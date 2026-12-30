#ifndef F11_ALERT_HPP
#define F11_ALERT_HPP

// BMW F11 NEXT6 R5 — 10-event vehicle alert engine + 6WA HUD large vector icons.
// Pure header (C++98/C++0x compatible, zero extra 0x6F1/CAN polling: reuses existing MOST2 rows 0/1/3 + speedcam).

#include "f11_hud_idle.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace f11alert {

enum AlertId {
    kAlertNone          = 0,
    kAlertWarmupDone    = 1,  // 예열 완료 (CLT >= 75C after cold cycle)
    kAlertColdOverload  = 2,  // 냉간 부하 경고
    kAlertLowVolt       = 3,  // 저전압 경고
    kAlertOverspeed     = 4,  // 과속 경고 (speedcam over_limit)
    kAlertDpfStart      = 5,  // DPF 재생 시작
    kAlertDpfEnd        = 6,  // DPF 재생 종료
    kAlertTjaOn         = 7,  // TJA 작동
    kAlertTjaOff        = 8,  // TJA 꺼짐
    kAlertOvertemp      = 9,  // 고온 경고 (CLT>=105 / oil>=120 / ATF>=110)
    kAlertDpfPark       = 10, // DPF 재생 중 정차(P단) 주의
    kAlertTurboCooldown = 11, // 터보 쿨다운(후열) 권장
    kAlertDpfSoon       = 12, // DPF 재생 임박 (soot >= 25g)
    kAlertPreview       = 99  // iDrive 볼륨 미리듣기 톤
};

// Alert option config (matches /var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-*)
struct AlertConfig {
    int volPct;           // 0..100 (0 = sound off; HUD icon still works for enabled alerts)
    bool enWarmup;        // !alert-warmup-off
    bool enColdLoad;      // !alert-coldload-off
    bool enLowVolt;       // !alert-lowvolt-off
    bool enOverspeed;     // !alert-overspeed-off
    bool enDpfStartEnd;   // !alert-dpf-off
    bool enTja;           // !alert-tja-off
    bool enOvertemp;      // !alert-overtemp-off
    bool enDpfPark;       // !alert-dpfpark-off
    bool enTurboCooldown; // !alert-cooldown-off
    bool enDpfSoon;       // !alert-dpfsoon-off

    AlertConfig()
        : volPct(70), enWarmup(true), enColdLoad(true), enLowVolt(true),
          enOverspeed(true), enDpfStartEnd(true), enTja(true), enOvertemp(true),
          enDpfPark(true), enTurboCooldown(true), enDpfSoon(true) {}

    bool enabled(AlertId id) const {
        switch (id) {
            case kAlertWarmupDone:    return enWarmup;
            case kAlertColdOverload:  return enColdLoad;
            case kAlertLowVolt:       return enLowVolt;
            case kAlertOverspeed:     return enOverspeed;
            case kAlertDpfStart:
            case kAlertDpfEnd:        return enDpfStartEnd;
            case kAlertTjaOn:
            case kAlertTjaOff:        return enTja;
            case kAlertOvertemp:      return enOvertemp;
            case kAlertDpfPark:       return enDpfPark;
            case kAlertTurboCooldown: return enTurboCooldown;
            case kAlertDpfSoon:       return enDpfSoon;
            default:                  return false;
        }
    }
};

struct AlertExtraSample {
    bool hasBattV;
    double battV;
    bool hasTransOil;
    double transOilC;
    AlertExtraSample() : hasBattV(false), battV(0.0), hasTransOil(false), transOilC(0.0) {}
};

