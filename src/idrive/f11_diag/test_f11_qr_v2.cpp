// Host unit test for F11QR v2 full expansion (ext_bitmap bits 0..21 including new signed bit 21).
// Verifies byte-exact match against Appendix A-1 (CROSS_QR), Appendix A-2 (v2_full_all_ext_dtc_clutch),
// new bit 21 (signed ZF 8HP clutch adaptation), strict boundaries (never clamp), DTC/clutch, v1 compat,
// page splitting (<= 528 Alnum chars), worst single record <= 332 B, pending auto-prune & manual clear.

#include "f11_qr_trip.hpp"
#include <assert.h>
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void toHex(const uint8_t* data, size_t len, char* out) {
    static const char* const h = "0123456789abcdef";
    for (size_t i = 0; i < len; ++i) {
        out[i * 2] = h[(data[i] >> 4) & 0xF];
        out[i * 2 + 1] = h[data[i] & 0xF];
    }
    out[len * 2] = '\0';
}

static uint64_t readUVarint(const uint8_t* buf, size_t* pos, size_t end) {
    uint64_t v = 0;
    int shift = 0;
    while (*pos < end) {
        uint8_t b = buf[(*pos)++];
        v |= (uint64_t)(b & 0x7Fu) << shift;
        if (!(b & 0x80u)) return v;
        shift += 7;
    }
    assert(0 && "truncated uvarint");
    return 0;
}

static int64_t readSVarint(const uint8_t* buf, size_t* pos, size_t end) {
    uint64_t zz = readUVarint(buf, pos, end);
    return (zz & 1ULL) ? -(int64_t)((zz >> 1) + 1ULL) : (int64_t)(zz >> 1);
}

static uint32_t readU32LE(const uint8_t* buf, size_t pos) {
    return (uint32_t)buf[pos] |
           ((uint32_t)buf[pos + 1] << 8) |
           ((uint32_t)buf[pos + 2] << 16) |
           ((uint32_t)buf[pos + 3] << 24);
}

static void test_vector_a_cross_qr() {
    f11qr::TripRecord t[2];
    const char* j0 = "{\"tx_id\":\"nbt_boot_123_1\",\"samples\":10,\"trip_km\":0,\"trip_min\":0}";
    const char* j1 = "{\"tx_id\":\"nbt_boot_124_2\",\"samples\":20,\"trip_km\":0,\"trip_min\":0,"
                     "\"idle_maf_kgh\":56.6,\"scan_hex\":\"121234560F\",\"odometer_km\":180123,\"trip_fuel_l\":4.25}";
    assert(f11qr::parseTripJson(j0, &t[0]));
    assert(f11qr::parseTripJson(j1, &t[1]));
    assert(t[0].ext_mask == 0u);
    assert(t[1].ext_mask == 0x00188200u); // bits 9, 15, 19, 20

    uint8_t frame[256];
    size_t flen = f11qr::encodeFrame(t, 2, 123u, 0, 1, frame, sizeof(frame));
    assert(flen == 59u);
    char hex[256];
    toHex(frame, flen, hex);
    const char* wantHex =
        "463102007b00000000010200017b010a0000000000000000000000017c02140000000000000000821800b60401121234560f9bff0aa903d84bcd51";
    if (strcmp(hex, wantHex) != 0) {
        printf("FAIL Vector A hex\n got : %s\n want: %s\n", hex, wantHex);
        exit(1);
    }
    char qr[256];
    strcpy(qr, "F11:2:");
    size_t b45 = f11qr::base45Encode(frame, flen, qr + 6, sizeof(qr) - 6);
    assert(b45 > 0);
    const char* wantQr =
        "F11:2:E*8HB0XOF000100HB0J80-50000000000000000100LUFZN2000000000+20O13L0N460PD2Q*AKWJTF1*L0AQ9 1";
    if (strcmp(qr, wantQr) != 0) {
        printf("FAIL Vector A QR\n got : %s\n want: %s\n", qr, wantQr);
        exit(1);
    }
    printf("PASS Vector A (CROSS_QR) byte-exact (%u B, %u chars)\n", (unsigned)flen, (unsigned)strlen(qr));
    printf("QR_VEC_A=%s\n", qr);
}

