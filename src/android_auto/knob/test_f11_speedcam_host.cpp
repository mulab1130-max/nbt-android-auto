// Host unit test for f11_speedcam.hpp (strict C++98, -fno-exceptions -fno-rtti).
#include "f11_speedcam.hpp"
#include <assert.h>
#include <stdio.h>
#include <time.h>

int main(int argc, char** argv) {
    f11cam::CameraHit sample;
    sample.active = true;
    sample.speed_kmh = 80;
    sample.dist_m = 600;
    assert(!f11cam::showStreetPhase(sample,0,true));
    assert(!f11cam::showStreetPhase(sample,2999,true));
    assert(f11cam::showStreetPhase(sample,3000,true));
    assert(!f11cam::showStreetPhase(sample,3000,false));
    assert(!f11cam::showStreetPhase(sample,6000,true));
    sample.over_limit = true;
    assert(!f11cam::showStreetPhase(sample,3000,true));
    sample.over_limit = false;
    sample.dist_m = 150;
    assert(!f11cam::showStreetPhase(sample,3000,true));
    const int types[] = {1, 4, 6};
    for (int i = 0; i < 3; ++i) {
        sample.cam_type = types[i];
        sample.avg_kmh = i ? 86 : 0;
        for (int nav = 0; nav < 2; ++nav) {
            sample.over_limit = false;
            const std::string normal = f11cam::SpeedCamEngine::formatHudTopLine(sample, nav, true);
            assert(normal.find("[80] ") == 0 && normal.find('!') == std::string::npos);
            sample.over_limit = true;
            sample.dist_m = 150;
            const std::string info = f11cam::SpeedCamEngine::formatHudTopLine(sample, nav, false);
            assert(info.find("[80] ") == 0);
            assert((info.find("150m") != std::string::npos) == nav);
            if (!i && nav) assert(info == "[80] 고정식 150m");
            sample.dist_m = 1200;
            assert(f11cam::SpeedCamEngine::formatHudTopLine(sample, nav, false).find("[80] ") == 0);
            assert(f11cam::SpeedCamEngine::formatHudTopLine(sample, nav, true) == "!!경고!!");
        }
    }
    f11cam::SectionProgress progress;
    for (int n = 0; n < 10; ++n) assert(!progress.departed(20, 0, 1));
    for (int n = 0; n < 10; ++n) assert(!progress.departed(20, 18, 1));
    assert(!progress.departed(1500, -500, 100));
    for (int n = 0; n < 30; ++n) assert(!progress.departed(2, 0, 2));
    for (int n = 0; n < 12; ++n) assert(!progress.departed(20, 4, 1));
    assert(progress.departed(20, 4, 1));
    if (argc == 2 && strcmp(argv[1], "--hud-only") == 0) return 0;
    if (argc < 2) {
        fprintf(stderr, "usage: %s <path/to/cameras.bin>\n", argv[0]);
        return 2;
    }
    f11cam::SpeedCamEngine eng;
    eng.setDbPath(argv[1]);
    assert(eng.loadDb());
    printf("Loaded %u cameras, date=%u\n", (unsigned)eng.count(), (unsigned)eng.dbDate());
    assert(eng.count() == 66143u);
    assert(eng.dbDate() == 20261201u);

    // 1. Test approaching real type-1 fixed camera (33.224560, 126.256040, hdg=43, spd=30)
    // Place car ~250m behind along heading 43 deg (so reverse bearing = 223 deg)
    const double camLat = 33.224560, camLon = 126.256040, hdgRad = 43.0 * 3.141592653589793 / 180.0;
    const double cosLat = cos(camLat * 3.141592653589793 / 180.0);
    const double carLat1 = camLat - (260.0 * cos(hdgRad)) / 111320.0;
    const double carLon1 = camLon - (260.0 * sin(hdgRad)) / (111320.0 * cosLat);
    const double carLat2 = camLat - (240.0 * cos(hdgRad)) / 111320.0;
    const double carLon2 = camLon - (240.0 * sin(hdgRad)) / (111320.0 * cosLat);

    eng.setFix(carLat1, carLon1, 0.0, false, 60.0, 1000);
    eng.setFix(carLat2, carLon2, 0.0, false, 60.0, 2000);
    f11cam::CameraHit hit = eng.query(2100, false);
    assert(hit.active);
    assert(hit.cam_type == 1);
    assert(hit.speed_kmh == 30);
    assert(hit.dist_m >= 210 && hit.dist_m <= 220);
    assert(f11cam::cameraLeadM(60,100) == 25);
    assert(f11cam::cameraLeadM(120,100) == 30);
    assert(f11cam::cameraLeadM(60,2501) == 0);
    assert(f11cam::cameraLeadM(0,100) == 0);
    printf("Test 1 (approach hit): OK -> %s (%dm)\n",
           f11cam::SpeedCamEngine::formatHudTopLine(hit, true).c_str(), hit.dist_m);

    // 2. Test opposite direction (+180 deg) -> must NOT trigger
    f11cam::SpeedCamEngine engOpp;
    engOpp.setDbPath(argv[1]);
    assert(engOpp.loadDb());
    engOpp.setFix(carLat2, carLon2, 0.0, false, 60.0, 1000);
    engOpp.setFix(carLat1, carLon1, 0.0, false, 60.0, 2000);
    f11cam::CameraHit missOpp = engOpp.query(2100, false);
    assert(!missOpp.active);
    printf("Test 2 (opposite direction reject): OK\n");

    // 3. Test parallel road offset (80m lateral) -> must NOT trigger
    f11cam::SpeedCamEngine engLat;
    engLat.setDbPath(argv[1]);
    assert(engLat.loadDb());
    const double perpRad = (43.0 + 90.0) * 3.141592653589793 / 180.0;
    const double offLat = (80.0 * cos(perpRad)) / 111320.0;
    const double offLon = (80.0 * sin(perpRad)) / (111320.0 * cosLat);
    engLat.setFix(carLat1 + offLat, carLon1 + offLon, 0.0, false, 60.0, 1000);
    engLat.setFix(carLat2 + offLat, carLon2 + offLon, 0.0, false, 60.0, 2000);
    f11cam::CameraHit missLat = engLat.query(2100, false);
    assert(!missLat.active);
    printf("Test 3 (parallel road 80m lateral reject): OK\n");

    // Inside the old 60 m gate, but on the adjacent road.
    f11cam::SpeedCamEngine adjacent, straight;
    adjacent.setDbPath(argv[1]);
    straight.setDbPath(argv[1]);
    assert(adjacent.loadDb() && straight.loadDb());
    adjacent.setFix(carLat2 + offLat * 0.4, carLon2 + offLon * 0.4, 43, true, 50, 3000);
    assert(!adjacent.query(3100, false).active);
    straight.setFix(camLat - 660*cos(hdgRad)/111320, camLon - 660*sin(hdgRad)/(111320*cosLat),
                  43, true, 50, 4000);
    assert(straight.query(4100, false).active);

    // 4. Test type-5 mobile/caution camera (33.168630, 126.271070, hdg=334, spd=0, type=5)
    // Must be ignored when includeMobileC=false, hit when includeMobileC=true
    const double mLat = 33.168630, mLon = 126.271070, mRad = 334.0 * 3.141592653589793 / 180.0;
    const double mCos = cos(mLat * 3.141592653589793 / 180.0);
    f11cam::SpeedCamEngine engMob;
    engMob.setDbPath(argv[1]);
    assert(engMob.loadDb());
    engMob.setFix(mLat - (220.0 * cos(mRad)) / 111320.0, mLon - (220.0 * sin(mRad)) / (111320.0 * mCos), 0, false, 50.0, 1000);
    engMob.setFix(mLat - (200.0 * cos(mRad)) / 111320.0, mLon - (200.0 * sin(mRad)) / (111320.0 * mCos), 0, false, 50.0, 2000);
    assert(!engMob.query(2100, false).active);
    f11cam::CameraHit hitMob = engMob.query(2100, true);
    assert(hitMob.active && hitMob.cam_type == 5);
    printf("Test 4 (type-5 C filter toggle): OK\n");

    // 5. Test USB auto-sync into fresh DB path + toast
#ifdef __QNXNTO__
    const char* dstDb = "/fs/ram3/test_f11_usb_dst.bin";
#elif defined(_WIN32)
    const char* dstDb = "build/test_f11_usb_dst.bin";
#else
    const char* dstDb = "/tmp/test_f11_usb_dst.bin";
#endif
    unlink(dstDb);
    f11cam::SpeedCamEngine engUsb;
    engUsb.setDbPath(dstDb);
    assert(!engUsb.loadDb());
    const char* usbList[1] = { argv[1] };
    assert(engUsb.pollUsbSync(5000, usbList, 1));
    assert(engUsb.count() == 66143u);
    assert(engUsb.syncToast(6000) == "CAM DB 20261201 OK");
    assert(engUsb.syncToast(11000).empty());
    // Second poll with same DB should not re-copy
    assert(!engUsb.pollUsbSync(20000, usbList, 1));
    unlink(dstDb);
    printf("Test 5 (USB auto-sync + toast): OK\n");

    // 6. Benchmark 10,000 lookups
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int hits = 0;
    for (int i = 0; i < 10000; ++i) {
        if (eng.query(2100, false).active) ++hits;
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    const double ms = (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
    printf("Test 6 (10,000 queries): %.2f ms total (%.4f ms/query, hits=%d)\n", ms, ms / 10000.0, hits);
    assert(hits == 10000);

    // 7. Test UBX binary stream parsing (8B devc-navsens prefix + NAV-VELNED + NAV-POSLLH)
    f11cam::SpeedCamEngine engUbx;
    engUbx.setDbPath(argv[1]);
    assert(engUbx.loadDb());
    std::vector<uint8_t> stream;
    // 8-byte devc-navsens prefix
    const uint8_t pfx[8] = { 0x54, 0x9f, 0x05, 0x00, 0x00, 0x00, 0x01, 0x00 };
    stream.insert(stream.end(), pfx, pfx + 8);
    // Helper lambda-less C++98 UBX frame builder
    {
        // NAV-VELNED (01 12, len 36): gSpeed=1500 cm/s (54 km/h), heading=43.0 deg (4300000)
        uint8_t pay[36]; memset(pay, 0, sizeof(pay));
        const uint32_t gspd = 1500u;
        const int32_t hdg = 4300000;
        memcpy(pay + 20, &gspd, 4);
        memcpy(pay + 24, &hdg, 4);
        uint8_t hdr[6] = { 0xB5, 0x62, 0x01, 0x12, 36, 0 };
        uint8_t cka = 0, ckb = 0;
        for (int i = 2; i < 6; ++i) { cka = (uint8_t)(cka + hdr[i]); ckb = (uint8_t)(ckb + cka); }
        for (int i = 0; i < 36; ++i) { cka = (uint8_t)(cka + pay[i]); ckb = (uint8_t)(ckb + cka); }
        stream.insert(stream.end(), hdr, hdr + 6);
        stream.insert(stream.end(), pay, pay + 36);
        stream.push_back(cka); stream.push_back(ckb);
    }
    stream.insert(stream.end(), pfx, pfx + 8);
    {
        // NAV-POSLLH (01 02, len 28): carLat2, carLon2, hAcc=1800mm (1.8m)
        uint8_t pay[28]; memset(pay, 0, sizeof(pay));
        const int32_t lon7 = (int32_t)floor(carLon2 * 1e7 + 0.5);
        const int32_t lat7 = (int32_t)floor(carLat2 * 1e7 + 0.5);
        const uint32_t hacc = 1800u;
        memcpy(pay + 4, &lon7, 4);
        memcpy(pay + 8, &lat7, 4);
        memcpy(pay + 20, &hacc, 4);
        uint8_t hdr[6] = { 0xB5, 0x62, 0x01, 0x02, 28, 0 };
        uint8_t cka = 0, ckb = 0;
        for (int i = 2; i < 6; ++i) { cka = (uint8_t)(cka + hdr[i]); ckb = (uint8_t)(ckb + cka); }
        for (int i = 0; i < 28; ++i) { cka = (uint8_t)(cka + pay[i]); ckb = (uint8_t)(ckb + cka); }
        stream.insert(stream.end(), hdr, hdr + 6);
        stream.insert(stream.end(), pay, pay + 28);
        stream.push_back(cka); stream.push_back(ckb);
    }
    // Feed in fragmented chunks to test reassembly
    engUbx.feedUbxBytes(&stream[0], 19, 3000);
    engUbx.feedUbxBytes(&stream[19], stream.size() - 19, 3050);
    f11cam::CameraHit ubxHit = engUbx.query(3100, false);
    assert(ubxHit.active && ubxHit.cam_type == 1 && ubxHit.speed_kmh == 30);
    // A reopened GPS fd replaying the same iTOW must not refresh the fix.
    engUbx.feedUbxBytes(&stream[0], stream.size(), 19000);
    assert(!engUbx.query(19010, false).active);
    printf("Test 7 (UBX /dev/nav/gps fragmented stream): OK -> %s\n",
           f11cam::SpeedCamEngine::formatHudTopLine(ubxHit, true).c_str());

    // 8. Test real section-average speed zone (type 3 start -> mid-section + tunnel gap -> type 4 exit)
    // Real pair from cameras.bin: start (33.260750, 126.517320, hdg=83, spd=50), end ~3379m along brg 83.9 deg
    f11cam::SpeedCamEngine engSec;
    engSec.setDbPath(argv[1]);
    assert(engSec.loadDb());
    const double sLat = 33.260750, sLon = 126.517320, sRad = 83.9 * 3.141592653589793 / 180.0;
    const double sCos = cos(sLat * 3.141592653589793 / 180.0);
    // 8a. Approach start gate (200m before) at 60 km/h
    engSec.setFix(sLat - (220.0 * cos(sRad)) / 111320.0, sLon - (220.0 * sin(sRad)) / (111320.0 * sCos), 83.0, true, 60.0, 10000);
    engSec.setFix(sLat - (200.0 * cos(sRad)) / 111320.0, sLon - (200.0 * sin(sRad)) / (111320.0 * sCos), 83.0, true, 60.0, 11200);
    f11cam::CameraHit hApp = engSec.query(11200, false);
    assert(hApp.active && hApp.cam_type == 3 && hApp.speed_kmh == 50);
    // 8b. Cross start gate (40m before -> triggers enterSection at t=20000)
    engSec.setFix(sLat - (40.0 * cos(sRad)) / 111320.0, sLon - (40.0 * sin(sRad)) / (111320.0 * sCos), 83.0, true, 60.0, 20000);
    engSec.query(20000, false);
    // 8c. Drive 1500m in 100s (simulated tunnel/normal -> avg = 54 km/h > 50 km/h limit!)
    engSec.setFix(sLat + (1460.0 * cos(sRad)) / 111320.0, sLon + (1460.0 * sin(sRad)) / (111320.0 * sCos), 83.0, true, 54.0, 120000);
    f11cam::CameraHit hMid = engSec.query(120000, false);
    assert(hMid.active && hMid.cam_type == 6 && hMid.speed_kmh == 50);
    assert(hMid.avg_kmh >= 52 && hMid.avg_kmh <= 56);
    assert(hMid.over_limit);
    assert(hMid.dist_m >= 1500 && hMid.dist_m <= 2200);
    printf("Test 8 (section-avg mid, over limit): OK -> '%s' | AA: '%s'\n",
           f11cam::SpeedCamEngine::formatHudTopLine(hMid, false).c_str(),
           f11cam::SpeedCamEngine::formatHudTopLine(hMid, true).c_str());
    // 8d. Reach exit gate (~3379m from start) and move 50m past it (3430m) -> must exit section cleanly
    engSec.setFix(sLat + (3360.0 * cos(sRad)) / 111320.0, sLon + (3360.0 * sin(sRad)) / (111320.0 * sCos), 83.0, true, 50.0, 250000);
    engSec.query(250000, false);
    engSec.setFix(sLat + (3430.0 * cos(sRad)) / 111320.0, sLon + (3430.0 * sin(sRad)) / (111320.0 * sCos), 83.0, true, 50.0, 255000);
    f11cam::CameraHit hEnd = engSec.query(255000, false);
    assert(!hEnd.active || hEnd.cam_type != 6);
    printf("Test 8 (section-avg exit): OK (active=%d, type=%u)\n", (int)hEnd.active, (unsigned)hEnd.cam_type);

    // 9. Test inter-fix dead-reckoning at 108 km/h (30 m/s) between 1 Hz GPS fixes
    {
        f11cam::SpeedCamEngine engDr;
        engDr.setDbPath(argv[1]);
        assert(engDr.loadDb());
        const double drCamLat = 33.224560, drCamLon = 126.256040, drRad = 43.0 * 3.141592653589793 / 180.0;
        const double drCos = cos(drCamLat * 3.141592653589793 / 180.0);
        const double appLat = drCamLat - (400.0 * cos(drRad)) / 111320.0;
        const double appLon = drCamLon - (400.0 * sin(drRad)) / (111320.0 * drCos);
        engDr.setFix(appLat, appLon, 43.0, true, 108.0, 10000);
        f11cam::CameraHit h0 = engDr.query(10000, false);
        f11cam::CameraHit h500 = engDr.query(10500, false);
        f11cam::CameraHit h1000 = engDr.query(11000, false);
        assert(h0.active && h500.active && h1000.active);
        assert(h500.dist_m < h0.dist_m);
        assert(h1000.dist_m < h500.dist_m);
        assert(h0.raw_dist_m == h1000.raw_dist_m);
        printf("Test 9 (inter-fix DR 108km/h): OK -> t0=%dm t500=%dm t1000=%dm\n", h0.dist_m, h500.dist_m, h1000.dist_m);
    }

    printf("ALL SPEEDCAM TESTS PASSED!\n");
    return 0;
}