// Parse batt_v (or ibs_v fallback) and trans_oil from existing MOST2 Row 1 JSON.
inline bool parseDriveExtraJson(const char* json, AlertExtraSample& out) {
    out = AlertExtraSample();
    if (!json) return false;
    double maskD = 0.0;
    if (!f11hud::parseJsonDouble(json, "\"drive_mask\":", maskD) || maskD < 0.0) return false;
    const unsigned mask = (unsigned)maskD;
    double v = 0.0;
    if (f11hud::parseJsonDouble(json, "\"ibs_v\":", v) && v >= 6.0 && v <= 18.0) {
        out.hasBattV = true;
        out.battV = v;
    } else if ((mask & 64u) != 0 && f11hud::parseJsonDouble(json, "\"batt_v\":", v) && v >= 6.0 && v <= 18.0) {
        out.hasBattV = true;
        out.battV = v;
    }
    if ((mask & 128u) != 0 && f11hud::parseJsonDouble(json, "\"trans_oil\":", v) && v >= -40.0 && v <= 180.0) {
        out.hasTransOil = true;
        out.transOilC = v;
    }
    return out.hasBattV || out.hasTransOil;
}

struct AlertBanner {
    AlertId id;
    std::string topText;   // concise Korean <= 20 cols for 6WA HUD top line
    std::string distTag;   // short readout (<= 4 chars)
    std::string unitTag;   // short unit/status (<= 4 chars)
    bool isWarning;        // true = orange highlight, false = white/normal
    long long untilMs;

    AlertBanner() : id(kAlertNone), isWarning(false), untilMs(0) {}
};

struct AlertInputs {
    f11hud::ColdSample cold;
    AlertExtraSample extra;
    f11hud::DpfHudSample dpf;
    f11hud::ColdLevel coldLevel;
    bool tjaActive;
    bool tjaValid;
    bool inParkGear;
    bool camOverLimit;
    int speedLimitKmh;
    AlertInputs()
        : coldLevel(f11hud::kColdNone), tjaActive(false), tjaValid(false),
          inParkGear(false), camOverLimit(false), speedLimitKmh(0) {}
};

struct AlertEngine {
    long long startedMs;
    bool prevWarmReady;    // mirrors ColdTracker::kColdWarmReady (CLT>=75 && OIL>=70)
    bool prevColdOverload;
    long long coldOverloadLastMs;
    long long lowVoltSinceMs;
    long long lowVoltLastMs;
    bool prevCamOver;
    long long camOverLastMs;
    bool dpfInit;
    bool prevDpfActive;
    long long dpfActiveSinceMs;
    long long dpfLastMs;
    bool dpfParkFiredForRegen;
    long long dpfParkLastMs;
    bool dpfSoonFired;
    bool tjaInit;
    bool prevTja;
    long long tjaLastMs;
    long long overtempSinceMs;
    long long overtempLastMs;
    long long hotEgtMs;
    bool prevPark;
    bool cooldownFiredForStop;
    AlertBanner banner;

    AlertEngine() { reset(0); }

    void reset(long long nowMs) {
        startedMs = nowMs;
        prevWarmReady = false;
        prevColdOverload = false;
        coldOverloadLastMs = -1000000LL;
        lowVoltSinceMs = -1;
        lowVoltLastMs = -1000000LL;
        prevCamOver = false;
        camOverLastMs = -1000000LL;
        dpfInit = false;
        prevDpfActive = false;
        dpfActiveSinceMs = -1;
        dpfLastMs = -1000000LL;
        dpfParkFiredForRegen = false;
        dpfParkLastMs = -1000000LL;
        dpfSoonFired = false;
        tjaInit = false;
        prevTja = false;
        tjaLastMs = -1000000LL;
        overtempSinceMs = -1;
        overtempLastMs = -1000000LL;
        hotEgtMs = -1;
        prevPark = false;
        cooldownFiredForStop = false;
        banner = AlertBanner();
    }

