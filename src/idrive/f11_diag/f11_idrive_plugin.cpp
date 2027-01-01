// BMW F11 525d (N47D20D) Native iDrive VehicleInformation Plugin
// Compiled 4 times with -DF11_PLUGIN_MODE=1|2|3|4:
//   1 = NbtF11Dpf    ("DPF 진단 및 재생")
//   2 = NbtF11Dtc    ("고장코드 확인")
//   3 = NbtF11Drive  ("구동계정보")
//   4 = NbtF11Xdrive ("xDrive 구동력")
//
// Talks to nbt_diagd_x86 over localhost UDP 127.0.0.1:19850.
// Built with -fno-exceptions -fno-rtti against libAppFramework.A.so & libCoreFramework.A.so.

#ifndef F11_PLUGIN_MODE
#define F11_PLUGIN_MODE 1
#endif

#include "../nbt_image_abi.hpp"
#include "../../f11_fav.hpp"
#if F11_PLUGIN_MODE == 1 || F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
#include "f11_cluster_png.hpp"
#include "f11_most_snapshot.hpp"
#elif F11_PLUGIN_MODE == 2
#include "f11_cluster_png.hpp"
#include "f11_qr_trip.hpp"
#endif
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <time.h>
#include <new>

namespace bmw {
class IDispatcher;
class Bundle;
class Parcel {
public:
    Parcel(bool);
    bool readBool(bool&) const;
    unsigned size() const;
    const unsigned char* getRawData() const;
private:
    uint32_t storage_[5];
};
template<class R, class A1, class A2, class A3, class A4> struct Delegate {
    void* object;
    R (*stub)(void*, A1);
};
typedef Delegate<bool, const Parcel&, void, void, void> ActionDelegate;
class TextID {
public:
    explicit TextID(unsigned id);
private:
    uint32_t storage_[4];
};
class PluginApp {
public:
    PluginApp(IDispatcher&, BasicString<char>, const Bundle&, const Bundle&);
    ~PluginApp();
    void post(Runnable*, unsigned);
    void triggerEvent(unsigned);
    void updateModel(unsigned, const TextID&);
    void updateModel(unsigned, int);
    void updateModel(unsigned, bool);
    void updateModel(unsigned, const char*);
    void updateModel(unsigned, const Image&);
    void addHandler(unsigned, unsigned, const ActionDelegate&);
    void addHandler(unsigned, const ActionDelegate&);
    bool start();
    void stop();
private:
    uint32_t opaque_[1024];
};
} // namespace bmw

struct PluginAppInfo {
    unsigned short major, minor;
    const char* name;
    const char* vendor;
    void* (*create)(void*, const char*, const void*, const void*);
    void (*destroy)(void*);
};

namespace {

#if F11_PLUGIN_MODE == 1
const char* const kPluginName = "NbtF11Dpf";
const unsigned kPollMs = 1000;
#elif F11_PLUGIN_MODE == 2
const char* const kPluginName = "NbtF11Dtc";
const unsigned kPollMs = 1000;
#elif F11_PLUGIN_MODE == 3
const char* const kPluginName = "NbtF11Drive";
const unsigned kPollMs = 500;
#else
const char* const kPluginName = "NbtF11Xdrive";
const unsigned kPollMs = 500;
#endif

// Shared XML IDs across all 3 plugins
const unsigned kStateMain = 10;
const unsigned kStateConfirm = 20;
#if F11_PLUGIN_MODE == 2
const unsigned kStateQr = 30;
const unsigned kActQrOpen = 206;
const unsigned kActQrPauseNext = 208;
const unsigned kActQrClearCompleted = 211;
const unsigned kModelQrImage = 315;
const unsigned kQrCycleMs = 800;
#endif
const unsigned kActRun1 = 201;      // Mode 1: confirm regen, Mode 2: scan DTC
const unsigned kActRun2 = 202;      // Mode 2: confirm clear DTC
const unsigned kActConfirmYes = 211;
const unsigned kActConfirmNo = 212;
const unsigned kModelLineBase = 301; // 301..312 (up to 12 raDataModel lines; 301=image, 302=summary in Mode 3)
const int kNumLines = 12;

const uint16_t kDaemonPort = 19850;

// ---- Lightweight UDP RPC to nbt_diagd_x86 (127.0.0.1:19850) ----
int udpRpc(const char* req, char* resp, size_t respLen, int timeoutMs) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    dst.sin_port = htons(kDaemonPort);

    ssize_t sent = sendto(fd, req, strlen(req), 0, (struct sockaddr*)&dst, sizeof(dst));
    if (sent <= 0) {
        close(fd);
        return -2;
    }

    fd_set rfds;
    struct timeval tv;
    FD_ZERO(&rfds);
    FD_SET(fd, &rfds);
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;

    int sel = select(fd + 1, &rfds, NULL, NULL, &tv);
    if (sel <= 0) {
        close(fd);
        return -3;
    }

    ssize_t n = recvfrom(fd, resp, respLen - 1, 0, NULL, NULL);
    close(fd);
    if (n <= 0) return -4;
    resp[n] = '\0';
    return (int)n;
}

// ---- Minimal JSON field extractors ----
bool jsonNum(const char* js, const char* key, double* out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char* p = strstr(js, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') ++p;
    char* end = NULL;
    double v = strtod(p, &end);
    if (end == p) return false;
    *out = v;
    return true;
}

bool jsonStr(const char* js, const char* key, char* out, size_t outLen) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char* p = strstr(js, pat);
    if (!p) return false;
    p += strlen(pat);
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < outLen) {
        if (*p == '\\' && p[1]) ++p;
        out[i++] = *p++;
    }
    out[i] = '\0';
    return true;
}

struct F11App;

struct PollTask : bmw::Runnable {
    F11App* app;
    bool active;
    PollTask() : app(NULL), active(false) {}
    void run();
};

#if F11_PLUGIN_MODE == 1 || F11_PLUGIN_MODE == 2 || F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
static uint8_t g_clusterPngBuf[f11viz::MAX_PNG_BYTES];
#endif
#if F11_PLUGIN_MODE == 2
struct QrTimerTask : bmw::Runnable {
    F11App* app;
    bool active;
    QrTimerTask() : app(NULL), active(false) {}
    void run();
};
static f11qr::QrBatch g_qrBatch;
#endif

static long long f11MonoMs() {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
    }
    return 0;
}

struct F11App {
#if F11_PLUGIN_MODE == 3
    int tab;
    bool inPreview;
    int previewTab;
    int lastPreviewTab;
    bool toolbarFocused;
    long long lastChildLeaveMs;
    char lastPreviewDtc[96];
    f11viz::MonitorData lastMonitor;
    long long extraUntil[28];
    double extra[28];
    bool extraValid[28];
    bool extraFresh(int i, long long now) const { return extraValid[i] && now < extraUntil[i]; }
#endif
    bmw::PluginApp* plugin;
    PollTask poll;
    pthread_mutex_t mx;
    char lines[kNumLines][96];
    char shown[kNumLines][96];
    char statusLine[96];
    char regenStatus[96];
#if F11_PLUGIN_MODE == 1
    f11viz::DpfTelemetry dpfViz;
    f11viz::DpfTelemetry lastDpfViz;
    bool hasLastViz;
    bool vizDirty;
#elif F11_PLUGIN_MODE == 2
    QrTimerTask qrTimer;
    bool qrFocused;
    bool qrPaused;
    int qrPage;
    long long qrLastBuildMs;
#elif F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
    f11viz::Telemetry viz;
    f11viz::Telemetry lastViz;
#if F11_PLUGIN_MODE == 4
    int lockedSelection;
#endif
    bool hasLastViz;
    bool vizDirty;
#endif
    bool mostSnapshot;
    int missCount;
    bool focused;
    bool stopping;
    bool cmdBusy;

