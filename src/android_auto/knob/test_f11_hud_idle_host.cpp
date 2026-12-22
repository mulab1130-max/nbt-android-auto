// Host unit test for f11_hud_idle.hpp and SpeedCamEngine::heading() (strict C++98, -fno-exceptions -fno-rtti).
//   g++ -std=c++98 -fno-exceptions -fno-rtti -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_f11_hud_idle_host.cpp -o /tmp/tfhi -lm -lpthread && /tmp/tfhi
#include "cluster_text.hpp"
#include "f11_hud_idle.hpp"
#include "f11_speedcam.hpp"
#include <stdio.h>
#include <string.h>

static int g_n = 0, g_fail = 0;

static void checkStr(const char* name, const std::string& got, const std::string& want) {
    ++g_n;
    if (got == want) return;
    ++g_fail;
    printf("FAIL %s: got='%s' want='%s'\n", name, got.c_str(), want.c_str());
}

static void checkInt(const char* name, long long got, long long want) {
    ++g_n;
    if (got == want) return;
    ++g_fail;
    printf("FAIL %s: got=%lld want=%lld\n", name, got, want);
}

static void checkBool(const char* name, bool cond) {
    ++g_n;
    if (cond) return;
    ++g_fail;
    printf("FAIL %s\n", name);
}

static int cols(const std::string& utf8) {
    const std::vector<unsigned> cps = ctext::codePoints(utf8);
    return ctext::width(cps, cps.size());
}

static time_t makeUtcEpoch(int y, int mo, int d, int h, int mi, int s) {
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = y - 1900;
    t.tm_mon = mo - 1;
    t.tm_mday = d;
    t.tm_hour = h;
    t.tm_min = mi;
    t.tm_sec = s;
#if defined(_WIN32)
    return _mkgmtime(&t);
#else
    return timegm(&t);
#endif
}

