#ifndef F11_FAV_HPP
#define F11_FAV_HPP
#include <stdio.h>
#include <unistd.h>
#include <time.h>
#include "idrive/pdc_state.hpp"

#ifndef F11_FAV_DIR
#define F11_FAV_DIR "/fs/ram3/"
#endif
namespace f11fav {
static const char* const input = F11_FAV_DIR "f11-fav-key";
static const char* const monitor = F11_FAV_DIR "f11-fav-drive";
static const char* const qr = F11_FAV_DIR "f11-fav-qr";
static inline long long now() {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return -1;
    return (long long)t.tv_sec*1000+t.tv_nsec/1000000;
}
static inline int number(const char* path) {
    FILE* f=fopen(path,"r");
    if (!f) return -1;
    char buf[128]={};
    int value=fgets(buf,sizeof buf,f) ? carNumber(buf) : -1;
    fclose(f);
    return value;
}
static inline bool clearToOpen() {
    int gear=number(F11_FAV_DIR "nbt-aa-gear");
    int pdc=number(F11_FAV_DIR "nbt-aa-pdc");
    return gear>=0 && gear!=kGearReverse && pdc==2;
}
static inline void cancel() {
    unlink(input);
    unlink(monitor);
    unlink(qr);
}
// Single producer per path. Rename publishes the whole request at once.
static inline bool publish(const char* path,int key,long long stamp) {
    if ((key!=4 && key!=5) || stamp<0) return false;
    char tmp[128];
    snprintf(tmp,sizeof tmp,"%s.tmp",path);
    FILE* f=fopen(tmp,"w");
    if (!f) return false;
    bool ok=fprintf(f,"%d %lld\n",key,stamp)>0;
    if (fclose(f) || !ok || rename(tmp,path)) { unlink(tmp); return false; }
    return true;
}
static inline int take(const char* path,long long at,long long& stamp) {
    if (access(path,F_OK)) return 0;
    char claimed[128];
    snprintf(claimed,sizeof claimed,"%s.read",path);
    if (rename(path,claimed)) return 0;
    FILE* f=fopen(claimed,"r");
    int key=0;
    if (f) {
        if (fscanf(f,"%d %lld",&key,&stamp)!=2) key=0;
        fclose(f);
    }
    unlink(claimed);
    if ((key!=4 && key!=5) || stamp<0 || at<stamp || at-stamp>900) return 0;
    return key;
}
static inline bool route(long long at,bool blocked) {
    long long stamp=0;
    int key=take(input,at,stamp);
    if (!key || blocked || !clearToOpen()) return false;
    return publish(key==4 ? monitor : qr,key,stamp);
}
static inline bool requested(int key,long long at) {
    long long stamp=0;
    return take(key==4 ? monitor : qr,at,stamp)==key && clearToOpen();
}
}
#endif