    F11App() : plugin(NULL),
#if F11_PLUGIN_MODE == 1 || F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
               hasLastViz(false), vizDirty(true),
#elif F11_PLUGIN_MODE == 2
               qrFocused(false), qrPaused(false), qrPage(0), qrLastBuildMs(0),
#endif
               mostSnapshot(false), missCount(0), focused(false), stopping(false), cmdBusy(false) {
#if F11_PLUGIN_MODE == 3
        tab=0;
        inPreview=false;
        previewTab=0;
        lastPreviewTab=-1;
        toolbarFocused=false;
        lastChildLeaveMs=0;
        lastPreviewDtc[0]='\0';
        memset(extraUntil,0,sizeof extraUntil);
        memset(&lastMonitor,0,sizeof lastMonitor);
        memset(extraValid,0,sizeof extraValid);
        memset(extra,0,sizeof extra);
#endif
        pthread_mutex_init(&mx, NULL);
        for (int i = 0; i < kNumLines; ++i) {
            lines[i][0] = '\0';
            shown[i][0] = '\0';
        }
        regenStatus[0] = statusLine[0] = '\0';
#if F11_PLUGIN_MODE == 1
        memset(&dpfViz, 0, sizeof(dpfViz));
        memset(&lastDpfViz, 0, sizeof(lastDpfViz));
#elif F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
        memset(&viz, 0, sizeof(viz));
        memset(&lastViz, 0, sizeof(lastViz));
#if F11_PLUGIN_MODE == 4
        lockedSelection = 0;
#endif
#endif
        poll.app = this;
#if F11_PLUGIN_MODE == 2
        qrTimer.app = this;
#endif
    }

    ~F11App() {
        pthread_mutex_destroy(&mx);
    }

    void setRegenLocked(const char* text) {
        snprintf(regenStatus,sizeof regenStatus,"%s",text);
    }
    void setLineLocked(int idx, const char* text) {
        if (idx < 0 || idx >= kNumLines) return;
        strncpy(lines[idx], text ? text : "", sizeof(lines[idx]) - 1);
        lines[idx][sizeof(lines[idx]) - 1] = '\0';
    }

#if F11_PLUGIN_MODE == 3
    void pushMonitor() {
        const int activeTab = inPreview ? previewTab : tab;
        if (!inPreview && activeTab==6) {
            char copy[kNumLines][96];
            pthread_mutex_lock(&mx);
            memcpy(copy,lines,sizeof copy);
            pthread_mutex_unlock(&mx);
            for (int j=0;j<kNumLines;++j)
                if (strcmp(shown[j],copy[j])) {
                    plugin->updateModel(320+j,copy[j]);
                    strcpy(shown[j],copy[j]);
                }
            return;
        }
        f11viz::MonitorData m;
        memset(&m,0,sizeof m);
        m.drive=viz;
        char buf[4096];
        timespec ts;
        if (clock_gettime(CLOCK_MONOTONIC,&ts)) return;
        long long now=ts.tv_sec*1000LL+ts.tv_nsec/1000000;
        FILE* fp=fopen("/fs/ram3/f11-most-live","r");
        if (fp) {
            if ((activeTab==2 || activeTab==7) && readMostRows(fp,now,buf,sizeof buf,1)) {
                f11viz::DpfTelemetry& d=m.dpf;
                double x;
                d.connected=jsonNum(buf,"dpf_soot",&x);
                if (d.connected) d.soot_g=x;
                if (jsonNum(buf,"dpf_ash",&x)) d.ash_g=x;
                if (jsonNum(buf,"dpf_diffp",&x)) d.diffp_bar=x;
                if (jsonNum(buf,"dpf_active",&x)) d.regen_active=x>0;
                if (jsonNum(buf,"dpf_req",&x)) d.regen_req=x>0;
                if (jsonNum(buf,"dpf_blocked",&x)) d.regen_blocked=x>0;
                if (jsonNum(buf,"dpf_avg_km",&x)) d.avg_km=x;
                if (jsonNum(buf,"dpf_since_km",&x)) d.since_km=x;
                if (jsonNum(buf,"dpf_time_s",&x)) d.time_s=x;
                if (jsonNum(buf,"egt_pre_dpf",&x)) d.egt_c=x;
                d.coolant_c=viz.coolant_c;
                pthread_mutex_lock(&mx);
                strncpy(d.status_msg,regenStatus,sizeof(d.status_msg)-1);
                pthread_mutex_unlock(&mx);
            }
            fclose(fp);
        }
        if (activeTab==3 && viz.connected) {
            m.railOk=extraFresh(0,now); m.rail=extra[0];
            m.mafOk=extraFresh(1,now); m.maf=extra[1];
            m.egrOk=extraFresh(2,now); m.egr=extra[2];
            m.railTgtOk=extraFresh(7,now); m.railTgt=extra[7];
            for (int ci=0; ci<4; ++ci) { m.injOk[ci]=extraFresh(8+ci,now); m.inj[ci]=extra[8+ci]; }
            m.injMgOk=extraFresh(12,now); m.injMg=extra[12];
            m.boostTgtOk=extraFresh(13,now); m.boostTgt=extra[13];
            m.turboVntOk=extraFresh(14,now); m.turboVnt=extra[14];
        }
        if (activeTab==4 && viz.connected) {
            bool allP=true, allT=true;
            for (int ci=0; ci<5; ++ci) {
                if (!extraFresh(17+ci,now)) allP=false;
                if (!extraFresh(22+ci,now)) allT=false;
                m.egsP[ci]=(int)extra[17+ci];
                m.egsT[ci]=(int)extra[22+ci];
            }
            m.egsPOk=allP;
            m.egsTOk=allT;
        }
        if (activeTab==5 && viz.connected) {
            m.ibsVOk=extraFresh(3,now); m.ibsV=extra[3];
            m.ibsAOk=extraFresh(27,now); m.ibsA=extra[27];
            m.altAOk=extraFresh(4,now); m.altA=extra[4];
            m.battTempOk=extraFresh(5,now); m.battTemp=extra[5];
        }
        if (activeTab==5 || activeTab==7) {
            fp=fopen("/fs/ram3/f11-trip-summary.json","r");
            if (fp) {
                size_t n=fread(buf,1,sizeof(buf)-1,fp);
                fclose(fp);
                buf[n]=0;
                m.minOk=jsonNum(buf,"min_batt_v",&m.minV);
                m.ambientOk=jsonNum(buf,"ambient_temp_c",&m.ambient);
                m.idleOk=jsonNum(buf,"diffp_idle_hpa",&m.idleP);
                m.loadOk=jsonNum(buf,"diffp_load_hpa",&m.loadP);
            }
        }
        if (inPreview) {
            char dtcHeadline[96];
            dtcHeadline[0] = '\0';
            if (activeTab==6) {
                pthread_mutex_lock(&mx);
                strncpy(dtcHeadline, lines[0], sizeof(dtcHeadline)-1);
                dtcHeadline[sizeof(dtcHeadline)-1] = '\0';
                pthread_mutex_unlock(&mx);
            }
            if (hasLastViz && lastPreviewTab==activeTab && !memcmp(&m,&lastMonitor,sizeof m) &&
                (activeTab!=6 || !strcmp(dtcHeadline, lastPreviewDtc))) return;
            size_t n=f11viz::renderMonitorPreview(activeTab,m,dtcHeadline,g_clusterPngBuf,sizeof g_clusterPngBuf);
            if (n) {
                bmw::Image img(g_clusterPngBuf,(unsigned)n);
                plugin->updateModel(300,img);
                lastMonitor=m;
                lastPreviewTab=activeTab;
                if (activeTab==6) {
                    strncpy(lastPreviewDtc, dtcHeadline, sizeof(lastPreviewDtc)-1);
                    lastPreviewDtc[sizeof(lastPreviewDtc)-1] = '\0';
                }
                hasLastViz=true;
            }
            return;
        }
        if (hasLastViz && !memcmp(&m,&lastMonitor,sizeof m)) return;
        size_t n=f11viz::renderMonitor(activeTab,m,g_clusterPngBuf,sizeof g_clusterPngBuf);
        if (n) {
            bmw::Image img(g_clusterPngBuf,(unsigned)n);
            plugin->updateModel(301+activeTab,img);
            lastMonitor=m;
            hasLastViz=true;
        }
    }
#endif

