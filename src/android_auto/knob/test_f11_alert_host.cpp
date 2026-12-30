// Host unit test for f11_alert.hpp and f11_alert_audio.hpp (10-event alerts, HUD icons, chime PCM).
#include "f11_alert_audio.hpp"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static void test_alert_triggers() {
    f11alert::AlertEngine eng;
    f11alert::AlertConfig cfg;
    f11alert::AlertInputs in;
    eng.reset(1000);

    // 1. Initial samples set baselines without false alarms
    in.tjaValid = true; in.tjaActive = false;
    in.dpf.valid = true; in.dpf.active = false; in.dpf.hasSoot = true; in.dpf.sootG = 14.0;
    in.cold.valid = true; in.cold.hasCoolant = true; in.cold.coolantC = 25; in.cold.hasRpm = true; in.cold.rpm = 800;
    in.extra.hasBattV = true; in.extra.battV = 14.2;
    assert(eng.update(in, cfg, 1000) == f11alert::kAlertNone);

    // 2. TJA on/off works immediately after baseline (no 20s grace delay)
    in.tjaActive = true;
    assert(eng.update(in, cfg, 2000) == f11alert::kAlertTjaOn);
    assert(eng.bannerActive(4500));
    in.tjaActive = false;
    assert(eng.update(in, cfg, 6000) == f11alert::kAlertTjaOff);

    // 3. Overspeed fires immediately on rising edge, repeats every 3s while active without re-showing banner, stops on clear
    in.camOverLimit = true; in.speedLimitKmh = 80;
    assert(eng.update(in, cfg, 7000) == f11alert::kAlertOverspeed);
    assert(eng.bannerActive(7000));
    assert(eng.update(in, cfg, 9000) == f11alert::kAlertNone);      // < 3s while still over limit
    assert(eng.update(in, cfg, 10000) == f11alert::kAlertOverspeed); // +3s repeat tick
    assert(!eng.bannerActive(10000));                                // repeat does not cover live !!경고!! HUD
    in.camOverLimit = false;
    assert(eng.update(in, cfg, 10500) == f11alert::kAlertNone);      // stops immediately when cleared
    in.camOverLimit = true;
    assert(eng.update(in, cfg, 11000) == f11alert::kAlertNone);      // < 2s bounce suppressed (since 10000)
    in.camOverLimit = false;
    assert(eng.update(in, cfg, 11500) == f11alert::kAlertNone);
    in.camOverLimit = true;
    assert(eng.update(in, cfg, 12500) == f11alert::kAlertOverspeed); // >= 2s rising-edge re-trigger allowed
    assert(eng.bannerActive(12500));
    in.camOverLimit = false;
    assert(eng.update(in, cfg, 16000) == f11alert::kAlertNone);      // stays silent once cleared

    // 4. Cold overload suppressed during 20s grace, fires after 20s
    in.coldLevel = f11hud::kColdOverload;
    assert(eng.update(in, cfg, 10000) == f11alert::kAlertNone);
    in.coldLevel = f11hud::kColdNone;
    assert(eng.update(in, cfg, 11000) == f11alert::kAlertNone);
    in.coldLevel = f11hud::kColdOverload;
    assert(eng.update(in, cfg, 22000) == f11alert::kAlertColdOverload);
    in.coldLevel = f11hud::kColdNone;

    // 5. Warmup complete fires ONCE on unified ColdTracker::kColdWarmReady rising edge (CLT>=75 && OIL>=70)
    in.cold.coolantC = 76;
    in.coldLevel = f11hud::kColdWarming;
    assert(eng.update(in, cfg, 28000) == f11alert::kAlertNone); // oil still warming
    in.coldLevel = f11hud::kColdWarmReady;
    assert(eng.update(in, cfg, 30000) == f11alert::kAlertWarmupDone);
    assert(eng.update(in, cfg, 31000) == f11alert::kAlertNone); // no repeat while still kColdWarmReady
    in.coldLevel = f11hud::kColdNone;

    // 6. Low voltage sustained >= 3s while running
    in.extra.battV = 11.8;
    assert(eng.update(in, cfg, 35000) == f11alert::kAlertNone);
    assert(eng.update(in, cfg, 38500) == f11alert::kAlertLowVolt);
    in.extra.battV = 14.3;

    // 7. Overtemp (ATF >= 110C sustained >= 3s)
    in.extra.hasTransOil = true; in.extra.transOilC = 112.0;
    assert(eng.update(in, cfg, 40000) == f11alert::kAlertNone);
    assert(eng.update(in, cfg, 43500) == f11alert::kAlertOvertemp);
    in.extra.transOilC = 85.0;

    // 8. DPF soon (soot >= 25g while inactive)
    in.dpf.sootG = 26.0;
    assert(eng.update(in, cfg, 50000) == f11alert::kAlertDpfSoon);

    // 9. DPF regen start -> park warning -> regen end
    in.dpf.active = true; in.dpf.hasEgt = true; in.dpf.egtC = 610.0;
    assert(eng.update(in, cfg, 60000) == f11alert::kAlertDpfStart);
    in.inParkGear = true;
    assert(eng.update(in, cfg, 62000) == f11alert::kAlertDpfPark);
    in.inParkGear = false;
    in.dpf.active = false;
    assert(eng.update(in, cfg, 130000) == f11alert::kAlertDpfEnd);

    // 10. Turbo cooldown when entering Park after recent EGT >= 450C
    in.inParkGear = true;
    assert(eng.update(in, cfg, 140000) == f11alert::kAlertTurboCooldown);

    // Disabled flag suppresses alert
    cfg.enTja = false;
    in.tjaActive = true;
    assert(eng.update(in, cfg, 150000) == f11alert::kAlertNone);

    // JSON extra parser check (batt_v/ibs_v + trans_oil)
    f11alert::AlertExtraSample ex;
    assert(f11alert::parseDriveExtraJson("{\"drive_mask\":192,\"batt_v\":14.1,\"trans_oil\":82}", ex));
    assert(ex.hasBattV && fabs(ex.battV - 14.1) < 0.01 && ex.hasTransOil && fabs(ex.transOilC - 82.0) < 0.01);
    puts("PASS alert triggers, grace period, cooldowns, ON/OFF gating, extra parser");
}