static void test_vector_b_full_ext() {
    const char* j =
        "{\"tx_id\":\"nbt_20261228_083015_601\",\"scanned_at\":\"2026-12-28T09:12:45Z\","
        "\"samples\":184,\"trip_km\":28,\"trip_min\":42,\"cold_start\":1,\"dpf_regen_interrupted\":0,"
        "\"avg_batt_v\":14.32,\"ambient_temp_c\":3.6,\"fuel_l\":42.4,\"range_km\":612,"
        "\"battery_soc_pct\":84,\"avg_cons_l100\":6.4,\"battery_v\":14.32,\"min_batt_v\":12.18,"
        "\"coolant_c\":88,\"oil_c\":94.4,\"intake_c\":21,\"atf_c\":74,\"max_boost_bar\":1.48,"
        "\"start_clt_c\":6,\"warmup_to_75c_s\":420,\"max_clt_c\":92,\"max_eoil_c\":98.2,"
        "\"max_atf_c\":79,\"max_egt_c\":412,\"diffp_idle_hpa\":11.4,\"diffp_load_hpa\":142.8,"
        "\"dpf_soot_g\":18.74,\"dpf_ash_g\":23.42,\"dpf_dist_since_km\":318,\"dpf_avg_regen_km\":520,"
        "\"scan_hex\":\"124A2B002F185C110208\",\"dtc_codes\":\"12-4A2B00-2F,18-5C1102-08\","
        "\"idle_maf_kgh\":38.6,\"inj_c1_mg\":0.42,\"inj_c2_mg\":-0.38,\"inj_c3_mg\":1.18,\"inj_c4_mg\":-1.22,"
        "\"inj_max_dev_mg\":2.4,\"oil_level_mm\":64.2,\"max_fuel_temp_c\":46,\"rail_max_dev_bar\":18,"
        "\"boost_max_dev_bar\":0.14,\"ibs_v\":14.28,\"ibs_current_a\":12.4,\"batt_temp_c\":18,"
        "\"alt_max_a\":94,\"egr_pct\":28.4,"
        "\"clutch_a_fill_mbar\":120,\"clutch_b_fill_mbar\":95,\"clutch_c_fill_mbar\":140,"
        "\"clutch_d_fill_mbar\":80,\"clutch_e_fill_mbar\":110,"
        "\"clutch_a_fast_ms\":24,\"clutch_b_fast_ms\":18,\"clutch_c_fast_ms\":32,"
        "\"clutch_d_fast_ms\":16,\"clutch_e_fast_ms\":22,"
        "\"vtg_oil_age\":48200,\"vtg_wear\":315}";
    f11qr::TripRecord r;
    assert(f11qr::parseTripJson(j, &r));
    assert(r.ext_mask == 0x0007FFFFu);
    assert((r.ext_mask & f11qr::EXT_RESERVED_MASK) == 0u);

    uint8_t frame[400];
    size_t flen = f11qr::encodeFrame(&r, 1, 610839776u, 0, 1, frame, sizeof(frame));
    assert(flen == 132u);
    char hex[400];
    toHex(frame, flen, hex);
    const char* wantHex =
        "46310200e0ac6824000101000097bcc8d906d904b8011c2a0dffefff0348a803e4045440980bc209b001e00e2a9401a8020ca403b801ac0f9e01b806e401a816d20ea612be028804ec27ffff0700544bec01f301f00182055c120e8203940bf801245e9c0202124a2b002f185c110208785f8c01506e1812201016c8f802bb02ef3e8e2a";
    if (strcmp(hex, wantHex) != 0) {
        printf("FAIL Vector B hex\n got : %s\n want: %s\n", hex, wantHex);
        exit(1);
    }
    char qr[400];
    strcpy(qr, "F11:2:");
    size_t b45 = f11qr::base45Encode(frame, flen, qr + 6, sizeof(qr) - 6);
    assert(b45 > 0);
    const char* wantQr =
        "F11:2:E*8HB06ISK7D100V50G30/%NSJRQJRZBNAP3SY1EFUUI0 AL7$SDTA/9J%NOCBMSESAH5J90TB02XKZBN$XL*/J+BN4$SABL:OQY:K.0OZ8HK%TFGW$*0OTAR$TJWUGFUUJGZSBO$1GK04N1M60A/BJB02E2SJ5-.5YSBPB0Z9FLVHP7A.13I24R*2+FV*SN1BUY/H";
    if (strcmp(qr, wantQr) != 0) {
        printf("FAIL Vector B QR\n got : %s\n want: %s\n", qr, wantQr);
        exit(1);
    }
    printf("PASS Vector B (v2_full_all_ext_dtc_clutch) byte-exact (%u B, %u chars)\n", (unsigned)flen, (unsigned)strlen(qr));
    printf("QR_VEC_B=%s\n", qr);
}

