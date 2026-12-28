// Host-only smoke tests. No NBT, socket or vehicle required.
#include "f11_cluster_png.hpp"
#include "f11_qr_trip.hpp"
#include <assert.h>

int main() {
    static uint8_t png[f11viz::MAX_PNG_BYTES];
    f11viz::MonitorData m;
    memset(&m,0,sizeof m);
    m.drive.connected=m.dpf.connected=1;
    m.drive.mask=511;
    m.railOk=m.mafOk=m.egrOk=true;
    m.rail=288.1; m.maf=56.59; m.egr=29.8;
    for (int tab=0;tab<8;tab++) {
        if (tab==6) continue; // DTC list uses native text rows.
        size_t n=f11viz::renderMonitor(tab,m,png,sizeof png);
        assert(n>100 && n<=sizeof png && png[0]==137 && png[1]=='P');
    }
    for (int tab=0;tab<7;tab++) {
        size_t n=f11viz::renderMonitorPreview(tab,m,"All ECUs OK",png,sizeof png);
        assert(n>100 && n<=sizeof png && png[0]==137 && png[1]=='P');
    }
    f11qr::TripRecord trips[2];
    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_boot_123_1\",\"samples\":10,\"idle_maf_kgh\":null}",trips));
    assert(f11qr::parseTripJson("{\"tx_id\":\"nbt_boot_124_2\",\"samples\":20,\"odometer_km\":180123,\"trip_fuel_l\":4.25,\"scan_hex\":\"121234560F\",\"idle_maf_kgh\":56.59}",trips+1));
    f11qr::TripRecord absent;
    assert(f11qr::parseTripJson("{\"tx_id\":\"a\",\"odometer_km\":0,\"trip_fuel_l\":0}",&absent) && !absent.odometer_km && !absent.trip_fuel_x100);
    f11qr::TripRecord over;
    assert(f11qr::parseTripJson("{\"tx_id\":\"b\",\"trip_fuel_l\":250.0}",&over) && !over.trip_fuel_x100);
    assert(trips[1].odometer_km==180123 && trips[1].trip_fuel_x100==425);
    uint8_t frame[400];
    assert(f11qr::encodeFrame(trips,1,123,0,1,frame,sizeof frame) && frame[2]==1);
    size_t n=f11qr::encodeFrame(trips,2,123,0,1,frame,sizeof frame);
    assert(n && frame[2]==2);
    for (size_t j=0;j<n;j++) printf("%02x",frame[j]);
    puts("");
    return 0;
}