    void pushToHmi() {
        if (!plugin || stopping) return;
#if F11_PLUGIN_MODE == 3
        pushMonitor();
#elif F11_PLUGIN_MODE == 1
        f11viz::DpfTelemetry dcopy;
        bool same = false;
        pthread_mutex_lock(&mx);
        strncpy(dpfViz.status_msg, statusLine, sizeof(dpfViz.status_msg) - 1);
        dpfViz.status_msg[sizeof(dpfViz.status_msg) - 1] = '\0';
        dcopy = dpfViz;
        if (hasLastViz && memcmp(&dcopy, &lastDpfViz, sizeof(dcopy)) == 0) {
            same = true;
        } else {
            lastDpfViz = dcopy;
            hasLastViz = true;
        }
        vizDirty = false;
        pthread_mutex_unlock(&mx);
        if (same) return;
        size_t pngLen = f11viz::renderDpfPng(dcopy, g_clusterPngBuf, sizeof(g_clusterPngBuf));
        if (pngLen > 0) {
            bmw::Image img(g_clusterPngBuf, (unsigned)pngLen);
            plugin->updateModel(kModelLineBase, img);
        }
#elif F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
        f11viz::Telemetry vcopy;
        bool same = false;
        pthread_mutex_lock(&mx);
        vcopy = viz;
#if F11_PLUGIN_MODE == 4
        const int selection = lockedSelection;
#endif
        if (hasLastViz && memcmp(&vcopy, &lastViz, sizeof(vcopy)) == 0) {
            same = true;
        } else {
            lastViz = vcopy;
            hasLastViz = true;
        }
        vizDirty = false;
        pthread_mutex_unlock(&mx);
        if (same) return;
#if F11_PLUGIN_MODE == 4
        size_t pngLen = f11viz::renderXdrivePng(vcopy, g_clusterPngBuf, sizeof(g_clusterPngBuf), selection);
#else
        size_t pngLen = f11viz::renderClusterPng(vcopy, g_clusterPngBuf, sizeof(g_clusterPngBuf));
#endif
        if (pngLen > 0) {
            bmw::Image img(g_clusterPngBuf, (unsigned)pngLen);
            plugin->updateModel(kModelLineBase, img);
        }
#else
        char copy[kNumLines][96];
        pthread_mutex_lock(&mx);
        memcpy(copy, lines, sizeof(copy));
        pthread_mutex_unlock(&mx);
        for (int i = 0; i < kNumLines; ++i) {
            if (strcmp(copy[i], shown[i]) != 0) {
                plugin->updateModel(kModelLineBase + (unsigned)i, copy[i]);
                strncpy(shown[i], copy[i], sizeof(shown[i]) - 1);
                shown[i][sizeof(shown[i]) - 1] = '\0';
            }
        }
#endif
    }

