#ifndef F11_QR_TRIP_HPP
#define F11_QR_TRIP_HPP

// BMW F11 NEXT6 R2 — F11QR v1 Trip Summary QR Encoder & Active-Trip Filter
// Pure C++98 / -fno-exceptions / -fno-rtti, zero external dependencies except qrcodegen.
// Implements the exact shared wire spec in f11-project/integration/F11QR_V1.md.

#include "qrcodegen.h"

#include <dirent.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace f11qr {

enum {
    MAX_PENDING_SCAN   = 128,
    MAX_FINISHED_TRIPS = 60,
    MAX_QR_PAGES       = 16,
    MAX_TRIPS_PER_PAGE = 6,
    MAX_FRAME_BYTES    = 400,
    MAX_QR_TEXT_BYTES  = 640,
    V14_M_MAX_ALNUM    = 528,
    V14_MAX_SIZE       = 73,
    QR_BUF_MAX         = qrcodegen_BUFFER_LEN_FOR_VERSION(14)
};

static const char* const kPendingDir   = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/trips/pending";
static const char* const kSentDir      = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/trips/sent";
static const char* const kActiveFile   = "/fs/ram3/f11-trip-summary.json";
static const char* const kMostLiveFile = "/fs/ram3/f11-most-live";
static const char* const kBase45Chars  = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";

struct TripRecord {
    char tx_id[48];
    char scanned_at[32];
    int tx_type;            // 0=time, 1=boot, 2=fallback
    uint64_t tx_epoch;
    uint32_t tx_pid;
    uint32_t tx_tail;
    uint32_t samples;
    uint32_t trip_km;
    uint32_t trip_min;
    int cold_start;
    int dpf_regen_interrupted;
    int dpf_valid;
    int has_batt_cnt;
    int has_finalized_field;
    int finalized;
    uint32_t bitmap;
    int32_t ambient_x10;
    uint32_t fuel_x10;
    uint32_t range_km;
    uint32_t soc_pct;
    uint32_t avg_cons_x10;
    uint32_t batt_x100;
    uint32_t min_batt_x100;
    int32_t coolant;
    int32_t oil_x10;
    int32_t intake;
    int32_t atf;
    int32_t max_boost_x100;
    int32_t last_boost_x100;
    int32_t start_clt;
    uint32_t warmup_s;
    int32_t max_clt;
    int32_t max_eoil_x10;
    int32_t max_atf;
    int32_t max_egt;
    int32_t diffp_idle_x10;
    int32_t diffp_load_x10;
    uint32_t soot_x100;
    uint32_t ash_x100;
    uint32_t since_km;
    uint32_t avg_regen_km;
    uint64_t scanned_epoch;
};

struct QrPage {
    uint8_t modules[QR_BUF_MAX];
    int qr_size;
    int qr_version;
    int ecc_low;
    int trip_cnt;
    int frame_bytes;
    int qr_chars;
};

struct QrBatch {
    uint32_t batch_id;
    int page_cnt;
    int total_trips;
    int skipped_active;
    int skipped_unfinalized;
    int skipped_legacy;
    int parse_errors;
    char latest_line[48];
    QrPage pages[MAX_QR_PAGES];
};

// Pure arithmetic UTC civil date -> Unix epoch seconds (Howard Hinnant algorithm, no timegm needed)
static inline int64_t daysFromCivil(int y, int m, int d) {
    y -= (m <= 2) ? 1 : 0;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const uint64_t yoe = (uint64_t)(y - (int)(era * 400));
    const uint64_t doy = (153u * (uint64_t)(m + (m > 2 ? -3 : 9)) + 2u) / 5u + (uint64_t)d - 1u;
    const uint64_t doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097LL + (int64_t)doe - 719468LL;
}

static inline bool isDigit(char c) { return c >= '0' && c <= '9'; }

static inline bool parseDigitsU(const char* s, int n, uint32_t* out) {
    uint32_t v = 0;
    for (int i = 0; i < n; ++i) {
        if (!isDigit(s[i])) return false;
        v = v * 10u + (uint32_t)(s[i] - '0');
    }
    *out = v;
    return true;
}

static inline bool parseAllDigitsU(const char* s, size_t n, uint32_t* out) {
    if (n == 0 || (n > 1 && s[0] == '0')) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < n; ++i) {
        if (!isDigit(s[i])) return false;
        if (v > 429496729u) return false;
        v = v * 10u + (uint32_t)(s[i] - '0');
    }
    *out = v;
    return true;
}

