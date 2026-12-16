// f11_speedcam.hpp - Offline speed camera DB (F11C 16-byte binary) + USB auto-sync + CDS GPS matcher.
// Strict C++98 (-fno-exceptions -fno-rtti) for QNX 6.5.0 GCC 4.4.2 and host unit tests.
#ifndef F11_SPEEDCAM_HPP
#define F11_SPEEDCAM_HPP

#include <ctype.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>

namespace f11cam {

struct CameraRec {
    int32_t lat_e6;
    int32_t lon_e6;
    uint16_t heading;    // 0..359 deg (car travel direction), >359 = omnidirectional
    uint8_t speed_kmh;   // 0 if unspecified (e.g. mobile/caution)
    uint8_t cam_type;    // 1=S(fixed), 2=T(signal+speed), 3=A(section start), 4=B(section end), 5=C(mobile/caution)
    uint16_t reserved1;
    uint16_t reserved2;
};

struct CameraHit {
    bool active;
    int dist_m;
    uint8_t speed_kmh;
    uint8_t cam_type;
    uint16_t heading;
    int32_t lat_e6;
    int32_t lon_e6;
    CameraHit() : active(false), dist_m(0), speed_kmh(0), cam_type(0), heading(0), lat_e6(0), lon_e6(0) {}
};

struct LatLess {
    bool operator()(const CameraRec& r, int32_t lat_e6) const { return r.lat_e6 < lat_e6; }
};

inline uint16_t rdU16(const uint8_t* p) {
    return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8));
}
inline uint32_t rdU32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline int32_t rdI32(const uint8_t* p) {
    return (int32_t)rdU32(p);
}

inline double angleDiff(double a, double b) {
    double d = fmod(a - b + 540.0, 360.0) - 180.0;
    return d < 0.0 ? -d : d;
}

inline bool parseJsonNumber(const char* s, const char* key, double& out) {
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* p = strstr(s, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':') ++p;
    if (!*p) return false;
    char* end = 0;
    double v = strtod(p, &end);
    if (end == p) return false;
    out = v;
    return true;
}

inline bool validateHeader(const uint8_t hdr[16], off_t fileSize, uint32_t& countOut, uint32_t& dateOut) {
    if (memcmp(hdr, "F11C", 4) != 0) return false;
    const uint16_t ver = rdU16(hdr + 4);
    if (ver != 1) return false;
    const uint32_t count = rdU32(hdr + 8);
    const uint32_t yyyymmdd = rdU32(hdr + 12);
    if (count == 0 || count > 500000u) return false;
    if (fileSize != (off_t)(16u + count * 16u)) return false;
    countOut = count;
    dateOut = yyyymmdd;
    return true;
}

class SpeedCamEngine {
public:
    SpeedCamEngine()
        : dbPath_("/var/opt/hmi/data/rw/NbtAndroidAutoRT/cameras.bin"),
          dbDate_(0), lastUsbCheckMs_(0), lastSyncMs_(0), lastSyncDate_(0),
          lastTripCheckMs_(0), lastTripMtime_(0),
          hasFix_(false), gpsMs_(0), lat_(0.0), lon_(0.0),
          hasPrevFix_(false), prevLat_(0.0), prevLon_(0.0), prevMs_(0),
          hasGpsHeading_(false), gpsHeading_(0.0),
          hasCdsHeading_(false), cdsHeading_(0.0),
          speedKmh_(0.0), loggedGps_(false) {}

    void setDbPath(const std::string& p) { dbPath_ = p; }
    uint32_t dbDate() const { return dbDate_; }
    size_t count() const { return recs_.size(); }
    bool hasGps() const { return hasFix_; }
    double lat() const { return lat_; }
    double lon() const { return lon_; }
    double speedKmh() const { return speedKmh_; }

