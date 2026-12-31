#ifndef F11_PANEL_H
#define F11_PANEL_H
#include "../../f11_most_row.h"
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define F11_LIVE "/fs/ram3/f11-most-live"
#define F11_PROBE_PAUSE "/var/opt/hmi/data/rw/NbtAndroidAutoRT/f11-probe-pause"
#define F11_MOST2_ON "/var/opt/hmi/data/rw/NbtAndroidAutoRT/most2.on"
#define F11_MOST2_OFF "/var/opt/hmi/data/rw/NbtAndroidAutoRT/most.off"
#define F11_HSFZ "/fs/ram3/nbt-f11-diag-overlay"
#define F11_TRIP_SUMMARY "/fs/ram3/f11-trip-summary.json"
#define F11_TRIPS_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT/trips"
#define F11_TRIPS_PENDING_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT/trips/pending"
#define F11_TRIP_MAX_PENDING 60
#define F11_MOST_RETRY_FLAG "/fs/ram3/f11-most-retry"
#define F11_MOST_RETRY_UI "/fs/ram3/f11-most-retry-ui"
#define F11_TANK_L 70.0

// On this F11 the observed CDS sequence is 3,5,2,5,6,...,12.
static inline const char *f11_gear(int code) {
    static const char *const gears[]={"--","N","R","P","D","D1","D2","D3","D4","D5","D6","D7","D8"};
    if (code==15) return "P";
    return code>=0 && code<=12 ? gears[code] : "--";
}

struct f11_sample {
    double maf, rail, egr_cmd, odometer_km, fuel_lph, ibs_v, ibs_a, alt_a, batt_temp_c, fuel_temp_c, rail_tgt_bar, oil_level_mm;
    double inj_mg, boost_tgt_bar, turbo_vnt_pct, oil_level_avg_mm;
    int has_maf, has_rail, has_egr, has_fuel_lph, has_ibs_v, has_ibs_a, has_alt_a, has_batt_temp, has_fuel_temp, has_rail_tgt, has_oil_level;
    int has_inj_mg, has_boost_tgt, has_turbo_vnt, has_oil_level_avg;
    double inj_c[4];
    int has_inj[4];
    int has_egs_p, egs_p[5];
    int has_egs_t, egs_t[5];
    long long extra_stamp;
    double rpm,boost,clt,atf,eoil,egt,batt,eng_trq,xdrv_f,soot,ash,diffp;
    double iat,accel,post_ic;
    int mask,dpf,xdrv_ok,has_post_ic,regen,req,blocked,since,avg;
};

// Reserve a fixed separator. The rear hatch stays anchored to the track
// while the boundary moves. A missing VTG sample is not 100% rear drive.
enum { F11_SPLIT_GAP = 5 };
static inline int f11_split_boundary(int width, int front, int valid) {
    if (!valid || front < 0 || front > 50 || width <= F11_SPLIT_GAP) return -1;
    return (front * (width - F11_SPLIT_GAP) + 50) / 100;
}

static inline int f11_split_level(int x, int y, int split, int white) {
    if (split < 0) return 28;
    if (x < split) return white;
    if (x < split + F11_SPLIT_GAP) return 0;
    return (x + y) % 10 < 4 ? 53 : 110;
}

enum f11_phase { F11_NORMAL, F11_REGEN, F11_END };
struct f11_cycle {
    enum f11_phase phase;
    int source;
    long long started, ended, last;
    double baseline, change;
};

// All times are monotonic and local to this decoder. Never infer a falling
// edge across source changes, data loss or a suspended display.
static inline void f11_update(struct f11_cycle *c, long long now, int source,
                              const struct f11_sample *v) {
    if (!source || !v->dpf || now<c->last || now-c->last>=20000 || c->source!=source)
        memset(c,0,sizeof *c);
    if (!source || !v->dpf) return;
    c->source=source;
    c->last=now;
    if (v->regen) {
        if (c->phase!=F11_REGEN) {
            c->phase=F11_REGEN;
            c->started=now;
            c->baseline=v->soot;
        }
        c->change=v->soot-c->baseline;
    } else if (c->phase==F11_REGEN) {
        c->phase=F11_END;
        c->ended=now;
        c->change=v->soot-c->baseline;
    } else if (c->phase==F11_END && now-c->ended>=30000) {
        c->phase=F11_NORMAL;
    }
}

static inline void f11_duration(const struct f11_cycle *c,char *out,size_t size) {
    long long seconds=((c->phase==F11_END ? c->ended : c->last)-c->started)/1000;
    snprintf(out,size,"%02lld:%02lld",seconds/60,seconds%60);
}

/* In-memory per-trip 1-row summary aggregator (zero extra CAN traffic).
 * Includes anti-misdiagnosis fields: ambient_c, start_clt_c, cold_start,
 * warmup_to_75c_s, conditional diffP (idle vs load), dpf_regen_interrupted. */
struct f11_trip_stats {
    char tx_id[48];
    long long last_maf_stamp;
    double idle_maf_sum;
    unsigned idle_maf_n, odometer_km;
    int has_prev_cons, trip_fuel_from_cds, has_prev_lph;
    long prev_cons;
    long long prev_cons_ms, prev_lph_ms, last_lph_stamp;
    double trip_fuel_l;
    long long started_ms, last_ms;
    int samples;
    int has_start_clt, cold_start, warmup_to_75c_s;
    double start_clt_c;
    int has_ambient, has_fuel, has_range, has_soc, has_avg_cons;
    double ambient_c, fuel_l, range_km, battery_soc_pct, avg_cons_l100;
    int trip_km, trip_min;
    int batt_cnt, has_max_clt, has_max_eoil, has_max_atf, has_max_boost, has_max_egt;
    double min_batt_v, batt_sum;
    double max_clt_c, max_eoil_c, max_atf_c, max_boost_bar, max_egt_c;
    int has_last_clt, has_last_eoil, has_last_iat, has_last_atf, has_last_boost, has_last_batt;
    double last_clt_c, last_eoil_c, last_iat_c, last_atf_c, last_boost_bar, last_batt_v;
    int diffp_idle_cnt, diffp_load_cnt;
    double diffp_idle_sum, diffp_load_sum;
    int dpf_valid, dpf_since_km, dpf_avg_km;
    double dpf_soot_g, dpf_ash_g;
    int dpf_regen_seen, dpf_regen_interrupted;
    /* R5 P1/P2 trip aggregates (arithmetic mean unless noted max/snapshot; null when n == 0):
     *   inj_c1..4_mg: mean of valid inj_c[0..3] (-20..20)
     *   inj_max_dev_mg: max - min of 4 means when all 4 have n > 0
     *   oil_level_mm: mean (prefer oil_level_avg_mm over oil_level_mm, 0 < x < 75)
     *   max_fuel_temp_c: max integer C (-60..150)
     *   rail_max_dev_bar: max |rail_bar - rail_tgt_bar| integer bar (0..2500)
     *   boost_max_dev_bar: max |boost - boost_tgt_bar| bar (0..5.00)
     *   ibs_v / ibs_current_a / batt_temp_c / egr_pct: mean
     *   alt_max_a: max integer A (0..400)
     *   clutch_a..e_adapt_mbar/ms (bit 21): latest valid signed ZF 8HP snapshot (ep0..4 / et0..4) */
    double inj_sum[4];
    unsigned inj_n[4];
    double oil_level_sum;
    unsigned oil_level_n;
    int has_max_fuel_temp;
    double max_fuel_temp_c;
    int has_rail_dev;
    double rail_max_dev_bar;
    int has_boost_dev;
    double boost_max_dev_bar;
    double ibs_v_sum, ibs_a_sum, batt_temp_sum, egr_sum;
    unsigned ibs_v_n, ibs_a_n, batt_temp_n, egr_n;
    int has_alt_max;
    double alt_max_a;
    int has_egs_p, egs_p[5];
    int has_egs_t, egs_t[5];
    int finalized;
    long long last_write_ms, last_persist_ms;
};