    static AlertBanner makeBanner(AlertId id, long long nowMs, const char* distStr, const char* unitStr) {
        AlertBanner b;
        b.id = id;
        b.distTag = distStr ? distStr : "";
        b.unitTag = unitStr ? unitStr : "";
        b.isWarning = false;
        long long dur = 4000LL;
        switch (id) {
            case kAlertWarmupDone:
                b.topText = "\xEC\x98\x88\xEC\x97\xB4 \xEC\x99\x84\xEB\xA3\x8C"; // 예열 완료
                break;
            case kAlertColdOverload:
                b.topText = "!!\xEB\x83\x89\xEA\xB0\x84 \xEB\xB6\x80\xED\x95\x98 \xEC\xA3\xBC\xEC\x9D\x98!!"; // !!냉간 부하 주의!!
                b.isWarning = true; dur = 5000LL;
                break;
            case kAlertLowVolt:
                b.topText = "\xEC\xA0\x80\xEC\xA0\x84\xEC\x95\x95 \xEA\xB2\xBD\xEA\xB3\xA0"; // 저전압 경고
                b.isWarning = true; dur = 5000LL;
                break;
            case kAlertOverspeed:
                b.topText = "\xEA\xB3\xBC\xEC\x86\x8D \xEC\xA3\xBC\xEC\x9D\x98!"; // 과속 주의!
                b.isWarning = true; dur = 2500LL;
                break;
            case kAlertDpfStart:
                b.topText = "DPF \xEC\x9E\xAC\xEC\x83\x9D \xEC\x8B\x9C\xEC\x9E\x91"; // DPF 재생 시작
                break;
            case kAlertDpfEnd:
                b.topText = "DPF \xEC\x9E\xAC\xEC\x83\x9D \xEC\x99\x84\xEB\xA3\x8C"; // DPF 재생 완료
                break;
            case kAlertTjaOn:
                b.topText = "TJA \xEC\x9E\x91\xEB\x8F\x99"; // TJA 작동
                dur = 3000LL;
                break;
            case kAlertTjaOff:
                b.topText = "TJA \xED\x95\xB4\xEC\xA0\x9C"; // TJA 해제
                dur = 3000LL;
                break;
            case kAlertOvertemp:
                b.topText = "\xEA\xB3\xA0\xEC\x98\xA8 \xEA\xB2\xBD\xEA\xB3\xA0!"; // 고온 경고!
                b.isWarning = true; dur = 5000LL;
                break;
            case kAlertDpfPark:
                b.topText = "DPF\xEC\x9E\xAC\xEC\x83\x9D \xEC\x8B\x9C\xEB\x8F\x99\xEC\x9C\xA0\xEC\xA7\x80"; // DPF재생 시동유지
                b.isWarning = true; dur = 5000LL;
                break;
            case kAlertTurboCooldown:
                b.topText = "\xED\x84\xB0\xEB\xB3\xB4 \xED\x9B\x84\xEC\x97\xB4 \xEA\xB6\x8C\xEC\x9E\xA5"; // 터보 후열 권장
                dur = 5000LL;
                break;
            case kAlertDpfSoon:
                b.topText = "DPF \xEC\x9E\xAC\xEC\x83\x9D \xEC\x9E\x84\xEB\xB0\x95"; // DPF 재생 임박
                dur = 4500LL;
                break;
            default:
                b.id = kAlertNone;
                return b;
        }
        b.untilMs = nowMs + dur;
        return b;
    }