    bool loadDb() {
        struct stat st;
        if (stat(dbPath_.c_str(), &st) != 0) return false;
        FILE* f = fopen(dbPath_.c_str(), "rb");
        if (!f) return false;
        uint8_t hdr[16];
        if (fread(hdr, 1, 16, f) != 16) { fclose(f); return false; }
        uint32_t cnt = 0, dt = 0;
        if (!validateHeader(hdr, st.st_size, cnt, dt)) { fclose(f); return false; }
        std::vector<CameraRec> tmp;
        tmp.resize(cnt);
        uint8_t buf[16 * 256];
        uint32_t idx = 0;
        while (idx < cnt) {
            const uint32_t chunk = (cnt - idx > 256u) ? 256u : (cnt - idx);
            if (fread(buf, 16, chunk, f) != chunk) { fclose(f); return false; }
            for (uint32_t i = 0; i < chunk; ++i) {
                const uint8_t* p = buf + i * 16;
                CameraRec& r = tmp[idx + i];
                r.lat_e6 = rdI32(p + 0);
                r.lon_e6 = rdI32(p + 4);
                r.heading = rdU16(p + 8);
                r.speed_kmh = p[10];
                r.cam_type = p[11];
                r.reserved1 = rdU16(p + 12);
                r.reserved2 = rdU16(p + 14);
            }
            idx += chunk;
        }
        fclose(f);
        recs_.swap(tmp);
        dbDate_ = dt;
        printf("[speedcam] loaded %u cameras (date %u) from %s\n",
               (unsigned)recs_.size(), (unsigned)dbDate_, dbPath_.c_str());
        return true;
    }

    // Check mounted USB drives every 10 s for a newer cameras.bin; copy atomically & reload.
    bool pollUsbSync(long long nowMs, const char* const* customPaths = 0, int customCount = 0) {
        if (lastUsbCheckMs_ != 0 && nowMs - lastUsbCheckMs_ < 10000) return false;
        lastUsbCheckMs_ = nowMs;
        static const char* const kDefaultUsb[] = {
            "/fs/usb0/cameras.bin", "/fs/usb0/CAMERAS.BIN",
            "/fs/usb1/cameras.bin", "/fs/usb1/CAMERAS.BIN",
            "/fs/usb2/cameras.bin", "/fs/usb2/CAMERAS.BIN"
        };
        const char* const* paths = customPaths ? customPaths : kDefaultUsb;
        const int nPaths = customPaths ? customCount : (int)(sizeof(kDefaultUsb) / sizeof(kDefaultUsb[0]));

        for (int i = 0; i < nPaths; ++i) {
            struct stat st;
            if (stat(paths[i], &st) != 0) continue;
            FILE* in = fopen(paths[i], "rb");
            if (!in) continue;
            uint8_t hdr[16];
            const size_t n = fread(hdr, 1, 16, in);
            uint32_t cnt = 0, dt = 0;
            const bool ok = (n == 16) && validateHeader(hdr, st.st_size, cnt, dt);
            if (!ok) { fclose(in); continue; }
            const bool newer = recs_.empty() || (dt > dbDate_) || (dt == dbDate_ && cnt != (uint32_t)recs_.size());
            if (!newer) { fclose(in); continue; }

            const std::string tmpPath = dbPath_ + ".tmp";
            FILE* out = fopen(tmpPath.c_str(), "wb");
            if (!out) { fclose(in); continue; }
            bool writeOk = (fwrite(hdr, 1, 16, out) == 16);
            uint8_t buf[16384];
            size_t total = 16;
            while (writeOk) {
                const size_t r = fread(buf, 1, sizeof(buf), in);
                if (r == 0) break;
                if (fwrite(buf, 1, r, out) != r) { writeOk = false; break; }
                total += r;
            }
            fflush(out);
            fsync(fileno(out));
            fclose(out);
            fclose(in);

            if (writeOk && total == (size_t)st.st_size && rename(tmpPath.c_str(), dbPath_.c_str()) == 0) {
                if (loadDb()) {
                    lastSyncMs_ = nowMs;
                    lastSyncDate_ = dbDate_;
                    printf("[speedcam] USB auto-sync OK from %s (date %u, %u cams)\n",
                           paths[i], (unsigned)dbDate_, (unsigned)recs_.size());
                    return true;
                }
            } else {
                unlink(tmpPath.c_str());
            }
        }
        return false;
    }

    // Returns brief 5 s HUD toast text after USB DB sync, or empty string.
    std::string syncToast(long long nowMs) const {
        if (lastSyncMs_ > 0 && nowMs - lastSyncMs_ < 5000) {
            char b[32];
            snprintf(b, sizeof(b), "CAM DB %u OK", (unsigned)lastSyncDate_);
            return std::string(b);
        }
        return std::string();
    }