static inline void f11_trip_ensure_tx_id(struct f11_trip_stats *t, long long now_ms, int pid) {
    if (t->tx_id[0] != '\0') return;
    time_t epoch = time(NULL);
    if (epoch >= 1577836800) {
        struct tm gtm;
        if (gmtime_r(&epoch, &gtm)) {
            snprintf(t->tx_id, sizeof(t->tx_id),
                     "nbt_%04d%02d%02d_%02d%02d%02d_%d",
                     gtm.tm_year + 1900, gtm.tm_mon + 1, gtm.tm_mday,
                     gtm.tm_hour, gtm.tm_min, gtm.tm_sec, pid);
            return;
        }
    }
    long long tail = now_ms >= 0 ? (now_ms % 1000000LL) : 0;
    snprintf(t->tx_id, sizeof(t->tx_id), "nbt_boot_%d_%lld", pid, tail);
}

static inline void f11_trip_update(struct f11_trip_stats *t, long long now,
                                   const struct f11_sample *v, int conn,
                                   int has_amb, double amb,
                                   int has_fuel, double fuel,
                                   int has_rng, double rng,
                                   int has_soc, double soc,
                                   int has_avg, double avg,
                                   int trip_km, int trip_min) {
    if (!t->started_ms && (conn || has_fuel || has_amb)) {
        t->started_ms = now;
        t->warmup_to_75c_s = -1;
    }
    if (now > 0) t->last_ms = now;
    if (has_amb) { t->has_ambient = 1; t->ambient_c = amb; }
    if (has_fuel) { t->has_fuel = 1; t->fuel_l = fuel; }
    if (has_rng) { t->has_range = 1; t->range_km = rng; }
    if (has_soc && soc >= 0 && soc < 255) { t->has_soc = 1; t->battery_soc_pct = soc; }
    if (has_avg && avg > 0 && avg < 99.0) { t->has_avg_cons = 1; t->avg_cons_l100 = avg; }
    if (trip_km >= 0) t->trip_km = trip_km;
    if (trip_min >= 0) t->trip_min = trip_min;

    if (!conn || !v) return;
    t->samples++;
    if (v->odometer_km>t->odometer_km && v->odometer_km<4294967295.0 &&
        v->odometer_km==(unsigned)v->odometer_km)
        t->odometer_km=(unsigned)v->odometer_km;
    if (v->has_maf && v->extra_stamp > t->last_maf_stamp &&
        (v->mask & 33)==33 && v->rpm>=600 && v->rpm<=950 && v->clt>=75 &&
        v->maf>=1 && v->maf<=2000) {
        t->last_maf_stamp=v->extra_stamp;
        t->idle_maf_sum+=v->maf;
        ++t->idle_maf_n;
    }

    if (v->mask & 8) {
        t->has_last_iat = 1;
        t->last_iat_c = v->iat;
    }
    if (v->mask & 32) {
        t->has_last_clt = 1;
        t->last_clt_c = v->clt;
        if (!t->has_start_clt) {
            t->has_start_clt = 1;
            t->start_clt_c = v->clt;
            t->cold_start = v->clt < 30.0 ? 1 : 0;
            t->warmup_to_75c_s = v->clt >= 75.0 ? 0 : -1;
        } else if (t->has_start_clt && t->warmup_to_75c_s < 0 && v->clt >= 75.0 && t->started_ms > 0) {
            /* R5-B1 (Option A): record warmup elapsed seconds from any < 75C start (cold or lukewarm). */
            int w = (int)((now - t->started_ms) / 1000);
            if (w < 1) w = 1;
            t->warmup_to_75c_s = w;
        }
        if (!t->has_max_clt || v->clt > t->max_clt_c) {
            t->has_max_clt = 1;
            t->max_clt_c = v->clt;
        }
    }
    if (v->mask & 64) {
        if (v->batt > 6.0 && v->batt < 18.0) {
            t->has_last_batt = 1;
            t->last_batt_v = v->batt;
            if (t->batt_cnt == 0 || v->batt < t->min_batt_v) t->min_batt_v = v->batt;
            t->batt_sum += v->batt;
            t->batt_cnt++;
        }
    }
    if (v->mask & 128) {
        t->has_last_atf = 1;
        t->last_atf_c = v->atf;
        if (!t->has_max_atf || v->atf > t->max_atf_c) {
            t->has_max_atf = 1;
            t->max_atf_c = v->atf;
        }
    }
    if (v->mask & 256) {
        t->has_last_eoil = 1;
        t->last_eoil_c = v->eoil;
        if (!t->has_max_eoil || v->eoil > t->max_eoil_c) {
            t->has_max_eoil = 1;
            t->max_eoil_c = v->eoil;
        }
    }
    if ((v->mask & 6) == 6) {
        t->has_last_boost = 1;
        t->last_boost_bar = v->boost;
        if (!t->has_max_boost || v->boost > t->max_boost_bar) {
            t->has_max_boost = 1;
            t->max_boost_bar = v->boost;
        }
    }
    if (v->dpf || (v->mask & 256)) {
        if (!t->has_max_egt || v->egt > t->max_egt_c) {
            t->has_max_egt = 1;
            t->max_egt_c = v->egt;
        }
    }
    if (v->dpf) {
        t->dpf_valid = 1;
        t->dpf_soot_g = v->soot;
        t->dpf_ash_g = v->ash;
        t->dpf_since_km = v->since;
        t->dpf_avg_km = v->avg;
        if (v->regen) {
            t->dpf_regen_seen = 1;
            t->dpf_regen_interrupted = 1;
        } else {
            /* Mark interrupted only if regen stopped while soot stayed elevated (>15g). */
            t->dpf_regen_interrupted = (t->dpf_regen_seen && v->soot > 15.0) ? 1 : 0;
        }
        if ((v->mask & 1) && v->rpm > 100.0 && v->rpm < 900.0 && v->diffp >= -20.0 && v->diffp < 200.0) {
            t->diffp_idle_sum += v->diffp;
            t->diffp_idle_cnt++;
        } else if ((((v->mask & 6) == 6) && v->boost > 0.8) || ((v->mask & 1) && v->rpm > 2200.0)) {
            if (v->diffp >= -20.0 && v->diffp < 600.0) {
                t->diffp_load_sum += v->diffp;
                t->diffp_load_cnt++;
            }
        }
    }
    /* R5 P1/P2 + bit 21 aggregation (strictly within PWA physical bounds; never zero-fill). */
    for (int ci = 0; ci < 4; ++ci) {
        if (v->has_inj[ci] && v->inj_c[ci] >= -20.0 && v->inj_c[ci] <= 20.0) {
            t->inj_sum[ci] += v->inj_c[ci];
            ++t->inj_n[ci];
        }
    }
    if (v->has_oil_level_avg && v->oil_level_avg_mm > 0.0 && v->oil_level_avg_mm < 75.0) {
        t->oil_level_sum += v->oil_level_avg_mm;
        ++t->oil_level_n;
    } else if (v->has_oil_level && v->oil_level_mm > 0.0 && v->oil_level_mm < 75.0) {
        t->oil_level_sum += v->oil_level_mm;
        ++t->oil_level_n;
    }
    if (v->has_fuel_temp && v->fuel_temp_c >= -60.0 && v->fuel_temp_c <= 150.0) {
        if (!t->has_max_fuel_temp || v->fuel_temp_c > t->max_fuel_temp_c) {
            t->has_max_fuel_temp = 1;
            t->max_fuel_temp_c = v->fuel_temp_c;
        }
    }
    if (v->has_rail && v->has_rail_tgt && v->rail >= 0.0 && v->rail_tgt_bar >= 0.0) {
        double dev = fabs(v->rail - v->rail_tgt_bar);
        if (dev >= 0.0 && dev <= 2500.0 && (!t->has_rail_dev || dev > t->rail_max_dev_bar)) {
            t->has_rail_dev = 1;
            t->rail_max_dev_bar = dev;
        }
    }
    if ((v->mask & 6) == 6 && v->has_boost_tgt) {
        double dev = fabs(v->boost - v->boost_tgt_bar);
        if (dev >= 0.0 && dev <= 5.0 && (!t->has_boost_dev || dev > t->boost_max_dev_bar)) {
            t->has_boost_dev = 1;
            t->boost_max_dev_bar = dev;
        }
    }
    if (v->has_ibs_v && v->ibs_v >= 0.0 && v->ibs_v <= 25.0) {
        t->ibs_v_sum += v->ibs_v;
        ++t->ibs_v_n;
    }
    if (v->has_ibs_a && v->ibs_a >= -1000.0 && v->ibs_a <= 1000.0) {
        t->ibs_a_sum += v->ibs_a;
        ++t->ibs_a_n;
    }
    if (v->has_batt_temp && v->batt_temp_c >= -60.0 && v->batt_temp_c <= 120.0) {
        t->batt_temp_sum += v->batt_temp_c;
        ++t->batt_temp_n;
    }
    if (v->has_alt_a && v->alt_a >= 0.0 && v->alt_a <= 400.0) {
        if (!t->has_alt_max || v->alt_a > t->alt_max_a) {
            t->has_alt_max = 1;
            t->alt_max_a = v->alt_a;
        }
    }
    if (v->has_egr && v->egr_cmd >= 0.0 && v->egr_cmd <= 100.0) {
        t->egr_sum += v->egr_cmd;
        ++t->egr_n;
    }
    if (v->has_egs_p) {
        t->has_egs_p = 1;
        for (int ci = 0; ci < 5; ++ci) t->egs_p[ci] = v->egs_p[ci];
    }
    if (v->has_egs_t) {
        t->has_egs_t = 1;
        for (int ci = 0; ci < 5; ++ci) t->egs_t[ci] = v->egs_t[ci];
    }
}

