#ifdef _WIN32
#include <time.h>
#define gmtime_r(epoch,out) (gmtime_s(out,epoch)==0 ? (out) : NULL)
#endif
#include "f11_panel.h"
#include <assert.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(path,mode) _mkdir(path)
#endif

static const char fixture[] =
    "10000 {\"connected\":1,\"dpf_soot\":17.690,\"dpf_ash\":4.750,\"dpf_diffp\":0.018000,"
    "\"dpf_active\":0,\"dpf_req\":0,\"dpf_blocked\":0,\"dpf_since_km\":167.482,\"dpf_time_s\":45995,"
    "\"dpf_avg_km\":448,\"egt_pre_dpf\":304.2}\n"
    "10000 {\"connected\":1,\"drive_mask\":511,\"rpm\":1950,\"boost\":1.12,\"coolant\":89,\"intake\":25,\"accel\":4,\"maf_kgh\":56.592,"
    "\"batt_v\":14.2,\"trans_oil\":78,\"engine_oil\":96,\"eng_trq\":285,\"egt_pre_dpf\":315,"
    "\"inj_mg\":5.22,\"boost_tgt_bar\":0.03,\"turbo_vnt_pct\":62.9,\"oil_level_mm\":58.6,\"oil_level_avg_mm\":59.2,\"ibs_a\":-1.20}\n"
    "10000 {\"connected\":1,\"xdrv_ok\":1,\"xdrv_f\":410,\"target_ok\":1,\"target_nm\":435}\n";

static void test_regen(void) {
    struct f11_sample v;
    struct f11_cycle c;
    char elapsed[24];
    memset(&v,0,sizeof v);
    memset(&c,0,sizeof c);
    v.req=v.dpf=1;
    v.soot=17.69;
    f11_update(&c,0,2,&v);
    assert(c.phase==F11_NORMAL);
    v.regen=1;
    f11_update(&c,1000,2,&v);
    v.soot=11.39;
    for (int t=2000;t<=523000;t+=1000) f11_update(&c,t,2,&v);
    f11_duration(&c,elapsed,sizeof elapsed);
    assert(!strcmp(elapsed,"08:42") && c.phase==F11_REGEN && fabs(c.change+6.3)<0.001);
    for (int t=524000;t<985000;t+=1000) f11_update(&c,t,2,&v);
    v.regen=0;
    v.soot=3.49;
    f11_update(&c,985000,2,&v);
    v.soot=4.0;
    for (int t=986000;t<1015000;t+=1000) f11_update(&c,t,2,&v);
    f11_duration(&c,elapsed,sizeof elapsed);
    assert(!strcmp(elapsed,"16:24") && c.phase==F11_END && fabs(c.change+14.2)<0.001);
    f11_update(&c,1015000,2,&v);
    assert(c.phase==F11_NORMAL);
    for (int mode=0; mode<4; ++mode) {
        v.regen=1;
        f11_update(&c,2000000,1,&v);
        assert(c.phase==F11_REGEN);
        v.regen=0;
        if (mode==0) f11_update(&c,2000500,0,&v); // paused
        if (mode==1) { v.dpf=0; f11_update(&c,2000500,1,&v); v.dpf=1; }
        f11_update(&c,mode==2 ? 2020000 : 2001000,mode==3 ? 2 : 1,&v);
        assert(c.phase==F11_NORMAL);
    }
    v.regen=1;
    f11_update(&c,3000000,2,&v);
    v.regen=0;
    f11_update(&c,3001000,2,&v);
    assert(c.phase==F11_END);
    v.regen=1;
    f11_update(&c,3002000,2,&v);
    assert(c.phase==F11_REGEN && c.started==3002000 && c.change==0);
}

static void test_split(void) {
    assert(f11_split_boundary(314,21,1)==65);
    assert(f11_split_boundary(314,0,0)==-1);
    assert(f11_split_boundary(314,51,1)==-1);
    for (int pct=0; pct<=50; ++pct) {
        int split=f11_split_boundary(314,pct,1);
        for (int y=0; y<14; ++y) {
            int front=0, gap=0, rear=0;
            for (int x=0; x<314; ++x) {
                int level=f11_split_level(x,y,split,211);
                assert(f11_split_level(x,y,-1,211)==28);
                if (level==211) ++front;
                else if (!level) ++gap;
                else {
                    assert(level==((x+y)%10<4 ? 53 : 110));
                    ++rear;
                }
            }
            assert(front==split && gap==5 && rear==309-front);
        }
    }
}