static inline bool parseIsoUtc(const char* s, uint64_t* outEpoch) {
    if (!s || strlen(s) != 20) return false;
    if (s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' || s[16] != ':' || s[19] != 'Z')
        return false;
    uint32_t y, mo, d, h, mi, sec;
    if (!parseDigitsU(s + 0, 4, &y) || !parseDigitsU(s + 5, 2, &mo) || !parseDigitsU(s + 8, 2, &d) ||
        !parseDigitsU(s + 11, 2, &h) || !parseDigitsU(s + 14, 2, &mi) || !parseDigitsU(s + 17, 2, &sec))
        return false;
    if (y < 1970 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || sec > 59) return false;
    int64_t days = daysFromCivil((int)y, (int)mo, (int)d);
    if (days < 0) return false;
    *outEpoch = (uint64_t)days * 86400ULL + (uint64_t)h * 3600ULL + (uint64_t)mi * 60ULL + (uint64_t)sec;
    return true;
}

static inline void classifyTxId(TripRecord* r) {
    const char* s = r->tx_id;
    size_t len = strlen(s);
    r->tx_type = 2;
    r->tx_epoch = 0;
    r->tx_pid = 0;
    r->tx_tail = 0;

    // nbt_YYYYMMDD_HHMMSS_<pid>
    if (len >= 21 && strncmp(s, "nbt_", 4) == 0 && s[12] == '_' && s[19] == '_') {
        uint32_t y, mo, d, h, mi, sec, pid;
        size_t plen = len - 20;
        if (plen >= 1 && plen <= 7 &&
            parseDigitsU(s + 4, 4, &y) && parseDigitsU(s + 8, 2, &mo) && parseDigitsU(s + 10, 2, &d) &&
            parseDigitsU(s + 13, 2, &h) && parseDigitsU(s + 15, 2, &mi) && parseDigitsU(s + 17, 2, &sec) &&
            parseAllDigitsU(s + 20, plen, &pid) &&
            y >= 1970 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31 && h <= 23 && mi <= 59 && sec <= 59) {
            int64_t days = daysFromCivil((int)y, (int)mo, (int)d);
            if (days >= 0) {
                r->tx_type = 0;
                r->tx_epoch = (uint64_t)days * 86400ULL + (uint64_t)h * 3600ULL + (uint64_t)mi * 60ULL + (uint64_t)sec;
                r->tx_pid = pid;
                return;
            }
        }
    }

    // nbt_boot_<pid>_<tail>
    if (len >= 12 && strncmp(s, "nbt_boot_", 9) == 0) {
        const char* u = strchr(s + 9, '_');
        if (u && !strchr(u + 1, '_')) {
            size_t plen = (size_t)(u - (s + 9));
            size_t tlen = len - (size_t)((u + 1) - s);
            uint32_t pid, tail;
            if (plen >= 1 && plen <= 7 && tlen >= 1 && tlen <= 6 &&
                parseAllDigitsU(s + 9, plen, &pid) && parseAllDigitsU(u + 1, tlen, &tail)) {
                r->tx_type = 1;
                r->tx_pid = pid;
                r->tx_tail = tail;
                return;
            }
        }
    }
}

static inline int32_t roundScaledI(double v, double scale) {
    double s = v * scale;
    return (int32_t)(s >= 0.0 ? floor(s + 0.5) : ceil(s - 0.5));
}

static inline uint32_t roundScaledU(double v, double scale) {
    if (v <= 0.0) return 0u;
    return (uint32_t)floor(v * scale + 0.5);
}

// Top-level JSON object scanner that skips nested objects/arrays and escaped string interiors.
// Safe against keys inside "raw_json":"{\"samples\":...}".
static inline bool findTopLevelValue(const char* js, const char* key, const char** outVal) {
    if (!js || !key) return false;
    size_t klen = strlen(key);
    const char* p = js;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    if (*p != '{') return false;
    ++p;
    int depth = 1;
    while (*p && depth > 0) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',') ++p;
        if (*p == '}') break;
        if (depth == 1 && *p == '"') {
            const char* kstart = p + 1;
            ++p;
            while (*p && *p != '"') {
                if (*p == '\\' && p[1]) p += 2;
                else ++p;
            }
            if (*p != '"') return false;
            size_t foundLen = (size_t)(p - kstart);
            ++p;
            while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
            if (*p != ':') return false;
            ++p;
            while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
            if (foundLen == klen && memcmp(kstart, key, klen) == 0) {
                *outVal = p;
                return true;
            }
        }
        // Skip current value
        if (*p == '"') {
            ++p;
            while (*p && *p != '"') {
                if (*p == '\\' && p[1]) p += 2;
                else ++p;
            }
            if (*p == '"') ++p;
        } else if (*p == '{' || *p == '[') {
            char openCh = *p;
            char closeCh = (openCh == '{') ? '}' : ']';
            int sub = 1;
            ++p;
            while (*p && sub > 0) {
                if (*p == '"') {
                    ++p;
                    while (*p && *p != '"') {
                        if (*p == '\\' && p[1]) p += 2;
                        else ++p;
                    }
                    if (*p == '"') ++p;
                } else if (*p == openCh) {
                    ++sub; ++p;
                } else if (*p == closeCh) {
                    --sub; ++p;
                } else {
                    ++p;
                }
            }
        } else {
            while (*p && *p != ',' && *p != '}' && *p != ']') ++p;
        }
    }
    return false;
}