static inline void f11_trip_update_fuel(struct f11_trip_stats *t, long long now,
                                        int has_cds_cons, long cds_cons, long fuel_scale,
                                        int has_fuel_lph, double fuel_lph, long long lph_stamp) {
    if (fuel_scale < 100 || fuel_scale > 10000) fuel_scale = 1000;
    if (has_cds_cons && cds_cons >= 0 && cds_cons <= 65535) {
        if (!t->has_prev_cons) {
            t->has_prev_cons = 1;
            t->prev_cons = cds_cons;
            t->prev_cons_ms = now;
        } else if (now > t->prev_cons_ms) {
            long long dt_ms = now - t->prev_cons_ms;
            long delta = (cds_cons - t->prev_cons) & 0xffff;
            t->prev_cons = cds_cons;
            t->prev_cons_ms = now;
            if (dt_ms > 0 && dt_ms <= 60000 && delta > 0) {
                double dl = (double)delta * 1e-6 * ((double)fuel_scale / 1000.0);
                if (dl > 0.0 && dl <= 0.065 &&
                    (dt_ms < 500 || (dl * 3600000.0 / (double)dt_ms) <= 80.0)) {
                    t->trip_fuel_l += dl;
                    t->trip_fuel_from_cds = 1;
                }
            }
        }
    } else if (!t->trip_fuel_from_cds && has_fuel_lph &&
               fuel_lph >= 0.0 && fuel_lph <= 80.0 && lph_stamp > t->last_lph_stamp) {
        if (t->has_prev_lph && lph_stamp > t->prev_lph_ms) {
            long long dt_ms = lph_stamp - t->prev_lph_ms;
            if (dt_ms > 0 && dt_ms <= 30000) {
                t->trip_fuel_l += fuel_lph * ((double)dt_ms / 3600000.0);
            }
        }
        t->has_prev_lph = 1;
        t->prev_lph_ms = lph_stamp;
        t->last_lph_stamp = lph_stamp;
    }
}