static void test_vector_c_bit21_signed_clutch() {
    const char* j =
        "{\"tx_id\":\"nbt_boot_2026_1\",\"samples\":10,\"trip_km\":5,\"trip_min\":8,"
        "\"clutch_a_adapt_mbar\":-214,\"clutch_b_adapt_mbar\":45,\"clutch_c_adapt_mbar\":0,"
        "\"clutch_d_adapt_mbar\":-12,\"clutch_e_adapt_mbar\":192,"
        "\"clutch_a_adapt_ms\":-8,\"clutch_b_adapt_ms\":14,\"clutch_c_adapt_ms\":0,"
        "\"clutch_d_adapt_ms\":-1,\"clutch_e_adapt_ms\":21}";
    f11qr::TripRecord r;
    assert(f11qr::parseTripJson(j, &r));
    assert(r.ext_mask == (1u << 21));
    assert((r.ext_mask & f11qr::EXT_RESERVED_MASK) == 0u);

    uint8_t frame[256];
    size_t flen = f11qr::encodeFrame(&r, 1, 20261230u, 0, 1, frame, sizeof(frame));
    assert(flen > 16u && frame[2] == 2);
    // Verify round-trip ZigZag decoding directly from frame bytes
    // Header 12 + type(1) + pid(2026 -> 2B) + tail(1) + samples(1) + km(1) + min(1) + flags(1) + base_bitmap(4)
    size_t pos = 12;
    assert(frame[pos++] == 1); // tx_type=boot
    assert(readUVarint(frame, &pos, flen - 4) == 2026u);
    assert(readUVarint(frame, &pos, flen - 4) == 1u);
    assert(readUVarint(frame, &pos, flen - 4) == 10u);
    assert(readUVarint(frame, &pos, flen - 4) == 5u);
    assert(readUVarint(frame, &pos, flen - 4) == 8u);
    pos += 1; // flags
    assert(readU32LE(frame, pos) == 0u); pos += 4;
    uint32_t extBm = readU32LE(frame, pos); pos += 4;
    assert(extBm == 0x00200000u);
    const int wantP[5] = {-214, 45, 0, -12, 192};
    const int wantT[5] = {-8, 14, 0, -1, 21};
    for (int i = 0; i < 5; ++i) assert(readSVarint(frame, &pos, flen - 4) == wantP[i]);
    for (int i = 0; i < 5; ++i) assert(readSVarint(frame, &pos, flen - 4) == wantT[i]);
    assert(pos == flen - 4);
    uint32_t wantCrc = f11qr::crc32Ieee(frame, flen - 4);
    assert(readU32LE(frame, flen - 4) == wantCrc);

    char hex[256], qr[256];
    toHex(frame, flen, hex);
    strcpy(qr, "F11:2:");
    assert(f11qr::base45Encode(frame, flen, qr + 6, sizeof(qr) - 6) > 0);
    printf("PASS Vector C (bit 21 signed ZF 8HP clutch adapt) %u B, %u chars\n", (unsigned)flen, (unsigned)strlen(qr));
    printf("VEC_C_HEX=%s\n", hex);
    printf("VEC_C_QR=%s\n", qr);
}