    void setFix(double latDeg, double lonDeg, double cdsHeadingDeg, bool hasCdsHdg, double spdKmh, long long nowMs) {
        if (latDeg < -90.0 || latDeg > 90.0 || lonDeg < -180.0 || lonDeg > 180.0) return;
        if (fabs(latDeg) < 0.001 && fabs(lonDeg) < 0.001) return;

        if (hasPrevFix_) {
            const double dy = (latDeg - prevLat_) * 111320.0;
            const double dx = (lonDeg - prevLon_) * 111320.0 * cos(latDeg * 0.017453292519943295);
            const double stepM = sqrt(dx * dx + dy * dy);
            if (stepM >= 8.0 && stepM < 500.0) {
                double brg = atan2(dx, dy) * 57.29577951308232;
                if (brg < 0.0) brg += 360.0;
                gpsHeading_ = brg;
                hasGpsHeading_ = true;
                const double dtS = (double)(nowMs - prevMs_) / 1000.0;
                if (dtS >= 0.2 && dtS <= 10.0 && spdKmh <= 0.1) {
                    speedKmh_ = (stepM / dtS) * 3.6;
                }
                prevLat_ = latDeg; prevLon_ = lonDeg; prevMs_ = nowMs;
            } else if (stepM >= 500.0) {
                prevLat_ = latDeg; prevLon_ = lonDeg; prevMs_ = nowMs;
            }
        } else {
            hasPrevFix_ = true;
            prevLat_ = latDeg; prevLon_ = lonDeg; prevMs_ = nowMs;
        }

        if (hasCdsHdg && cdsHeadingDeg >= 0.0 && cdsHeadingDeg <= 360.0) {
            cdsHeading_ = fmod(cdsHeadingDeg, 360.0);
            hasCdsHeading_ = true;
        }
        if (spdKmh > 0.1) speedKmh_ = spdKmh;
        lat_ = latDeg;
        lon_ = lonDeg;
        hasFix_ = true;
        gpsMs_ = nowMs;
    }