static inline int f11_trip_format_json_ex(const struct f11_trip_stats *t, int finalized, char *buf, size_t cap) {
    char amb[24] = "null", fuel[24] = "null", fuelp[24] = "null", rng[24] = "null", soc[24] = "null";
    char avgc[24] = "null", minb[24] = "null", avgb[24] = "null", battv[24] = "null";
    char lclt[24] = "null", leoil[24] = "null", liat[24] = "null", latf[24] = "null", bst[24] = "null";
    char sclt[24] = "null", wup[24] = "null";
    char mclt[24] = "null", meoil[24] = "null", matf[24] = "null", mbst[24] = "null", megt[24] = "null";
    char di[24] = "null", dl[24] = "null";
    char soot[24] = "null", ash[24] = "null", since[24] = "null", davg[24] = "null";
    char scanned[32] = "";
    char memo[160] = "";
    char raw_esc[320] = "";
    const char *tx = t->tx_id[0] ? t->tx_id : "nbt_unsaved";

    time_t epoch = time(NULL);
    if (epoch >= 1577836800) {
        struct tm gtm;
        if (gmtime_r(&epoch, &gtm)) {
            snprintf(scanned, sizeof scanned, "%04d-%02d-%02dT%02d:%02d:%02dZ",
                     gtm.tm_year + 1900, gtm.tm_mon + 1, gtm.tm_mday,
                     gtm.tm_hour, gtm.tm_min, gtm.tm_sec);
        }
    }

    if (t->has_ambient) snprintf(amb, sizeof amb, "%.1f", t->ambient_c);
    if (t->has_fuel) {
        double pct = (t->fuel_l / F11_TANK_L) * 100.0;
        if (pct < 0.0) pct = 0.0;
        if (pct > 100.0) pct = 100.0;
        snprintf(fuel, sizeof fuel, "%.1f", t->fuel_l);
        snprintf(fuelp, sizeof fuelp, "%.1f", pct);
    }
    if (t->has_range) snprintf(rng, sizeof rng, "%.0f", t->range_km);
    if (t->has_soc) snprintf(soc, sizeof soc, "%.0f", t->battery_soc_pct);
    if (t->has_avg_cons) snprintf(avgc, sizeof avgc, "%.1f", t->avg_cons_l100);
    if (t->batt_cnt > 0) {
        snprintf(minb, sizeof minb, "%.2f", t->min_batt_v);
        snprintf(avgb, sizeof avgb, "%.2f", t->batt_sum / t->batt_cnt);
        snprintf(battv, sizeof battv, "%.2f", t->batt_sum / t->batt_cnt);
    } else if (t->has_last_batt) {
        snprintf(battv, sizeof battv, "%.2f", t->last_batt_v);
    }
    if (t->has_last_clt) snprintf(lclt, sizeof lclt, "%.0f", t->last_clt_c);
    if (t->has_last_eoil) snprintf(leoil, sizeof leoil, "%.1f", t->last_eoil_c);
    if (t->has_last_iat) snprintf(liat, sizeof liat, "%.0f", t->last_iat_c);
    if (t->has_last_atf) snprintf(latf, sizeof latf, "%.0f", t->last_atf_c);
    if (t->has_max_boost) snprintf(bst, sizeof bst, "%.2f", t->max_boost_bar);
    else if (t->has_last_boost) snprintf(bst, sizeof bst, "%.2f", t->last_boost_bar);
    if (t->has_start_clt) snprintf(sclt, sizeof sclt, "%.0f", t->start_clt_c);
    if (t->has_start_clt && t->warmup_to_75c_s >= 0) snprintf(wup, sizeof wup, "%d", t->warmup_to_75c_s);
    if (t->has_max_clt) snprintf(mclt, sizeof mclt, "%.0f", t->max_clt_c);
    if (t->has_max_eoil) snprintf(meoil, sizeof meoil, "%.1f", t->max_eoil_c);
    if (t->has_max_atf) snprintf(matf, sizeof matf, "%.0f", t->max_atf_c);
    if (t->has_max_boost) snprintf(mbst, sizeof mbst, "%.2f", t->max_boost_bar);
    if (t->has_max_egt) snprintf(megt, sizeof megt, "%.0f", t->max_egt_c);
    if (t->diffp_idle_cnt > 0) snprintf(di, sizeof di, "%.1f", t->diffp_idle_sum / t->diffp_idle_cnt);
    if (t->diffp_load_cnt > 0) snprintf(dl, sizeof dl, "%.1f", t->diffp_load_sum / t->diffp_load_cnt);
    if (t->dpf_valid) {
        snprintf(soot, sizeof soot, "%.2f", t->dpf_soot_g);
        snprintf(ash, sizeof ash, "%.2f", t->dpf_ash_g);
        snprintf(since, sizeof since, "%d", t->dpf_since_km);
        snprintf(davg, sizeof davg, "%d", t->dpf_avg_km);
    }

    snprintf(raw_esc, sizeof raw_esc,
        "{\\\"samples\\\":%d,\\\"trip_km\\\":%d,\\\"trip_min\\\":%d,"
        "\\\"avg_cons_l100\\\":%s,\\\"cold_start\\\":%d,"
        "\\\"dpf_ash_g\\\":%s,\\\"dpf_since_km\\\":%s,\\\"dpf_avg_km\\\":%s,\\\"max_egt_c\\\":%s}",
        t->samples, t->trip_km, t->trip_min, avgc, t->cold_start, ash, since, davg, megt);

    if (t->dpf_valid) {
        snprintf(memo, sizeof memo, "trip %dkm %dm, samples %d, ash %.1fg, since %d/%dkm",
                 t->trip_km, t->trip_min, t->samples, t->dpf_ash_g, t->dpf_since_km, t->dpf_avg_km);
    } else {
        snprintf(memo, sizeof memo, "trip %dkm %dm, samples %d",
                 t->trip_km, t->trip_min, t->samples);
    }

    char codes[161]="";
    FILE *scan=fopen("/fs/ram3/f11-scan","r");
    if (scan) {
        long long stamp=0;
        if (fscanf(scan,"%lld %160[0-9A-F]",&stamp,codes)!=2 || !t->started_ms ||
            stamp<t->started_ms || stamp>t->last_ms || strlen(codes)%10) codes[0]=0;
        fclose(scan);
    }
    char dtcs[209]="";
    for (unsigned j=0;j<strlen(codes)/10;++j) {
        const char *s=codes+10*j;
        size_t off=strlen(dtcs);
        snprintf(dtcs+off,sizeof dtcs-off,"%s%.2s-%.6s-%.2s",j?",":"",s,s+2,s+8);
    }
    char odo[16]="null";
    if (t->odometer_km) snprintf(odo,sizeof odo,"%u",t->odometer_km);
    char tfuel[24]="null";
    unsigned tfx = t->trip_fuel_l > 0.0 ? (unsigned)(t->trip_fuel_l * 100.0 + 0.5) : 0u;
    if (tfx >= 1u && tfx <= 20000u) snprintf(tfuel, sizeof tfuel, "%.2f", (double)tfx / 100.0);
    char maf[24]="null";
    if (t->idle_maf_n) snprintf(maf,sizeof maf,"%.1f",t->idle_maf_sum/t->idle_maf_n);
    char inj_s[4][16] = {"null","null","null","null"};
    char inj_dev[16] = "null";
    double inj_mean[4] = {0,0,0,0};
    int inj_all = 1;
    for (int ci = 0; ci < 4; ++ci) {
        if (t->inj_n[ci] > 0) {
            inj_mean[ci] = t->inj_sum[ci] / t->inj_n[ci];
            snprintf(inj_s[ci], sizeof inj_s[ci], "%.2f", inj_mean[ci]);
        } else {
            inj_all = 0;
        }
    }
    if (inj_all) {
        double mn = inj_mean[0], mx = inj_mean[0];
        for (int ci = 1; ci < 4; ++ci) {
            if (inj_mean[ci] < mn) mn = inj_mean[ci];
            if (inj_mean[ci] > mx) mx = inj_mean[ci];
        }
        snprintf(inj_dev, sizeof inj_dev, "%.2f", mx - mn);
    }
    char oill[16]="null", mft[16]="null", rdev[16]="null", bdev[16]="null";
    char ibsv_s[16]="null", ibsa_s[16]="null", btmp_s[16]="null", alta_s[16]="null", egrp_s[16]="null";
    if (t->oil_level_n > 0) snprintf(oill, sizeof oill, "%.1f", t->oil_level_sum / t->oil_level_n);
    if (t->has_max_fuel_temp) snprintf(mft, sizeof mft, "%d", (int)(t->max_fuel_temp_c >= 0 ? t->max_fuel_temp_c + 0.5 : t->max_fuel_temp_c - 0.5));
    if (t->has_rail_dev) snprintf(rdev, sizeof rdev, "%d", (int)(t->rail_max_dev_bar + 0.5));
    if (t->has_boost_dev) snprintf(bdev, sizeof bdev, "%.2f", t->boost_max_dev_bar);
    if (t->ibs_v_n > 0) snprintf(ibsv_s, sizeof ibsv_s, "%.2f", t->ibs_v_sum / t->ibs_v_n);
    if (t->ibs_a_n > 0) snprintf(ibsa_s, sizeof ibsa_s, "%.1f", t->ibs_a_sum / t->ibs_a_n);
    if (t->batt_temp_n > 0) {
        double bm = t->batt_temp_sum / t->batt_temp_n;
        snprintf(btmp_s, sizeof btmp_s, "%d", (int)(bm >= 0 ? bm + 0.5 : bm - 0.5));
    }
    if (t->has_alt_max) snprintf(alta_s, sizeof alta_s, "%d", (int)(t->alt_max_a + 0.5));
    if (t->egr_n > 0) snprintf(egrp_s, sizeof egrp_s, "%.1f", t->egr_sum / t->egr_n);
    char ep_s[5][16] = {"null","null","null","null","null"};
    char et_s[5][16] = {"null","null","null","null","null"};
    if (t->has_egs_p) {
        for (int ci = 0; ci < 5; ++ci) snprintf(ep_s[ci], sizeof ep_s[ci], "%d", t->egs_p[ci]);
    }
    if (t->has_egs_t) {
        for (int ci = 0; ci < 5; ++ci) snprintf(et_s[ci], sizeof et_s[ci], "%d", t->egs_t[ci]);
    }
    return snprintf(buf, cap,
        "{\"tx_id\":\"%s\",\"scanned_at\":\"%s\",\"source\":\"nbt_most2_trip\",\"trip_finalized\":%d,"
        "\"idle_maf_kgh\":%s,\"scan_hex\":\"%s\",\"odometer_km\":%s,\"trip_fuel_l\":%s,\"battery_v\":%s,\"coolant_c\":%s,\"oil_c\":%s,"
        "\"inj_c1_mg\":%s,\"inj_c2_mg\":%s,\"inj_c3_mg\":%s,\"inj_c4_mg\":%s,\"inj_max_dev_mg\":%s,"
        "\"oil_level_mm\":%s,\"max_fuel_temp_c\":%s,\"rail_max_dev_bar\":%s,\"boost_max_dev_bar\":%s,"
        "\"ibs_v\":%s,\"ibs_current_a\":%s,\"batt_temp_c\":%s,\"alt_max_a\":%s,\"egr_pct\":%s,"
        "\"clutch_a_adapt_mbar\":%s,\"clutch_b_adapt_mbar\":%s,\"clutch_c_adapt_mbar\":%s,\"clutch_d_adapt_mbar\":%s,\"clutch_e_adapt_mbar\":%s,"
        "\"clutch_a_adapt_ms\":%s,\"clutch_b_adapt_ms\":%s,\"clutch_c_adapt_ms\":%s,\"clutch_d_adapt_ms\":%s,\"clutch_e_adapt_ms\":%s,"
        "\"intake_c\":%s,\"fuel_pct\":%s,\"boost_bar\":%s,\"atf_c\":%s,"
        "\"dpf_soot\":%s,\"dtc_codes\":\"%s\","
        "\"fuel_l\":%s,\"range_km\":%s,\"battery_soc_pct\":%s,"
        "\"ambient_temp_c\":%s,\"start_clt_c\":%s,\"warmup_to_75c_s\":%s,"
        "\"min_batt_v\":%s,\"max_clt_c\":%s,\"max_eoil_c\":%s,\"max_atf_c\":%s,"
        "\"diffp_idle_hpa\":%s,\"diffp_load_hpa\":%s,\"dpf_regen_interrupted\":%d,"
        "\"raw_json\":\"%s\",\"memo\":\"%s\","
        "\"samples\":%d,\"trip_km\":%d,\"trip_min\":%d,\"avg_cons_l100\":%s,"
        "\"cold_start\":%d,\"avg_batt_v\":%s,\"max_boost_bar\":%s,\"max_egt_c\":%s,"
        "\"dpf_soot_g\":%s,\"dpf_ash_g\":%s,\"dpf_dist_since_km\":%s,\"dpf_avg_regen_km\":%s}\n",
        tx, scanned, finalized ? 1 : 0, maf, codes, odo, tfuel,
        battv, lclt, leoil,
        inj_s[0], inj_s[1], inj_s[2], inj_s[3], inj_dev,
        oill, mft, rdev, bdev,
        ibsv_s, ibsa_s, btmp_s, alta_s, egrp_s,
        ep_s[0], ep_s[1], ep_s[2], ep_s[3], ep_s[4],
        et_s[0], et_s[1], et_s[2], et_s[3], et_s[4],
        liat, fuelp, bst, latf,
        soot, dtcs,
        fuel, rng, soc,
        amb, sclt, wup,
        minb, mclt, meoil, matf,
        di, dl, t->dpf_regen_interrupted,
        raw_esc, memo,
        t->samples, t->trip_km, t->trip_min, avgc,
        t->cold_start, avgb, mbst, megt,
        soot, ash, since, davg);
}

