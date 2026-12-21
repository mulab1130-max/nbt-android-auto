#include "f11_most_snapshot.hpp"
#include "f11_cluster_png.hpp"
#include <assert.h>

#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
int main() {
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    FILE* f=fopen("build/most2/fixture.txt","w+b");
    assert(f);
    fputs("10000 {\"connected\":1,\"dpf_soot\":17.69}\n"
          "10000 {\"connected\":1,\"drive_mask\":511,\"boost\":0.56}\n"
          "10000 {\"connected\":1,\"xdrv_ok\":1,\"target_nm\":100}\n",f);
    char b[2048];
    rewind(f);
    assert(readMostRows(f,11000,b,sizeof b,4) && strstr(b,"target_nm") && strstr(b,"boost") && !strstr(b,"soot"));
    assert(!strstr(b+3,"connected"));
    rewind(f);
    assert(readMostRows(f,17999,b,sizeof b,4) && strstr(b,"target_nm") && strstr(b,"boost"));
    rewind(f);
    assert(readMostRows(f,18000,b,sizeof b,4) && !strstr(b,"target_nm") && strstr(b,"boost"));
    rewind(f);
    assert(readMostRows(f,22000,b,sizeof b,3) && !strcmp(b,"{}"));
    rewind(f);
    assert(readMostRows(f,29999,b,sizeof b,1) && strstr(b,"soot") && !strstr(b,"boost"));
    rewind(f);
    assert(readMostRows(f,30000,b,sizeof b,1) && !strcmp(b,"{}"));
    rewind(f);
    assert(readMostRows(f,30000,b,sizeof b,4) && !strcmp(b,"{}"));
    fclose(f);
    static uint8_t png[f11viz::MAX_PNG_BYTES];
    f11viz::Telemetry t={};
    t.connected=t.xdrv_ok=1; t.most=true; t.mask=511;
    t.rpm=1950; t.eng_trq_nm=285; t.xdrv_front_nm=410;
    t.boost_bar=1.12f;
    f11viz::Telemetry other=t;
    other.most=false;
    assert(f11viz::renderXdrivePng(other,png,sizeof png)>0);
    other.most=true;
    other.xdrv_ok=false;
    assert(f11viz::renderXdrivePng(other,png,sizeof png)>0);
    other.connected=0;
    assert(f11viz::renderClusterPng(other,png,sizeof png)>0);
    assert(f11viz::renderClusterPng(t,png,sizeof png)>0);
    f11viz::DpfTelemetry d={};
    assert(f11viz::renderDpfPng(d,png,sizeof png)>0);
    d.connected=1; d.soot_g=18.4f; d.ash_g=4.7f; d.coolant_c=89.0f; d.egt_c=315.0f; d.avg_km=448; d.diffp_bar=0.018f; d.since_km=175; d.time_s=48876;
    assert(f11viz::renderDpfPng(d,png,sizeof png)>0);
    size_t n=f11viz::renderXdrivePng(t,png,sizeof png);
    assert(n && n<sizeof png);
    assert(fwrite(png,1,n,stdout)==n);
}
