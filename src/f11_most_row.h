#ifndef F11_MOST_ROW_H
#define F11_MOST_ROW_H
#include <stdio.h>
#include <string.h>

// Shared by the C AA decoder and C++ iDrive plugins. A missing or expired
// group is not a framing error and must not hide the other two groups.
static inline int f11_read_row(FILE *f, long long now, int i, char *line, size_t cap, char **out) {
    const int ttl[] = {20000,12000,8000};
    const char* keys[] = {"\"dpf_soot\":","\"drive_mask\":","\"xdrv_ok\":"};
    long long stamp;
    *out=NULL;
    if (i<0 || i>=3 || !fgets(line,cap,f) || sscanf(line,"%lld",&stamp)!=1) return 0;
    char *json=strchr(line,' ');
    if (!json || *++json!='{') return 0;
    size_t len=strlen(json);
    if (len<3 || json[len-2]!='}' || json[len-1]!='\n') return 0;
    if (stamp>0 && stamp<=now && now-stamp<ttl[i] && strstr(json,keys[i]) &&
        !strncmp(json,"{\"connected\":1,",15)) *out=json;
    return 1;
}
#endif