static inline int f11_trip_format_json(const struct f11_trip_stats *t, char *buf, size_t cap) {
    return f11_trip_format_json_ex(t, t ? t->finalized : 0, buf, cap);
}

struct f11_trip_file_entry {
    char name[96];
    time_t mtime;
};

static inline int f11_trip_entry_cmp(const void *a, const void *b) {
    const struct f11_trip_file_entry *ea = (const struct f11_trip_file_entry *)a;
    const struct f11_trip_file_entry *eb = (const struct f11_trip_file_entry *)b;
    if (ea->mtime < eb->mtime) return -1;
    if (ea->mtime > eb->mtime) return 1;
    return strcmp(ea->name, eb->name);
}

static inline void f11_trip_prune_pending(const char *dir_path, int max_files) {
    if (!dir_path || max_files <= 0) return;
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct f11_trip_file_entry entries[128];
    int count = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && count < 128) {
        size_t len = strlen(de->d_name);
        if (len < 6 || len >= sizeof(entries[0].name)) continue;
        if (strcmp(de->d_name + len - 5, ".json") != 0) continue;
        char full[256];
        int fn = snprintf(full, sizeof(full), "%s/%s", dir_path, de->d_name);
        if (fn <= 0 || fn >= (int)sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        strcpy(entries[count].name, de->d_name);
        entries[count].mtime = st.st_mtime;
        count++;
    }
    closedir(d);
    if (count <= max_files) return;
    qsort(entries, (size_t)count, sizeof(entries[0]), f11_trip_entry_cmp);
    int remove_n = count - max_files;
    for (int i = 0; i < remove_n; ++i) {
        char full[256];
        int fn = snprintf(full, sizeof(full), "%s/%s", dir_path, entries[i].name);
        if (fn > 0 && fn < (int)sizeof(full)) unlink(full);
    }
}

