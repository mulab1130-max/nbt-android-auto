#ifndef F11_PANEL_H
#define F11_PANEL_H
#include "../../f11_most_row.h"
#include <stdlib.h>
#include <math.h>

#define F11_LIVE "/fs/ram3/f11-most-live"
#define F11_HSFZ "/fs/ram3/nbt-f11-diag-overlay"

// On this F11 the observed CDS sequence is 3,5,2,5,6,...,12.
static inline const char *f11_gear(int code) {
    static const char *const gears[]={"--","N","R","P","D","D1","D2","D3","D4","D5","D6","D7","D8"};
    if (code==15) return "P";
    return code>=0 && code<=12 ? gears[code] : "--";
}

struct f11_sample {
    double rpm,boost,clt,atf,eoil,egt,batt,eng_trq,xdrv_f,soot,ash,diffp;
    int mask,dpf,xdrv_ok,regen,req,blocked,since,avg;
};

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
    char line[600], *json;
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
                FIELD("egt_pre_dpf",s->egt)) {
                s->diffp*=1000.0; // bar to hPa
                s->regen=(int)active; s->req=(int)req; s->blocked=(int)blocked;
                s->since=(int)since; s->avg=(int)avg; s->dpf=1;
            }
        } else if (i==1) {
            double mask;
            if (!FIELD("drive_mask",mask) || mask<0 || mask>511) continue;
            s->mask=(int)mask;
            if (!FIELD("rpm",s->rpm)) s->mask &= ~1;
            if (!FIELD("boost",s->boost)) s->mask &= ~6;
            if (!FIELD("coolant",s->clt)) s->mask &= ~32;
            if (!FIELD("batt_v",s->batt)) s->mask &= ~64;
            if (!FIELD("trans_oil",s->atf)) s->mask &= ~128;
            if ((s->mask&256) && !(FIELD("engine_oil",s->eoil) &&
                FIELD("eng_trq",s->eng_trq) && FIELD("egt_pre_dpf",s->egt))) s->mask &= ~256;
        } else {
            double valid;
            s->xdrv_ok=FIELD("xdrv_ok",valid) && valid==1 && FIELD("xdrv_f",s->xdrv_f);
        }
#undef FIELD
    }
    return s->mask || s->xdrv_ok || s->dpf;
}
#endif
