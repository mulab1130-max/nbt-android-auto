// Run in a private temporary directory. Files model the QNX RAM mailbox.
#ifdef _WIN32
// The test supplies explicit timestamps to route() and requested().
#include <time.h>
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
static int clock_gettime(int, struct timespec*) { return -1; }
#endif
#endif
#define F11_FAV_DIR "./"
#include "../../f11_fav.hpp"
#include <assert.h>

static void state(int gear,int pdc) {
    FILE* f=fopen("nbt-aa-gear","w");
    assert(f);
    fprintf(f,"{\"gear\":%d}\n",gear);
    fclose(f);
    f=fopen("nbt-aa-pdc","w");
    assert(f);
    fprintf(f,"{\"PDCStatus\":%d}\n",pdc);
    fclose(f);
}
int main() {
    using namespace f11fav;
    assert(!clearToOpen());
    state(3,2);
    for (int n=0;n<40;++n) {
        int key=4+n%2;
        assert(publish(input,key,1000));
        assert(route(1250,false));
        assert(!requested(9-key,1300));
        assert(requested(key,1400));
        assert(!requested(key,1450));
    }
    for (int k=1;k<=8;++k)
        if (k!=4 && k!=5) assert(!publish(input,k,1000));
    assert(publish(input,4,1000) && !route(1001,true));
    assert(!route(1002,false));
    assert(publish(input,5,1000) && !route(1901,false));
    assert(publish(input,4,1000) && !route(999,false));
    assert(publish(input,4,1000) && route(1200,false));
    assert(!requested(4,1901));
    assert(publish(input,4,1000) && route(1150,false));
    cancel();
    assert(!requested(4,1170));
    state(2,2);
    assert(publish(input,5,1000) && !route(1100,false));
    for (int st=1;st<=3;st+=2) {
        state(3,2);
        assert(publish(input,4,1000) && route(1100,false));
        state(3,st);
        assert(!requested(4,1150));
        state(3,2);
        assert(!requested(4,1200));
    }
    unlink("nbt-aa-gear");
    unlink("nbt-aa-pdc");
    puts("PASS: 40 alternating requests, single consumption, cancellation, stale, reverse, PDC and lockout");
}
