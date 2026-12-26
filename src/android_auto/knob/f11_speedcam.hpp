// f11_speedcam.hpp - Offline speed camera DB (F11C 16-byte binary) + USB auto-sync + CDS GPS matcher.
// Strict C++98 (-fno-exceptions -fno-rtti) for QNX 6.5.0 GCC 4.4.2 and host unit tests.
#ifndef F11_SPEEDCAM_HPP
#define F11_SPEEDCAM_HPP

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef __QNXNTO__
#include <sys/neutrino.h>
#endif
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>

namespace f11cam {

// Only accepted GPS steps count. Normal forward travel cancels a short bend.
struct SectionProgress {
    double lostM;
    unsigned samples;
    SectionProgress() : lostM(0), samples(0) {}
    bool departed(double step, double forward, double seconds) {
        if (seconds > 6 || step > 150) {
            *this = SectionProgress();  // tunnel or discontinuity
            return false;
        }
        if (step < 3 || step / seconds < 2) return false;
        if (forward < step * 0.55) {
            lostM += step;
            ++samples;
        } else {
            lostM = std::max(0.0, lostM - 2 * step);
            if (!lostM) samples = 0;
        }
        return lostM >= 250 && samples >= 5;
    }
};

inline long long monoMs() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000LL + (long long)(t.tv_nsec / 1000000L);
}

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
    int raw_dist_m;  // before display compensation
    int dist_m;
    uint8_t speed_kmh;
    uint8_t cam_type;    // 1..5 spot camera, 6 = active section-average zone
    uint16_t heading;
    int32_t lat_e6;
    int32_t lon_e6;
    int avg_kmh;         // >0 when inside section enforcement zone
    bool over_limit;     // true when avg_kmh > speed_kmh
    CameraHit() : active(false), raw_dist_m(0), dist_m(0), speed_kmh(0), cam_type(0), heading(0),
                  lat_e6(0), lon_e6(0), avg_kmh(0), over_limit(false) {}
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

