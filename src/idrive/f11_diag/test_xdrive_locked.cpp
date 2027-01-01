#include "f11_cluster_png.hpp"
#include <assert.h>

// Host test: the same telemetry must redraw after either locked selection.
int main() {
    static uint8_t png[3][f11viz::MAX_PNG_BYTES];
    f11viz::Telemetry t;
    memset(&t, 0, sizeof t);
    size_t n[3];
    for (int connected = 0; connected <= 1; ++connected) {
        t.connected = t.xdrv_ok = connected;
        t.rpm = connected * 1600;
        t.eng_trq_nm = connected * 300;
        t.xdrv_front_nm = connected * 680;
        for (int choice = 0; choice < 3; ++choice) {
            n[choice] = f11viz::renderXdrivePng(t, png[choice], sizeof png[choice], choice);
            assert(n[choice] > 24 && n[choice] <= sizeof png[choice]);
            assert(!memcmp(png[choice], "\x89PNG\r\n\x1a\n", 8));
            for (int j = 0; j < choice; ++j)
                assert(n[j] != n[choice] || memcmp(png[j], png[choice], n[j]));
        }
    }
    return 0;
}