static void test_trip_summary_and_queue(void) {
    struct f11_trip_stats t;
    struct f11_sample v;
    char json[2048];
    memset(&t, 0, sizeof t);
    memset(&v, 0, sizeof v);
    v.mask = 1 | 2 | 4 | 8 | 16 | 32 | 64 | 128 | 256;
    v.rpm = 780;
    v.boost = 0.95;
    v.iat = 24.0;
    v.accel = 15.0;
    v.clt = 22.0;
    v.batt = 14.1;
    v.atf = 45.0;
    v.eoil = 60.0;
    v.egt = 280.0;
    v.dpf = 1;
    v.soot = 18.2;
    v.ash = 4.8;
    v.diffp = 9.0;
    v.since = 167;
    v.avg = 448;
    f11_trip_update(&t, 1000, &v, 1, 1, 12.5, 1, 35.0, 1, 520.0, 1, 86.0, 1, 7.2, 12, 25);
    v.rpm = 2500;
    v.clt = 82.0;
    v.batt = 13.8;
    v.atf = 70.0;
    v.eoil = 95.5;
    v.diffp = 42.0;
    f11_trip_update(&t, 121000, &v, 1, 1, 12.0, 1, 35.0, 1, 510.0, 1, 85.0, 1, 7.1, 15, 27);
    f11_trip_ensure_tx_id(&t, 121000, 4242);
    assert(strncmp(t.tx_id, "nbt_", 4) == 0);
    assert(t.cold_start == 1 && t.warmup_to_75c_s == 120);
    assert(fabs(t.min_batt_v - 13.8) < 0.01);
    assert(t.diffp_idle_cnt == 1 && t.diffp_load_cnt == 1);
    int n = f11_trip_format_json(&t, json, sizeof json);
    assert(n > 0 && n < (int)sizeof json);
    const char *keys[] = {
        "\"tx_id\":", "\"scanned_at\":", "\"source\":\"nbt_most2_trip\"",
        "\"odometer_km\":null", "\"battery_v\":", "\"coolant_c\":", "\"oil_c\":",
        "\"intake_c\":", "\"fuel_pct\":50.0", "\"boost_bar\":", "\"atf_c\":",
        "\"dpf_soot\":", "\"dtc_codes\":", "\"fuel_l\":", "\"range_km\":",
        "\"battery_soc_pct\":", "\"ambient_temp_c\":", "\"start_clt_c\":",
        "\"warmup_to_75c_s\":120", "\"min_batt_v\":", "\"max_clt_c\":",
        "\"max_eoil_c\":", "\"max_atf_c\":", "\"diffp_idle_hpa\":",
        "\"diffp_load_hpa\":", "\"dpf_regen_interrupted\":0", "\"raw_json\":", "\"memo\":"
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i)
        assert(strstr(json, keys[i]) != NULL);
    /* Verify atomic persist & 60-file prune */
    const char *dir = "build/most2/test-trips-pending";
    mkdir("build/most2", 0755);
    mkdir(dir, 0755);
    for (int i = 0; i < 65; ++i) {
        snprintf(t.tx_id, sizeof(t.tx_id), "nbt_test_%03d", i);
        assert(f11_trip_persist_pending(&t, dir, 1000 + i, 100 + i, F11_TRIP_MAX_PENDING) == 0);
    }
    DIR *d = opendir(dir);
    assert(d != NULL);
    int left = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len >= 6 && strcmp(de->d_name + len - 5, ".json") == 0) left++;
    }
    closedir(d);
    assert(left == F11_TRIP_MAX_PENDING);
    for (int i = 0; i < 65; ++i) {
        char p[256];
        snprintf(p, sizeof(p), "%s/nbt_test_%03d.json", dir, i);
        unlink(p);
    }
    rmdir(dir);
    puts("F11 28-column trip summary and pending queue prune tests passed");
}