    // Returns newly fired AlertId (or kAlertNone). Updates active banner lifetime.
    AlertId update(const AlertInputs& in, const AlertConfig& cfg, long long nowMs) {
        if (startedMs == 0) startedMs = nowMs;
        if (banner.id != kAlertNone && nowMs >= banner.untilMs) banner = AlertBanner();

        const bool pastGrace = (nowMs - startedMs >= 20000LL);
        AlertId fired = kAlertNone;
        bool suppressBanner = false;
        char dTag[16] = "";
        char uTag[16] = "";

        // 1) TJA On / Off (live transition, no 20s startup delay after initial sync)
        if (in.tjaValid) {
            if (!tjaInit) {
                tjaInit = true;
                prevTja = in.tjaActive;
            } else if (in.tjaActive != prevTja) {
                prevTja = in.tjaActive;
                if (cfg.enabled(in.tjaActive ? kAlertTjaOn : kAlertTjaOff) && nowMs - tjaLastMs >= 3000LL) {
                    tjaLastMs = nowMs;
                    fired = in.tjaActive ? kAlertTjaOn : kAlertTjaOff;
                    strcpy(dTag, "TJA");
                    strcpy(uTag, in.tjaActive ? "ON" : "OFF");
                }
            }
        }

        // 2) Overspeed (live speedcam over_limit: immediate fire, repeats every 3s while active without covering HUD)
        if (in.camOverLimit) {
            const bool isRepeat = prevCamOver;
            const long long minGapMs = isRepeat ? 3000LL : 2000LL;
            if (fired == kAlertNone && cfg.enabled(kAlertOverspeed) && nowMs - camOverLastMs >= minGapMs) {
                camOverLastMs = nowMs;
                fired = kAlertOverspeed;
                if (in.speedLimitKmh > 0) snprintf(dTag, sizeof(dTag), "%d", in.speedLimitKmh);
                else strcpy(dTag, "LIM");
                strcpy(uTag, "!");
                if (isRepeat) suppressBanner = true;
            }
        }
        prevCamOver = in.camOverLimit;

        // 3) Warmup done (unified with ColdTracker: rising edge of kColdWarmReady, CLT>=75 && OIL>=70)
        const bool isWarmReady = (in.coldLevel == f11hud::kColdWarmReady);
        if (isWarmReady && !prevWarmReady) {
            if (fired == kAlertNone && pastGrace && cfg.enabled(kAlertWarmupDone)) {
                fired = kAlertWarmupDone;
                snprintf(dTag, sizeof(dTag), "%d", in.cold.hasCoolant ? in.cold.coolantC : 75);
                strcpy(uTag, "C");
            }
        }
        prevWarmReady = isWarmReady;

        // 4) Cold overload rising edge
        const bool isColdOv = (in.coldLevel == f11hud::kColdOverload);
        if (isColdOv && !prevColdOverload) {
            if (fired == kAlertNone && pastGrace && cfg.enabled(kAlertColdOverload) &&
                nowMs - coldOverloadLastMs >= 30000LL) {
                coldOverloadLastMs = nowMs;
                fired = kAlertColdOverload;
                snprintf(dTag, sizeof(dTag), "%d", in.cold.hasCoolant ? in.cold.coolantC : 0);
                strcpy(uTag, "C!");
            }
        }
        prevColdOverload = isColdOv;

        // 5) Overtemp warning (coolant >= 105C, engine oil >= 120C, ATF >= 110C sustained 3s)
        bool hotNow = false;
        int hotVal = 0;
        const char* hotUnit = "C!";
        if (in.cold.hasCoolant && in.cold.coolantC >= 105) { hotNow = true; hotVal = in.cold.coolantC; hotUnit = "CLT"; }
        else if (in.cold.hasOil && in.cold.oilC >= 120.0) { hotNow = true; hotVal = (int)(in.cold.oilC + 0.5); hotUnit = "OIL"; }
        else if (in.extra.hasTransOil && in.extra.transOilC >= 110.0) { hotNow = true; hotVal = (int)(in.extra.transOilC + 0.5); hotUnit = "ATF"; }
        if (hotNow) {
            if (overtempSinceMs < 0) overtempSinceMs = nowMs;
            if (pastGrace && nowMs - overtempSinceMs >= 3000LL &&
                cfg.enabled(kAlertOvertemp) && nowMs - overtempLastMs >= 60000LL) {
                overtempLastMs = nowMs;
                fired = kAlertOvertemp;
                snprintf(dTag, sizeof(dTag), "%d", hotVal);
                strcpy(uTag, hotUnit);
            }
        } else {
            overtempSinceMs = -1;
        }

        // 6) Low voltage (running < 12.2V for 3s, or IG-on < 11.6V for 5s)
        if (in.extra.hasBattV) {
            const bool running = in.cold.hasRpm && in.cold.rpm >= 400.0;
            const bool igOnly = in.cold.hasRpm && in.cold.rpm < 300.0;
            const bool lowNow = (running && in.extra.battV < 12.2) || (igOnly && in.extra.battV < 11.6);
            const long long holdMs = running ? 3000LL : 5000LL;
            if (lowNow) {
                if (lowVoltSinceMs < 0) lowVoltSinceMs = nowMs;
                if (pastGrace && fired == kAlertNone && nowMs - lowVoltSinceMs >= holdMs &&
                    cfg.enabled(kAlertLowVolt) && nowMs - lowVoltLastMs >= 120000LL) {
                    lowVoltLastMs = nowMs;
                    fired = kAlertLowVolt;
                    snprintf(dTag, sizeof(dTag), "%.1f", in.extra.battV);
                    strcpy(uTag, "V!");
                }
            } else {
                lowVoltSinceMs = -1;
            }
        }

        // 7) DPF regen start / end / park warning / soon
        if (in.dpf.valid) {
            if (in.dpf.hasEgt && in.dpf.egtC >= 450.0) hotEgtMs = nowMs;
            if (!dpfInit) {
                dpfInit = true;
                prevDpfActive = in.dpf.active;
                if (in.dpf.active) dpfActiveSinceMs = nowMs;
            } else if (in.dpf.active != prevDpfActive) {
                if (in.dpf.active) {
                    dpfActiveSinceMs = nowMs;
                    dpfParkFiredForRegen = false;
                    dpfSoonFired = false;
                    if (fired == kAlertNone && pastGrace && cfg.enabled(kAlertDpfStart) && nowMs - dpfLastMs >= 60000LL) {
                        dpfLastMs = nowMs;
                        fired = kAlertDpfStart;
                        if (in.dpf.hasSoot) snprintf(dTag, sizeof(dTag), "%.0fg", in.dpf.sootG);
                        else strcpy(dTag, "DPF");
                        strcpy(uTag, "ON");
                    }
                } else {
                    const bool realRun = (dpfActiveSinceMs >= 0 && nowMs - dpfActiveSinceMs >= 15000LL);
                    dpfActiveSinceMs = -1;
                    dpfParkFiredForRegen = false;
                    if (realRun && fired == kAlertNone && pastGrace && cfg.enabled(kAlertDpfEnd) && nowMs - dpfLastMs >= 60000LL) {
                        dpfLastMs = nowMs;
                        fired = kAlertDpfEnd;
                        if (in.dpf.hasSoot) snprintf(dTag, sizeof(dTag), "%.0fg", in.dpf.sootG);
                        else strcpy(dTag, "DPF");
                        strcpy(uTag, "OK");
                    }
                }
                prevDpfActive = in.dpf.active;
            }

            // DPF regen while parked in P
            if (in.dpf.active && in.inParkGear) {
                if (fired == kAlertNone && pastGrace && cfg.enabled(kAlertDpfPark) &&
                    (!dpfParkFiredForRegen || nowMs - dpfParkLastMs >= 45000LL)) {
                    dpfParkFiredForRegen = true;
                    dpfParkLastMs = nowMs;
                    fired = kAlertDpfPark;
                    strcpy(dTag, "DPF");
                    strcpy(uTag, "P!");
                }
            }

            // DPF regeneration imminent (soot >= 25g, re-arm below 20g)
            if (!in.dpf.active && in.dpf.hasSoot) {
                if (in.dpf.sootG < 20.0) dpfSoonFired = false;
                else if (in.dpf.sootG >= 25.0 && !dpfSoonFired) {
                    dpfSoonFired = true;
                    if (fired == kAlertNone && pastGrace && cfg.enabled(kAlertDpfSoon)) {
                        fired = kAlertDpfSoon;
                        snprintf(dTag, sizeof(dTag), "%.0fg", in.dpf.sootG);
                        strcpy(uTag, "SOON");
                    }
                }
            }
        }

        // 8) Turbo cooldown advisory: EGT >= 450C within last 120s, then enters Park gear
        if (!in.inParkGear) {
            cooldownFiredForStop = false;
        } else if (!prevPark && in.inParkGear && !cooldownFiredForStop) {
            cooldownFiredForStop = true;
            if (fired == kAlertNone && pastGrace && hotEgtMs >= 0 && nowMs - hotEgtMs <= 120000LL &&
                cfg.enabled(kAlertTurboCooldown) && !(in.dpf.valid && in.dpf.active)) {
                fired = kAlertTurboCooldown;
                strcpy(dTag, "HOT");
                strcpy(uTag, "COOL");
            }
        }
        prevPark = in.inParkGear;

        if (fired != kAlertNone && !suppressBanner) {
            banner = makeBanner(fired, nowMs, dTag, uTag);
        }
        return fired;
    }