    void refreshTelemetry() {
#if F11_PLUGIN_MODE == 1 || F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
        char buf[2048];
        int n = 0;
        FILE* f = fopen("/fs/ram3/f11-most-live","r");
        if (f) {
            timespec ts;
            if (!clock_gettime(CLOCK_MONOTONIC,&ts) &&
                readMostRows(f,ts.tv_sec*1000LL+ts.tv_nsec/1000000,buf,sizeof buf,F11_PLUGIN_MODE==3 ? 4 : F11_PLUGIN_MODE))
                n = (int)strlen(buf);
            fclose(f);
        }
        const bool expired = mostSnapshot && !n;
        mostSnapshot = n > 0;
        if (!n) n = udpRpc("{\"cmd\":\"get_telemetry\"}", buf, sizeof(buf), 450);
        pthread_mutex_lock(&mx);
        if (expired) missCount = 2;
        if (n <= 0) {
            if (++missCount >= 3) {
#if F11_PLUGIN_MODE == 1
                memset(&dpfViz,0,sizeof(dpfViz));
                if (dpfViz.coolant_c == 0.0f) {
                    FILE* tf = fopen("/fs/ram3/nbt-aa-trip", "r");
                    if (tf) {
                        char tbuf[2048];
                        size_t tn = fread(tbuf, 1, sizeof(tbuf) - 1, tf);
                        fclose(tf);
                        tbuf[tn] = '\0';
                        const char* et = strstr(tbuf, "engine.temperature ");
                        double v = 0;
                        if (et && jsonNum(et, "engine", &v)) dpfViz.coolant_c = (float)v;
                    }
                }
                vizDirty = true;
#elif F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
                memset(&viz, 0, sizeof(viz));
#if F11_PLUGIN_MODE == 3
                memset(extraValid, 0, sizeof(extraValid));
                memset(extraUntil, 0, sizeof(extraUntil));
#endif
                FILE* tf = fopen("/fs/ram3/nbt-aa-trip", "r");
                if (tf) {
                    char tbuf[2048];
                    size_t tn = fread(tbuf, 1, sizeof(tbuf) - 1, tf);
                    fclose(tf);
                    tbuf[tn] = '\0';
                    const char* et = strstr(tbuf, "engine.temperature ");
                    if (et) {
                        double v = 0;
                        if (jsonNum(et, "engine", &v)) viz.coolant_c = (float)v;
                        if (jsonNum(et, "oil", &v)) viz.engine_oil_c = (float)v;
                    }
                    const char* bt = strstr(tbuf, "sensors.battery ");
                    if (bt) {
                        double v = 0;
                        if (jsonNum(bt, "battery", &v) && v >= 0.0 && v < 255.0) viz.batt_soc = (float)v;
                    }
                }
                vizDirty = true;
#endif
            }
            pthread_mutex_unlock(&mx);
            return;
        }
        missCount = 0;
        double connected = 0;
        jsonNum(buf, "connected", &connected);
#if F11_PLUGIN_MODE == 1
        double soot = 0, ash = 0, cool = 0, egt = 0, backp = 0, diffp = 0;
        double rem = 0, avg = 0, skm = 0, fuel = 0, tsec = 0;
        double act = 0, blk = 0, abt = 0, req = 0;
        jsonNum(buf, "dpf_soot", &soot);
        jsonNum(buf, "dpf_ash", &ash);
        jsonNum(buf, "coolant", &cool);
        jsonNum(buf, "egt_pre_dpf", &egt);
        jsonNum(buf, "dpf_backp", &backp);
        jsonNum(buf, "dpf_diffp", &diffp);
        jsonNum(buf, "dpf_rem_km", &rem);
        jsonNum(buf, "dpf_avg_km", &avg);
        jsonNum(buf, "dpf_since_km", &skm);
        jsonNum(buf, "dpf_fuel_l", &fuel);
        jsonNum(buf, "dpf_time_s", &tsec);
        jsonNum(buf, "dpf_active", &act);
        jsonNum(buf, "dpf_req", &req);
        jsonNum(buf, "dpf_blocked", &blk);
        jsonNum(buf, "dpf_aborted", &abt);

        dpfViz.connected     = connected > 0.5 ? 1 : 0;
        dpfViz.regen_active  = act > 0.5 ? 1 : 0;
        dpfViz.regen_req     = req > 0.5 ? 1 : 0;
        dpfViz.regen_blocked = blk > 0.5 ? 1 : 0;
        dpfViz.regen_aborted = abt > 0.5 ? 1 : 0;
        dpfViz.soot_g        = (float)soot;
        dpfViz.ash_g         = (float)ash;
        dpfViz.coolant_c     = (float)cool;
        dpfViz.egt_c         = (float)egt;
        dpfViz.backp_bar     = (float)backp;
        dpfViz.diffp_bar     = (float)diffp;
        dpfViz.rem_km        = rem > 0 ? (unsigned)rem : 0U;
        dpfViz.avg_km        = avg > 0 ? (unsigned)avg : 0U;
        dpfViz.since_km      = skm > 0 ? (unsigned)skm : 0U;
        dpfViz.fuel_l        = (float)fuel;
        dpfViz.time_s        = tsec > 0 ? (unsigned)tsec : 0U;

        if (dpfViz.coolant_c == 0.0f) {
            FILE* tf = fopen("/fs/ram3/nbt-aa-trip", "r");
            if (tf) {
                char tbuf[2048];
                size_t tn = fread(tbuf, 1, sizeof(tbuf) - 1, tf);
                fclose(tf);
                tbuf[tn] = '\0';
                const char* et = strstr(tbuf, "engine.temperature ");
                double v = 0;
                if (et && jsonNum(et, "engine", &v)) dpfViz.coolant_c = (float)v;
            }
        }
        vizDirty = true;
#elif F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
        double rpm = 0, accel = 0, boost = 0, cool = 0, trans = 0, eoil = 0;
        double intake = 0, postic = 0, egt = 0, bv = 0, soc = 0, tja = 0;
        double etrq = 0, xdrvf = 0, xdrvok = 0;
        jsonNum(buf, "rpm", &rpm);
        jsonNum(buf, "accel", &accel);
        jsonNum(buf, "boost", &boost);
        jsonNum(buf, "coolant", &cool);
        jsonNum(buf, "trans_oil", &trans);
        jsonNum(buf, "engine_oil", &eoil);
        jsonNum(buf, "intake", &intake);
        jsonNum(buf, "post_ic", &postic);
        jsonNum(buf, "egt_pre_dpf", &egt);
        jsonNum(buf, "batt_v", &bv);
        jsonNum(buf, "batt_soc", &soc);
        jsonNum(buf, "tja_active", &tja);
        jsonNum(buf, "eng_trq", &etrq);
        jsonNum(buf, "xdrv_f", &xdrvf);
        jsonNum(buf, "xdrv_ok", &xdrvok);

        double mask=0;
        jsonNum(buf,"drive_mask",&mask);
#if F11_PLUGIN_MODE == 3
        double sample[28];
        memset(sample,0,sizeof sample);
        bool valid[28]={
            jsonNum(buf,"rail_bar",&sample[0]),
            jsonNum(buf,"maf_kgh",&sample[1]),
            jsonNum(buf,"egr_cmd_pct",&sample[2]),
            jsonNum(buf,"ibs_v",&sample[3]),
            jsonNum(buf,"alt_a",&sample[4]),
            jsonNum(buf,"batt_temp_c",&sample[5]),
            jsonNum(buf,"fuel_temp_c",&sample[6]),
            jsonNum(buf,"rail_tgt_bar",&sample[7]),
            jsonNum(buf,"inj_c1",&sample[8]),
            jsonNum(buf,"inj_c2",&sample[9]),
            jsonNum(buf,"inj_c3",&sample[10]),
            jsonNum(buf,"inj_c4",&sample[11]),
            jsonNum(buf,"inj_mg",&sample[12]),
            jsonNum(buf,"boost_tgt_bar",&sample[13]),
            jsonNum(buf,"turbo_vnt_pct",&sample[14]),
            jsonNum(buf,"oil_level_mm",&sample[15]),
            jsonNum(buf,"oil_level_avg_mm",&sample[16]),
            jsonNum(buf,"ep0",&sample[17]),
            jsonNum(buf,"ep1",&sample[18]),
            jsonNum(buf,"ep2",&sample[19]),
            jsonNum(buf,"ep3",&sample[20]),
            jsonNum(buf,"ep4",&sample[21]),
            jsonNum(buf,"et0",&sample[22]),
            jsonNum(buf,"et1",&sample[23]),
            jsonNum(buf,"et2",&sample[24]),
            jsonNum(buf,"et3",&sample[25]),
            jsonNum(buf,"et4",&sample[26]),
            jsonNum(buf,"ibs_a",&sample[27])
        };
        if (valid[3] && (sample[3]<8.0 || sample[3]>18.0)) valid[3]=false;
        if (valid[4] && (sample[4]<0.0 || sample[4]>250.0)) valid[4]=false;
        if (valid[5] && (sample[5]<-40.0 || sample[5]>90.0)) valid[5]=false;
        if (valid[6] && (sample[6]<-40.0 || sample[6]>120.0)) valid[6]=false;
        if (valid[7] && (sample[7]<0.0 || sample[7]>2500.0)) valid[7]=false;
        for (int ci=8; ci<12; ++ci)
            if (valid[ci] && (sample[ci]<-10.0 || sample[ci]>10.0)) valid[ci]=false;
        if (valid[12] && (sample[12]<0.0 || sample[12]>120.0)) valid[12]=false;
        if (valid[13] && (sample[13]<-0.5 || sample[13]>3.5)) valid[13]=false;
        if (valid[14] && (sample[14]<0.0 || sample[14]>100.0)) valid[14]=false;
        if (valid[15] && (sample[15]<=0.0 || sample[15]>=75.0)) valid[15]=false;
        if (valid[16] && (sample[16]<=0.0 || sample[16]>=75.0)) valid[16]=false;
        for (int ci=17; ci<22; ++ci)
            if (valid[ci] && (sample[ci]<-1000.0 || sample[ci]>1000.0)) valid[ci]=false;
        for (int ci=22; ci<27; ++ci)
            if (valid[ci] && (sample[ci]<-200.0 || sample[ci]>200.0)) valid[ci]=false;
        if (valid[27] && (sample[27]<-200.0 || sample[27]>200.0)) valid[27]=false;
        bool anyValid = false;
        for (int ci=0; ci<28; ++ci) if (valid[ci]) anyValid = true;
        timespec tick;
        if (anyValid && !clock_gettime(CLOCK_MONOTONIC,&tick)) {
            long long expMs=tick.tv_sec*1000LL+tick.tv_nsec/1000000+18000;
            for (int ci=0; ci<28; ++ci) {
                if (valid[ci]) {
                    extra[ci]=sample[ci];
                    extraValid[ci]=true;
                    extraUntil[ci]=expMs;
                }
            }
        }
#endif
        viz.most = mostSnapshot;
        viz.mask = mostSnapshot ? (unsigned)mask : 511u;
        if (mostSnapshot) {
            if (!(viz.mask & 1)) rpm=0;
            if ((viz.mask & 6)!=6) boost=0;
            if (!(viz.mask & 8)) intake=0;
            if (!(viz.mask & 16)) accel=0;
            if (!(viz.mask & 32)) cool=0;
            if (!(viz.mask & 64)) bv=0;
            if (!(viz.mask & 128)) trans=0;
            if (!(viz.mask & 256)) eoil=postic=etrq=egt=0;
        }
        viz.connected     = connected > 0.5 ? 1 : 0;
        viz.tja_active    = tja > 0.5 ? 1 : 0;
        viz.rpm           = (float)rpm;
        viz.accel_pct     = (float)accel;
        viz.boost_bar     = (float)boost;
        viz.coolant_c     = (float)cool;
        viz.trans_oil_c   = (float)trans;
        viz.engine_oil_c  = (float)eoil;
        viz.intake_c      = (float)intake;
        viz.post_ic_c     = (float)postic;
        viz.egt_c         = (float)egt;
        viz.batt_v        = (float)bv;
        viz.batt_soc      = (float)soc;
        viz.eng_trq_nm    = (float)etrq;
        viz.xdrv_front_nm = (float)xdrvf;
        viz.xdrv_ok       = xdrvok > 0.5 ? 1 : 0;

        // Fill live coolant, engine oil, and battery SOC from BMW native CDS (/fs/ram3/nbt-aa-trip) when DDE DIDs are unmapped
        if (viz.coolant_c == 0.0f || viz.engine_oil_c == 0.0f || viz.batt_soc == 0.0f) {
            FILE* tf = fopen("/fs/ram3/nbt-aa-trip", "r");
            if (tf) {
                char tbuf[2048];
                size_t tn = fread(tbuf, 1, sizeof(tbuf) - 1, tf);
                fclose(tf);
                tbuf[tn] = '\0';
                const char* et = strstr(tbuf, "engine.temperature ");
                if (et) {
                    double v = 0;
                    if (viz.coolant_c == 0.0f && jsonNum(et, "engine", &v)) viz.coolant_c = (float)v;
                    if (viz.engine_oil_c == 0.0f && jsonNum(et, "oil", &v)) viz.engine_oil_c = (float)v;
                }
                const char* bt = strstr(tbuf, "sensors.battery ");
                if (bt && viz.batt_soc == 0.0f) {
                    double v = 0;
                    if (jsonNum(bt, "battery", &v) && v >= 0.0 && v < 255.0) viz.batt_soc = (float)v;
                }
            }
        }
        vizDirty = true;
#endif
        pthread_mutex_unlock(&mx);
#endif
    }
};

