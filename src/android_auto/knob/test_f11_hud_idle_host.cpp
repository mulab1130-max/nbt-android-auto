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

    checkStr("ang_45_deg", f11hud::formatAngle(45.0, true), "045'");
    checkStr("ang_3596_wrap", f11hud::formatAngle(359.6, true), "000'");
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

    // 5. Nav top-line schedule (14 s road, 3 s remaining dist, 3 s ETA, 3 s date/time; road-only <= 80 m)
    checkInt("mode_0", f11hud::navTopMode(0, true, true, 500), f11hud::kTopRoad);
    checkInt("mode_13", f11hud::navTopMode(13900, true, true, 500), f11hud::kTopRoad);
    checkInt("mode_14", f11hud::navTopMode(14000, true, true, 500), f11hud::kTopRemainDist);
    checkInt("mode_16", f11hud::navTopMode(16900, true, true, 500), f11hud::kTopRemainDist);
    checkInt("mode_17", f11hud::navTopMode(17000, true, true, 500), f11hud::kTopEta);
    checkInt("mode_19", f11hud::navTopMode(19900, true, true, 500), f11hud::kTopEta);
    checkInt("mode_20", f11hud::navTopMode(20000, true, true, 500), f11hud::kTopDateTime);
    checkInt("mode_22", f11hud::navTopMode(22900, true, true, 500), f11hud::kTopDateTime);
    checkInt("mode_23", f11hud::navTopMode(23000, true, true, 500), f11hud::kTopRoad);
    checkInt("mode_near_80", f11hud::navTopMode(15000, true, true, 80), f11hud::kTopRoad);
    checkInt("mode_near_0", f11hud::navTopMode(18000, true, true, 0), f11hud::kTopRoad);
    checkInt("mode_no_eta", f11hud::navTopMode(15000, true, false, 500), f11hud::kTopRoad);
    checkInt("mode_no_road_0", f11hud::navTopMode(0, false, true, 500), f11hud::kTopRemainDist);
    checkInt("mode_no_road_3", f11hud::navTopMode(3000, false, true, 500), f11hud::kTopEta);
    checkInt("mode_no_road_6", f11hud::navTopMode(6000, false, true, 500), f11hud::kTopDateTime);
    checkInt("mode_no_road_9", f11hud::navTopMode(9000, false, true, 500), f11hud::kTopRemainDist);
    // Cold-warming nav top-line schedule
    checkInt("mode_cw_0", f11hud::navTopMode(0, true, true, 500, true), f11hud::kTopRoad);
    checkInt("mode_cw_11", f11hud::navTopMode(11900, true, true, 500, true), f11hud::kTopRoad);
    checkInt("mode_cw_12", f11hud::navTopMode(12000, true, true, 500, true), f11hud::kTopRemainDist);
    checkInt("mode_cw_15", f11hud::navTopMode(15000, true, true, 500, true), f11hud::kTopEta);
    checkInt("mode_cw_18", f11hud::navTopMode(18000, true, true, 500, true), f11hud::kTopDateTime);
    checkInt("mode_cw_21", f11hud::navTopMode(21000, true, true, 500, true), f11hud::kTopColdTemp);
    checkInt("mode_cw_24", f11hud::navTopMode(24900, true, true, 500, true), f11hud::kTopColdTemp);
    checkInt("mode_cw_25", f11hud::navTopMode(25000, true, true, 500, true), f11hud::kTopRoad);
    checkInt("mode_cw_noroad_9", f11hud::navTopMode(9000, false, true, 500, true), f11hud::kTopColdTemp);
    checkInt("mode_cw_noroad_13", f11hud::navTopMode(13000, false, true, 500, true), f11hud::kTopRemainDist);
    checkInt("mode_cw_noeta_0", f11hud::navTopMode(0, true, false, 500, true), f11hud::kTopRoad);
    checkInt("mode_cw_noeta_10", f11hud::navTopMode(10000, true, false, 500, true), f11hud::kTopColdTemp);
    checkInt("mode_cw_near_80", f11hud::navTopMode(22000, true, true, 80, true), f11hud::kTopRoad);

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

#ifdef _WIN32
    const char* tmpGear = "build/test_nbt_aa_gear";