    bool bannerActive(long long nowMs) const {
        return banner.id != kAlertNone && nowMs < banner.untilMs;
    }
};

// Large filled-polygon vector icons for 6WA HUD (x=44..128, y=28..108, unmistakable at a glance)
inline void appendRing(std::vector<f11hud::Poly>& out, double cx, double cy, double rIn, double rOut,
                       int segs, f11hud::IdleColorRole role) {
    const double pi2 = 6.283185307179586;
    for (int i = 0; i < segs; ++i) {
        const double a0 = pi2 * (double)i / (double)segs;
        const double a1 = pi2 * (double)(i + 1) / (double)segs;
        out.push_back(f11hud::withRole(f11hud::makeQuad4(
            f11hud::Pt(f11hud::roundInt(cx + rOut * cos(a0)), f11hud::roundInt(cy + rOut * sin(a0))),
            f11hud::Pt(f11hud::roundInt(cx + rOut * cos(a1)), f11hud::roundInt(cy + rOut * sin(a1))),
            f11hud::Pt(f11hud::roundInt(cx + rIn * cos(a1)),  f11hud::roundInt(cy + rIn * sin(a1))),
            f11hud::Pt(f11hud::roundInt(cx + rIn * cos(a0)),  f11hud::roundInt(cy + rIn * sin(a0)))), role));
    }
}