static inline int f11_trip_persist_pending_ex(struct f11_trip_stats *t,
                                              const char *pending_dir,
                                              long long now_ms, int pid,
                                              int max_files, int finalized) {
    if (!t || !pending_dir || !pending_dir[0]) return -1;
    /* Same-tx_id immutability guard: never downgrade an already-finalized trip. */
    if (t->finalized && !finalized) return 0;
    f11_trip_ensure_tx_id(t, now_ms, pid);
    char json[4096];
    int n = f11_trip_format_json_ex(t, finalized ? 1 : 0, json, sizeof(json));
    if (n <= 0 || n >= (int)sizeof(json)) return -2;
    char final_path[256], tmp_path[264];
    int pn = snprintf(final_path, sizeof(final_path), "%s/%s.json", pending_dir, t->tx_id);
    int tn = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", final_path);
    if (pn <= 0 || pn >= (int)sizeof(final_path) || tn <= 0 || tn >= (int)sizeof(tmp_path)) return -3;
    const int is_new_file = (access(final_path, F_OK) != 0);
    FILE *fp = fopen(tmp_path, "w");
    if (!fp) return -4;
    if (fputs(json, fp) == EOF || fclose(fp) != 0) {
        unlink(tmp_path);
        return -5;
    }
    if (rename(tmp_path, final_path) != 0) {
        unlink(tmp_path);
        return -6;
    }
    if (finalized) t->finalized = 1;
    /* Only scan/prune pending directory on new file creation or finalization (cuts flash/stat I/O). */
    if (is_new_file || finalized) {
        f11_trip_prune_pending(pending_dir, max_files);
    }
    return 0;
}

static inline int f11_trip_persist_pending(struct f11_trip_stats *t,
                                           const char *pending_dir,
                                           long long now_ms, int pid,
                                           int max_files) {
    return f11_trip_persist_pending_ex(t, pending_dir, now_ms, pid, max_files, 0);
}

static inline int f11_num(const char *json,const char *key,double *v) {
    const char *p=strstr(json,key);
    if (!p) return 0;
    p+=strlen(key);
    char *end;
    double x=strtod(p,&end);
    if (end==p || (*end!=',' && *end!='}') || !(x>=-10000000 && x<=10000000)) return 0;
    *v=x;
    return 1;
}