struct WorkerArg {
    F11App* app;
    int op; // 1 = dpf_regen, 2 = scan_dtc, 3 = clear_dtc
};

void* cmdWorker(void* p) {
    WorkerArg* arg = static_cast<WorkerArg*>(p);
    F11App* app = arg->app;
    int op = arg->op;
    delete arg;

    char resp[8192];
    if (op == 1 &&
        access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/most2.on", F_OK) == 0 &&
        access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/most.off", F_OK) != 0) {
        const char* const kReqPath = "/fs/ram3/f11-dpf-regen-req";
        const char* const kResPath = "/fs/ram3/f11-dpf-regen-res";
        unlink(kResPath);
        int fd = open(kReqPath, O_CREAT | O_WRONLY | O_TRUNC, 0600);
        if (fd < 0) {
            pthread_mutex_lock(&app->mx);
            snprintf(app->statusLine, sizeof(app->statusLine), "Comm error: cannot signal MOST2 reader");
            app->setRegenLocked(app->statusLine);
            app->cmdBusy = false;
            pthread_mutex_unlock(&app->mx);
#if F11_PLUGIN_MODE != 3
            app->pushToHmi();
#endif
            return NULL;
        }
        close(fd);
        int got = 0;
        for (int i = 0; i < 80; ++i) {
            FILE* rf = fopen(kResPath, "r");
            if (rf) {
                size_t rn = fread(resp, 1, sizeof(resp) - 1, rf);
                fclose(rf);
                resp[rn] = '\0';
                unlink(kResPath);
                if (rn > 0) { got = 1; break; }
            }
            usleep(100000);
        }
        pthread_mutex_lock(&app->mx);
        if (!got) {
            unlink(kReqPath);
            snprintf(app->statusLine, sizeof(app->statusLine), "Comm error: MOST2 reader did not reply");
        } else {
            double ok = 0;
            char reason[160] = "";
            jsonNum(resp, "ok", &ok);
            jsonStr(resp, "reason", reason, sizeof(reason));
            snprintf(app->statusLine, sizeof(app->statusLine), "%s: %s",
                     ok > 0.5 ? "OK" : "REJECTED",
                     reason[0] ? reason : (ok > 0.5 ? "2E 5FB4 sent" : "Failed"));
        }
        app->setRegenLocked(app->statusLine);
        app->cmdBusy = false;
        pthread_mutex_unlock(&app->mx);
#if F11_PLUGIN_MODE != 3
        app->pushToHmi();
#endif
        return NULL;
    }
    int n = 0;
    if ((op == 2 || op == 3) &&
        access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/most2.on", F_OK) == 0 &&
        access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/most.off", F_OK) != 0) {
        const char* const kDtcReq = "/fs/ram3/f11-dtc-req";
        const char* const kDtcRes = "/fs/ram3/f11-dtc-res";
        unlink(kDtcRes);
        FILE* wf = fopen(kDtcReq, "w");
        if (wf) {
            fputs(op == 2 ? "scan\n" : "clear\n", wf);
            fclose(wf);
            for (int i = 0; i < 150; ++i) {
                FILE* rf = fopen(kDtcRes, "r");
                if (rf) {
                    size_t rn = fread(resp, 1, sizeof(resp) - 1, rf);
                    fclose(rf);
                    resp[rn] = '\0';
                    unlink(kDtcRes);
                    if (rn > 0) { n = (int)rn; break; }
                }
                usleep(100000);
            }
            if (n <= 0) unlink(kDtcReq);
        } else {
            n = -1;
        }
    } else {
        const char* req = (op == 1) ? "{\"cmd\":\"dpf_regen\"}"
                        : (op == 2) ? "{\"cmd\":\"scan_dtc\"}"
                                    : "{\"cmd\":\"clear_dtc\"}";
        n = udpRpc(req, resp, sizeof(resp), 8000);
    }

    pthread_mutex_lock(&app->mx);
    if (n <= 0) {
        snprintf(app->statusLine, sizeof(app->statusLine), "Comm error: nbt_diagd no reply (%d)", n);
        if (op == 1) app->setRegenLocked(app->statusLine);
        else app->setLineLocked(0, app->statusLine);
    } else if (op == 1 || op == 3) {
        double ok = 0;
        char reason[160] = "";
        jsonNum(resp, "ok", &ok);
        jsonStr(resp, "reason", reason, sizeof(reason));
        snprintf(app->statusLine, sizeof(app->statusLine), "%s: %s",
                 ok > 0.5 ? "OK" : "REJECTED",
                 reason[0] ? reason : (ok > 0.5 ? "Done" : "Failed"));
        if (op == 1) app->setRegenLocked(app->statusLine);
        else app->setLineLocked(0, app->statusLine);
    } else if (op == 2) {
        double ok = 0, count = 0;
        jsonNum(resp, "ok", &ok);
        jsonNum(resp, "count", &count);
        for (int i = 0; i < kNumLines; ++i) app->setLineLocked(i, "");
        if (ok < 0.5) {
            app->setLineLocked(0, "Scan failed: check ZGW connection");
        } else if ((int)count == 0) {
            app->setLineLocked(0, "All ECUs OK (0 DTCs)");
        } else {
            char hdr[96];
            snprintf(hdr, sizeof(hdr), "Found %d DTC(s) (showing top %d):",
                     (int)count, (int)count > (kNumLines - 1) ? (kNumLines - 1) : (int)count);
            app->setLineLocked(0, hdr);
            const char* cur = strstr(resp, "\"dtcs\":[");
            int row = 1;
            while (cur && row < kNumLines) {
                const char* obj = strchr(cur, '{');
                if (!obj) break;
                const char* end = strchr(obj, '}');
                if (!end) break;
                char slice[160];
                size_t slen = (size_t)(end - obj + 1);
                if (slen >= sizeof(slice)) slen = sizeof(slice) - 1;
                memcpy(slice, obj, slen);
                slice[slen] = '\0';
                char ecu[16] = "", name[32] = "", code[16] = "", st[16] = "";
                jsonStr(slice, "ecu", ecu, sizeof(ecu));
                jsonStr(slice, "ecu_name", name, sizeof(name));
                jsonStr(slice, "code", code, sizeof(code));
                jsonStr(slice, "status", st, sizeof(st));
                char line[96];
                snprintf(line, sizeof(line), "[%s %-10s] %s (0x%s)", ecu, name, code, st);
                app->setLineLocked(row++, line);
                cur = end + 1;
            }
        }
    }
    app->cmdBusy = false;
    pthread_mutex_unlock(&app->mx);
    return NULL;
}

