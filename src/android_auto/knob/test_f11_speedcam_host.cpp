// Host unit test for f11_speedcam.hpp (strict C++98, -fno-exceptions -fno-rtti).
#include "f11_speedcam.hpp"
#include <assert.h>
#include <stdio.h>
#include <time.h>

int main(int argc, char** argv) {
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
    assert(hit.dist_m >= 230 && hit.dist_m <= 250);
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
    const char* dstDb = "/tmp/test_f11_usb_dst.bin";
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
    printf("ALL SPEEDCAM TESTS PASSED!\n");
    return 0;
}