#else
    const char* tmpGear = "/tmp/test_nbt_aa_gear";
#endif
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

    // 9. TJA-integrated idle polygons & top-line helpers
    const std::vector<f11hud::Poly> idleOff = f11hud::gearTapePolys("D4", true, 241.0, false);
    const std::vector<f11hud::Poly> idleTja = f11hud::gearTapePolys("D4", true, 241.0, true);
    checkBool("gt_tja_more_polys", idleTja.size() == idleOff.size() + 13);
    // Verify 20 px vertical gap between 44 px gear (y 16..60) and compass letters (>=80)
    {
        const std::vector<f11hud::Poly> gapPs = f11hud::gearTapePolys("D4", true, 0.0, false);
        int gearMinY = 999;
        int gearMaxY = 0;
        int compMinY = 999;
        for (size_t i = 0; i < gapPs.size(); ++i) {
            int pMinY = 999, pMaxY = 0;
            for (size_t j = 0; j < gapPs[i].p.size(); ++j) {
                if (gapPs[i].p[j].y < pMinY) pMinY = gapPs[i].p[j].y;
                if (gapPs[i].p[j].y > pMaxY) pMaxY = gapPs[i].p[j].y;
            }
            if (pMaxY <= 65) {
                if (pMinY < gearMinY) gearMinY = pMinY;
                if (pMaxY > gearMaxY) gearMaxY = pMaxY;
            }
            if (pMinY >= 70 && pMinY < compMinY) compMinY = pMinY;
        }
        checkInt("gt_gear_top_16", gearMinY, 16);
        checkBool("gt_gear_bottom_60", gearMaxY <= 60);
        checkBool("gt_compass_top_80", compMinY >= 80);
        checkBool("gt_gap_ge_20", (compMinY - gearMaxY) >= 20);
    }
    // navCamIconPhase alternation checks
    checkBool("cam_icon_no_nav", !f11hud::navCamIconPhase(false, true, false, 0));
    checkBool("cam_icon_no_cam", !f11hud::navCamIconPhase(true, false, false, 0));
    checkBool("cam_icon_near_turn", !f11hud::navCamIconPhase(true, true, true, 0));
    checkBool("cam_icon_neg_elapsed", !f11hud::navCamIconPhase(true, true, false, -1));
    checkBool("cam_icon_phase_0", f11hud::navCamIconPhase(true, true, false, 0));
    checkBool("cam_icon_phase_2999", f11hud::navCamIconPhase(true, true, false, 2999));
    checkBool("cam_icon_phase_3000", !f11hud::navCamIconPhase(true, true, false, 3000));
    checkBool("cam_icon_phase_5999", !f11hud::navCamIconPhase(true, true, false, 5999));
    checkBool("cam_icon_phase_6000", f11hud::navCamIconPhase(true, true, false, 6000));
    // Cold-engine warning HUD checks (10s/5s cycle, RPM 2300, boost 0.8 bar, "!!냉간 부하 주의!!", "예열 완료")
    {
        f11hud::ColdSample cs;
        checkBool("cold_parse_ok", f11hud::parseDriveLiveJson(
            "{\"connected\":1,\"drive_mask\":295,\"rpm\":1800.0,\"boost\":0.25,\"coolant\":42,\"engine_oil\":38.4}", cs));
        checkBool("cold_parse_fields", cs.hasCoolant && cs.coolantC == 42 && cs.hasOil && fabs(cs.oilC - 38.4) < 0.01 &&
                                       cs.hasRpm && fabs(cs.rpm - 1800.0) < 0.1 && cs.hasBoost && fabs(cs.boostBar - 0.25) < 0.01);
        checkStr("cold_temp_line", f11hud::formatColdTempLine(cs), "수온42도 유온38도");
        checkBool("cold_temp_cols", cols(f11hud::formatColdTempLine(cs)) <= 21);
        checkStr("cold_alert_text", f11hud::coldAlertText(), "!!냉간 부하 주의!!");
        checkBool("cold_alert_cols", cols(f11hud::coldAlertText()) <= 21);
        checkStr("cold_ready_text", f11hud::coldWarmReadyText(), "예열 완료");
        checkBool("cold_phase_0", !f11hud::idleColdTempPhase(0));
        checkBool("cold_phase_9999", !f11hud::idleColdTempPhase(9999));
        checkBool("cold_phase_10000", f11hud::idleColdTempPhase(10000));
        checkBool("cold_phase_14999", f11hud::idleColdTempPhase(14999));
        checkBool("cold_phase_15000", !f11hud::idleColdTempPhase(15000));

        f11hud::ColdTracker tr;
        checkInt("cold_enter_warming", (int)tr.update(cs, 1000, true), (int)f11hud::kColdWarming);
        cs.rpm = 2300.0;
        checkInt("cold_rpm_debounce_0", (int)tr.update(cs, 2000, true), (int)f11hud::kColdWarming);
        checkInt("cold_rpm_overload_1s", (int)tr.update(cs, 3000, true), (int)f11hud::kColdOverload);
        cs.rpm = 1900.0; cs.boostBar = 0.2;
        checkInt("cold_overload_clear", (int)tr.update(cs, 3500, true), (int)f11hud::kColdWarming);
        cs.rpm = 250.0; cs.boostBar = 1.0;
        checkInt("cold_eng_off_guard", (int)tr.update(cs, 5000, true), (int)f11hud::kColdWarming);
        cs.coolantC = 74; cs.oilC = 70.0; cs.rpm = 1200.0; cs.boostBar = 0.1;
        checkInt("cold_wait_clt_75", (int)tr.update(cs, 5500, true), (int)f11hud::kColdWarming);
        cs.coolantC = 75; cs.oilC = 69.0;
        checkInt("cold_wait_oil_70", (int)tr.update(cs, 5800, true), (int)f11hud::kColdWarming);
        cs.coolantC = 75; cs.oilC = 70.0;
        checkInt("cold_warm_ready_start", (int)tr.update(cs, 6000, true), (int)f11hud::kColdWarmReady);
        checkInt("cold_warm_ready_mid", (int)tr.update(cs, 8999, true), (int)f11hud::kColdWarmReady);
        checkInt("cold_warm_ready_end", (int)tr.update(cs, 9000, true), (int)f11hud::kColdNone);
        checkInt("cold_disabled_reset", (int)tr.update(cs, 9100, false), (int)f11hud::kColdNone);

        const std::vector<f11hud::Poly> idleCold = f11hud::gearTapePolys("D4", true, 241.0, false, true, false);
        checkBool("gt_cold_plus_5", idleCold.size() == idleOff.size() + 5);
    }
    for (size_t i = 0; i < idleTja.size(); ++i) {
        const std::vector<f11hud::Pt>& pts = idleTja[i].p;
        checkBool("gt_tja_vcount", pts.size() == 3 || pts.size() == 4);
        int sign = 0;
        for (size_t j = 0; j < pts.size(); ++j) {
            checkBool("gt_tja_bounds", pts[j].x >= f11hud::kCanvasX0 && pts[j].x <= f11hud::kCanvasX1 &&
                                       pts[j].y >= f11hud::kCanvasY0 && pts[j].y <= f11hud::kCanvasY1);
            const f11hud::Pt& a = pts[j];
            const f11hud::Pt& b = pts[(j + 1) % pts.size()];
            const f11hud::Pt& c = pts[(j + 2) % pts.size()];
            const int cross = (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x);
            if (cross != 0) {
                const int s = cross > 0 ? 1 : -1;
                if (sign == 0) sign = s;
                else checkBool("gt_tja_convex", s == sign);
            }
        }
    }
    checkStr("idle_top_off", f11hud::formatTopLine("12/21(월) 23:25", false), "12/21(월) 23:25");
    checkStr("idle_top_tja", f11hud::formatTopLine("12/21(월) 23:25", true), "TJA 12/21(월) 23:25");
    checkBool("idle_top_tja_cols", cols(f11hud::formatTopLine("12/21(월) 23:25", true)) <= 21);
    checkStr("idle_top_tja_empty", f11hud::formatTopLine("", true), "TJA");
    checkStr("eight_hangul", ctext::roadPage("가나다라마바사아", 1, 16, true), ctext::street("TJA 가나다라마바사아", 21));
    checkStr("long_road_first", ctext::roadPage("한밭대로, 정부대전청사", 0, 16, true), ctext::street("TJA 한밭대로", 21));
    checkStr("long_road_next", ctext::roadPage("한밭대로, 정부대전청사", 1, 16, true), ctext::street("TJA 정부대전청사", 21));
    checkBool("eta_tja", cols(f11hud::formatTopLine(f11hud::compactEta(etaLong), true)) <= 21);
    checkBool("remaining_tja", cols(f11hud::formatTopLine(rdLong, true)) <= 21);
    for (int kind = 1; kind <= 6; ++kind) {
        f11cam::CameraHit hit;
        hit.cam_type = kind; hit.speed_kmh = 110; hit.avg_kmh = 115;
        hit.dist_m = 1100; hit.over_limit = true;
        for (int flash = 0; flash <= 1; ++flash) {
            std::string line = f11hud::formatTopLine(f11cam::SpeedCamEngine::formatHudTopLine(hit, true, flash != 0, true), true);
            checkBool("cam_tja", line.find("TJA ") == 0 && cols(line) <= 21);
            checkBool("cam_value", line.find(flash ? "!!" : "1100m") != std::string::npos);
        }
    }
    f11hud::HudCountdown countdown;
    checkInt("approach", countdown.update(90,78,false),78);
    checkInt("braking", countdown.update(85,82,true),78);
    checkInt("stopped", countdown.update(85,85,true),78);
    checkInt("new_target", countdown.update(80,80,false),80);
    checkInt("turn_left", f11hud::turnHudMeters(7,1,90,54,1),78);
    checkInt("turn_right", f11hud::turnHudMeters(8,1,90,120,0),75);
    checkInt("turn_stop", f11hud::turnHudMeters(8,1,90,0,0),90);
    checkInt("turn_stale", f11hud::turnHudMeters(8,1,90,60,3),90);
    checkInt("turn_not_metric", f11hud::turnHudMeters(8,6,90,60,0),90);
    checkInt("turn_floor", f11hud::turnHudMeters(7,1,4,60,0),1);

    // Fast dead-reckoned guidance distance (all active forward maneuvers, km->m transition, guards)
    {
        f11hud::NavHudDist p0 = f11hud::predictNavHudDist(12, 1, 500, "500", 108.0, 0);      // fork, 30 m/s * 0.5 s = 15 m -> 485 -> 490
        f11hud::NavHudDist p1 = f11hud::predictNavHudDist(12, 1, 500, "500", 108.0, 500);    // 30 m/s * 1.0 s = 30 m -> 470
        f11hud::NavHudDist p2 = f11hud::predictNavHudDist(24, 1, 500, "500", 108.0, 1000);   // ramp, 30 m/s * 1.5 s = 45 m -> 455 -> 460
        f11hud::NavHudDist p3 = f11hud::predictNavHudDist(32, 1, 500, "500", 108.0, 1500);   // roundabout, 30 m/s * 2.0 s = 60 m -> 440
        checkBool("pred_fork_0_1", p0.meters >= p1.meters && p1.meters < 500 && p1.unit == 1);
        checkBool("pred_ramp_roundabout", p2.meters < p1.meters && p3.meters < p2.meters && p3.meters == 440);
        checkStr("pred_text_440", p3.text, "440");

        f11hud::NavHudDist pNear = f11hud::predictNavHudDist(7, 1, 100, "100", 72.0, 1000); // 20 m/s * 1.5 s = 30 m -> 70
        checkInt("pred_near_70", pNear.meters, 70);
        checkInt("pred_near_unit", pNear.unit, 1);

        f11hud::NavHudDist pKmToM = f11hud::predictNavHudDist(12, 2, 1000, "1.0", 108.0, 1000); // 1000 - 45 = 955 -> 960 m
        checkInt("pred_km_to_m_unit", pKmToM.unit, 1);
        checkBool("pred_km_to_m_val", pKmToM.meters >= 950 && pKmToM.meters <= 960);

        f11hud::NavHudDist pStop = f11hud::predictNavHudDist(7, 1, 200, "200", 0.0, 1000);
        checkInt("pred_stopped", pStop.meters, 200);
        f11hud::NavHudDist pStale = f11hud::predictNavHudDist(7, 1, 200, "200", 108.0, 2600);
        checkInt("pred_stale", pStale.meters, 200);
        f11hud::NavHudDist pDest = f11hud::predictNavHudDist(19, 1, 200, "200", 108.0, 1000);
        checkInt("pred_dest_unchanged", pDest.meters, 200);
        f11hud::NavHudDist pImp = f11hud::predictNavHudDist(7, 6, 200, "200", 108.0, 1000);
        checkInt("pred_imperial_unchanged", pImp.meters, 200);

        f11hud::HudCountdown fastCd;
        checkInt("pred_cd_start", fastCd.update(500, p1.meters, false), p1.meters);
        checkInt("pred_cd_decel_clamp", fastCd.update(500, p0.meters, true), p1.meters);
        checkInt("pred_cd_advance", fastCd.update(500, p3.meters, true), p3.meters);
    }

    // Multi-color compass tape roles: 'N' -> kIdleNorth, center pointer -> kIdlePointer, E/S/W -> kIdleNormal
    {
        const std::vector<f11hud::Poly> northPs = f11hud::gearTapePolys("D", true, 0.0, false);
        int nNorth = 0, nPtr = 0;
        for (size_t i = 0; i < northPs.size(); ++i) {
            if (northPs[i].role == f11hud::kIdleNorth) ++nNorth;
            else if (northPs[i].role == f11hud::kIdlePointer) ++nPtr;
        }
        checkInt("role_north_3", nNorth, 3);
        checkInt("role_ptr_1", nPtr, 1);

        const std::vector<f11hud::Poly> eastPs = f11hud::gearTapePolys("D", true, 90.0, false);
        int eNorth = 0, ePtr = 0;
        for (size_t i = 0; i < eastPs.size(); ++i) {
            if (eastPs[i].role == f11hud::kIdleNorth) ++eNorth;
            else if (eastPs[i].role == f11hud::kIdlePointer) ++ePtr;
        }
        checkInt("role_east_no_north", eNorth, 0);
        checkInt("role_east_ptr_1", ePtr, 1);
    }

    // 10. Last driving heading parse & flash-wear-safe persistence throttle
    {
        double parsed = -1.0;
        checkBool("hdg_parse_ok", f11hud::parseHeadingText("241.5\n", parsed) && fabs(parsed - 241.5) < 0.01);
        checkBool("hdg_parse_360", f11hud::parseHeadingText("360.0", parsed) && fabs(parsed - 0.0) < 0.01);
        checkBool("hdg_parse_ws", f11hud::parseHeadingText("  12.3  ", parsed) && fabs(parsed - 12.3) < 0.01);
        checkBool("hdg_parse_empty", !f11hud::parseHeadingText("", parsed));
        checkBool("hdg_parse_null", !f11hud::parseHeadingText(0, parsed));
        checkBool("hdg_parse_bad", !f11hud::parseHeadingText("abc", parsed));
        checkBool("hdg_parse_neg", !f11hud::parseHeadingText("-1.0", parsed));
        checkBool("hdg_parse_over", !f11hud::parseHeadingText("361.0", parsed));
        checkBool("hdg_parse_nan", !f11hud::parseHeadingText("nan", parsed));

        // First fix always persists
        checkBool("persist_first", f11hud::shouldPersistHeading(120.0, false, 0.0, 1000, 0, 30.0));
        // Driving: throttled within 15 s or < 10 deg change
        checkBool("persist_drive_too_soon", !f11hud::shouldPersistHeading(180.0, true, 120.0, 10000, 1000, 50.0));
        checkBool("persist_drive_small_diff", !f11hud::shouldPersistHeading(128.0, true, 120.0, 20000, 1000, 50.0));
        checkBool("persist_drive_ok", f11hud::shouldPersistHeading(130.5, true, 120.0, 16000, 1000, 50.0));
        // Stopped (< 2 km/h): persists after 5 s if >= 3 deg change
        checkBool("persist_stop_too_soon", !f11hud::shouldPersistHeading(125.0, true, 120.0, 4000, 1000, 0.0));
        checkBool("persist_stop_small", !f11hud::shouldPersistHeading(122.0, true, 120.0, 10000, 1000, 0.0));
        checkBool("persist_stop_ok", f11hud::shouldPersistHeading(123.5, true, 120.0, 6000, 1000, 0.0));
    }

    // 11. SpeedCamEngine::heading() prefers instantaneous CDS/UBX Doppler heading over lagged 8 m chord bearing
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

    // 12. TjaLatch Stop&Go standstill hold logic
    {
        f11hud::TjaLatch latch;
        checkBool("tja_init_off", !latch.update(false, true, 0.0, true, 1000));
        checkBool("tja_raw_on", latch.update(true, true, 15.0, true, 2000) && !latch.holding);
        // Stop in D: 0x21 drops to 0x20 -> holds up to 60 s
        checkBool("tja_hold_stop_start", latch.update(false, true, 0.0, true, 3000) && latch.holding);
        eng.setFix(36.3514, 127.3845, 0, false, 0.0, 9000);
        double speed = -1;
        checkBool("gps_zero", eng.freshSpeed(9050, speed) && speed == 0);
        checkBool("stop_after_5s", latch.update(false,true,speed,true,9050));
        checkBool("speed_timeout", !eng.freshSpeed(11501, speed));
        checkBool("tja_hold_stop_30s", latch.update(false, true, 1.5, true, 33000) && latch.holding);
        checkBool("tja_hold_stop_60s", latch.update(false, true, 0.0, true, 63000) && latch.holding);
        checkBool("tja_hold_stop_expire", !latch.update(false, true, 0.0, true, 63001) && !latch.holding);
        checkBool("resume_on", latch.update(true,true,10,true,64000));
        checkBool("resume_stop", latch.update(false,true,0,true,65000));
        checkBool("resume_gap", latch.update(false,true,0,false,66000));
        checkBool("resume_creep", latch.update(false,true,3.5,true,67000));
        checkBool("resume_moving", latch.update(false,true,7,true,68000));
        checkBool("resume_raw", latch.update(true,true,7,true,68100) && !latch.holding);
        // Re-engage, shift out of D -> immediate clear
        checkBool("tja_reengage", latch.update(true, true, 10.0, true, 70000));
        checkBool("tja_clear_park", !latch.update(false, false, 0.0, true, 70100));
        // Re-engage, resume moving >=5 km/h without 0x21 -> clears after 1.5 s
        checkBool("tja_reengage2", latch.update(true, true, 10.0, true, 80000));
        checkBool("tja_moving_grace", latch.update(false, true, 8.0, true, 81000) && latch.holding);
        checkBool("tja_moving_still_grace", latch.update(false, true, 8.0, true, 82500) && latch.holding);
        checkBool("tja_moving_clear", !latch.update(false, true, 8.0, true, 82501));
    }

    // DPF active regeneration HUD telemetry & alert formatting
    {
        f11hud::DpfHudSample d;
        checkBool("dpf_parse_inactive",
                  f11hud::parseDpfLiveJson("{\"connected\":1,\"dpf_active\":0,\"dpf_soot\":14.2,\"egt_pre_dpf\":290.0}", d) &&
                  d.valid && !d.active && f11hud::formatDpfRegenLine(d, true).empty());
        checkBool("dpf_parse_active",
                  f11hud::parseDpfLiveJson("{\"connected\":1,\"dpf_active\":1,\"dpf_soot\":18.4,\"egt_pre_dpf\":610.5}", d) &&
                  d.valid && d.active && d.hasSoot && d.hasEgt);
        const std::string parkLine = f11hud::formatDpfRegenLine(d, true);
        const std::string driveLine = f11hud::formatDpfRegenLine(d, false);
        checkBool("dpf_park_warn", parkLine == "DPF\xEC\x9E\xAC\xEC\x83\x9D \xEC\x8B\x9C\xEB\x8F\x99\xEC\x9C\xA0\xEC\xA7\x80");
        checkBool("dpf_drive_warn", driveLine == "DPF\xEC\x9E\xAC\xEC\x83\x9D 18g 610C");
        checkBool("dpf_phase_on", f11hud::dpfRegenAlertPhase(1000) && f11hud::dpfRegenAlertPhase(3999));
        checkBool("dpf_phase_off", !f11hud::dpfRegenAlertPhase(4000) && !f11hud::dpfRegenAlertPhase(9999));
    }

    printf("test_f11_hud_idle_host: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