inline void appendCheckmark(std::vector<f11hud::Poly>& out, int x0, int y0, int s, f11hud::IdleColorRole role) {
    // Bold angled check: (x0, y0+s) -> (x0+s, y0+2s) -> (x0+3s, y0)
    out.push_back(f11hud::withRole(f11hud::makeQuad4(
        f11hud::Pt(x0, y0 + s), f11hud::Pt(x0 + s/2, y0 + s/2),
        f11hud::Pt(x0 + s + 2, y0 + 2*s - 2), f11hud::Pt(x0 + s - 2, y0 + 2*s + 4)), role));
    out.push_back(f11hud::withRole(f11hud::makeQuad4(
        f11hud::Pt(x0 + s - 3, y0 + 2*s - 1), f11hud::Pt(x0 + 3*s, y0),
        f11hud::Pt(x0 + 3*s + 5, y0 + 5), f11hud::Pt(x0 + s + 2, y0 + 2*s + 5)), role));
}

inline void appendExcl(std::vector<f11hud::Poly>& out, int cx, int yTop, int yBot, int w, f11hud::IdleColorRole role) {
    out.push_back(f11hud::withRole(f11hud::makeQuad(cx - w, yTop, cx + w, yBot - 16), role));
    out.push_back(f11hud::withRole(f11hud::makeQuad(cx - w, yBot - 10, cx + w, yBot), role));
}

inline void appendThermo(std::vector<f11hud::Poly>& out, int cx, f11hud::IdleColorRole role) {
    out.push_back(f11hud::withRole(f11hud::makeQuad(cx - 6, 32, cx + 6, 78), role));   // stem
    out.push_back(f11hud::withRole(f11hud::makeQuad(cx - 14, 78, cx + 14, 98), role)); // bulb wide
    out.push_back(f11hud::withRole(f11hud::makeQuad(cx - 10, 72, cx + 10, 104), role));// bulb tall
    out.push_back(f11hud::withRole(f11hud::makeQuad(cx + 8, 40, cx + 18, 45), role));  // tick 1
    out.push_back(f11hud::withRole(f11hud::makeQuad(cx + 8, 52, cx + 18, 57), role));  // tick 2
    out.push_back(f11hud::withRole(f11hud::makeQuad(cx + 8, 64, cx + 18, 69), role));  // tick 3
}