void spawnCmd(F11App* app, int op, const char* busyMsg) {
    pthread_mutex_lock(&app->mx);
    if (app->cmdBusy) {
        pthread_mutex_unlock(&app->mx);
        return;
    }
    app->cmdBusy = true;
    strncpy(app->statusLine, busyMsg, sizeof(app->statusLine) - 1);
    app->statusLine[sizeof(app->statusLine) - 1] = '\0';
    if (op == 1) app->setRegenLocked(busyMsg);
    else {
        for (int idx=1;idx<kNumLines;++idx) app->setLineLocked(idx,"");
        app->setLineLocked(0, busyMsg);
    }
    pthread_mutex_unlock(&app->mx);
    app->pushToHmi();

    WorkerArg* arg = new (std::nothrow) WorkerArg;
    if (!arg) {
        pthread_mutex_lock(&app->mx);
        app->cmdBusy = false;
        pthread_mutex_unlock(&app->mx);
        return;
    }
    arg->app = app;
    arg->op = op;
    pthread_t th;
    if (pthread_create(&th, NULL, cmdWorker, arg) == 0) {
        pthread_detach(th);
    } else {
        delete arg;
        pthread_mutex_lock(&app->mx);
        app->cmdBusy = false;
        pthread_mutex_unlock(&app->mx);
    }
}

#if F11_PLUGIN_MODE == 2
static long long qrMonoMs() {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
    }
    return 0;
}

static FILE* openCappedRamLog(const char* path) {
    struct stat st;
    const char* mode = "a";
    if (stat(path, &st) == 0 && st.st_size > 262144) mode = "w";
    return fopen(path, mode);
}

static void qrLog(const char* msg) {
    FILE* f = openCappedRamLog("/fs/ram3/nbt-f11-qr.log");
    if (!f) return;
    fprintf(f, "%lld %s\n", qrMonoMs(), msg);
    fclose(f);
}

bool qrGetModuleCb(const uint8_t* mods, int x, int y) {
    return qrcodegen_getModule(mods, x, y);
}

void pushQrPage(F11App* app) {
    if (!app || !app->plugin || app->stopping) return;
    int pageCnt = g_qrBatch.page_cnt;
    if (pageCnt > 0 && app->qrPage >= pageCnt) app->qrPage = 0;
    size_t pngLen = 0;
    if (pageCnt > 0) {
        const f11qr::QrPage& pg = g_qrBatch.pages[app->qrPage];
        pngLen = f11viz::renderQrPng(pg.modules, pg.qr_size, &qrGetModuleCb,
                                     app->qrPage, pageCnt, g_qrBatch.total_trips,
                                     g_qrBatch.skipped_active, g_qrBatch.batch_id,
                                     pg.qr_version, pg.ecc_low, pg.trip_cnt,
                                     g_qrBatch.latest_line,
                                     g_clusterPngBuf, sizeof(g_clusterPngBuf));
    } else {
        pngLen = f11viz::renderQrPng(NULL, 0, NULL,
                                     0, 0, 0,
                                     g_qrBatch.skipped_active, g_qrBatch.batch_id,
                                     0, 0, 0,
                                     g_qrBatch.latest_line,
                                     g_clusterPngBuf, sizeof(g_clusterPngBuf));
    }
    if (pngLen > 0) {
        bmw::Image img(g_clusterPngBuf, (unsigned)pngLen);
        app->plugin->updateModel(kModelQrImage, img);
        char lbuf[96];
        snprintf(lbuf, sizeof(lbuf), "push page=%d/%d trips=%d skip=%d png=%u",
                 app->qrPage + 1, pageCnt, g_qrBatch.total_trips,
                 g_qrBatch.skipped_active, (unsigned)pngLen);
        qrLog(lbuf);
    } else {
        qrLog("push failed: pngLen=0");
    }
}

void enterQrView(F11App* app, const char* reason) {
    if (!app || app->stopping || !app->plugin) return;
    long long now = qrMonoMs();
    if (app->qrLastBuildMs == 0 || now < app->qrLastBuildMs || now - app->qrLastBuildMs >= 500) {
        f11qr::buildBatch(&g_qrBatch);
        app->qrLastBuildMs = now;
        app->qrPage = 0;
        char lbuf[144];
        snprintf(lbuf, sizeof(lbuf), "enter(%s) trips=%d pages=%d skip=%d unfin=%d legacy=%d pruned=%d err=%d batch=%08X",
                 reason, g_qrBatch.total_trips, g_qrBatch.page_cnt,
                 g_qrBatch.skipped_active, g_qrBatch.skipped_unfinalized,
                 g_qrBatch.skipped_legacy, g_qrBatch.pruned_count, g_qrBatch.parse_errors, (unsigned)g_qrBatch.batch_id);
        qrLog(lbuf);
    }
    app->qrFocused = true;
    pushQrPage(app);
    if (g_qrBatch.page_cnt > 1 && !app->qrTimer.active && app->plugin) {
        app->qrTimer.active = true;
        app->plugin->post(&app->qrTimer, kQrCycleMs);
    }
}

void QrTimerTask::run() {
    if (!app || app->stopping || !app->plugin || !app->qrFocused || app->qrPaused || g_qrBatch.page_cnt <= 1) {
        active = false;
        return;
    }
    app->qrPage = (app->qrPage + 1) % g_qrBatch.page_cnt;
    pushQrPage(app);
    app->plugin->post(this, kQrCycleMs);
}

bool onActQrPauseNext(void* obj, const bmw::Parcel&) {
    F11App* app = static_cast<F11App*>(obj);
    if (!app || app->stopping || !app->plugin || g_qrBatch.page_cnt <= 0) return true;
    if (!app->qrPaused) {
        app->qrPaused = true;
        app->qrTimer.active = false;
        qrLog("pause");
    } else {
        app->qrPage = (app->qrPage + 1) % g_qrBatch.page_cnt;
        pushQrPage(app);
        qrLog("next(paused)");
    }
    return true;
}

bool onActQrClearCompleted(void* obj, const bmw::Parcel&) {
    F11App* app = static_cast<F11App*>(obj);
    if (!app || app->stopping || !app->plugin) return true;
    int removed = f11qr::clearCompletedPending(f11qr::kPendingDir, f11qr::kActiveFile);
    app->qrPaused = false;
    app->qrTimer.active = false;
    app->qrPage = 0;
    app->qrLastBuildMs = 0;
    char lbuf[96];
    snprintf(lbuf, sizeof(lbuf), "clear completed removed=%d", removed);
    qrLog(lbuf);
    enterQrView(app, "clear");
    return true;
}

bool onQrFocus(void* obj, const bmw::Parcel& p) {
    F11App* app = static_cast<F11App*>(obj);
    bool gain = true;
    p.readBool(gain);
    if (gain) {
        enterQrView(app, "focus");
    } else {
        app->qrFocused = false;
        app->qrPaused = false;
        app->qrTimer.active = false;
        qrLog("leave(focus)");
    }
    return true;
}
#endif