    // Parse /fs/ram3/nbt-aa-trip written by aa_entry_plugin.cpp (navigation.GPSPosition / GPSExtendedInfo).
    void pollTripFile(const char* path, long long nowMs) {
        if (lastTripCheckMs_ != 0 && nowMs - lastTripCheckMs_ < 250) return;
        lastTripCheckMs_ = nowMs;
        struct stat st;
        if (stat(path, &st) != 0) return;
        if (st.st_mtime == lastTripMtime_ && hasFix_) return;
        lastTripMtime_ = st.st_mtime;

        FILE* f = fopen(path, "r");
        if (!f) return;
        char line[512];
        bool gotPos = false, gotHdg = false;
        double latV = 0.0, lonV = 0.0, hdgV = 0.0, spdV = 0.0;
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "navigation.GPSPosition ", 23) == 0) {
                const char* j = line + 23;
                if ((parseJsonNumber(j, "latitude", latV) || parseJsonNumber(j, "lat", latV)) &&
                    (parseJsonNumber(j, "longitude", lonV) || parseJsonNumber(j, "lon", lonV) || parseJsonNumber(j, "lng", lonV))) {
                    if (fabs(latV) > 180.0 && fabs(latV) < 1e8) latV *= 1e-6;
                    if (fabs(lonV) > 180.0 && fabs(lonV) < 1e8) lonV *= 1e-6;
                    gotPos = true;
                    if (!loggedGps_) {
                        printf("[speedcam] CDS GPSPosition: %.6f, %.6f (raw: %s", latV, lonV, j);
                        loggedGps_ = true;
                    }
                }
            } else if (strncmp(line, "navigation.GPSExtendedInfo ", 27) == 0) {
                const char* j = line + 27;
                if (parseJsonNumber(j, "heading", hdgV) || parseJsonNumber(j, "course", hdgV)) gotHdg = true;
                double s = 0.0;
                if (parseJsonNumber(j, "speed", s) && s >= 0.0) spdV = s;
            }
        }
        fclose(f);
        if (gotPos) setFix(latV, lonV, hdgV, gotHdg, spdV, nowMs);
    }

    // Query nearest matching speed camera ahead within dynamic alert range.
    CameraHit query(long long nowMs, bool includeMobileC) const {
        CameraHit best;
        if (recs_.empty() || !hasFix_) return best;
        if (nowMs - gpsMs_ > 15000) return best;
        // Korea sanity bounds (avoids 0,0 before GPS lock)
        if (lat_ < 32.0 || lat_ > 40.0 || lon_ < 124.0 || lon_ > 132.0) return best;

        double alertM = speedKmh_ * 8.0;
        if (alertM < 450.0) alertM = 450.0;
        if (alertM > 700.0) alertM = 700.0;

        const int32_t curLatE6 = (int32_t)floor(lat_ * 1e6 + 0.5);
        const int32_t dlatE6 = (int32_t)ceil((alertM / 111320.0) * 1e6) + 500;
        const int32_t minLat = curLatE6 - dlatE6;
        const int32_t maxLat = curLatE6 + dlatE6;

        const bool haveHdg = hasGpsHeading_ || hasCdsHeading_;
        const double carHdg = hasGpsHeading_ ? gpsHeading_ : cdsHeading_;
        const double cosLat = cos(lat_ * 0.017453292519943295);

        std::vector<CameraRec>::const_iterator it =
            std::lower_bound(recs_.begin(), recs_.end(), minLat, LatLess());
        double bestDist = 1e9;
        for (; it != recs_.end() && it->lat_e6 <= maxLat; ++it) {
            if (it->cam_type == 5 && !includeMobileC) continue;
            const double dy = (it->lat_e6 * 1e-6 - lat_) * 111320.0;
            const double dx = (it->lon_e6 * 1e-6 - lon_) * 111320.0 * cosLat;
            const double dist = sqrt(dx * dx + dy * dy);
            if (dist < 15.0 || dist > alertM) continue;

            if (haveHdg) {
                if (it->heading <= 359u && angleDiff(carHdg, (double)it->heading) > 45.0) continue;
                double brg = atan2(dx, dy) * 57.29577951308232;
                if (brg < 0.0) brg += 360.0;
                const double fwdDiff = angleDiff(carHdg, brg);
                if (fwdDiff > 38.0) continue;
                const double latOff = dist * sin(fwdDiff * 0.017453292519943295);
                if (latOff > 45.0) continue;
            }
            if (dist < bestDist) {
                bestDist = dist;
                best.active = true;
                best.dist_m = ((int)((dist + 5.0) / 10.0)) * 10;
                if (best.dist_m < 10) best.dist_m = 10;
                best.speed_kmh = it->speed_kmh;
                best.cam_type = it->cam_type;
                best.heading = it->heading;
                best.lat_e6 = it->lat_e6;
                best.lon_e6 = it->lon_e6;
            }
        }
        return best;
    }

    static std::string formatHudTopLine(const CameraHit& h, bool withDist) {
        const char* kind = "\xEB\x8B\xA8\xEC\x86\x8D"; // 단속
        if (h.cam_type == 1) kind = "\xEA\xB3\xA0\xEC\xA0\x95\xEC\x8B\x9D";       // 고정식
        else if (h.cam_type == 2) kind = "\xEC\x8B\xA0\xED\x98\xB8\xEA\xB3\xBC\xEC\x86\x8D"; // 신호과속
        else if (h.cam_type == 3) kind = "\xEA\xB5\xAC\xEA\xB0\x84\xEC\x8B\x9C\xEC\x9E\x91"; // 구간시작
        else if (h.cam_type == 4) kind = "\xEA\xB5\xAC\xEA\xB0\x84\xEC\xA2\x85\xEB\xA3\x8C"; // 구간종료
        else if (h.cam_type == 5) kind = "\xEC\x9D\xB4\xEB\x8F\x99\xEC\x8B\x9D";             // 이동식
        char buf[64];
        if (withDist) {
            if (h.speed_kmh > 0) snprintf(buf, sizeof(buf), "[%u] %s %dm", (unsigned)h.speed_kmh, kind, h.dist_m);
            else snprintf(buf, sizeof(buf), "%s %dm", kind, h.dist_m);
        } else {
            if (h.speed_kmh > 0) snprintf(buf, sizeof(buf), "[%u] %s", (unsigned)h.speed_kmh, kind);
            else snprintf(buf, sizeof(buf), "%s", kind);
        }
        return std::string(buf);
    }

private:
    std::string dbPath_;
    std::vector<CameraRec> recs_;
    uint32_t dbDate_;
    long long lastUsbCheckMs_;
    long long lastSyncMs_;
    uint32_t lastSyncDate_;
    long long lastTripCheckMs_;
    time_t lastTripMtime_;
    bool hasFix_;
    long long gpsMs_;
    double lat_, lon_;
    bool hasPrevFix_;
    double prevLat_, prevLon_;
    long long prevMs_;
    bool hasGpsHeading_;
    double gpsHeading_;
    bool hasCdsHeading_;
    double cdsHeading_;
    double speedKmh_;
    bool loggedGps_;
};

}  // namespace f11cam

#endif  // F11_SPEEDCAM_HPP