inline void appendWarningTriangle(std::vector<f11hud::Poly>& out, f11hud::IdleColorRole role) {
    // Clean non-crossing mitered triangle: outer apex (86,26), bottom-left (42,104), bottom-right (130,104)
    out.push_back(f11hud::withRole(f11hud::makeQuad4(f11hud::Pt(86, 26), f11hud::Pt(86, 41), f11hud::Pt(55, 97), f11hud::Pt(42, 104)), role));
    out.push_back(f11hud::withRole(f11hud::makeQuad4(f11hud::Pt(86, 26), f11hud::Pt(130, 104), f11hud::Pt(117, 97), f11hud::Pt(86, 41)), role));
    out.push_back(f11hud::withRole(f11hud::makeQuad4(f11hud::Pt(42, 104), f11hud::Pt(55, 97), f11hud::Pt(117, 97), f11hud::Pt(130, 104)), role));
}

inline void appendDpfBox(std::vector<f11hud::Poly>& out, f11hud::IdleColorRole role) {
    // Large DPF canister + inlet/outlet pipes (x=46..126, y=42..92)
    out.push_back(f11hud::withRole(f11hud::makeQuad(44, 62, 56, 72), role));    // left pipe
    out.push_back(f11hud::withRole(f11hud::makeQuad(116, 62, 128, 72), role));  // right pipe
    out.push_back(f11hud::withRole(f11hud::makeQuad(56, 40, 116, 46), role));   // top
    out.push_back(f11hud::withRole(f11hud::makeQuad(56, 88, 116, 94), role));   // bottom
    out.push_back(f11hud::withRole(f11hud::makeQuad(56, 40, 62, 94), role));    // left
    out.push_back(f11hud::withRole(f11hud::makeQuad(110, 40, 116, 94), role));  // right
}