inline void geoDistBrg(double lat1, double lon1, double lat2, double lon2, double& distM, double& brgDeg) {
    const double dy = (lat2 - lat1) * 111320.0;
    const double dx = (lon2 - lon1) * 111320.0 * cos(lat1 * 0.017453292519943295);
    distM = sqrt(dx * dx + dy * dy);
    double b = atan2(dx, dy) * 57.29577951308232;
    if (b < 0.0) b += 360.0;
    brgDeg = b;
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

// The caller restarts elapsed time when a turn releases the HUD line.
inline bool showStreetPhase(const CameraHit& cam, long long elapsedMs, bool hasStreet) {
    return hasStreet && cam.dist_m > 300 && !cam.over_limit && (elapsedMs / 3000) % 2 == 1;
}

// HUD lead only. Keep raw geometry for camera selection and section gates.
inline int cameraLeadM(double kmh, long long ageMs) {
    if (ageMs < 0 || ageMs > 2500 || !(kmh >= 5.0 && kmh <= 300.0)) return 0;
    const double lead = kmh * 1.5 / 3.6;
    return lead >= 30.0 ? 30 : (int)(lead + 0.5);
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
          speedKmh_(0.0), speedMs_(-1), loggedGps_(false), loggedRead_(false),
          gpsDevPath_("/dev/nav/gps"), gpsThreadStarted_(false), gpsStop_(0),
          ubxLen_(0), lastTow_(0xffffffffu), ubxFixType_(3), ubxHasHeading_(false),
          ubxHeading_(0.0), ubxSpeedKmh_(0.0), ubxVelocityMs_(-1),
          armedStart_(false), armedLat_(0.0), armedLon_(0.0), armedHdg_(0.0),
          armedSpd_(0), armedDistM_(9999.0), armedMs_(0),
          secActive_(false), secStartMs_(0), secLastMs_(0),
          secLastLat_(0.0), secLastLon_(0.0), secDistM_(0.0),
          secEndLat_(0.0), secEndLon_(0.0), secTotalM_(0.0),
          secMinRemM_(999999.0), secLimitKmh_(0), secHasEnd_(false),
          secStartLatE6_(0), secStartLonE6_(0),
          lastGpsLogMs_(0), lastMissLogMs_(0), lastStatLogMs_(0),
          lastHitLatE6_(0), lastHitLonE6_(0), lastHitType_(0),
          readCount_(0), posCount_(0), velCount_(0) {
        pthread_mutex_init(&gpsMx_, 0);
    }

    ~SpeedCamEngine() {
        gpsStop_ = 1;
        pthread_mutex_destroy(&gpsMx_);
    }

    void setDbPath(const std::string& p) { dbPath_ = p; }
    void setGpsDevice(const std::string& p) { gpsDevPath_ = p; }
    uint32_t dbDate() const { return dbDate_; }
    size_t count() const { return recs_.size(); }
    bool hasGps() const { return hasFix_; }
    double lat() const { return lat_; }
    double lon() const { return lon_; }
    bool freshSpeed(long long now, double& speed) const {
        pthread_mutex_lock(&gpsMx_);
        const bool valid = speedMs_ >= 0 && now >= speedMs_ && now - speedMs_ <= 2500;
        speed = valid ? speedKmh_ : 0.0;
        pthread_mutex_unlock(&gpsMx_);
        return valid;
    }
    double speedKmh() const {
        pthread_mutex_lock(&gpsMx_);
        const double speed = speedKmh_;
        pthread_mutex_unlock(&gpsMx_);
        return speed;
    }
    bool heading(double& degOut) const {
        pthread_mutex_lock(&gpsMx_);
        const bool ok = hasCdsHeading_ || hasGpsHeading_;
        if (ok) degOut = hasCdsHeading_ ? cdsHeading_ : gpsHeading_;
        pthread_mutex_unlock(&gpsMx_);
        return ok;
    }

    struct RecLatCmp {
        bool operator()(const CameraRec& a, const CameraRec& b) const { return a.lat_e6 < b.lat_e6; }
    };

    bool loadDb() {
        struct stat st;
        if (stat(dbPath_.c_str(), &st) != 0) {
            printf("[speedcam] DB not found: %s\n", dbPath_.c_str());
            return false;
        }
        FILE* f = fopen(dbPath_.c_str(), "rb");
        if (!f) {
            printf("[speedcam] failed to open DB: %s\n", dbPath_.c_str());
            return false;
        }
        uint8_t hdr[16];
        if (fread(hdr, 1, 16, f) != 16) { fclose(f); return false; }
        uint32_t cnt = 0, dt = 0;
        if (!validateHeader(hdr, st.st_size, cnt, dt)) {
            printf("[speedcam] invalid DB header/size: %s (%ld bytes)\n", dbPath_.c_str(), (long)st.st_size);
            fclose(f);
            return false;
        }
        std::vector<CameraRec> tmp;
        tmp.resize(cnt);
        uint8_t buf[16 * 256];
        uint32_t idx = 0;
        bool sorted = true;
        int32_t prevLat = -2147483647;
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
                if (r.lat_e6 < prevLat) sorted = false;
                prevLat = r.lat_e6;
            }
            idx += chunk;
        }
        fclose(f);
        if (!sorted) {
            printf("[speedcam] DB unsorted by lat_e6, sorting %u records\n", (unsigned)tmp.size());
            std::sort(tmp.begin(), tmp.end(), RecLatCmp());
        }
        recs_.swap(tmp);
        sectionEnds_.clear();
        for (size_t i = 0; i < recs_.size(); ++i) {
            if (recs_[i].cam_type == 4) sectionEnds_.push_back(i);
        }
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

        pthread_mutex_lock(&gpsMx_);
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
                if (dtS >= 0.2 && dtS <= 10.0 && spdKmh < 0.0) {
                    speedKmh_ = (stepM / dtS) * 3.6;
                    speedMs_ = nowMs;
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
        // Zero is a measured stop. Only a missing speed (-1) permits position fallback.
        if (spdKmh >= 0.0) { speedKmh_ = spdKmh; speedMs_ = nowMs; }
        lat_ = latDeg;
        lon_ = lonDeg;
        hasFix_ = true;
        gpsMs_ = nowMs;
        if (secActive_) {
            const double dtS = (double)(nowMs - secLastMs_) / 1000.0;
            if (dtS > 0.05) {
                double stepM = 0.0, dummyBrg = 0.0;
                geoDistBrg(secLastLat_, secLastLon_, latDeg, lonDeg, stepM, dummyBrg);
                if (stepM >= 2.0 && (stepM / dtS) <= 65.0) {
                    double forward = stepM;
                    if (secHasEnd_) {
                        double oldRange, newRange, bearing;
                        geoDistBrg(secLastLat_, secLastLon_, secEndLat_, secEndLon_, oldRange, bearing);
                        geoDistBrg(latDeg, lonDeg, secEndLat_, secEndLon_, newRange, bearing);
                        forward = oldRange - newRange;
                    } else if (secHeading_ <= 359) {
                        forward = stepM * cos(angleDiff(dummyBrg, secHeading_) * 0.017453292519943295);
                    }
                    if (progress_.departed(stepM, forward, dtS)) secDeparted_ = true;
                    secDistM_ += stepM;
                    secLastLat_ = latDeg;
                    secLastLon_ = lonDeg;
                    secLastMs_ = nowMs;
                }
            }
        }
        pthread_mutex_unlock(&gpsMx_);
    }

    // Feed raw bytes from /dev/nav/gps (devc-navsens 8B header + standard u-blox UBX 0xB5 0x62 frames).
    void feedUbxBytes(const uint8_t* data, size_t len, long long nowMs) {
        size_t pos = 0;
        while (pos < len) {
            const size_t space = sizeof(ubxBuf_) - ubxLen_;
            if (space == 0) {
                // Keep tail in case sync starts near end
                memmove(ubxBuf_, ubxBuf_ + sizeof(ubxBuf_) / 2, sizeof(ubxBuf_) / 2);
                ubxLen_ = sizeof(ubxBuf_) / 2;
                continue;
            }
            const size_t take = (len - pos < space) ? (len - pos) : space;
            memcpy(ubxBuf_ + ubxLen_, data + pos, take);
            ubxLen_ += take;
            pos += take;

            size_t i = 0;
            while (i + 8 <= ubxLen_) {
                if (ubxBuf_[i] == 0xB5 && ubxBuf_[i + 1] == 0x62) {
                    const uint8_t cls = ubxBuf_[i + 2];
                    const uint8_t mid = ubxBuf_[i + 3];
                    const uint16_t plen = rdU16(ubxBuf_ + i + 4);
                    if (plen > 1024u) { ++i; continue; }
                    if (i + 6u + plen + 2u > ubxLen_) break; // wait for rest of frame
                    uint8_t cka = 0, ckb = 0;
                    for (size_t k = i + 2; k < i + 6u + plen; ++k) {
                        cka = (uint8_t)(cka + ubxBuf_[k]);
                        ckb = (uint8_t)(ckb + cka);
                    }
                    if (cka == ubxBuf_[i + 6u + plen] && ckb == ubxBuf_[i + 6u + plen + 1u]) {
                        handleUbxFrame(cls, mid, ubxBuf_ + i + 6, plen, nowMs);
                        i += 6u + plen + 2u;
                        continue;
                    }
                }
                ++i;
            }
            if (i > 0) {
                memmove(ubxBuf_, ubxBuf_ + i, ubxLen_ - i);
                ubxLen_ -= i;
            }
        }
    }

    // Start detached blocking reader thread for HU_NBT /dev/nav/gps (QNX devc-navsens requires blocking read()).
    void pollUbxDevice(long long /*nowMs*/) {
        if (gpsThreadStarted_) return;
        gpsThreadStarted_ = true;
        pthread_t th;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&th, &attr, &SpeedCamEngine::ubxThreadEntry, this) != 0) {
            gpsThreadStarted_ = false;
        }
        pthread_attr_destroy(&attr);
    }

    // Parse /fs/ram3/nbt-aa-trip written by aa_entry_plugin.cpp (fallback if CDS ever provides GPS).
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
        double latV = 0.0, lonV = 0.0, hdgV = 0.0, spdV = -1.0;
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

    // Query nearest matching speed camera ahead within dynamic alert range,
    // and track section-average speed enforcement zones (type 3 start -> type 4 end).
    CameraHit query(long long nowMs, bool includeMobileC) {
        CameraHit best;
        if (recs_.empty()) return best;

        pthread_mutex_lock(&gpsMx_);
        const bool fix = hasFix_;
        const long long gMs = gpsMs_;
        const double curLat = lat_;
        const double curLon = lon_;
        const bool haveHdg = hasGpsHeading_ || hasCdsHeading_;
        const double carHdg = hasGpsHeading_ ? gpsHeading_ : cdsHeading_;
        const double curSpd = speedKmh_;
        const int leadM = cameraLeadM(curSpd, speedMs_ < 0 ? -1 : nowMs - speedMs_);
        const bool inSec = secActive_;
        const bool departed = inSec && secDeparted_;
        const double secDist = secDistM_;
        const long long secStartMs = secStartMs_;
        pthread_mutex_unlock(&gpsMx_);

        if (lastStatLogMs_ == 0 || nowMs - lastStatLogMs_ >= 10000) {
            lastStatLogMs_ = nowMs;
            printf("[speedcam] STAT: fix=%d age=%lldms spd=%.0f hdgOk=%d hdg=%.0f lat=%.5f lon=%.5f fixT=%u r=%u p=%u v=%u\n",
                   (int)fix, fix ? (nowMs - gMs) : -1LL, curSpd, (int)haveHdg, carHdg,
                   curLat, curLon, (unsigned)ubxFixType_, (unsigned)readCount_,
                   (unsigned)posCount_, (unsigned)velCount_);
        }

        if (!fix) return best;
        if (nowMs - gMs > 15000) return best;
        // Korea sanity bounds (avoids 0,0 before GPS lock)
        if (curLat < 32.0 || curLat > 40.0 || curLon < 124.0 || curLon > 132.0) return best;
        if (!haveHdg) return best;   // do not false-trigger while parked with unknown heading

        if (curSpd >= 3.0 && (lastGpsLogMs_ == 0 || nowMs - lastGpsLogMs_ >= 10000)) {
            lastGpsLogMs_ = nowMs;
            printf("[speedcam] GPS: lat=%.6f lon=%.6f spd=%.0f hdg=%.0f\n", curLat, curLon, curSpd, carHdg);
        }

        double alertM = curSpd * 10.0;   // 50 km/h -> 500 m ... 90 km/h+ -> 900 m
        if (alertM < 500.0) alertM = 500.0;
        if (alertM > 900.0) alertM = 900.0;

        alertM += 200.0 + leadM; // extra lead only for well aligned approaches
        const int32_t curLatE6 = (int32_t)floor(curLat * 1e6 + 0.5);
        const int32_t dlatE6 = (int32_t)ceil((alertM / 111320.0) * 1e6) + 500;
        const int32_t minLat = curLatE6 - dlatE6;
        const int32_t maxLat = curLatE6 + dlatE6;

        const double cosLat = cos(curLat * 0.017453292519943295);

        std::vector<CameraRec>::const_iterator it =
            std::lower_bound(recs_.begin(), recs_.end(), minLat, LatLess());
        double bestLat = 0;
        double bestFwd = 0.0;
        double bestDist = 1e9;
        double missDist = 1e9;
        uint8_t missType = 0, missSpd = 0;
        uint16_t missCamHdg = 0;
        double missFwd = 0.0, missLat = 0.0;
        for (; it != recs_.end() && it->lat_e6 <= maxLat; ++it) {
            if (it->cam_type == 5 && !includeMobileC) continue;
            const double dy = (it->lat_e6 * 1e-6 - curLat) * 111320.0;
            const double dx = (it->lon_e6 * 1e-6 - curLon) * 111320.0 * cosLat;
            const double dist = sqrt(dx * dx + dy * dy);
            if (dist < 15.0 || dist > alertM) continue;

            double brg = atan2(dx, dy) * 57.29577951308232;
            if (brg < 0.0) brg += 360.0;
            const double fwdDiff = angleDiff(carHdg, brg);
            const double latOff = dist * sin(fwdDiff * 0.017453292519943295);
            // Keep the extra 200 m for straight approaches. Unknown headings
            // cannot corroborate the approach, so use a narrower corridor.
            const bool early = dist > alertM - 200.0;
            const bool known = it->heading <= 359u;
            const double lateralLimit = !known ? 14.0 : early ? 18.0 : 24.0;
            const bool hdgOk = !known || angleDiff(carHdg, it->heading) <= (early ? 15.0 : 35.0);
            if (!hdgOk || fwdDiff > 35.0 || latOff > lateralLimit) {
                if (dist < 450.0 && fwdDiff <= 80.0 && dist < missDist) {
                    missDist = dist;
                    missType = it->cam_type;
                    missSpd = it->speed_kmh;
                    missCamHdg = it->heading;
                    missFwd = fwdDiff;
                    missLat = latOff;
                }
                continue;
            }

            if (dist < bestDist) {
                bestLat = latOff;
                bestFwd = fwdDiff;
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
        if (best.active) {
            if (best.lat_e6 != lastHitLatE6_ || best.lon_e6 != lastHitLonE6_ || best.cam_type != lastHitType_) {
                lastHitLatE6_ = best.lat_e6;
                lastHitLonE6_ = best.lon_e6;
                lastHitType_ = best.cam_type;
                printf("[speedcam] HIT: type=%u spd=%u dist=%dm camHdg=%u carHdg=%.0f mono_ms=%lld lateral=%.1f age_ms=%lld\n",
                       (unsigned)best.cam_type, (unsigned)best.speed_kmh, best.dist_m,
                       (unsigned)best.heading, carHdg, nowMs, bestLat, nowMs-gMs);
            }
        } else {
            lastHitType_ = 0;
            if (missDist < 450.0 && (lastMissLogMs_ == 0 || nowMs - lastMissLogMs_ >= 5000)) {
                lastMissLogMs_ = nowMs;
                printf("[speedcam] NEAR-MISS: d=%.0fm type=%u spd=%u camHdg=%u carHdg=%.0f fwd=%.0f lat=%.0fm\n",
                       missDist, (unsigned)missType, (unsigned)missSpd, (unsigned)missCamHdg,
                       carHdg, missFwd, missLat);
            }
        }

        // Spot camera over the limit (section zones set over_limit below from the running average)
        if (best.active && best.speed_kmh > 0 && curSpd > (double)best.speed_kmh) best.over_limit = true;

        // Update section-average state machine
        if (departed) {
            armedStart_ = false;
            clearSection("sustained route divergence");
        }
        updateSection(nowMs, curLat, curLon, curSpd, best, inSec && !departed, secDist, secStartMs);

        // Compute live average speed if inside a section
        if (secActive_) {
            const double elapsedS = (double)(nowMs - secStartMs_) / 1000.0;
            const int avgKmh = (elapsedS >= 3.0) ? (int)((secDist / elapsedS) * 3.6 + 0.5) : (int)(curSpd + 0.5);
            const bool over = (secLimitKmh_ > 0 && avgKmh > (int)secLimitKmh_);
            if (best.active) {
                // Attach live average when approaching the section exit camera
                if (best.cam_type == 4) {
                    best.avg_kmh = avgKmh;
                    best.over_limit = over;
                }
            } else {
                best.active = true;
                best.cam_type = 6;
                best.speed_kmh = secLimitKmh_;
                best.avg_kmh = avgKmh;
                best.over_limit = over;
                if (secHasEnd_) {
                    double remM = 0.0, dummyB = 0.0;
                    geoDistBrg(curLat, curLon, secEndLat_, secEndLon_, remM, dummyB);
                    const long long fixAgeMsSec = (nowMs > gMs) ? (nowMs - gMs) : 0;
                    if (fixAgeMsSec > 0 && fixAgeMsSec <= 1500 && curSpd >= 5.0) {
                        remM -= (curSpd / 3.6) * ((double)fixAgeMsSec / 1000.0);
                        if (remM < 10.0) remM = 10.0;
                    }
                    best.dist_m = (remM >= 1000.0)
                        ? (((int)((remM + 50.0) / 100.0)) * 100)
                        : (((int)((remM + 5.0) / 10.0)) * 10);
                    if (best.dist_m < 10) best.dist_m = 10;
                } else {
                    best.dist_m = 0;
                }
            }
        }
        best.raw_dist_m = best.dist_m;
        const long long fixAgeMs = (nowMs > gMs) ? (nowMs - gMs) : 0;
        double drM = 0.0;
        if (best.active && best.cam_type != 6 && fixAgeMs > 0 && fixAgeMs <= 1500 && curSpd >= 5.0) {
            drM = (curSpd / 3.6) * ((double)fixAgeMs / 1000.0) * cos(bestFwd * 0.017453292519943295);
            if (drM < 0.0) drM = 0.0;
        }
        if (best.active && best.cam_type != 6 && (leadM > 0 || drM > 0.0)) {
            const int meters = (int)(bestDist - drM - leadM + 5.0);
            best.dist_m = meters < 10 ? 10 : (meters / 10) * 10;
        }
        return best;
    }

    static void formatDist(int distM, std::string& distOut, std::string& unitOut) {
        char buf[16];
        if (distM >= 1000) {
            snprintf(buf, sizeof(buf), "%.1f", (double)distM / 1000.0);
            distOut = buf;
            unitOut = "km";
        } else if (distM > 0) {
            snprintf(buf, sizeof(buf), "%d", distM);
            distOut = buf;
            unitOut = "m";
        } else {
            distOut = "--";
            unitOut = "";
        }
    }

    static std::string formatHudTopLine(const CameraHit& h, bool withDist, bool warningPhase = false, bool compact = false) {
        if (h.over_limit && warningPhase) return "!!\xEA\xB2\xBD\xEA\xB3\xA0!!"; // !!경고!!
        // Between warning flashes keep the camera identity and speed limit.
        char buf[64];
        if (compact && withDist && (h.cam_type == 6 || (h.cam_type == 4 && h.avg_kmh > 0))) {
            snprintf(buf, sizeof(buf), "[%u] %s%d %dm", (unsigned)h.speed_kmh,
                     h.cam_type == 4 ? "끝" : "평", h.avg_kmh, h.dist_m);
            return std::string(buf);
        }
        if (h.cam_type == 6) {
            // Active section-average cruising
            if (withDist) {
                if (h.dist_m >= 1000) {
                    snprintf(buf, sizeof(buf), "[%u] \xED\x8F\x89%d %.1fkm",
                             (unsigned)h.speed_kmh, h.avg_kmh, (double)h.dist_m / 1000.0);
                } else {
                    snprintf(buf, sizeof(buf), "[%u] \xED\x8F\x89%d %dm",
                             (unsigned)h.speed_kmh, h.avg_kmh, h.dist_m);
                }
            } else {
                snprintf(buf, sizeof(buf), "[%u] \xED\x8F\x89\xEA\xB7\xA0 %dkm/h",
                         (unsigned)h.speed_kmh, h.avg_kmh);
            }
            return std::string(buf);
        }
        if (h.cam_type == 4 && h.avg_kmh > 0) {
            // Approaching section exit gate while tracking average
            if (withDist) {
                snprintf(buf, sizeof(buf), "[%u] \xEC\xA2\x85\xEB\xA3\x8C \xED\x8F\x89%d %dm",
                         (unsigned)h.speed_kmh, h.avg_kmh, h.dist_m);
            } else {
                snprintf(buf, sizeof(buf), "[%u] \xEC\xA2\x85\xEB\xA3\x8C \xED\x8F\x89%d",
                         (unsigned)h.speed_kmh, h.avg_kmh);
            }
            return std::string(buf);
        }
        const char* kind = "\xEB\x8B\xA8\xEC\x86\x8D"; // 단속
        if (h.cam_type == 1) kind = "\xEA\xB3\xA0\xEC\xA0\x95\xEC\x8B\x9D";       // 고정식
        else if (h.cam_type == 2) kind = "\xEC\x8B\xA0\xED\x98\xB8\xEA\xB3\xBC\xEC\x86\x8D"; // 신호과속
        else if (h.cam_type == 3) kind = "\xEA\xB5\xAC\xEA\xB0\x84\xEC\x8B\x9C\xEC\x9E\x91"; // 구간시작
        else if (h.cam_type == 4) kind = "\xEA\xB5\xAC\xEA\xB0\x84\xEC\xA2\x85\xEB\xA3\x8C"; // 구간종료
        else if (h.cam_type == 5) kind = "\xEC\x9D\xB4\xEB\x8F\x99\xEC\x8B\x9D";             // 이동식
        if (compact && withDist) {
            const char* const shortNames[] = {"단속","고정","신호","시작","종료","이동"};
            kind = shortNames[h.cam_type <= 5 ? h.cam_type : 0];
        }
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
    // Reopening devc-navsens can replay a buffered position. Only advance
    // gpsMs_ on a newer GPS epoch, including the Sunday week rollover.
    bool newPosition(const uint8_t* pay) {
        const uint32_t week = 604800000u;
        const uint32_t tow = rdU32(pay);
        if (tow >= week) return false;
        if (lastTow_ != 0xffffffffu) {
            const uint32_t delta = (tow + week - lastTow_) % week;
            if (!delta || delta > week / 2) return false;
        }
        lastTow_ = tow;
        return true;
    }

    void handleUbxFrame(uint8_t cls, uint8_t mid, const uint8_t* pay, uint16_t len, long long nowMs) {
        if (cls == 0x01 && mid == 0x03 && len >= 16) {          // UBX-NAV-STATUS
            ubxFixType_ = pay[4];
        } else if (cls == 0x01 && mid == 0x12 && len >= 36) {   // UBX-NAV-VELNED
            ++velCount_;
            const uint32_t gSpdCmS = rdU32(pay + 20);
            const int32_t hdgE5 = rdI32(pay + 24);
            ubxVelocityMs_ = nowMs;
            ubxSpeedKmh_ = (double)gSpdCmS * 0.036;
            if (ubxSpeedKmh_ >= 5.0) {
                double h = (double)hdgE5 * 1e-5;
                while (h < 0.0) h += 360.0;
                ubxHeading_ = fmod(h, 360.0);
                ubxHasHeading_ = true;
            }
        } else if (cls == 0x01 && mid == 0x02 && len >= 28) {   // UBX-NAV-POSLLH
            ++posCount_;
            const double lon = (double)rdI32(pay + 4) * 1e-7;
            const double lat = (double)rdI32(pay + 8) * 1e-7;
            const uint32_t hAccMm = rdU32(pay + 20);
            if (ubxFixType_ >= 1 && hAccMm < 200000u &&
                lat >= 32.0 && lat <= 40.0 && lon >= 124.0 && lon <= 132.0 && newPosition(pay)) {
                if (!loggedGps_) {
                    printf("[speedcam] UBX GPS lock: lat=%.6f, lon=%.6f, hAcc=%.1fm, fix=%u\n",
                           lat, lon, hAccMm / 1000.0, (unsigned)ubxFixType_);
                    loggedGps_ = true;
                }
                const bool haveVelocity = ubxVelocityMs_ >= 0 && nowMs - ubxVelocityMs_ <= 1500;
                setFix(lat, lon, ubxHeading_, ubxHasHeading_, haveVelocity ? ubxSpeedKmh_ : -1.0, nowMs);
            }
        } else if (cls == 0x01 && mid == 0x07 && len >= 92) {   // UBX-NAV-PVT
            const uint8_t fix = pay[20];
            if (fix >= 1 && newPosition(pay)) {
                const double lon = (double)rdI32(pay + 24) * 1e-7;
                const double lat = (double)rdI32(pay + 28) * 1e-7;
                const double spd = (double)rdI32(pay + 60) * 0.0036;
                double h = (double)rdI32(pay + 64) * 1e-5;
                while (h < 0.0) h += 360.0;
                const bool hasH = (spd >= 5.0);
                if (!loggedGps_) {
                    printf("[speedcam] UBX PVT lock: lat=%.6f, lon=%.6f, spd=%.1f\n", lat, lon, spd);
                    loggedGps_ = true;
                }
                setFix(lat, lon, fmod(h, 360.0), hasH, spd, nowMs);
            }
        }
    }

    static void* ubxThreadEntry(void* arg) {
        static_cast<SpeedCamEngine*>(arg)->ubxThreadLoop();
        return 0;
    }

    void ubxThreadLoop() {
        uint8_t tmp[512];
        unsigned opened = 0;
        while (!gpsStop_) {
            const int fd = open(gpsDevPath_.c_str(), O_RDONLY);
            if (fd < 0) {
                if (!loggedRead_) {
                    printf("[speedcam] open %s failed (errno=%d)\n", gpsDevPath_.c_str(), errno);
                }
                usleep(2000000);
                continue;
            }
            ++opened;
            if (opened <= 2 || opened % 100 == 0)
                printf("[speedcam] native GPS open #%u (bounded read fd=%d)\n", opened, fd);
            ubxLen_ = 0;
            bool received = false;
            while (!gpsStop_) {
#ifdef __QNXNTO__
                // The F11 driver stalls in REPLY after two epochs. Its timed
                // read can return EINTR instead of ETIMEDOUT. Reopen on both.
                const _Uint64t ns = 1400000000ULL;
                if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                                 NULL, &ns, NULL) < 0) {
                    if (opened <= 2) printf("[speedcam] GPS timer failed errno=%d\n", errno);
                    break;
                }
#endif
                const ssize_t n = read(fd, tmp, sizeof(tmp));
                if (n > 0) {
                    received = true;
                    ++readCount_;
                    if (!loggedRead_) {
                        printf("[speedcam] native GPS first read: %d bytes (%02X %02X %02X %02X %02X %02X %02X %02X)\n",
                               (int)n,
                               n > 0 ? tmp[0] : 0, n > 1 ? tmp[1] : 0, n > 2 ? tmp[2] : 0, n > 3 ? tmp[3] : 0,
                               n > 4 ? tmp[4] : 0, n > 5 ? tmp[5] : 0, n > 6 ? tmp[6] : 0, n > 7 ? tmp[7] : 0);
                        loggedRead_ = true;
                    }
                    feedUbxBytes(tmp, (size_t)n, monoMs());
                } else {
                    if (opened <= 2 || opened % 100 == 0)
                        printf("[speedcam] GPS reopen (n=%d, errno=%d)\n", (int)n, errno);
                    break;
                }
            }
            close(fd);
            if (!gpsStop_) usleep(received ? 150000 : 1000000);
        }
    }

    std::string dbPath_;
    std::vector<CameraRec> recs_;
    uint32_t dbDate_;
    long long lastUsbCheckMs_;
    long long lastSyncMs_;
    uint32_t lastSyncDate_;
    long long lastTripCheckMs_;
    time_t lastTripMtime_;
    mutable pthread_mutex_t gpsMx_;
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
    long long speedMs_;
    bool loggedGps_;
    bool loggedRead_;
    std::string gpsDevPath_;
    bool gpsThreadStarted_;
    volatile int gpsStop_;
    uint8_t ubxBuf_[4096];
    size_t ubxLen_;
    uint32_t lastTow_;
    uint8_t ubxFixType_;
    bool ubxHasHeading_;
    void enterSection(long long nowMs, double curLat, double curLon,
                      int32_t startLatE6, int32_t startLonE6, double startHdg, uint8_t limitKmh) {
        // Find nearest matching section-end camera (type 4) within 300m..25km ahead
        const double sLat = startLatE6 * 1e-6;
        const double sLon = startLonE6 * 1e-6;
        bool found = false;
        double bestD = 1e9;
        double eLat = 0.0, eLon = 0.0;
        for (size_t i = 0; i < sectionEnds_.size(); ++i) {
            const CameraRec& e = recs_[sectionEnds_[i]];
            if (limitKmh > 0 && e.speed_kmh > 0 && e.speed_kmh != limitKmh) continue;
            double d = 0.0, brg = 0.0;
            geoDistBrg(sLat, sLon, e.lat_e6 * 1e-6, e.lon_e6 * 1e-6, d, brg);
            if (d < 300.0 || d > 25000.0) continue;
            if (startHdg <= 359.0 && angleDiff(startHdg, brg) > 75.0) continue;
            if (e.heading <= 359u && startHdg <= 359.0 && angleDiff(startHdg, (double)e.heading) > 85.0) continue;
            if (d < bestD) {
                bestD = d;
                eLat = e.lat_e6 * 1e-6;
                eLon = e.lon_e6 * 1e-6;
                found = true;
            }
        }
        pthread_mutex_lock(&gpsMx_);
        secActive_ = true;
        progress_ = SectionProgress();
        secDeparted_ = false;
        secHeading_ = startHdg;
        secStartMs_ = nowMs;
        secLastMs_ = nowMs;
        secLastLat_ = curLat;
        secLastLon_ = curLon;
        secDistM_ = 0.0;
        secLimitKmh_ = limitKmh;
        secHasEnd_ = found;
        secEndLat_ = eLat;
        secEndLon_ = eLon;
        secTotalM_ = found ? bestD : 15000.0;
        secMinRemM_ = secTotalM_;
        secStartLatE6_ = startLatE6;
        secStartLonE6_ = startLonE6;
        pthread_mutex_unlock(&gpsMx_);
        printf("[speedcam] SECTION ENTER: limit=%u km/h, end=%s (%.0fm)\n",
               (unsigned)limitKmh, found ? "matched" : "timeout-only", secTotalM_);
    }

    void clearSection(const char* reason) {
        if (!secActive_) return;
        pthread_mutex_lock(&gpsMx_);
        secActive_ = false;
        secDistM_ = 0.0;
        secHasEnd_ = false;
        pthread_mutex_unlock(&gpsMx_);
        printf("[speedcam] SECTION EXIT (%s)\n", reason);
    }

    void updateSection(long long nowMs, double curLat, double curLon, double curSpd,
                       const CameraHit& spot, bool inSec, double secDist, long long secStartMs) {
        // 1. Arm / trigger on approaching or passing a section-start camera (type 3)
        if (spot.active && spot.cam_type == 3) {
            const bool sameAsActive = inSec && spot.lat_e6 == secStartLatE6_ && spot.lon_e6 == secStartLonE6_;
            if (!sameAsActive) {
                armedStart_ = true;
                armedLat_ = spot.lat_e6 * 1e-6;
                armedLon_ = spot.lon_e6 * 1e-6;
                armedHdg_ = (double)spot.heading;
                armedSpd_ = spot.speed_kmh;
                armedDistM_ = (double)spot.dist_m;
                armedMs_ = nowMs;
                if (spot.dist_m <= 65 && curSpd >= 10.0) {
                    armedStart_ = false;
                    enterSection(nowMs, curLat, curLon, spot.lat_e6, spot.lon_e6,
                                 (double)spot.heading, spot.speed_kmh);
                }
            }
        } else if (armedStart_) {
            // If we were <=120m ahead of a section start and it just dropped behind us within 4s -> entered!
            if (armedDistM_ <= 120.0 && (nowMs - armedMs_) <= 4000 && curSpd >= 10.0) {
                const int32_t sLatE6 = (int32_t)floor(armedLat_ * 1e6 + 0.5);
                const int32_t sLonE6 = (int32_t)floor(armedLon_ * 1e6 + 0.5);
                armedStart_ = false;
                enterSection(nowMs, curLat, curLon, sLatE6, sLonE6, armedHdg_, armedSpd_);
            } else if ((nowMs - armedMs_) > 6000) {
                armedStart_ = false;
            }
        }

        // 2. Check exit conditions when active
        if (secActive_) {
            const double elapsedS = (double)(nowMs - secStartMs) / 1000.0;
            if (elapsedS > 1800.0) { clearSection("30min timeout"); return; }
            if (spot.active && spot.cam_type == 4 && spot.dist_m <= 65) {
                clearSection("passed exit gate");
                return;
            }
            if (secHasEnd_) {
                double remM = 0.0, dummyB = 0.0;
                geoDistBrg(curLat, curLon, secEndLat_, secEndLon_, remM, dummyB);
                if (remM < secMinRemM_) secMinRemM_ = remM;
                if (remM <= 65.0) { clearSection("reached exit"); return; }
                if (secMinRemM_ <= 250.0 && remM > secMinRemM_ + 60.0) {
                    clearSection("passed exit");
                    return;
                }
                if (remM > secTotalM_ + 3000.0) { clearSection("off-route"); return; }
            }
            if (secDist > secTotalM_ * 1.45 + 1000.0) {
                clearSection("distance exceeded");
                return;
            }
        }
    }

    std::vector<size_t> sectionEnds_;
    double ubxHeading_;
    double ubxSpeedKmh_;
    long long ubxVelocityMs_;
    bool armedStart_;
    double armedLat_, armedLon_, armedHdg_;
    uint8_t armedSpd_;
    double armedDistM_;
    long long armedMs_;
    bool secActive_;
    SectionProgress progress_;
    bool secDeparted_;
    double secHeading_;
    long long secStartMs_;
    long long secLastMs_;
    double secLastLat_, secLastLon_;
    double secDistM_;
    double secEndLat_, secEndLon_;
    double secTotalM_;
    double secMinRemM_;
    uint8_t secLimitKmh_;
    bool secHasEnd_;
    int32_t secStartLatE6_, secStartLonE6_;
    long long lastGpsLogMs_;
    long long lastMissLogMs_;
    long long lastStatLogMs_;
    int32_t lastHitLatE6_, lastHitLonE6_;
    uint8_t lastHitType_;
    volatile uint32_t readCount_;
    volatile uint32_t posCount_;
    volatile uint32_t velCount_;
};

}  // namespace f11cam

#endif  // F11_SPEEDCAM_HPP
