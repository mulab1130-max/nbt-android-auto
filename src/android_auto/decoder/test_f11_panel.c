#include "f11_panel.h"
#include <assert.h>

static const char fixture[] =
    "10000 {\"connected\":1,\"dpf_soot\":17.690,\"dpf_ash\":4.750,\"dpf_diffp\":0.018000,"
    "\"dpf_active\":0,\"dpf_req\":0,\"dpf_blocked\":0,\"dpf_since_km\":167.482,\"dpf_time_s\":45995,"
    "\"dpf_avg_km\":448,\"egt_pre_dpf\":304.2}\n"
    "10000 {\"connected\":1,\"drive_mask\":511,\"rpm\":1950,\"boost\":1.12,\"coolant\":89,"
    "\"batt_v\":14.2,\"trans_oil\":78,\"engine_oil\":96,\"eng_trq\":285,\"egt_pre_dpf\":315}\n"
    "10000 {\"connected\":1,\"xdrv_ok\":1,\"xdrv_f\":410,\"target_ok\":1,\"target_nm\":435}\n";

int main(void) {
    const char *expected[]={"--","N","R","P","D","D1","D2","D3","D4","D5","D6","D7","D8","--","--","P"};
    for (int i=0;i<16;++i) assert(!strcmp(f11_gear(i),expected[i]));
    assert(!strcmp(f11_gear(-1),"--"));
    struct f11_sample v;
    FILE *f=fopen("build/most2/panel-fixture.txt","w+b");
    assert(f);
    fputs(fixture,f);
    rewind(f);
    assert(f11_most_panel(f,11000,&v) && v.dpf && v.mask==511 && v.xdrv_ok);
    assert(v.diffp>17.99 && v.diffp<18.01 && v.since==167 && v.avg==448);
    assert(v.rpm==1950 && v.egt==315 && v.xdrv_f==410 && v.eng_trq==285);
    rewind(f);
    assert(f11_most_panel(f,13000,&v) && !v.xdrv_ok && v.dpf && v.mask);
    rewind(f);
    assert(f11_most_panel(f,15000,&v) && !v.xdrv_ok && !v.mask && v.egt==304.2);
    rewind(f);
    assert(!f11_most_panel(f,22000,&v));
    rewind(f);
    assert(!f11_most_panel(f,9999,&v));
    rewind(f);
    fputs("10000 {}\n10000 {\"connected\":1,\"drive_mask\":1,\"boost\":1.20,\"rpm\":785}\n10000 {}\n",f);
    rewind(f);
    assert(f11_most_panel(f,11000,&v) && v.mask==1 && !v.dpf && !v.xdrv_ok);
    rewind(f);
    fputs("10000 {\"connected\":1,\n",f);
    rewind(f);
    assert(!f11_most_panel(f,11000,&v));
    fclose(f);
    puts("F11 panel gear, units, group expiry, partial and truncated data passed");
    return 0;
}