inline std::vector<f11hud::Poly> alertIconPolys(AlertId id) {
    std::vector<f11hud::Poly> out;
    const f11hud::IdleColorRole warn = f11hud::kIdleNorth;
    const f11hud::IdleColorRole norm = f11hud::kIdleNormal;
    switch (id) {
        case kAlertWarmupDone:
            appendThermo(out, 66, norm);
            appendCheckmark(out, 88, 52, 12, norm);
            break;
        case kAlertColdOverload:
            appendWarningTriangle(out, warn);
            out.push_back(f11hud::withRole(f11hud::makeQuad(83, 57, 89, 78), warn)); // stem (>=5px inner margin)
            out.push_back(f11hud::withRole(f11hud::makeQuad(83, 84, 89, 91), warn)); // dot
            break;
        case kAlertOvertemp:
            // Thermometer at cx=64 + bold '!' at cx=106
            out.push_back(f11hud::withRole(f11hud::makeQuad(58, 32, 70, 76), warn));   // stem
            out.push_back(f11hud::withRole(f11hud::makeQuad(50, 76, 78, 96), warn));   // bulb wide
            out.push_back(f11hud::withRole(f11hud::makeQuad(54, 70, 74, 102), warn));  // bulb tall
            out.push_back(f11hud::withRole(f11hud::makeQuad(72, 40, 82, 45), warn));   // tick 1
            out.push_back(f11hud::withRole(f11hud::makeQuad(72, 52, 82, 57), warn));   // tick 2
            out.push_back(f11hud::withRole(f11hud::makeQuad(72, 64, 82, 69), warn));   // tick 3
            out.push_back(f11hud::withRole(f11hud::makeQuad(102, 38, 110, 74), warn)); // bold '!' stem
            out.push_back(f11hud::withRole(f11hud::makeQuad(102, 82, 110, 92), warn)); // bold '!' dot
            break;
        case kAlertLowVolt:
            // Large car battery outline + terminals + bold '!'
            out.push_back(f11hud::withRole(f11hud::makeQuad(58, 34, 72, 46), warn));
            out.push_back(f11hud::withRole(f11hud::makeQuad(100, 34, 114, 46), warn));
            out.push_back(f11hud::withRole(f11hud::makeQuad(46, 46, 126, 52), warn));
            out.push_back(f11hud::withRole(f11hud::makeQuad(46, 96, 126, 102), warn));
            out.push_back(f11hud::withRole(f11hud::makeQuad(46, 46, 52, 102), warn));
            out.push_back(f11hud::withRole(f11hud::makeQuad(120, 46, 126, 102), warn));
            appendExcl(out, 86, 56, 92, 4, warn);
            break;
        case kAlertOverspeed:
            appendRing(out, 86.0, 68.0, 29.0, 37.0, 12, warn);
            appendExcl(out, 86, 46, 90, 5, warn);
            break;
        case kAlertDpfStart:
            appendDpfBox(out, norm);
            // Active flame/dots inside canister
            out.push_back(f11hud::withRole(f11hud::makeQuad(70, 58, 78, 78), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(82, 50, 90, 82), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(94, 58, 102, 78), norm));
            break;
        case kAlertDpfEnd:
            appendDpfBox(out, norm);
            appendCheckmark(out, 72, 54, 10, norm);
            break;
        case kAlertDpfPark:
            appendDpfBox(out, warn);
            // Bold 'P' inside canister
            out.push_back(f11hud::withRole(f11hud::makeQuad(74, 51, 81, 83), warn));
            out.push_back(f11hud::withRole(f11hud::makeQuad(74, 51, 98, 57), warn));
            out.push_back(f11hud::withRole(f11hud::makeQuad(74, 65, 98, 71), warn));
            out.push_back(f11hud::withRole(f11hud::makeQuad(92, 51, 98, 71), warn));
            break;
        case kAlertDpfSoon:
            appendDpfBox(out, norm);
            // Heavy soot bars inside canister
            out.push_back(f11hud::withRole(f11hud::makeQuad(68, 54, 76, 62), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(82, 54, 90, 62), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(96, 54, 104, 62), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(68, 70, 76, 78), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(82, 70, 90, 78), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(96, 70, 104, 78), norm));
            break;
        case kAlertTjaOn:
        case kAlertTjaOff: {
            const f11hud::IdleColorRole r = (id == kAlertTjaOff) ? warn : norm;
            appendRing(out, 86.0, 68.0, 22.0, 30.0, 12, r);
            out.push_back(f11hud::withRole(f11hud::makeQuad(58, 65, 114, 72), r)); // spoke
            out.push_back(f11hud::withRole(f11hud::makeQuad(82, 68, 90, 96), r));  // stem
            out.push_back(f11hud::withRole(f11hud::makeQuad4(f11hud::Pt(44, 104), f11hud::Pt(50, 104), f11hud::Pt(58, 34), f11hud::Pt(52, 34)), r));
            out.push_back(f11hud::withRole(f11hud::makeQuad4(f11hud::Pt(114, 34), f11hud::Pt(120, 34), f11hud::Pt(128, 104), f11hud::Pt(122, 104)), r));
            if (id == kAlertTjaOff) {
                out.push_back(f11hud::withRole(f11hud::makeQuad4(
                    f11hud::Pt(56, 36), f11hud::Pt(64, 36), f11hud::Pt(116, 100), f11hud::Pt(108, 100)), r));
            }
            break;
        }
        case kAlertTurboCooldown:
            // Large turbo snail housing + intake + cooldown bar
            appendRing(out, 80.0, 72.0, 18.0, 28.0, 12, norm);
            out.push_back(f11hud::withRole(f11hud::makeQuad(80, 44, 124, 54), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(74, 66, 86, 78), norm));
            // Small clock hand / pause bar cue
            out.push_back(f11hud::withRole(f11hud::makeQuad(112, 62, 118, 92), norm));
            out.push_back(f11hud::withRole(f11hud::makeQuad(104, 86, 126, 92), norm));
            break;
        default:
            break;
    }
    return out;
}

} // namespace f11alert

#endif // F11_ALERT_HPP