static void test_boundaries_and_compat() {
    f11qr::TripRecord r;
    // Out-of-range values MUST omit bit=0, NEVER clamp
    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_boot_1_1\",\"boost_max_dev_bar\":5.00,\"egr_pct\":100.0,\"odometer_km\":2000000,\"trip_fuel_l\":200.00,\"vtg_oil_age\":1000000000,\"clutch_a_adapt_mbar\":-1000,\"clutch_e_adapt_ms\":200}", &r));
    assert(r.ext_mask & (1u << 8));
    assert(r.ext_mask & (1u << 14));
    assert(r.ext_mask & (1u << 17));
    assert(r.ext_mask & (1u << 19));
    assert(r.ext_mask & (1u << 20));
    assert(r.ext_mask & (1u << 21));

    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_boot_1_2\",\"boost_max_dev_bar\":5.01,\"egr_pct\":100.1,\"odometer_km\":2000001,\"trip_fuel_l\":200.01,\"vtg_oil_age\":1000000001,\"clutch_a_adapt_mbar\":-1001}", &r));
    assert(r.ext_mask == 0u);

    // dtc_codes fallback when scan_hex is absent
    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_boot_1_3\",\"dtc_codes\":\"12-4A2B00-2F,18-5C1102-08\"}", &r));
    assert((r.ext_mask & (1u << 15)) != 0 && r.scanCount == 2);
    assert(r.scan[0] == 0x12 && r.scan[1] == 0x4A && r.scan[4] == 0x2F && r.scan[5] == 0x18 && r.scan[9] == 0x08);

    // Single new bit forces frame v2; no ext bits keeps v1
    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_boot_1_4\",\"egr_pct\":0}", &r));
    assert(r.ext_mask == (1u << 14));
    uint8_t buf[128];
    assert(f11qr::encodeFrame(&r, 1, 1u, 0, 1, buf, sizeof(buf)) > 0 && buf[2] == 2);

    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_boot_1_5\",\"egr_pct\":null,\"inj_c1_mg\":null,\"vtg_oil_age\":null}", &r));
    assert(r.ext_mask == 0u);
    assert(f11qr::encodeFrame(&r, 1, 1u, 0, 1, buf, sizeof(buf)) > 0 && buf[2] == 1);

    // Partial unsigned bit 16 sets bit 16 with missing slots = 0
    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_boot_1_6\",\"clutch_b_fill_mbar\":150}", &r));
    assert((r.ext_mask & (1u << 16)) && r.clutch_fill_mbar[0] == 0 && r.clutch_fill_mbar[1] == 150);

    // Worst-case single record (all 22 bits + 16 DTCs) stays <= 332 B
    f11qr::TripRecord w;
    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_20261228_083015_601\",\"samples\":500,\"trip_km\":999,\"trip_min\":999,"
                                "\"inj_c1_mg\":-19.99,\"inj_c2_mg\":19.99,\"inj_c3_mg\":-19.99,\"inj_c4_mg\":19.99,"
                                "\"inj_max_dev_mg\":39.98,\"oil_level_mm\":74.9,\"max_fuel_temp_c\":120,"
                                "\"rail_max_dev_bar\":2500,\"boost_max_dev_bar\":5.00,\"idle_maf_kgh\":2000,"
                                "\"ibs_v\":25.00,\"ibs_current_a\":-999.9,\"batt_temp_c\":-40,\"alt_max_a\":400,\"egr_pct\":100,"
                                "\"clutch_a_fill_mbar\":20000,\"clutch_b_fill_mbar\":20000,\"clutch_c_fill_mbar\":20000,\"clutch_d_fill_mbar\":20000,\"clutch_e_fill_mbar\":20000,"
                                "\"clutch_a_fast_ms\":5000,\"clutch_b_fast_ms\":5000,\"clutch_c_fast_ms\":5000,\"clutch_d_fast_ms\":5000,\"clutch_e_fast_ms\":5000,"
                                "\"vtg_oil_age\":1000000000,\"vtg_wear\":1000000000,\"odometer_km\":2000000,\"trip_fuel_l\":200.00,"
                                "\"clutch_a_adapt_mbar\":-1000,\"clutch_b_adapt_mbar\":-1000,\"clutch_c_adapt_mbar\":-1000,\"clutch_d_adapt_mbar\":-1000,\"clutch_e_adapt_mbar\":-1000,"
                                "\"clutch_a_adapt_ms\":-200,\"clutch_b_adapt_ms\":-200,\"clutch_c_adapt_ms\":-200,\"clutch_d_adapt_ms\":-200,\"clutch_e_adapt_ms\":-200}", &w));
    w.scanCount = 16;
    w.ext_mask |= (1u << 15);
    uint8_t wbuf[400];
    size_t wlen = f11qr::encodeFrame(&w, 1, 99u, 0, 1, wbuf, sizeof(wbuf));
    assert(wlen > 0 && wlen <= 332u);
    printf("PASS boundaries, dtc_codes fallback, v1/v2 compat, worst single record = %u B (<=332)\n", (unsigned)wlen);
}