#if F11_PLUGIN_MODE != 2
void PollTask::run() {
    if (!app || app->stopping || !app->plugin) {
        active = false;
        return;
    }
    if (app->focused) {
        app->refreshTelemetry();
        app->pushToHmi();
        app->plugin->post(this, kPollMs);
    } else {
        active = false;
    }
}
#else
void PollTask::run() {
    active = false;
}
#endif

void requestMostRetry(bool force) {
#if F11_PLUGIN_MODE == 1 || F11_PLUGIN_MODE == 3 || F11_PLUGIN_MODE == 4
    if (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/most2.on", F_OK) != 0 ||
        access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/most.off", F_OK) == 0 ||
        access("/fs/ram3/f11-commute.lock/owner", F_OK) == 0) {
        return;
    }
    static long long lastReqMs = 0;
    struct timespec ts;
    long long nowMs = 0;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        nowMs = ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
    }
    if (!force && lastReqMs > 0 && nowMs > lastReqMs && nowMs - lastReqMs < 3000) {
        return;
    }
    lastReqMs = nowMs;
    int fd = open("/fs/ram3/f11-most-retry", O_CREAT | O_WRONLY, 0600);
    if (fd >= 0) close(fd);
#else
    (void)force;
#endif
}

#if F11_PLUGIN_MODE == 4
template<int Choice>
bool onLockedSelection(void* obj, const bmw::Parcel&) {
    F11App* app = static_cast<F11App*>(obj);
    if (!app->focused || app->stopping) return true;
    pthread_mutex_lock(&app->mx);
    app->lockedSelection = Choice;
    app->hasLastViz = false;
    app->vizDirty = true;
    pthread_mutex_unlock(&app->mx);
    app->pushToHmi();
    return true;
}
#endif
#if F11_PLUGIN_MODE == 1 || F11_PLUGIN_MODE == 4
bool onMainFocus(void* obj, const bmw::Parcel& p) {
    F11App* app = static_cast<F11App*>(obj);
    bool gain = true;
    p.readBool(gain);
    app->focused = gain;
    if (gain) {
        app->refreshTelemetry();
#if F11_PLUGIN_MODE == 1
        bool conn = false;
        pthread_mutex_lock(&app->mx);
        conn = app->dpfViz.connected != 0;
        pthread_mutex_unlock(&app->mx);
        if (!conn) requestMostRetry(false);
#elif F11_PLUGIN_MODE == 4
        bool conn = false;
        pthread_mutex_lock(&app->mx);
        app->lockedSelection = 0;
        app->hasLastViz = false;
        app->vizDirty = true;
        conn = app->viz.connected != 0;
        pthread_mutex_unlock(&app->mx);
        if (!conn) requestMostRetry(false);
#endif
        app->pushToHmi();
        if (!app->poll.active && app->plugin) {
            app->poll.active = true;
            app->plugin->post(&app->poll, kPollMs);
        }
    }
    return true;
}
#endif

#if F11_PLUGIN_MODE == 1
bool onActRun2(void* obj, const bmw::Parcel&) {
    F11App* app = static_cast<F11App*>(obj);
    requestMostRetry(true);
    pthread_mutex_lock(&app->mx);
    app->missCount = 0;
    app->statusLine[0] = '\0';
    pthread_mutex_unlock(&app->mx);
    app->refreshTelemetry();
    app->pushToHmi();
    return true;
}

bool onConfirmYes(void* obj, const bmw::Parcel&) {
    F11App* app = static_cast<F11App*>(obj);
    spawnCmd(app, 1, "Requesting DPF regen (2E 5FB4)...");
    return true;
}

bool onConfirmNo(void*, const bmw::Parcel&) {
    return true;
}
#endif

#if F11_PLUGIN_MODE == 3
static void showPreviewTab(F11App* app, int idx) {
    if (!app || app->stopping || !app->plugin) return;
    app->toolbarFocused = true;
    app->inPreview = true;
    app->previewTab = idx;
    app->tab = idx;
    app->hasLastViz = false;
    app->focused = true;
    app->refreshTelemetry();
    app->pushToHmi();
    if (!app->poll.active && app->plugin) {
        app->poll.active = true;
        app->plugin->post(&app->poll, kPollMs);
    }
}
bool onMonitorHubFocus(void* obj, const bmw::Parcel& p) {
    F11App* app = static_cast<F11App*>(obj);
    bool gain = true;
    p.readBool(gain);
    if (gain) {
        app->inPreview = true;
        app->tab = app->previewTab;
        app->hasLastViz = false;
        app->focused = true;
        app->refreshTelemetry();
        app->pushToHmi();
        if (!app->poll.active && app->plugin) {
            app->poll.active = true;
            app->plugin->post(&app->poll, kPollMs);
        }
    } else if (app->inPreview) {
        app->inPreview = false;
        app->focused = false;
    }
    return true;
}
template<int N>
bool onToolbarSelect(void* obj, const bmw::Parcel&) {
    showPreviewTab(static_cast<F11App*>(obj), N);
    return true;
}
template<int N>
bool onToolbarBtnFocus(void* obj, const bmw::Parcel& p) {
    bool gain = true;
    p.readBool(gain);
    if (gain) showPreviewTab(static_cast<F11App*>(obj), N);
    return true;
}
bool onPreviewBtnFocus(void* obj, const bmw::Parcel& p) {
    F11App* app = static_cast<F11App*>(obj);
    bool gain = true;
    p.readBool(gain);
    if (gain && app && !app->stopping && app->plugin) {
        long long now = f11MonoMs();
        if (app->inPreview && app->toolbarFocused && (now - app->lastChildLeaveMs > 800)) {
            app->toolbarFocused = false;
            app->plugin->triggerEvent(780 + (unsigned)app->previewTab);
        } else {
            app->toolbarFocused = false;
        }
    }
    return true;
}
bool onMonitorNoop(void*, const bmw::Parcel&) {
    return true;
}
template<int N>
bool onMonitorFocus(void* obj,const bmw::Parcel& p) {
    F11App* app=static_cast<F11App*>(obj);
    bool gain=true;
    p.readBool(gain);
    if (!gain) {
        app->lastChildLeaveMs = f11MonoMs();
        if (!app->inPreview && app->tab==N) app->focused=false;
        return true;
    }
    app->inPreview=false;
    app->toolbarFocused=false;
    app->tab=N;
    app->hasLastViz=false;
    app->focused=true;
    app->refreshTelemetry();
    app->pushToHmi();
    if (!app->poll.active && app->plugin) {
        app->poll.active=true;
        app->plugin->post(&app->poll,kPollMs);
    }
    return true;
}
template<int Op>
bool onMonitorAction(void* obj,const bmw::Parcel&) {
    F11App* app=static_cast<F11App*>(obj);
    if (Op==0) {
        app->hasLastViz=false;
        app->refreshTelemetry();
        app->pushToHmi();
    } else {
        spawnCmd(app,Op,Op==1 ? "Requesting DPF regen (2E 5FB4)..." :
                        Op==2 ? "Scanning Vehicle ECUs..." : "Clearing DTCs (checking engine OFF)...");
    }
    return true;
}
#endif