static void test_r4_maf(void) {
    struct f11_trip_stats t={0};
    struct f11_sample v={0};
    v.odometer_km=180123;
    v.has_maf=1; v.maf=56.592; v.rpm=778; v.mask=33;
    for (int j=0;j<4;++j) {
        if (j) v.odometer_km=0;
        v.clt=j ? 83 : 65;
        v.extra_stamp=j<2 ? j+1 : 2;
        f11_trip_update(&t,1000+j,&v,1,0,0,0,0,0,0,0,0,0,0,0,0);
    }
    assert(t.idle_maf_n==1);
    char buf[4096];
    int n=f11_trip_format_json_ex(&t,1,buf,sizeof buf);
    assert(strstr(buf,"\"odometer_km\":180123"));
    assert(strstr(buf,"\"trip_fuel_l\":null"));
    assert(n>0 && n<(int)sizeof buf && strstr(buf,"\"idle_maf_kgh\":56.6"));
}

static void test_trip_fuel(void) {
    /* 1. CDS 16-bit wraparound: 60000 -> 4464 = 10000 uL = 0.01 L */
    struct f11_trip_stats t={0};
    f11_trip_update_fuel(&t, 1000, 1, 60000, 1000, 0, 0.0, 0);
    f11_trip_update_fuel(&t, 6000, 1, 4464, 1000, 0, 0.0, 0);
    assert(t.trip_fuel_from_cds == 1);
    assert(t.trip_fuel_l > 0.0099 && t.trip_fuel_l < 0.0101);
    /* Fallback L/h must be ignored once CDS produced deltas (no double-counting). */
    f11_trip_update_fuel(&t, 11000, 0, 0, 1000, 1, 10.0, 11000);
    f11_trip_update_fuel(&t, 21000, 0, 0, 1000, 1, 10.0, 21000);
    assert(t.trip_fuel_l > 0.0099 && t.trip_fuel_l < 0.0101);
    /* Accumulate 24 more steps of 50000 uL (0.05 L) -> total 1.21 L */
    long c = 4464;
    long long ms = 22000;
    for (int i = 0; i < 24; ++i) {
        c = (c + 50000) & 0xffff;
        ms += 5000;
        f11_trip_update_fuel(&t, ms, 1, c, 1000, 0, 0.0, 0);
    }
    char buf[4096];
    int n = f11_trip_format_json_ex(&t, 1, buf, sizeof buf);
    assert(n > 0 && n < (int)sizeof buf && strstr(buf, "\"trip_fuel_l\":1.21"));

    /* 2. Fallback fuel_lph integration: 3.6 L/h for 10s = 0.01 L, then 36 L/h for 10s = 0.10 L -> 0.11 L */
    struct f11_trip_stats fb={0};
    f11_trip_update_fuel(&fb, 1000, 0, 0, 1000, 1, 3.6, 1000);
    f11_trip_update_fuel(&fb, 11000, 0, 0, 1000, 1, 3.6, 11000);
    f11_trip_update_fuel(&fb, 21000, 0, 0, 1000, 1, 36.0, 21000);
    assert(!fb.trip_fuel_from_cds);
    n = f11_trip_format_json_ex(&fb, 1, buf, sizeof buf);
    assert(n > 0 && n < (int)sizeof buf && strstr(buf, "\"trip_fuel_l\":0.11"));
    puts("F11 trip_fuel_l CDS wraparound and fuel_lph fallback tests passed");
}