static inline bool readTopStr(const char* js, const char* key, char* out, size_t cap) {
    const char* v = NULL;
    if (!findTopLevelValue(js, key, &v) || *v != '"') return false;
    ++v;
    size_t i = 0;
    while (*v && *v != '"') {
        if (*v == '\\' && v[1]) ++v;
        if (i + 1 < cap) out[i++] = *v;
        ++v;
    }
    out[i] = '\0';
    return true;
}

static inline bool readTopNum(const char* js, const char* key, double* out) {
    const char* v = NULL;
    if (!findTopLevelValue(js, key, &v)) return false;
    if (strncmp(v, "null", 4) == 0) return false;
    char* end = NULL;
    double x = strtod(v, &end);
    if (end == v) return false;
    if (!(x >= -10000000.0 && x <= 10000000.0)) return false;
    *out = x;
    return true;
}

static inline bool isJsonDelim(char c) {
    return c == '\0' || c == ',' || c == '}' || c == ']' ||
           c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// Strict top-level finalization flag reader: only integer 1 or boolean true counts as finalized.
static inline void readTopFinalized(const char* js, int* hasField, int* isFinalized) {
    *hasField = 0;
    *isFinalized = 0;
    const char* v = NULL;
    if (!findTopLevelValue(js, "trip_finalized", &v)) return;
    *hasField = 1;
    if (strncmp(v, "true", 4) == 0 && isJsonDelim(v[4])) {
        *isFinalized = 1;
        return;
    }
    if (v[0] == '1' && isJsonDelim(v[1])) {
        *isFinalized = 1;
        return;
    }
}

static inline bool parseTripJson(const char* js, TripRecord* r) {
    memset(r, 0, sizeof(*r));
    if (!readTopStr(js, "tx_id", r->tx_id, sizeof(r->tx_id)) || r->tx_id[0] == '\0') return false;
    classifyTxId(r);
    readTopFinalized(js, &r->has_finalized_field, &r->finalized);

    readTopStr(js, "scanned_at", r->scanned_at, sizeof(r->scanned_at));
    if (r->scanned_at[0] && parseIsoUtc(r->scanned_at, &r->scanned_epoch)) {
        r->bitmap |= (1u << 25);
    }

    double x = 0.0;
    if (readTopNum(js, "samples", &x) && x >= 0.0) r->samples = roundScaledU(x, 1.0);
    if (readTopNum(js, "trip_km", &x) && x >= 0.0) r->trip_km = roundScaledU(x, 1.0);
    if (readTopNum(js, "trip_min", &x) && x >= 0.0) r->trip_min = roundScaledU(x, 1.0);
    if (readTopNum(js, "cold_start", &x) && x > 0.5) r->cold_start = 1;
    if (readTopNum(js, "dpf_regen_interrupted", &x) && x > 0.5) r->dpf_regen_interrupted = 1;
    if (readTopNum(js, "avg_batt_v", &x)) r->has_batt_cnt = 1;

    if (readTopNum(js, "ambient_temp_c", &x))    { r->bitmap |= (1u << 0);  r->ambient_x10 = roundScaledI(x, 10.0); }
    if (readTopNum(js, "fuel_l", &x) && x >= 0)  { r->bitmap |= (1u << 1);  r->fuel_x10 = roundScaledU(x, 10.0); }
    if (readTopNum(js, "range_km", &x) && x >= 0){ r->bitmap |= (1u << 2);  r->range_km = roundScaledU(x, 1.0); }
    if (readTopNum(js, "battery_soc_pct", &x) && x >= 0) { r->bitmap |= (1u << 3); r->soc_pct = roundScaledU(x, 1.0); }
    if (readTopNum(js, "avg_cons_l100", &x) && x >= 0)   { r->bitmap |= (1u << 4); r->avg_cons_x10 = roundScaledU(x, 10.0); }
    if (readTopNum(js, "battery_v", &x) && x >= 0)       { r->bitmap |= (1u << 5); r->batt_x100 = roundScaledU(x, 100.0); }
    if (readTopNum(js, "min_batt_v", &x) && x >= 0)      { r->bitmap |= (1u << 6); r->min_batt_x100 = roundScaledU(x, 100.0); }
    if (readTopNum(js, "coolant_c", &x))         { r->bitmap |= (1u << 7);  r->coolant = roundScaledI(x, 1.0); }
    if (readTopNum(js, "oil_c", &x))             { r->bitmap |= (1u << 8);  r->oil_x10 = roundScaledI(x, 10.0); }
    if (readTopNum(js, "intake_c", &x))          { r->bitmap |= (1u << 9);  r->intake = roundScaledI(x, 1.0); }
    if (readTopNum(js, "atf_c", &x))             { r->bitmap |= (1u << 10); r->atf = roundScaledI(x, 1.0); }

    bool hasMaxBoost = readTopNum(js, "max_boost_bar", &x);
    if (hasMaxBoost) {
        r->bitmap |= (1u << 11);
        r->max_boost_x100 = roundScaledI(x, 100.0);
    } else if (readTopNum(js, "boost_bar", &x)) {
        r->bitmap |= (1u << 12);
        r->last_boost_x100 = roundScaledI(x, 100.0);
    }

    if (readTopNum(js, "start_clt_c", &x))            { r->bitmap |= (1u << 13); r->start_clt = roundScaledI(x, 1.0); }
    if (readTopNum(js, "warmup_to_75c_s", &x) && x >= 0) { r->bitmap |= (1u << 14); r->warmup_s = roundScaledU(x, 1.0); }
    if (readTopNum(js, "max_clt_c", &x))              { r->bitmap |= (1u << 15); r->max_clt = roundScaledI(x, 1.0); }
    if (readTopNum(js, "max_eoil_c", &x))             { r->bitmap |= (1u << 16); r->max_eoil_x10 = roundScaledI(x, 10.0); }
    if (readTopNum(js, "max_atf_c", &x))              { r->bitmap |= (1u << 17); r->max_atf = roundScaledI(x, 1.0); }
    if (readTopNum(js, "max_egt_c", &x))              { r->bitmap |= (1u << 18); r->max_egt = roundScaledI(x, 1.0); }
    if (readTopNum(js, "diffp_idle_hpa", &x))         { r->bitmap |= (1u << 19); r->diffp_idle_x10 = roundScaledI(x, 10.0); }
    if (readTopNum(js, "diffp_load_hpa", &x))         { r->bitmap |= (1u << 20); r->diffp_load_x10 = roundScaledI(x, 10.0); }

    bool hasSoot = false;
    if (readTopNum(js, "dpf_soot_g", &x) && x >= 0)      { r->bitmap |= (1u << 21); r->soot_x100 = roundScaledU(x, 100.0); hasSoot = true; }
    else if (readTopNum(js, "dpf_soot", &x) && x >= 0)   { r->bitmap |= (1u << 21); r->soot_x100 = roundScaledU(x, 100.0); hasSoot = true; }
    bool hasAsh = false;
    if (readTopNum(js, "dpf_ash_g", &x) && x >= 0)       { r->bitmap |= (1u << 22); r->ash_x100 = roundScaledU(x, 100.0); hasAsh = true; }
    if (readTopNum(js, "dpf_dist_since_km", &x) && x >= 0) { r->bitmap |= (1u << 23); r->since_km = roundScaledU(x, 1.0); }
    if (readTopNum(js, "dpf_avg_regen_km", &x) && x >= 0)  { r->bitmap |= (1u << 24); r->avg_regen_km = roundScaledU(x, 1.0); }

    r->dpf_valid = (hasSoot && hasAsh) ? 1 : 0;
    return true;
}

struct ByteBuf {
    uint8_t* data;
    size_t cap;
    size_t len;
    bool overflow;

    ByteBuf(uint8_t* p, size_t c) : data(p), cap(c), len(0), overflow(false) {}
    void putU8(uint8_t b) {
        if (len < cap) data[len++] = b;
        else overflow = true;
    }
    void putBytes(const uint8_t* p, size_t n) {
        if (len + n <= cap) {
            memcpy(data + len, p, n);
            len += n;
        } else {
            overflow = true;
        }
    }
    void putU32LE(uint32_t v) {
        putU8((uint8_t)(v & 0xFFu));
        putU8((uint8_t)((v >> 8) & 0xFFu));
        putU8((uint8_t)((v >> 16) & 0xFFu));
        putU8((uint8_t)((v >> 24) & 0xFFu));
    }
    void putUVarint(uint64_t v) {
        for (;;) {
            uint8_t b = (uint8_t)(v & 0x7Fu);
            v >>= 7;
            if (v) putU8((uint8_t)(b | 0x80u));
            else { putU8(b); return; }
        }
    }
    void putSVarint(int64_t v) {
        uint64_t zz = (v >= 0) ? ((uint64_t)v * 2ULL) : ((uint64_t)(-(v + 1)) * 2ULL + 1ULL);
        putUVarint(zz);
    }
};

static inline uint32_t crc32Ieee(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static inline uint32_t fnv1aUpdate(uint32_t h, const void* data, size_t len) {
    const uint8_t* p = (const uint8_t*)data;
    for (size_t i = 0; i < len; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static inline size_t base45Encode(const uint8_t* in, size_t inLen, char* out, size_t outCap) {
    size_t i = 0, o = 0;
    while (i + 1 < inLen) {
        if (o + 3 >= outCap) return 0;
        uint32_t x = ((uint32_t)in[i] << 8) | (uint32_t)in[i + 1];
        out[o++] = kBase45Chars[x % 45u];
        x /= 45u;
        out[o++] = kBase45Chars[x % 45u];
        out[o++] = kBase45Chars[x / 45u];
        i += 2;
    }
    if (i < inLen) {
        if (o + 2 >= outCap) return 0;
        uint32_t x = in[i];
        out[o++] = kBase45Chars[x % 45u];
        out[o++] = kBase45Chars[x / 45u];
    }
    out[o] = '\0';
    return o;
}

static inline void encodeTrip(const TripRecord& r, ByteBuf& b) {
    b.putU8((uint8_t)r.tx_type);
    if (r.tx_type == 0) {
        b.putUVarint(r.tx_epoch);
        b.putUVarint(r.tx_pid);
    } else if (r.tx_type == 1) {
        b.putUVarint(r.tx_pid);
        b.putUVarint(r.tx_tail);
    } else {
        size_t n = strlen(r.tx_id);
        if (n > 47) n = 47;
        b.putUVarint(n);
        b.putBytes((const uint8_t*)r.tx_id, n);
    }

    b.putUVarint(r.samples);
    b.putUVarint(r.trip_km);
    b.putUVarint(r.trip_min);

    uint8_t flags = (uint8_t)((r.cold_start ? 1 : 0) |
                              (r.dpf_regen_interrupted ? 2 : 0) |
                              (r.dpf_valid ? 4 : 0) |
                              (r.has_batt_cnt ? 8 : 0));
    b.putU8(flags);
    b.putU32LE(r.bitmap);

    if (r.bitmap & (1u << 0))  b.putSVarint(r.ambient_x10);
    if (r.bitmap & (1u << 1))  b.putUVarint(r.fuel_x10);
    if (r.bitmap & (1u << 2))  b.putUVarint(r.range_km);
    if (r.bitmap & (1u << 3))  b.putUVarint(r.soc_pct);
    if (r.bitmap & (1u << 4))  b.putUVarint(r.avg_cons_x10);
    if (r.bitmap & (1u << 5))  b.putUVarint(r.batt_x100);
    if (r.bitmap & (1u << 6))  b.putUVarint(r.min_batt_x100);
    if (r.bitmap & (1u << 7))  b.putSVarint(r.coolant);
    if (r.bitmap & (1u << 8))  b.putSVarint(r.oil_x10);
    if (r.bitmap & (1u << 9))  b.putSVarint(r.intake);
    if (r.bitmap & (1u << 10)) b.putSVarint(r.atf);
    if (r.bitmap & (1u << 11)) b.putSVarint(r.max_boost_x100);
    if (r.bitmap & (1u << 12)) b.putSVarint(r.last_boost_x100);
    if (r.bitmap & (1u << 13)) b.putSVarint(r.start_clt);
    if (r.bitmap & (1u << 14)) b.putUVarint(r.warmup_s);
    if (r.bitmap & (1u << 15)) b.putSVarint(r.max_clt);
    if (r.bitmap & (1u << 16)) b.putSVarint(r.max_eoil_x10);
    if (r.bitmap & (1u << 17)) b.putSVarint(r.max_atf);
    if (r.bitmap & (1u << 18)) b.putSVarint(r.max_egt);
    if (r.bitmap & (1u << 19)) b.putSVarint(r.diffp_idle_x10);
    if (r.bitmap & (1u << 20)) b.putSVarint(r.diffp_load_x10);
    if (r.bitmap & (1u << 21)) b.putUVarint(r.soot_x100);
    if (r.bitmap & (1u << 22)) b.putUVarint(r.ash_x100);
    if (r.bitmap & (1u << 23)) b.putUVarint(r.since_km);
    if (r.bitmap & (1u << 24)) b.putUVarint(r.avg_regen_km);
    if (r.bitmap & (1u << 25)) {
        if (r.tx_type == 0) {
            int64_t delta = (int64_t)r.scanned_epoch - (int64_t)r.tx_epoch;
            b.putSVarint(delta);
        } else {
            b.putUVarint(r.scanned_epoch);
        }
    }
}

static inline size_t encodeFrame(const TripRecord* trips, int count, uint32_t batchId,
                                 int pageIdx, int pageCnt, uint8_t* out, size_t cap) {
    ByteBuf b(out, cap);
    b.putU8('F');
    b.putU8('1');
    b.putU8(1); // version 1
    b.putU8(0); // frame_flags = 0 (uncompressed)
    b.putU32LE(batchId);
    b.putU8((uint8_t)pageIdx);
    b.putU8((uint8_t)pageCnt);
    b.putU8((uint8_t)count);
    b.putU8(0); // reserved
    for (int i = 0; i < count; ++i) encodeTrip(trips[i], b);
    if (b.overflow || b.len + 4 > cap) return 0;
    uint32_t crc = crc32Ieee(out, b.len);
    b.putU32LE(crc);
    return b.overflow ? 0 : b.len;
}

static inline bool readSmallFile(const char* path, char* buf, size_t cap) {
    FILE* fp = fopen(path, "r");
    if (!fp) return false;
    size_t n = fread(buf, 1, cap - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    return n > 0;
}

struct FileEntry {
    char name[96];
    time_t mtime;
};

static int cmpFileDesc(const void* a, const void* b) {
    const FileEntry* ea = (const FileEntry*)a;
    const FileEntry* eb = (const FileEntry*)b;
    if (ea->mtime > eb->mtime) return -1;
    if (ea->mtime < eb->mtime) return 1;
    return strcmp(eb->name, ea->name);
}

static inline int estimateQrChars(const TripRecord* trips, int count) {
    static uint8_t tmp[MAX_FRAME_BYTES];
    size_t n = encodeFrame(trips, count, 1u, 0, 1, tmp, sizeof(tmp));
    if (n == 0) return 99999;
    size_t b45 = ((n + 1) / 2) * 3;
    if (n % 2 == 1) b45 -= 1;
    return 6 + (int)b45;
}

static inline void buildBatchFromPaths(QrBatch* batch,
                                       const char* pendingDir,
                                       const char* activeFile,
                                       const char* mostLiveFile,
                                       time_t nowEpoch) {
    (void)mostLiveFile;
    (void)nowEpoch;
    memset(batch, 0, sizeof(*batch));

    // Defense-in-depth: also identify the active in-progress trip tx_id if present.
    char activeTx[48] = "";
    static char fileBuf[4096];
    if (activeFile && activeFile[0] && readSmallFile(activeFile, fileBuf, sizeof(fileBuf))) {
        readTopStr(fileBuf, "tx_id", activeTx, sizeof(activeTx));
    }

    DIR* d = pendingDir ? opendir(pendingDir) : NULL;
    if (!d) {
        snprintf(batch->latest_line, sizeof(batch->latest_line), "DIR UNAVAILABLE");
        return;
    }

    static FileEntry files[MAX_PENDING_SCAN];
    int fcnt = 0;
    struct dirent* de;
    while ((de = readdir(d)) != NULL && fcnt < MAX_PENDING_SCAN) {
        size_t len = strlen(de->d_name);
        if (len < 6 || len >= sizeof(files[0].name)) continue;
        if (strcmp(de->d_name + len - 5, ".json") != 0) continue;
        char full[256];
        int fn = snprintf(full, sizeof(full), "%s/%s", pendingDir, de->d_name);
        if (fn <= 0 || fn >= (int)sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        strcpy(files[fcnt].name, de->d_name);
        files[fcnt].mtime = st.st_mtime;
        ++fcnt;
    }
    closedir(d);

    if (fcnt > 1) qsort(files, (size_t)fcnt, sizeof(files[0]), cmpFileDesc);

    static TripRecord trips[MAX_FINISHED_TRIPS];
    int tcnt = 0;
    uint32_t hash = 2166136261u;

    for (int i = 0; i < fcnt && tcnt < MAX_FINISHED_TRIPS; ++i) {
        char base[96];
        size_t nlen = strlen(files[i].name);
        memcpy(base, files[i].name, nlen - 5);
        base[nlen - 5] = '\0';

        // Defense-in-depth: skip active trip by exact tx_id match
        if (activeTx[0] && strcmp(base, activeTx) == 0) {
            ++batch->skipped_active;
            continue;
        }

        char full[256];
        snprintf(full, sizeof(full), "%s/%s", pendingDir, files[i].name);
        if (!readSmallFile(full, fileBuf, sizeof(fileBuf))) {
            ++batch->parse_errors;
            continue;
        }
        TripRecord rec;
        if (!parseTripJson(fileBuf, &rec)) {
            ++batch->parse_errors;
            continue;
        }
        if (activeTx[0] && strcmp(rec.tx_id, activeTx) == 0) {
            ++batch->skipped_active;
            continue;
        }
        // STRICT P0 ALLOW-LIST: only explicitly finalized trips may enter QR.
        // Legacy files without trip_finalized are preserved untouched on disk for ENET sync.
        if (!rec.has_finalized_field) {
            ++batch->skipped_legacy;
            ++batch->skipped_active;
            continue;
        }
        if (rec.finalized != 1) {
            ++batch->skipped_unfinalized;
            ++batch->skipped_active;
            continue;
        }

        trips[tcnt++] = rec;
        hash = fnv1aUpdate(hash, rec.tx_id, strlen(rec.tx_id));
        hash = fnv1aUpdate(hash, &rec.samples, sizeof(rec.samples));
        hash = fnv1aUpdate(hash, &rec.trip_km, sizeof(rec.trip_km));
    }

    batch->batch_id = (hash == 0u) ? 1u : hash;
    batch->total_trips = tcnt;
    if (tcnt == 0) {
        snprintf(batch->latest_line, sizeof(batch->latest_line), "NONE");
        return;
    }

    // Human-readable latest trip line (only glyphs supported by 5x7 font)
    if (trips[0].scanned_at[0] != '\0' && strlen(trips[0].scanned_at) >= 10) {
        char datePart[11];
        memcpy(datePart, trips[0].scanned_at, 10);
        datePart[10] = '\0';
        snprintf(batch->latest_line, sizeof(batch->latest_line), "%s %uKM %uM",
                 datePart, (unsigned)trips[0].trip_km, (unsigned)trips[0].trip_min);
    } else {
        snprintf(batch->latest_line, sizeof(batch->latest_line), "BOOT %uKM %uM",
                 (unsigned)trips[0].trip_km, (unsigned)trips[0].trip_min);
    }

    // Split finished trips into independent pages fitting V14-M (<=528 Alnum chars)
    int pageStarts[MAX_QR_PAGES];
    int pageCounts[MAX_QR_PAGES];
    int pcnt = 0;
    int idx = 0;
    while (idx < tcnt && pcnt < MAX_QR_PAGES) {
        int start = idx;
        int take = 1;
        while (idx + take < tcnt && take < MAX_TRIPS_PER_PAGE) {
            if (estimateQrChars(trips + start, take + 1) <= V14_M_MAX_ALNUM) {
                ++take;
            } else {
                break;
            }
        }
        pageStarts[pcnt] = start;
        pageCounts[pcnt] = take;
        ++pcnt;
        idx += take;
    }

    static uint8_t frameBuf[MAX_FRAME_BYTES];
    static char qrText[MAX_QR_TEXT_BYTES];
    static uint8_t qrTmp[QR_BUF_MAX];

    int builtPages = 0;
    for (int p = 0; p < pcnt; ++p) {
        size_t flen = encodeFrame(trips + pageStarts[p], pageCounts[p], batch->batch_id,
                                  p, pcnt, frameBuf, sizeof(frameBuf));
        if (flen == 0) continue;
        strcpy(qrText, "F11:1:");
        size_t b45Len = base45Encode(frameBuf, flen, qrText + 6, sizeof(qrText) - 6);
        if (b45Len == 0) continue;

        QrPage& page = batch->pages[builtPages];
        bool ok = qrcodegen_encodeText(qrText, qrTmp, page.modules,
                                       qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN, 14,
                                       qrcodegen_Mask_AUTO, true);
        page.ecc_low = 0;
        if (!ok) {
            ok = qrcodegen_encodeText(qrText, qrTmp, page.modules,
                                      qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, 14,
                                      qrcodegen_Mask_AUTO, true);
            page.ecc_low = 1;
        }
        if (!ok) continue;

        page.qr_size = qrcodegen_getSize(page.modules);
        page.qr_version = (page.qr_size - 17) / 4;
        page.trip_cnt = pageCounts[p];
        page.frame_bytes = (int)flen;
        page.qr_chars = 6 + (int)b45Len;
        ++builtPages;
    }
    batch->page_cnt = builtPages;
}

static inline void buildBatch(QrBatch* batch) {
    buildBatchFromPaths(batch, kPendingDir, kActiveFile, kMostLiveFile, time(NULL));
}

// Move only explicitly finalized trips ("trip_finalized":1/true) from pending -> sent.
// Active/unfinalized (0) and legacy files without the flag are preserved untouched.
static inline int archiveFinalizedTrips(const char* pendingDir, const char* sentDir, int maxSent = 100) {
    if (!pendingDir || !pendingDir[0] || !sentDir || !sentDir[0]) return -1;
    mkdir(sentDir, 0755);

    DIR* d = opendir(pendingDir);
    if (!d) return -2;

    static FileEntry files[MAX_PENDING_SCAN];
    int fcnt = 0;
    struct dirent* de;
    while ((de = readdir(d)) != NULL && fcnt < MAX_PENDING_SCAN) {
        size_t len = strlen(de->d_name);
        if (len < 6 || len >= sizeof(files[0].name)) continue;
        if (strcmp(de->d_name + len - 5, ".json") != 0) continue;
        char full[256];
        int fn = snprintf(full, sizeof(full), "%s/%s", pendingDir, de->d_name);
        if (fn <= 0 || fn >= (int)sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        strcpy(files[fcnt].name, de->d_name);
        files[fcnt].mtime = st.st_mtime;
        ++fcnt;
    }
    closedir(d);

    static char fileBuf[4096];
    int moved = 0;
    for (int i = 0; i < fcnt; ++i) {
        char src[256], dst[256];
        snprintf(src, sizeof(src), "%s/%s", pendingDir, files[i].name);
        if (!readSmallFile(src, fileBuf, sizeof(fileBuf))) continue;
        int hasFlag = 0, isFin = 0;
        readTopFinalized(fileBuf, &hasFlag, &isFin);
        if (!hasFlag || isFin != 1) continue;
        snprintf(dst, sizeof(dst), "%s/%s", sentDir, files[i].name);
        if (rename(src, dst) == 0) {
            ++moved;
        }
    }

    // Keep at most maxSent newest archived files in sentDir
    if (maxSent > 0) {
        DIR* sd = opendir(sentDir);
        if (sd) {
            int scnt = 0;
            static FileEntry sfiles[MAX_PENDING_SCAN];
            while ((de = readdir(sd)) != NULL && scnt < MAX_PENDING_SCAN) {
                size_t len = strlen(de->d_name);
                if (len < 6 || len >= sizeof(sfiles[0].name)) continue;
                if (strcmp(de->d_name + len - 5, ".json") != 0) continue;
                char full[256];
                int fn = snprintf(full, sizeof(full), "%s/%s", sentDir, de->d_name);
                if (fn <= 0 || fn >= (int)sizeof(full)) continue;
                struct stat st;
                if (stat(full, &st) != 0) continue;
                strcpy(sfiles[scnt].name, de->d_name);
                sfiles[scnt].mtime = st.st_mtime;
                ++scnt;
            }
            closedir(sd);
            if (scnt > maxSent) {
                qsort(sfiles, (size_t)scnt, sizeof(sfiles[0]), cmpFileDesc);
                for (int i = maxSent; i < scnt; ++i) {
                    char full[256];
                    snprintf(full, sizeof(full), "%s/%s", sentDir, sfiles[i].name);
                    unlink(full);
                }
            }
        }
    }
    return moved;
}

} // namespace f11qr

#endif // F11_QR_TRIP_HPP