#if F11_PLUGIN_MODE == 2 || F11_PLUGIN_MODE == 3
// Poll independently of the telemetry timer, including while unfocused.
struct FavouriteWatch : bmw::Runnable {
    F11App* owner;
    void run() {
        if (!owner || owner->stopping || !owner->plugin) return;
        if (f11fav::requested(F11_PLUGIN_MODE==3 ? 4 : 5,f11fav::now())) {
            struct timespec ts;
            long long ms = 0;
            if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
                ms = ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
            struct stat fst;
            const char* fmode = (stat("/fs/ram3/nbt-f11-fav.log", &fst) == 0 && fst.st_size > 262144) ? "w" : "a";
            if (FILE* f = fopen("/fs/ram3/nbt-f11-fav.log", fmode)) {
                fprintf(f, "%lld trigger 790 mode=%d\n", ms, (int)F11_PLUGIN_MODE);
                fclose(f);
            }
            owner->plugin->triggerEvent(790);
        }
        if (owner && !owner->stopping && owner->plugin)
            owner->plugin->post(this,150);
    }
};
static FavouriteWatch favWatch;
static bool onFavourite(void* obj, const bmw::Parcel&) {
    // AA's checker cancels pending holds when the driver explicitly leaves.
    int fd=open("/fs/ram3/nbt-aa-leave",O_CREAT|O_WRONLY|O_TRUNC,0644);
    if (fd>=0) close(fd);
#if F11_PLUGIN_MODE == 2
    enterQrView(static_cast<F11App*>(obj), "fav");
#else
    (void)obj;
#endif
    return true;
}
#endif

static F11App g_f11App;
static bool g_f11Created = false;

void* pluginCreate(void* dispatcher, const char* name, const void* resBundle, const void* cfgBundle) {
    if (access("/fs/usb0/disable_aacp.txt", F_OK) == 0 ||
        access("/fs/usb1/disable_aacp.txt", F_OK) == 0) {
        return NULL;
    }
    if (!dispatcher || !resBundle || !cfgBundle) return NULL;
    if (g_f11Created && g_f11App.plugin) {
        return g_f11App.plugin;
    }

    F11App* app = &g_f11App;
    app->plugin = NULL;
    app->focused = false;
    app->stopping = false;
    app->poll.app = app;

    bmw::BasicString<char> appName(name ? name : kPluginName);
    app->plugin = new (std::nothrow) bmw::PluginApp(
        *static_cast<bmw::IDispatcher*>(dispatcher),
        appName,
        *static_cast<const bmw::Bundle*>(resBundle),
        *static_cast<const bmw::Bundle*>(cfgBundle));
    if (!app->plugin) {
        return NULL;
    }

#if F11_PLUGIN_MODE == 3
    bmw::ActionDelegate hubDel = { app, &onMonitorHubFocus };
    app->plugin->addHandler(10, 1, hubDel);
    bmw::ActionDelegate tbSelects[] = {
        {app,&onToolbarSelect<0>},{app,&onToolbarSelect<1>},{app,&onToolbarSelect<2>},{app,&onToolbarSelect<3>},
        {app,&onToolbarSelect<4>},{app,&onToolbarSelect<5>},{app,&onToolbarSelect<6>}
    };
    bmw::ActionDelegate tbFocus[] = {
        {app,&onToolbarBtnFocus<0>},{app,&onToolbarBtnFocus<1>},{app,&onToolbarBtnFocus<2>},{app,&onToolbarBtnFocus<3>},
        {app,&onToolbarBtnFocus<4>},{app,&onToolbarBtnFocus<5>},{app,&onToolbarBtnFocus<6>}
    };
    bmw::ActionDelegate noopDel = { app, &onMonitorNoop };
    for (int j=0;j<7;++j) {
        app->plugin->addHandler(290+j, tbSelects[j]);
        app->plugin->addHandler(500+j, 1, tbFocus[j]);
        app->plugin->addHandler(770+j, noopDel);
    }
    bmw::ActionDelegate prevFocusDel = { app, &onPreviewBtnFocus };
    app->plugin->addHandler(509, 1, prevFocusDel);
    bmw::ActionDelegate tabs[]={
        {app,&onMonitorFocus<0>},{app,&onMonitorFocus<1>},{app,&onMonitorFocus<2>},{app,&onMonitorFocus<3>},
        {app,&onMonitorFocus<4>},{app,&onMonitorFocus<5>},{app,&onMonitorFocus<6>},{app,&onMonitorFocus<7>}
    };
    app->plugin->addHandler(18, 1, tabs[0]);
    for (int j=1;j<8;++j) app->plugin->addHandler(10+j,1,tabs[j]);
    bmw::ActionDelegate commands[]={
        {app,&onMonitorAction<0>},{app,&onMonitorAction<1>},{app,&onMonitorAction<2>},{app,&onMonitorAction<3>}
    };
    app->plugin->addHandler(250,commands[0]);
    app->plugin->addHandler(270,commands[1]);
    app->plugin->addHandler(251,commands[2]);
    app->plugin->addHandler(271,commands[3]);
#elif F11_PLUGIN_MODE != 2
    bmw::ActionDelegate focusDel = { app, &onMainFocus };
    app->plugin->addHandler(kStateMain, 1, focusDel);
#if F11_PLUGIN_MODE == 4
    bmw::ActionDelegate onDel = { app, &onLockedSelection<1> };
    bmw::ActionDelegate offDel = { app, &onLockedSelection<2> };
    app->plugin->addHandler(241, onDel);
    app->plugin->addHandler(242, offDel);
#endif
#endif

#if F11_PLUGIN_MODE == 1
    bmw::ActionDelegate yesDel = { app, &onConfirmYes };
    bmw::ActionDelegate noDel = { app, &onConfirmNo };
    app->plugin->addHandler(kActConfirmYes, yesDel);
    app->plugin->addHandler(kActConfirmNo, noDel);
    bmw::ActionDelegate run2Del = { app, &onActRun2 };
    app->plugin->addHandler(kActRun2, run2Del);
#elif F11_PLUGIN_MODE == 2
    bmw::ActionDelegate qrPauseDel = { app, &onActQrPauseNext };
    app->plugin->addHandler(kActQrPauseNext, qrPauseDel);
    bmw::ActionDelegate qrClearDel = { app, &onActQrClearCompleted };
    app->plugin->addHandler(kActQrClearCompleted, qrClearDel);
    bmw::ActionDelegate qrFocusDel = { app, &onQrFocus };
    app->plugin->addHandler(kStateQr, 1, qrFocusDel);
#endif

#if F11_PLUGIN_MODE == 2 || F11_PLUGIN_MODE == 3
    bmw::ActionDelegate favDel={app,&onFavourite};
    app->plugin->addHandler(792,favDel);
#endif
    g_f11Created = true;
    app->plugin->start();
#if F11_PLUGIN_MODE == 2 || F11_PLUGIN_MODE == 3
    favWatch.owner=app;
    app->plugin->post(&favWatch,150);
#endif
    /* CRITICAL: AppFramework expects bmw::IPluginApp* (the bmw::PluginApp* itself), NOT wrapper F11App*! */
    return app->plugin;
}

void pluginDestroy(void* p) {
    if (!g_f11Created) return;
    F11App* app = &g_f11App;
    app->stopping = true;
#if F11_PLUGIN_MODE == 2 || F11_PLUGIN_MODE == 3
    favWatch.owner=NULL;
#endif
    app->focused = false;
#if F11_PLUGIN_MODE == 2
    app->qrFocused = false;
    app->qrTimer.active = false;
#endif
    bmw::PluginApp* plugin = static_cast<bmw::PluginApp*>(p ? p : app->plugin);
    if (plugin) {
        plugin->stop();
        delete plugin;
    }
    app->plugin = NULL;
    g_f11Created = false;
}

} // namespace

#if defined(__i386__) || defined(_M_IX86)
typedef char PluginAppInfoSizeCheck[(sizeof(PluginAppInfo) == 20) ? 1 : -1];
#endif

extern "C" {
#if F11_PLUGIN_MODE == 2
__attribute__((visibility("default")))
extern const char f11qr_version_marker[] = "F11QR v1 trip sync ready";
#endif
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {
    1, 0,
    kPluginName,
    "mulab1130-max",
    &pluginCreate,
    &pluginDestroy
};
}