int main() {
    // 1. Cardinal & angle formatting
    checkStr("card_0", f11hud::cardinal8(0.0), "N");
    checkStr("card_359", f11hud::cardinal8(359.0), "N");
    checkStr("card_neg45", f11hud::cardinal8(-45.0), "NW");
    checkStr("card_45", f11hud::cardinal8(45.0), "NE");
    checkStr("card_90", f11hud::cardinal8(90.0), "E");
    checkStr("card_135", f11hud::cardinal8(135.0), "SE");
    checkStr("card_180", f11hud::cardinal8(180.0), "S");
    checkStr("card_225", f11hud::cardinal8(225.0), "SW");
    checkStr("card_270", f11hud::cardinal8(270.0), "W");

    checkStr("ang_45_deg", f11hud::formatAngle(45.0, true), "045\xB0");
    checkStr("ang_3596_wrap", f11hud::formatAngle(359.6, true), "000\xB0");
    checkStr("ang_45_plain", f11hud::formatAngle(45.0, false), "045");
    checkBool("ang_max4", f11hud::formatAngle(359.0, true).size() <= 4);

    checkBool("diff_wrap", fabs(f11hud::angleDiffDeg(358.0, 2.0) - 4.0) < 0.001);
    checkBool("sdiff_left", fabs(f11hud::signedAngleDiffDeg(350.0, 10.0) - (-20.0)) < 0.001);
    checkBool("sdiff_right", fabs(f11hud::signedAngleDiffDeg(10.0, 350.0) - 20.0) < 0.001);

    // 2. Date/time formatting (UTC 2026-12-21 14:25 = KST 2026-12-21 Mon 23:25)
    const time_t tMonUtc = makeUtcEpoch(2026, 12, 21, 14, 25, 0);
    const std::string dt = f11hud::formatDateTime(tMonUtc, 23 * 60 + 25, 10000, 10000);
    checkStr("dt_kst", dt, "12/21(월) 23:25");
    checkInt("dt_cols", cols(dt), 15);

    // Midnight rollover: UTC 2026-12-21 15:10 = KST 2026-12-22 Tue 00:10
    const time_t tMidUtc = makeUtcEpoch(2026, 12, 21, 15, 10, 0);
    checkStr("dt_midnight", f11hud::formatDateTime(tMidUtc, 10, 10000, 10000), "12/22(화) 00:10");

    // Small clock drift (+2 min car clock vs UTC) stays on correct date
    checkStr("dt_drift", f11hud::formatDateTime(tMonUtc, 23 * 60 + 27, 10000, 10000), "12/21(월) 23:27");

    // Midnight drift: UTC 14:59:50 = KST 12/21 23:59:50, car clock 00:00 -> 12/22(화) 00:00
    const time_t tPreMidUtc = makeUtcEpoch(2026, 12, 21, 14, 59, 50);
    checkStr("dt_drift_next_day", f11hud::formatDateTime(tPreMidUtc, 0, 10000, 10000), "12/22(화) 00:00");

    // Midnight drift: UTC 15:00:10 = KST 12/22 00:00:10, car clock 23:59 -> 12/21(월) 23:59
    const time_t tPostMidUtc = makeUtcEpoch(2026, 12, 21, 15, 0, 10);
    checkStr("dt_drift_prev_day", f11hud::formatDateTime(tPostMidUtc, 23 * 60 + 59, 10000, 10000), "12/21(월) 23:59");

    // Fallback when E0 515 not yet received (QNX UTC -> KST)
    checkStr("dt_fallback_kst", f11hud::formatDateTime(tMonUtc, -1, 10000, 10000), "12/21(월) 23:25");

    // Before system clock sync, never show 1970
    checkStr("dt_unsynced", f11hud::formatDateTime(1000, 23 * 60 + 25, 10000, 10000), "23:25");

    // 3. Remaining distance formatting
    const std::string rdShort = f11hud::formatRemainingDist(850);
    const std::string rdMid = f11hud::formatRemainingDist(12400);
    const std::string rdLong = f11hud::formatRemainingDist(124300);
    checkStr("rd_850", rdShort, "남은거리 850m");
    checkStr("rd_12400", rdMid, "남은거리 12.4km");
    checkStr("rd_124300", rdLong, "남은거리 124km");
    checkInt("rd_mid_cols", cols(rdMid), 15);
    checkBool("rd_fit21", cols(rdShort) <= 21 && cols(rdMid) <= 21 && cols(rdLong) <= 21);

    // 4. ETA formatting (17 cols for <60 min, 18 cols for >=60 min)
    const std::string eta31 = f11hud::formatEta(31 * 60, 23 * 60 + 25, 10000, 10000);
    checkStr("eta_31", eta31, "도착 23:56 (31분)");
    checkInt("eta_31_cols", cols(eta31), 17);

    const std::string etaMid = f11hud::formatEta(29 * 60, 23 * 60 + 45, 10000, 10000);
    checkStr("eta_midnight", etaMid, "도착 00:14 (29분)");
    checkInt("eta_mid_cols", cols(etaMid), 17);

    const std::string etaLong = f11hud::formatEta(135 * 60, 23 * 60 + 25, 10000, 10000);
    checkStr("eta_long", etaLong, "도착 01:40 (2h15m)");
    checkInt("eta_long_cols", cols(etaLong), 18);

    const std::string etaHr = f11hud::formatEta(120 * 60, 23 * 60, 10000, 10000);
    checkStr("eta_exact_hr", etaHr, "도착 01:00 (2h)");
    checkBool("eta_all_fit21", cols(eta31) <= 21 && cols(etaMid) <= 21 && cols(etaLong) <= 21 && cols(etaHr) <= 21);

    // Elapsed clock advance (2 min after last E0 515)
    checkStr("eta_elapsed", f11hud::formatEta(10 * 60, 10 * 60, 130000, 10000), "도착 10:12 (10분)");

    // 5. Nav top-line schedule (14 s road, 3 s remaining dist, 3 s ETA; road-only <= 80 m)
    checkInt("mode_0", f11hud::navTopMode(0, true, true, 500), f11hud::kTopRoad);
    checkInt("mode_13", f11hud::navTopMode(13900, true, true, 500), f11hud::kTopRoad);
    checkInt("mode_14", f11hud::navTopMode(14000, true, true, 500), f11hud::kTopRemainDist);
    checkInt("mode_16", f11hud::navTopMode(16900, true, true, 500), f11hud::kTopRemainDist);
    checkInt("mode_17", f11hud::navTopMode(17000, true, true, 500), f11hud::kTopEta);
    checkInt("mode_19", f11hud::navTopMode(19900, true, true, 500), f11hud::kTopEta);
    checkInt("mode_20", f11hud::navTopMode(20000, true, true, 500), f11hud::kTopRoad);
    checkInt("mode_near_80", f11hud::navTopMode(15000, true, true, 80), f11hud::kTopRoad);
    checkInt("mode_near_0", f11hud::navTopMode(18000, true, true, 0), f11hud::kTopRoad);
    checkInt("mode_no_eta", f11hud::navTopMode(15000, true, false, 500), f11hud::kTopRoad);
    checkInt("mode_no_road_0", f11hud::navTopMode(0, false, true, 500), f11hud::kTopRemainDist);
    checkInt("mode_no_road_3", f11hud::navTopMode(3000, false, true, 500), f11hud::kTopEta);

    // 6. Gear label/text/file parsing (must match f11_panel.h f11_gear())
    static const char* const kWantGears[16] = {
        "--", "N", "R", "P", "D", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "D8", "--", "--", "P"
    };
    for (int g = 0; g < 16; ++g) {
        checkStr("gear_label", f11hud::gearLabel(g), kWantGears[g]);
    }
    checkStr("gear_neg", f11hud::gearLabel(-1), "--");
    checkStr("gear_16", f11hud::gearLabel(16), "--");
    checkInt("parse_json2", f11hud::parseGearText("{\"gear\":2}"), 2);
    checkInt("parse_json12", f11hud::parseGearText("{\"gear\":12}\n"), 12);
    checkInt("parse_plain", f11hud::parseGearText("5\n"), 5);
    checkInt("parse_neg", f11hud::parseGearText("{\"gear\":-1}"), -1);
    checkInt("parse_empty", f11hud::parseGearText(""), -1);
    checkInt("parse_null", f11hud::parseGearText(0), -1);

    const char* tmpGear = "/tmp/test_nbt_aa_gear";
    FILE* gf = fopen(tmpGear, "w");
    checkBool("tmp_gear_open", gf != 0);
    if (gf) { fprintf(gf, "{\"gear\":9}\n"); fclose(gf); }
    checkInt("read_gear_file", f11hud::readGearFile(tmpGear), 9);
    remove(tmpGear);
    checkInt("read_gear_missing", f11hud::readGearFile(tmpGear), -1);

    // 8. Gear + tape polygons: all 13 gear labels x heading states, bounds + convexity
    static const char* const kAllGears[13] = {
        "--", "N", "R", "P", "D", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "D8"
    };
    const double gHdgs[] = { 0, 45, 90, 180, 225, 270, 359 };
    for (size_t gi = 0; gi < 13; ++gi) {
        const std::vector<f11hud::Poly> noH = f11hud::gearTapePolys(kAllGears[gi], false, 0.0);
        checkBool("gt_no_hdg_cnt", noH.size() >= 6 && noH.size() <= 20);
        for (size_t hi = 0; hi < sizeof(gHdgs) / sizeof(gHdgs[0]); ++hi) {
            const std::vector<f11hud::Poly> ps = f11hud::gearTapePolys(kAllGears[gi], true, gHdgs[hi]);
            checkBool("gt_hdg_cnt", ps.size() >= 15 && ps.size() <= 36);
            for (size_t i = 0; i < ps.size(); ++i) {
                const std::vector<f11hud::Pt>& pts = ps[i].p;
                checkBool("gt_vcount", pts.size() == 3 || pts.size() == 4);
                int sign = 0;
                for (size_t j = 0; j < pts.size(); ++j) {
                    checkBool("gt_bounds", pts[j].x >= f11hud::kCanvasX0 && pts[j].x <= f11hud::kCanvasX1 &&
                                           pts[j].y >= f11hud::kCanvasY0 && pts[j].y <= f11hud::kCanvasY1);
                    const f11hud::Pt& a = pts[j];
                    const f11hud::Pt& b = pts[(j + 1) % pts.size()];
                    const f11hud::Pt& c = pts[(j + 2) % pts.size()];
                    const int cross = (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x);
                    if (cross != 0) {
                        const int s = cross > 0 ? 1 : -1;
                        if (sign == 0) sign = s;
                        else checkBool("gt_convex", s == sign);
                    }
                }
            }
        }
    }

    // 9. SpeedCamEngine::heading() prefers instantaneous CDS/UBX Doppler heading over lagged 8 m chord bearing
    f11cam::SpeedCamEngine eng;
    double hdg = -1.0;
    checkBool("eng_no_hdg", !eng.heading(hdg));
    eng.setFix(36.3504, 127.3845, 45.0, true, 60.0, 1000);
    checkBool("eng_has_hdg", eng.heading(hdg));
    checkBool("eng_hdg_45", fabs(hdg - 45.0) < 0.001);
    // Move ~111 m north (chord bearing ~0 deg) while reporting live Doppler heading 123 deg
    eng.setFix(36.3514, 127.3845, 123.0, true, 60.0, 2000);
    checkBool("eng_hdg_prefers_cds", eng.heading(hdg) && fabs(hdg - 123.0) < 0.001);
    // Without CDS heading, falls back to chord bearing (~0 deg)
    f11cam::SpeedCamEngine engChord;
    engChord.setFix(36.3504, 127.3845, 0.0, false, 60.0, 1000);
    engChord.setFix(36.3514, 127.3845, 0.0, false, 60.0, 2000);
    checkBool("eng_hdg_chord_fallback", engChord.heading(hdg) && f11hud::angleDiffDeg(hdg, 0.0) < 1.0);

    printf("test_f11_hud_idle_host: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
