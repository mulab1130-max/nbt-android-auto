#ifndef F11_MOST_SNAPSHOT_HPP
#define F11_MOST_SNAPSHOT_HPP
#include "../../f11_most_row.h"
#include <string.h>

// Local RAM format: three timestamped JSON lines, oldest sample time per
// group. Never let a fresh VTG response extend DPF or powertrain validity.
inline bool readMostRows(FILE* f, long long now, char* out, size_t cap, int mode) {
    char line[1200];
    size_t used = 1;
    if (cap < 3) return false;
    out[0]='{';
    for (int i=0;i<3;++i) {
        char* json;
        if (!f11_read_row(f,now,i,line,sizeof line,&json)) return false;
        if (!json) continue;
        size_t len=strlen(json);
        if ((mode==1 && i!=0) || (mode==3 && i!=1) || (mode==4 && i==0)) continue;
        const char prefix[] = "{\"connected\":1,";
        if (strncmp(json,prefix,sizeof prefix-1) || used+len>=cap) return false;
        size_t skip = used>1 ? sizeof prefix-1 : 1;
        if (used>1) out[used++]=',';
        memcpy(out+used,json+skip,len-2-skip);
        used+=len-2-skip;
    }
    out[used++]='}';
    out[used]=0;
    return true;
}
#endif