static void test_extra_cache_merge(void) {
    struct f11_extra_cache cache;
    struct f11_sample full, partial, out;
    memset(&cache, 0, sizeof cache);
    memset(&full, 0, sizeof full);
    full.has_rail = 1; full.rail = 333.0;
    full.has_maf = 1; full.maf = 62.6;
    full.has_egr = 1; full.egr_cmd = 16.0;
    full.has_ibs_v = 1; full.ibs_v = 14.92;
    full.has_ibs_a = 1; full.ibs_a = -37.4;
    full.has_alt_a = 1; full.alt_a = 123.0;
    full.has_batt_temp = 1; full.batt_temp_c = 6.0;
    full.has_fuel_temp = 1; full.fuel_temp_c = 20.0;
    full.has_rail_tgt = 1; full.rail_tgt_bar = 332.0;
    full.has_oil_level = 1; full.oil_level_mm = 58.6;
    full.has_oil_level_avg = 1; full.oil_level_avg_mm = 59.2;
    full.has_inj_mg = 1; full.inj_mg = 13.6;
    full.has_boost_tgt = 1; full.boost_tgt_bar = 0.03;
    full.has_turbo_vnt = 1; full.turbo_vnt_pct = 89.0;
    full.has_inj[0] = 1; full.inj_c[0] = 0.06;
    full.has_inj[1] = 1; full.inj_c[1] = 0.08;
    full.has_inj[2] = 1; full.inj_c[2] = 0.09;
    full.has_inj[3] = 1; full.inj_c[3] = -0.24;
    f11_extra_merge(&cache, &full, 10000);

    /* Partial mid-cycle snapshot containing only rail and maf (Photo 2 scenario). */
    memset(&partial, 0, sizeof partial);
    partial.has_rail = 1; partial.rail = 324.0;
    partial.has_maf = 1; partial.maf = 22.9;
    f11_extra_merge(&cache, &partial, 11000);

    memset(&out, 0, sizeof out);
    f11_extra_apply(&cache, &out, 11200, 18000);
    assert(out.has_rail && fabs(out.rail - 324.0) < 0.01);
    assert(out.has_maf && fabs(out.maf - 22.9) < 0.01);
    assert(out.has_egr && fabs(out.egr_cmd - 16.0) < 0.01);
    assert(out.has_ibs_v && fabs(out.ibs_v - 14.92) < 0.01);
    assert(out.has_ibs_a && fabs(out.ibs_a + 37.4) < 0.01);
    assert(out.has_alt_a && fabs(out.alt_a - 123.0) < 0.01);
    assert(out.has_batt_temp && fabs(out.batt_temp_c - 6.0) < 0.01);
    assert(out.has_fuel_temp && fabs(out.fuel_temp_c - 20.0) < 0.01);
    assert(out.has_rail_tgt && fabs(out.rail_tgt_bar - 332.0) < 0.01);
    assert(out.has_oil_level && fabs(out.oil_level_mm - 58.6) < 0.01);
    assert(out.has_oil_level_avg && fabs(out.oil_level_avg_mm - 59.2) < 0.01);
    assert(out.has_inj_mg && fabs(out.inj_mg - 13.6) < 0.01);
    assert(out.has_boost_tgt && fabs(out.boost_tgt_bar - 0.03) < 0.01);
    assert(out.has_turbo_vnt && fabs(out.turbo_vnt_pct - 89.0) < 0.01);
    assert(out.has_inj[0] && fabs(out.inj_c[0] - 0.06) < 0.001);
    assert(out.has_inj[1] && fabs(out.inj_c[1] - 0.08) < 0.001);
    assert(out.has_inj[2] && fabs(out.inj_c[2] - 0.09) < 0.001);
    assert(out.has_inj[3] && fabs(out.inj_c[3] + 0.24) < 0.001);

    /* At t=28500, fields from t=10000 expire while rail/maf from t=11000 remain fresh. */
    memset(&out, 0, sizeof out);
    f11_extra_apply(&cache, &out, 28500, 18000);
    assert(out.has_rail && out.has_maf);
    assert(!out.has_egr && !out.has_ibs_v && !out.has_ibs_a && !out.has_alt_a);
    assert(!out.has_batt_temp && !out.has_fuel_temp && !out.has_rail_tgt);
    assert(!out.has_oil_level && !out.has_oil_level_avg && !out.has_inj_mg);
    assert(!out.has_boost_tgt && !out.has_turbo_vnt);
    assert(!out.has_inj[0] && !out.has_inj[1] && !out.has_inj[2] && !out.has_inj[3]);

    /* At t=29500, all fields expire. */
    memset(&out, 0, sizeof out);
    f11_extra_apply(&cache, &out, 29500, 18000);
    assert(!out.has_rail && !out.has_maf);
    puts("F11 extra cache per-field merge and TTL expiry tests passed");
}