static void writeFile(const char* path, const char* content) {
    FILE* f = fopen(path, "w");
    assert(f);
    fputs(content, f);
    fclose(f);
}

static int countJson(const char* dir) {
    DIR* d = opendir(dir);
    assert(d);
    int n = 0;
    struct dirent* de;
    while ((de = readdir(d)) != NULL) {
        size_t l = strlen(de->d_name);
        if (l >= 6 && strcmp(de->d_name + l - 5, ".json") == 0) ++n;
    }
    closedir(d);
    return n;
}

static void test_pending_prune_and_clear() {
    const char* dir = "build/most2/test-qr-prune";
    _mkdir("build/most2");
    _mkdir(dir);
    // Clean leftovers if any
    DIR* d = opendir(dir);
    if (d) {
        struct dirent* de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            char p[256]; snprintf(p, sizeof(p), "%s/%s", dir, de->d_name); unlink(p);
        }
        closedir(d);
    }

    char path[256], js[256];
    for (int i = 0; i < 65; ++i) {
        snprintf(path, sizeof(path), "%s/nbt_20261201_%06d_1.json", dir, i);
        snprintf(js, sizeof(js), "{\"tx_id\":\"nbt_20261201_%06d_1\",\"trip_finalized\":1,\"samples\":5,\"trip_km\":1,\"trip_min\":2,\"egr_pct\":12.5}", i);
        writeFile(path, js);
    }
    const char* activePath = "build/most2/test-qr-active.json";
    writeFile(activePath, "{\"tx_id\":\"nbt_active_1\",\"trip_finalized\":0,\"samples\":1}");
    snprintf(path, sizeof(path), "%s/nbt_active_1.json", dir);
    writeFile(path, "{\"tx_id\":\"nbt_active_1\",\"trip_finalized\":1,\"samples\":1}");
    snprintf(path, sizeof(path), "%s/nbt_unfin_1.json", dir);
    writeFile(path, "{\"tx_id\":\"nbt_unfin_1\",\"trip_finalized\":0,\"samples\":2}");
    snprintf(path, sizeof(path), "%s/nbt_legacy_1.json", dir);
    writeFile(path, "{\"tx_id\":\"nbt_legacy_1\",\"samples\":3,\"trip_km\":4}");

    f11qr::QrBatch batch;
    // Pass nowEpoch far in future so old mtime+60 < nowEpoch allows pruning the 5 oldest finalized
    f11qr::buildBatchFromPaths(&batch, dir, activePath, NULL, time(NULL) + 3600);
    assert(batch.total_trips == 60);
    assert(batch.pruned_count == 5);
    assert(batch.skipped_active >= 3);
    assert(batch.skipped_unfinalized == 1);
    assert(batch.skipped_legacy == 1);
    assert(countJson(dir) == 63); // 60 finalized + active + unfin + legacy
    for (int p = 0; p < batch.page_cnt; ++p) {
        assert(batch.pages[p].qr_chars <= f11qr::V14_M_MAX_ALNUM);
    }

    int cleared = f11qr::clearCompletedPending(dir, activePath);
    assert(cleared == 60);
    assert(countJson(dir) == 3); // ONLY active + unfin + legacy remain!

    // Cleanup
    snprintf(path, sizeof(path), "%s/nbt_active_1.json", dir); unlink(path);
    snprintf(path, sizeof(path), "%s/nbt_unfin_1.json", dir); unlink(path);
    snprintf(path, sizeof(path), "%s/nbt_legacy_1.json", dir); unlink(path);
    unlink(activePath);
    _rmdir(dir);
    printf("PASS auto-prune (65->60, pruned=5) + manual clear (removed=60, kept active/unfin/legacy)\n");
}

int main() {
    test_vector_a_cross_qr();
    test_vector_b_full_ext();
    test_vector_c_bit21_signed_clutch();
    test_boundaries_and_compat();
    test_pending_prune_and_clear();
    puts("ALL F11QR v2 TESTS PASSED");
    return 0;
}