static inline int f11_most_panel(FILE *f,long long now,struct f11_sample *s) {
    char line[1200], *json;
    memset(s,0,sizeof *s);
    for (int i=0;i<3;++i) {
        if (!f11_read_row(f,now,i,line,sizeof line,&json)) return 0;
        if (!json) continue;
#define FIELD(key,dest) f11_num(json,"\"" key "\":",&(dest))
        if (i==0) {
            double active,req,blocked,since,avg;
            if (FIELD("dpf_soot",s->soot) && FIELD("dpf_ash",s->ash) &&
                FIELD("dpf_diffp",s->diffp) && FIELD("dpf_active",active) &&
                FIELD("dpf_req",req) && FIELD("dpf_blocked",blocked) &&
                FIELD("dpf_since_km",since) && FIELD("dpf_avg_km",avg) &&
                FIELD("egt_pre_dpf",s->egt) && (active==0 || active==1) && s->soot>=0) {
                s->diffp*=1000.0; // bar to hPa
                s->regen=(int)active; s->req=(int)req; s->blocked=(int)blocked;
                s->since=(int)since; s->avg=(int)avg; s->dpf=1;
            }
        } else if (i==1) {
            double mask;
            if (!FIELD("drive_mask",mask) || mask<0 || mask>511) continue;
            s->mask=(int)mask;
            s->extra_stamp=atoll(line);
            double km;
            if (FIELD("odometer_km",km)) s->odometer_km=km;
            s->has_maf=FIELD("maf_kgh",s->maf);
            s->has_rail=FIELD("rail_bar",s->rail);
            s->has_egr=FIELD("egr_cmd_pct",s->egr_cmd);
            s->has_fuel_lph=FIELD("fuel_lph",s->fuel_lph);
            {
                double ibsv, ibsa, alta, btmp, ftmp, rtgt;
                if (FIELD("ibs_v",ibsv) && ibsv>=8.0 && ibsv<=18.0) {
                    s->ibs_v=ibsv;
                    s->has_ibs_v=1;
                }
                if (FIELD("ibs_a",ibsa) && ibsa>=-200.0 && ibsa<=200.0) {
                    s->ibs_a=ibsa;
                    s->has_ibs_a=1;
                }
                if (FIELD("alt_a",alta) && alta>=0.0 && alta<=250.0) {
                    s->alt_a=alta;
                    s->has_alt_a=1;
                }
                if (FIELD("batt_temp_c",btmp) && btmp>=-40.0 && btmp<=90.0) {
                    s->batt_temp_c=btmp;
                    s->has_batt_temp=1;
                }
                if (FIELD("fuel_temp_c",ftmp) && ftmp>=-40.0 && ftmp<=120.0) {
                    s->fuel_temp_c=ftmp;
                    s->has_fuel_temp=1;
                }
                if (FIELD("rail_tgt_bar",rtgt) && rtgt>=0.0 && rtgt<=2500.0) {
                    s->rail_tgt_bar=rtgt;
                    s->has_rail_tgt=1;
                }
                {
                    double oilv;
                    if (FIELD("oil_level_mm",oilv) && oilv>0.0 && oilv<75.0) {
                        s->oil_level_mm=oilv;
                        s->has_oil_level=1;
                    }
                    double oila;
                    if (FIELD("oil_level_avg_mm",oila) && oila>0.0 && oila<75.0) {
                        s->oil_level_avg_mm=oila;
                        s->has_oil_level_avg=1;
                    }
                    double injm, btgt, vnt;
                    if (FIELD("inj_mg",injm) && injm>=0.0 && injm<=120.0) {
                        s->inj_mg=injm;
                        s->has_inj_mg=1;
                    }
                    if (FIELD("boost_tgt_bar",btgt) && btgt>=-0.5 && btgt<=3.5) {
                        s->boost_tgt_bar=btgt;
                        s->has_boost_tgt=1;
                    }
                    if (FIELD("turbo_vnt_pct",vnt) && vnt>=0.0 && vnt<=100.0) {
                        s->turbo_vnt_pct=vnt;
                        s->has_turbo_vnt=1;
                    }
                    double cv;
                    if (FIELD("inj_c1",cv) && cv>=-10.0 && cv<=10.0) { s->inj_c[0]=cv; s->has_inj[0]=1; }
                    if (FIELD("inj_c2",cv) && cv>=-10.0 && cv<=10.0) { s->inj_c[1]=cv; s->has_inj[1]=1; }
                    if (FIELD("inj_c3",cv) && cv>=-10.0 && cv<=10.0) { s->inj_c[2]=cv; s->has_inj[2]=1; }
                    if (FIELD("inj_c4",cv) && cv>=-10.0 && cv<=10.0) { s->inj_c[3]=cv; s->has_inj[3]=1; }
                    {
                        static const char *const kEpKeys[5] = {"\"ep0\":","\"ep1\":","\"ep2\":","\"ep3\":","\"ep4\":"};
                        static const char *const kEtKeys[5] = {"\"et0\":","\"et1\":","\"et2\":","\"et3\":","\"et4\":"};
                        int ep_ok = 1, et_ok = 1;
                        int ep_tmp[5], et_tmp[5];
                        for (int ci = 0; ci < 5; ++ci) {
                            double ev = 0.0;
                            if (f11_num(json, kEpKeys[ci], &ev) && ev >= -1000.0 && ev <= 1000.0 && floor(ev) == ev) {
                                ep_tmp[ci] = (int)ev;
                            } else {
                                ep_ok = 0;
                            }
                            if (f11_num(json, kEtKeys[ci], &ev) && ev >= -200.0 && ev <= 200.0 && floor(ev) == ev) {
                                et_tmp[ci] = (int)ev;
                            } else {
                                et_ok = 0;
                            }
                        }
                        if (ep_ok) {
                            s->has_egs_p = 1;
                            for (int ci = 0; ci < 5; ++ci) s->egs_p[ci] = ep_tmp[ci];
                        }
                        if (et_ok) {
                            s->has_egs_t = 1;
                            for (int ci = 0; ci < 5; ++ci) s->egs_t[ci] = et_tmp[ci];
                        }
                    }
                }
            }
            if (!FIELD("rpm",s->rpm)) s->mask &= ~1;
            if (!FIELD("boost",s->boost)) s->mask &= ~6;
            if (!FIELD("intake",s->iat)) s->mask &= ~8;
            if (!FIELD("accel",s->accel)) s->mask &= ~16;
            if (!FIELD("coolant",s->clt)) s->mask &= ~32;
            if (!FIELD("batt_v",s->batt)) s->mask &= ~64;
            if (!FIELD("trans_oil",s->atf)) s->mask &= ~128;
            if ((s->mask&256) && !(FIELD("engine_oil",s->eoil) &&
                FIELD("eng_trq",s->eng_trq) && FIELD("egt_pre_dpf",s->egt))) s->mask &= ~256;
            s->has_post_ic = (s->mask&256) && FIELD("post_ic",s->post_ic);
        } else {
            double valid;
            s->xdrv_ok=FIELD("xdrv_ok",valid) && valid==1 && FIELD("xdrv_f",s->xdrv_f);
        }
#undef FIELD
    }
    return s->mask || s->xdrv_ok || s->dpf;
}

struct f11_extra_cache {
    struct f11_sample data;
    long long ts_rail, ts_maf, ts_egr;
    long long ts_ibs_v, ts_ibs_a, ts_alt_a, ts_batt_temp, ts_fuel_temp;
    long long ts_rail_tgt, ts_oil_level, ts_oil_level_avg;
    long long ts_inj_mg, ts_boost_tgt, ts_turbo_vnt;
    long long ts_inj[4];
    long long ts_egs_p, ts_egs_t;
};

static inline void f11_extra_merge(struct f11_extra_cache *c,
                                   const struct f11_sample *v, long long now) {
    if (!c || !v || now <= 0) return;
    if (v->has_rail) { c->data.rail = v->rail; c->ts_rail = now; }
    if (v->has_maf) { c->data.maf = v->maf; c->ts_maf = now; }
    if (v->has_egr) { c->data.egr_cmd = v->egr_cmd; c->ts_egr = now; }
    if (v->has_ibs_v) { c->data.ibs_v = v->ibs_v; c->ts_ibs_v = now; }
    if (v->has_ibs_a) { c->data.ibs_a = v->ibs_a; c->ts_ibs_a = now; }
    if (v->has_alt_a) { c->data.alt_a = v->alt_a; c->ts_alt_a = now; }
    if (v->has_batt_temp) { c->data.batt_temp_c = v->batt_temp_c; c->ts_batt_temp = now; }
    if (v->has_fuel_temp) { c->data.fuel_temp_c = v->fuel_temp_c; c->ts_fuel_temp = now; }
    if (v->has_rail_tgt) { c->data.rail_tgt_bar = v->rail_tgt_bar; c->ts_rail_tgt = now; }
    if (v->has_oil_level) { c->data.oil_level_mm = v->oil_level_mm; c->ts_oil_level = now; }
    if (v->has_oil_level_avg) { c->data.oil_level_avg_mm = v->oil_level_avg_mm; c->ts_oil_level_avg = now; }
    if (v->has_inj_mg) { c->data.inj_mg = v->inj_mg; c->ts_inj_mg = now; }
    if (v->has_boost_tgt) { c->data.boost_tgt_bar = v->boost_tgt_bar; c->ts_boost_tgt = now; }
    if (v->has_turbo_vnt) { c->data.turbo_vnt_pct = v->turbo_vnt_pct; c->ts_turbo_vnt = now; }
    for (int ci = 0; ci < 4; ++ci) {
        if (v->has_inj[ci]) { c->data.inj_c[ci] = v->inj_c[ci]; c->ts_inj[ci] = now; }
    }
    if (v->has_egs_p) {
        for (int ci = 0; ci < 5; ++ci) c->data.egs_p[ci] = v->egs_p[ci];
        c->ts_egs_p = now;
    }
    if (v->has_egs_t) {
        for (int ci = 0; ci < 5; ++ci) c->data.egs_t[ci] = v->egs_t[ci];
        c->ts_egs_t = now;
    }
}