static void test_wup_and_r5_stats(void) {
    char buf[4096];
    /* 1. Uninitialized before first CLT sample -> null (guards static zero-init) */
    struct f11_trip_stats u;
    memset(&u, 0, sizeof u);
    int n = f11_trip_format_json_ex(&u, 0, buf, sizeof buf);
    assert(n > 0 && n < (int)sizeof buf);
    assert(strstr(buf, "\"warmup_to_75c_s\":null"));
    assert(strstr(buf, "\"inj_c1_mg\":null"));
    assert(strstr(buf, "\"inj_max_dev_mg\":null"));
    assert(strstr(buf, "\"clutch_a_adapt_mbar\":null"));

    /* 2. Cold start (22 -> 75C in 120s) */
    struct f11_trip_stats cold;
    struct f11_sample v;
    memset(&cold, 0, sizeof cold);
    memset(&v, 0, sizeof v);
    v.mask = 32 | 6;
    v.clt = 22.0;
    v.boost = 0.50;
    f11_trip_update(&cold, 1000, &v, 1, 0,0,0,0,0,0,0,0,0,0, 0, 0);
    v.clt = 68.0;
    f11_trip_update(&cold, 61000, &v, 1, 0,0,0,0,0,0,0,0,0,0, 1, 1);
    assert(cold.warmup_to_75c_s == -1);
    n = f11_trip_format_json_ex(&cold, 0, buf, sizeof buf);
    assert(strstr(buf, "\"warmup_to_75c_s\":null"));
    v.clt = 75.0;
    f11_trip_update(&cold, 121000, &v, 1, 0,0,0,0,0,0,0,0,0,0, 2, 2);
    assert(cold.cold_start == 1 && cold.warmup_to_75c_s == 120);

    /* 3. Lukewarm start (35 -> 75C in 60s) -> Option A records 60s, keeps cold_start == 0 */
    struct f11_trip_stats luke;
    memset(&luke, 0, sizeof luke);
    v.clt = 35.0;
    f11_trip_update(&luke, 1000, &v, 1, 0,0,0,0,0,0,0,0,0,0, 0, 0);
    v.clt = 75.0;
    f11_trip_update(&luke, 61000, &v, 1, 0,0,0,0,0,0,0,0,0,0, 1, 1);
    assert(luke.cold_start == 0 && luke.has_start_clt == 1 && luke.warmup_to_75c_s == 60);
    n = f11_trip_format_json_ex(&luke, 1, buf, sizeof buf);
    assert(strstr(buf, "\"warmup_to_75c_s\":60") && strstr(buf, "\"cold_start\":0"));

    /* 4. Already warm start (82C) -> WUP 0s */
    struct f11_trip_stats warm;
    memset(&warm, 0, sizeof warm);
    v.clt = 82.0;
    f11_trip_update(&warm, 1000, &v, 1, 0,0,0,0,0,0,0,0,0,0, 0, 0);
    assert(warm.has_start_clt == 1 && warm.warmup_to_75c_s == 0);
    n = f11_trip_format_json_ex(&warm, 1, buf, sizeof buf);
    assert(strstr(buf, "\"warmup_to_75c_s\":0"));

    /* 5. R5 P1 + verified P2 + signed ZF 8HP (ep0..4/et0..4 -> bit 21) JSON formatting */
    struct f11_trip_stats r5;
    memset(&r5, 0, sizeof r5);
    const char *most_r5 =
        "10000 {\"connected\":1,\"dpf_soot\":18.0,\"dpf_ash\":5.0,\"dpf_diffp\":0.015,"
        "\"dpf_active\":0,\"dpf_req\":0,\"dpf_blocked\":0,\"dpf_since_km\":200,\"dpf_avg_km\":450,\"egt_pre_dpf\":300}\n"
        "10000 {\"connected\":1,\"drive_mask\":511,\"rpm\":800,\"boost\":1.20,\"coolant\":85,\"intake\":20,\"accel\":5,"
        "\"batt_v\":14.4,\"trans_oil\":72,\"engine_oil\":92,\"eng_trq\":120,\"egt_pre_dpf\":300,"
        "\"rail_bar\":350,\"rail_tgt_bar\":332,\"boost_tgt_bar\":1.06,\"egr_cmd_pct\":28.4,"
        "\"ibs_v\":14.28,\"ibs_a\":-12.4,\"alt_a\":94,\"batt_temp_c\":18,\"fuel_temp_c\":46,"
        "\"oil_level_avg_mm\":64.2,\"inj_c1\":0.42,\"inj_c2\":-0.38,\"inj_c3\":1.18,\"inj_c4\":-1.22,"
        "\"ep0\":-214,\"ep1\":45,\"ep2\":0,\"ep3\":-12,\"ep4\":192,"
        "\"et0\":-8,\"et1\":14,\"et2\":0,\"et3\":-1,\"et4\":21}\n"
        "10000 {\"connected\":1,\"xdrv_ok\":1,\"xdrv_f\":300}\n";
    FILE *mf = fopen("build/most2/panel-r5-fixture.txt", "w+b");
    assert(mf);
    fputs(most_r5, mf);
    rewind(mf);
    assert(f11_most_panel(mf, 11000, &v));
    fclose(mf);
    assert(v.has_egs_p && v.egs_p[0] == -214 && v.egs_p[4] == 192);
    assert(v.has_egs_t && v.egs_t[0] == -8 && v.egs_t[4] == 21);
    f11_trip_update(&r5, 11000, &v, 1, 1, 10.0, 1, 42.0, 1, 600.0, 1, 84.0, 1, 6.4, 28, 42);
    n = f11_trip_format_json_ex(&r5, 1, buf, sizeof buf);
    assert(n > 0 && n < 2500);
    assert(strstr(buf, "\"inj_c1_mg\":0.42"));
    assert(strstr(buf, "\"inj_c2_mg\":-0.38"));
    assert(strstr(buf, "\"inj_c3_mg\":1.18"));
    assert(strstr(buf, "\"inj_c4_mg\":-1.22"));
    assert(strstr(buf, "\"inj_max_dev_mg\":2.40"));
    assert(strstr(buf, "\"oil_level_mm\":64.2"));
    assert(strstr(buf, "\"max_fuel_temp_c\":46"));
    assert(strstr(buf, "\"rail_max_dev_bar\":18"));
    assert(strstr(buf, "\"boost_max_dev_bar\":0.14"));
    assert(strstr(buf, "\"ibs_v\":14.28"));
    assert(strstr(buf, "\"ibs_current_a\":-12.4"));
    assert(strstr(buf, "\"batt_temp_c\":18"));
    assert(strstr(buf, "\"alt_max_a\":94"));
    assert(strstr(buf, "\"egr_pct\":28.4"));
    assert(strstr(buf, "\"clutch_a_adapt_mbar\":-214"));
    assert(strstr(buf, "\"clutch_e_adapt_mbar\":192"));
    assert(strstr(buf, "\"clutch_a_adapt_ms\":-8"));
    assert(strstr(buf, "\"clutch_e_adapt_ms\":21"));
    printf("F11 WUP and R5 stats tests passed (worst JSON len=%d B)\n", n);
}