static void test_icons_and_audio() {
    const f11alert::AlertId allIds[] = {
        f11alert::kAlertWarmupDone, f11alert::kAlertColdOverload, f11alert::kAlertLowVolt,
        f11alert::kAlertOverspeed, f11alert::kAlertDpfStart, f11alert::kAlertDpfEnd,
        f11alert::kAlertTjaOn, f11alert::kAlertTjaOff, f11alert::kAlertOvertemp,
        f11alert::kAlertDpfPark, f11alert::kAlertTurboCooldown, f11alert::kAlertDpfSoon
    };
    for (size_t i = 0; i < sizeof(allIds) / sizeof(allIds[0]); ++i) {
        std::vector<f11hud::Poly> polys = f11alert::alertIconPolys(allIds[i]);
        assert(!polys.empty());
        for (size_t j = 0; j < polys.size(); ++j) {
            assert(polys[j].p.size() >= 3);
            for (size_t k = 0; k < polys[j].p.size(); ++k) {
                assert(polys[j].p[k].x >= 35 && polys[j].p[k].x <= 140);
                assert(polys[j].p[k].y >= 20 && polys[j].p[k].y <= 115);
            }
        }
        std::vector<int16_t> pcm;
        size_t frames = f11audio::synthChimeStereo((int)allIds[i], 70, pcm);
        assert(frames > 10000 && frames < 70000 && pcm.size() == frames * 2);
        int peak = 0;
        for (size_t k = 0; k < pcm.size(); ++k) {
            int a = abs((int)pcm[k]);
            if (a > peak) peak = a;
        }
        assert(peak > 3000 && peak <= 31600);
        // True stereo check for bmw_oem tones (L/R micro-detune + early reflection)
        if (allIds[i] == f11alert::kAlertTjaOn || allIds[i] == f11alert::kAlertTjaOff ||
            allIds[i] == f11alert::kAlertOverspeed) {
            bool stereoDiff = false;
            for (size_t f = 0; f < frames; ++f) {
                if (pcm[f * 2] != pcm[f * 2 + 1]) { stereoDiff = true; break; }
            }
            assert(stereoDiff);
        }
        // Volume 0 produces silence / 0 frames
        assert(f11audio::synthChimeStereo((int)allIds[i], 0, pcm) == 0);
    }
    // True stereo check for preview tone as well
    {
        std::vector<int16_t> pv;
        size_t pframes = f11audio::synthChimeStereo(f11alert::kAlertPreview, 70, pv);
        assert(pframes > 10000 && pframes < 70000);
        bool stereoDiff = false;
        for (size_t f = 0; f < pframes; ++f) {
            if (pv[f * 2] != pv[f * 2 + 1]) { stereoDiff = true; break; }
        }
        assert(stereoDiff);
    }
    // Volume scaling check (30% vs 60% linear below soft-clip knee, and 100% > 60% <= 31600)
    std::vector<int16_t> p30, p60, p100;
    f11audio::synthChimeStereo(f11alert::kAlertPreview, 30, p30);
    f11audio::synthChimeStereo(f11alert::kAlertPreview, 60, p60);
    f11audio::synthChimeStereo(f11alert::kAlertPreview, 100, p100);
    int m30 = 0, m60 = 0, m100 = 0;
    for (size_t k = 0; k < p30.size(); ++k) if (abs((int)p30[k]) > m30) m30 = abs((int)p30[k]);
    for (size_t k = 0; k < p60.size(); ++k) if (abs((int)p60[k]) > m60) m60 = abs((int)p60[k]);
    for (size_t k = 0; k < p100.size(); ++k) if (abs((int)p100[k]) > m100) m100 = abs((int)p100[k]);
    assert(m30 > 0 && m60 > m30 && abs(m60 - m30 * 2) < 15 && m100 > m60 && m100 <= 31600);
    puts("PASS 12 large HUD icon bounds + chime PCM synthesis & volume scaling");
}

int main() {
    test_alert_triggers();
    test_icons_and_audio();
    puts("ALL F11 ALERT HOST TESTS PASSED");
    return 0;
}