static inline void f11_extra_apply(const struct f11_extra_cache *c,
                                   struct f11_sample *v, long long now, long long ttl_ms) {
    if (!c || !v || now <= 0 || ttl_ms <= 0) return;
#define F11_APPLY_FIELD(ts, has_f, val_f) \
    if ((ts) > 0 && now >= (ts) && now - (ts) < ttl_ms) { v->has_f = 1; v->val_f = c->data.val_f; }
    F11_APPLY_FIELD(c->ts_rail, has_rail, rail)
    F11_APPLY_FIELD(c->ts_maf, has_maf, maf)
    F11_APPLY_FIELD(c->ts_egr, has_egr, egr_cmd)
    F11_APPLY_FIELD(c->ts_ibs_v, has_ibs_v, ibs_v)
    F11_APPLY_FIELD(c->ts_ibs_a, has_ibs_a, ibs_a)
    F11_APPLY_FIELD(c->ts_alt_a, has_alt_a, alt_a)
    F11_APPLY_FIELD(c->ts_batt_temp, has_batt_temp, batt_temp_c)
    F11_APPLY_FIELD(c->ts_fuel_temp, has_fuel_temp, fuel_temp_c)
    F11_APPLY_FIELD(c->ts_rail_tgt, has_rail_tgt, rail_tgt_bar)
    F11_APPLY_FIELD(c->ts_oil_level, has_oil_level, oil_level_mm)
    F11_APPLY_FIELD(c->ts_oil_level_avg, has_oil_level_avg, oil_level_avg_mm)
    F11_APPLY_FIELD(c->ts_inj_mg, has_inj_mg, inj_mg)
    F11_APPLY_FIELD(c->ts_boost_tgt, has_boost_tgt, boost_tgt_bar)
    F11_APPLY_FIELD(c->ts_turbo_vnt, has_turbo_vnt, turbo_vnt_pct)
    for (int ci = 0; ci < 4; ++ci) {
        F11_APPLY_FIELD(c->ts_inj[ci], has_inj[ci], inj_c[ci])
    }
    if (c->ts_egs_p > 0 && now >= c->ts_egs_p && now - c->ts_egs_p < ttl_ms) {
        v->has_egs_p = 1;
        for (int ci = 0; ci < 5; ++ci) v->egs_p[ci] = c->data.egs_p[ci];
    }
    if (c->ts_egs_t > 0 && now >= c->ts_egs_t && now - c->ts_egs_t < ttl_ms) {
        v->has_egs_t = 1;
        for (int ci = 0; ci < 5; ++ci) v->egs_t[ci] = c->data.egs_t[ci];
    }
#undef F11_APPLY_FIELD
}

struct f11_live_hold {
    struct f11_sample dpf_data, drive_data, xdrv_data;
    long long dpf_ms, xdrv_ms;
    long long drive_bit_ms[9]; // 0:rpm(1), 1:boost(6), 2:iat(8), 3:accel(16), 4:clt(32), 5:batt(64), 6:atf(128), 7:eoil/trq/egt/post_ic(256)
};

static inline int f11_live_hold_update(struct f11_live_hold *h,
                                       struct f11_sample *v,
                                       long long now,
                                       long long ttl_ms) {
    if (!h || !v || now <= 0 || ttl_ms <= 0) return v ? (v->mask || v->dpf || v->xdrv_ok) : 0;

    /* DPF group */
    if (v->dpf) {
        h->dpf_data.soot = v->soot;
        h->dpf_data.ash = v->ash;
        h->dpf_data.diffp = v->diffp;
        h->dpf_data.regen = v->regen;
        h->dpf_data.req = v->req;
        h->dpf_data.blocked = v->blocked;
        h->dpf_data.since = v->since;
        h->dpf_data.avg = v->avg;
        h->dpf_data.egt = v->egt;
        h->dpf_ms = now;
    } else if (h->dpf_ms > 0 && now >= h->dpf_ms && now - h->dpf_ms < ttl_ms) {
        v->dpf = 1;
        v->soot = h->dpf_data.soot;
        v->ash = h->dpf_data.ash;
        v->diffp = h->dpf_data.diffp;
        v->regen = h->dpf_data.regen;
        v->req = h->dpf_data.req;
        v->blocked = h->dpf_data.blocked;
        v->since = h->dpf_data.since;
        v->avg = h->dpf_data.avg;
        if (!(v->mask & 256)) v->egt = h->dpf_data.egt;
    }

    /* Drive group (per-bit) */
#define F11_HOLD_DRIVE(idx, bitmask, assign_save, assign_load) \
    if ((v->mask & (bitmask)) == (bitmask)) { assign_save; h->drive_bit_ms[idx] = now; } \
    else if (h->drive_bit_ms[idx] > 0 && now >= h->drive_bit_ms[idx] && now - h->drive_bit_ms[idx] < ttl_ms) { \
        assign_load; v->mask |= (bitmask); \
    }
    F11_HOLD_DRIVE(0, 1,   h->drive_data.rpm = v->rpm,       v->rpm = h->drive_data.rpm)
    F11_HOLD_DRIVE(1, 6,   h->drive_data.boost = v->boost,   v->boost = h->drive_data.boost)
    F11_HOLD_DRIVE(2, 8,   h->drive_data.iat = v->iat,       v->iat = h->drive_data.iat)
    F11_HOLD_DRIVE(3, 16,  h->drive_data.accel = v->accel,   v->accel = h->drive_data.accel)
    F11_HOLD_DRIVE(4, 32,  h->drive_data.clt = v->clt,       v->clt = h->drive_data.clt)
    F11_HOLD_DRIVE(5, 64,  h->drive_data.batt = v->batt,     v->batt = h->drive_data.batt)
    F11_HOLD_DRIVE(6, 128, h->drive_data.atf = v->atf,       v->atf = h->drive_data.atf)
    F11_HOLD_DRIVE(7, 256,
        { h->drive_data.eoil = v->eoil; h->drive_data.eng_trq = v->eng_trq;
          h->drive_data.egt = v->egt; h->drive_data.has_post_ic = v->has_post_ic;
          h->drive_data.post_ic = v->post_ic; },
        { v->eoil = h->drive_data.eoil; v->eng_trq = h->drive_data.eng_trq;
          v->egt = h->drive_data.egt; v->has_post_ic = h->drive_data.has_post_ic;
          v->post_ic = h->drive_data.post_ic; })
#undef F11_HOLD_DRIVE

    /* xDrive group */
    if (v->xdrv_ok) {
        h->xdrv_data.xdrv_f = v->xdrv_f;
        h->xdrv_ms = now;
    } else if (h->xdrv_ms > 0 && now >= h->xdrv_ms && now - h->xdrv_ms < ttl_ms) {
        v->xdrv_ok = 1;
        v->xdrv_f = h->xdrv_data.xdrv_f;
    }

    return (v->mask || v->dpf || v->xdrv_ok) ? 1 : 0;
}
#endif