static void test_live_hold_no_flicker(void) {
    struct f11_live_hold h;
    struct f11_extra_cache extra;
    struct f11_sample v;
    memset(&h, 0, sizeof h);
    memset(&extra, 0, sizeof extra);
    memset(&v, 0, sizeof v);

    /* Full sample at t=10000 populates DPF + Drive (511) + xDrive + extra */
    v.dpf = 1; v.soot = 17.5; v.ash = 4.8; v.diffp = 15.0; v.since = 120; v.avg = 450; v.egt = 310.0;
    v.mask = 511; v.rpm = 780; v.boost = 0.02; v.iat = 24; v.accel = 0; v.clt = 88;
    v.batt = 14.3; v.atf = 72; v.eoil = 95; v.eng_trq = 20; v.has_post_ic = 1; v.post_ic = 22.5;
    v.xdrv_ok = 1; v.xdrv_f = 120;
    v.has_inj[0] = 1; v.inj_c[0] = 0.06;
    v.has_ibs_a = 1; v.ibs_a = -12.3;
    f11_extra_merge(&extra, &v, 10000);
    assert(f11_live_hold_update(&h, &v, 10000, 25000) == 1);

    /* Partial sample at t=19000: xDrive and drive bit 256 drop out */
    memset(&v, 0, sizeof v);
    v.dpf = 1; v.soot = 17.6; v.ash = 4.8; v.diffp = 16.0; v.since = 121; v.avg = 450; v.egt = 305.0;
    v.mask = 255; v.rpm = 790; v.boost = 0.03; v.iat = 24; v.accel = 0; v.clt = 88;
    v.batt = 14.3; v.atf = 72;
    assert(f11_live_hold_update(&h, &v, 19000, 25000) == 1);
    assert(v.xdrv_ok == 1 && fabs(v.xdrv_f - 120.0) < 0.01);
    assert(v.mask == 511 && fabs(v.eoil - 95.0) < 0.01 && v.has_post_ic && fabs(v.post_ic - 22.5) < 0.01);

    /* Transient !conn at t=20000: all 3 groups and extra remain held (no wipe) */
    memset(&v, 0, sizeof v);
    assert(f11_live_hold_update(&h, &v, 20000, 25000) == 1);
    f11_extra_apply(&extra, &v, 20000, 30000);
    assert(v.dpf == 1 && v.mask == 511 && v.xdrv_ok == 1);
    assert(v.has_inj[0] && fabs(v.inj_c[0] - 0.06) < 0.001);
    assert(v.has_ibs_a && fabs(v.ibs_a + 12.3) < 0.01);

    /* At t=34999, bit 256/xdrv (from t=10000) are still valid; at t=35000 they expire */
    memset(&v, 0, sizeof v);
    assert(f11_live_hold_update(&h, &v, 34999, 25000) == 1);
    assert(v.xdrv_ok == 1 && v.mask == 511);

    memset(&v, 0, sizeof v);
    assert(f11_live_hold_update(&h, &v, 35000, 25000) == 1);
    assert(!v.xdrv_ok && v.mask == 255 && v.dpf == 1);
    f11_extra_apply(&extra, &v, 40000, 30000);
    assert(!v.has_inj[0] && !v.has_ibs_a);

    /* At t=45000, everything from t=19000 expires cleanly */
    memset(&v, 0, sizeof v);
    assert(f11_live_hold_update(&h, &v, 45000, 25000) == 0);
    puts("F11 live hold and extra persistence no-flicker tests passed");
}

int main(void) {
    test_extra_cache_merge();
    test_live_hold_no_flicker();
    test_r4_maf();
    test_trip_fuel();
    test_wup_and_r5_stats();
    test_split();
    test_regen();
    test_trip_summary_and_queue();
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
    assert(v.has_maf && v.maf==56.592 && v.extra_stamp==10000 && !v.has_rail);
    assert(v.has_inj_mg && fabs(v.inj_mg-5.22)<0.01);
    assert(v.has_boost_tgt && fabs(v.boost_tgt_bar-0.03)<0.01);
    assert(v.has_turbo_vnt && fabs(v.turbo_vnt_pct-62.9)<0.1);
    assert(v.has_oil_level && fabs(v.oil_level_mm-58.6)<0.1);
    assert(v.has_oil_level_avg && fabs(v.oil_level_avg_mm-59.2)<0.1);
    assert(v.has_ibs_a && fabs(v.ibs_a+1.20)<0.01);
    assert(v.rpm==1950 && v.egt==315 && v.xdrv_f==410 && v.eng_trq==285);
    rewind(f);
    assert(f11_most_panel(f,17999,&v) && v.xdrv_ok && v.dpf && v.mask);
    rewind(f);
    assert(f11_most_panel(f,18000,&v) && !v.xdrv_ok && v.dpf && v.mask);
    rewind(f);
    assert(f11_most_panel(f,22000,&v) && !v.xdrv_ok && !v.mask && v.dpf && v.egt==304.2);
    rewind(f);
    assert(!f11_most_panel(f,30000,&v));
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
