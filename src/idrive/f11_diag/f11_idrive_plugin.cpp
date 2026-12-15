// BMW F11 525d (N47D20D) Native iDrive VehicleInformation Plugin
// Compiled 3 times with -DF11_PLUGIN_MODE=1|2|3:
//   1 = NbtF11Dpf   ("DPF 진단 및 재생")
//   2 = NbtF11Dtc   ("고장코드 확인")
//   3 = NbtF11Drive ("구동계정보")
//
// Talks to nbt_diagd_x86 over localhost UDP 127.0.0.1:19850.
// Built with -fno-exceptions -fno-rtti against libAppFramework.A.so & libCoreFramework.A.so.

#ifndef F11_PLUGIN_MODE
#define F11_PLUGIN_MODE 1
#endif

#include "../nbt_image_abi.hpp"
#include <arpa/inet.h>
#include <errno.h>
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
#else
const char* const kPluginName = "NbtF11Drive";
const unsigned kPollMs = 500;
#endif

// Shared XML IDs across all 3 plugins
const unsigned kStateMain = 10;
const unsigned kStateConfirm = 20;
const unsigned kActRun1 = 201;      // Mode 1: confirm regen, Mode 2: scan DTC
const unsigned kActRun2 = 202;      // Mode 2: confirm clear DTC
const unsigned kActConfirmYes = 211;
const unsigned kActConfirmNo = 212;
const unsigned kModelLineBase = 301; // 301..308 (8 raDataModel lines)
const int kNumLines = 8;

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

struct F11App {
    bmw::PluginApp* plugin;
    PollTask poll;
    pthread_mutex_t mx;
    char lines[kNumLines][96];
    char shown[kNumLines][96];
    char statusLine[96];
    bool focused;
    bool stopping;
    bool cmdBusy;

    F11App() : plugin(NULL), focused(false), stopping(false), cmdBusy(false) {
        pthread_mutex_init(&mx, NULL);
        for (int i = 0; i < kNumLines; ++i) {
            lines[i][0] = '\0';
            shown[i][0] = '\0';
        }
        statusLine[0] = '\0';
        poll.app = this;
    }

    ~F11App() {
        pthread_mutex_destroy(&mx);
    }

    void setLineLocked(int idx, const char* text) {
        if (idx < 0 || idx >= kNumLines) return;
        strncpy(lines[idx], text ? text : "", sizeof(lines[idx]) - 1);
        lines[idx][sizeof(lines[idx]) - 1] = '\0';
    }

    void pushToHmi() {
        if (!plugin || stopping) return;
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
    }

    void refreshTelemetry() {
#if F11_PLUGIN_MODE == 1 || F11_PLUGIN_MODE == 3
        char buf[2048];
        int n = udpRpc("{\"cmd\":\"get_telemetry\"}", buf, sizeof(buf), 150);
        pthread_mutex_lock(&mx);
        if (n <= 0) {
            setLineLocked(0, "진단 데몬(nbt_diagd) 연결 대기 중...");
            setLineLocked(1, "ZGW 169.254.98.45 통신 확인 필요");
            if (statusLine[0]) setLineLocked(6, statusLine);
            pthread_mutex_unlock(&mx);
            return;
        }
        double connected = 0;
        jsonNum(buf, "connected", &connected);
#if F11_PLUGIN_MODE == 1
        double soot = 0, ash = 0, cool = 0, egt = 0, backp = 0, diffp = 0;
        double rem = 0, avg = 0, skm = 0, fuel = 0, tsec = 0;
        double act = 0, blk = 0, abt = 0;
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
        jsonNum(buf, "dpf_blocked", &blk);
        jsonNum(buf, "dpf_aborted", &abt);

        unsigned hrs = ((unsigned)tsec) / 3600U;
        unsigned mins = (((unsigned)tsec) % 3600U) / 60U;
        char l[96];
        snprintf(l, sizeof(l), "상태: %s | 활성:%s 차단:%s 중단:%s",
                 connected > 0.5 ? "연결됨" : "미연결",
                 act > 0.5 ? "YES" : "NO",
                 blk > 0.5 ? "YES" : "NO",
                 abt > 0.5 ? "YES" : "NO");
        setLineLocked(0, l);
        snprintf(l, sizeof(l), "수트: %.2f g  |  오일애시: %.2f g", soot, ash);
        setLineLocked(1, l);
        snprintf(l, sizeof(l), "냉각수: %.1f C  |  DPF전단: %.1f C", cool, egt);
        setLineLocked(2, l);
        snprintf(l, sizeof(l), "배압: %.3f bar  |  차압: %.3f bar", backp, diffp);
        setLineLocked(3, l);
        snprintf(l, sizeof(l), "잔여: %.0f km  |  평균주기: %.0f km", rem, avg);
        setLineLocked(4, l);
        snprintf(l, sizeof(l), "재생후: %.0f km | %.1f L | %02u:%02u", skm, fuel, hrs, mins);
        setLineLocked(5, l);
        setLineLocked(6, statusLine[0] ? statusLine : "조건: 냉각수 >= 75C, 수트 <= 60g");
#elif F11_PLUGIN_MODE == 3
        double rpm = 0, accel = 0, boost = 0, cool = 0, trans = 0, eoil = 0;
        double intake = 0, postic = 0, egt = 0, bv = 0, soc = 0;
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

        char l[96];
        snprintf(l, sizeof(l), "엔진 RPM: %.0f rpm  |  가속페달: %.1f %%", rpm, accel);
        setLineLocked(0, l);
        snprintf(l, sizeof(l), "상대 부스트압: %+.2f bar  (%s)", boost, connected > 0.5 ? "LIVE" : "OFFLINE");
        setLineLocked(1, l);
        snprintf(l, sizeof(l), "냉각수: %.1f C  |  8HP 미션오일: %.1f C", cool, trans);
        setLineLocked(2, l);
        snprintf(l, sizeof(l), "엔진오일: %.1f C  |  DPF전단 EGT: %.1f C", eoil, egt);
        setLineLocked(3, l);
        snprintf(l, sizeof(l), "흡기온도: %.1f C  |  인터쿨러후단: %.1f C", intake, postic);
        setLineLocked(4, l);
        snprintf(l, sizeof(l), "배터리: %.1f V  |  SOC: %.0f %%", bv, soc);
        setLineLocked(5, l);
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
    const char* req = (op == 1) ? "{\"cmd\":\"dpf_regen\"}"
                    : (op == 2) ? "{\"cmd\":\"scan_dtc\"}"
                                : "{\"cmd\":\"clear_dtc\"}";
    int n = udpRpc(req, resp, sizeof(resp), 8000);

    pthread_mutex_lock(&app->mx);
    if (n <= 0) {
        snprintf(app->statusLine, sizeof(app->statusLine), "통신 오류: nbt_diagd 응답 없음 (%d)", n);
        if (op == 1) app->setLineLocked(6, app->statusLine);
        else app->setLineLocked(0, app->statusLine);
    } else if (op == 1 || op == 3) {
        double ok = 0;
        char reason[160] = "";
        jsonNum(resp, "ok", &ok);
        jsonStr(resp, "reason", reason, sizeof(reason));
        snprintf(app->statusLine, sizeof(app->statusLine), "%s: %s",
                 ok > 0.5 ? "완료" : "거부/실패",
                 reason[0] ? reason : (ok > 0.5 ? "정상 처리됨" : "오류"));
        if (op == 1) app->setLineLocked(6, app->statusLine);
        else app->setLineLocked(0, app->statusLine);
    } else if (op == 2) {
        double ok = 0, count = 0;
        jsonNum(resp, "ok", &ok);
        jsonNum(resp, "count", &count);
        for (int i = 0; i < kNumLines; ++i) app->setLineLocked(i, "");
        if (ok < 0.5) {
            app->setLineLocked(0, "스캔 실패: ZGW 연결 확인 필요");
        } else if ((int)count == 0) {
            app->setLineLocked(0, "F11 9개 ECU 정상 (고장코드 0건)");
        } else {
            char hdr[96];
            snprintf(hdr, sizeof(hdr), "스캔 완료: 총 %d건 발견 (상위 %d건 표시)",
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
    if (op == 1) app->setLineLocked(6, busyMsg);
    else app->setLineLocked(0, busyMsg);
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

bool onMainFocus(void* obj, const bmw::Parcel& p) {
    F11App* app = static_cast<F11App*>(obj);
    bool gain = true;
    p.readBool(gain);
    app->focused = gain;
    if (gain) {
#if F11_PLUGIN_MODE == 2
        pthread_mutex_lock(&app->mx);
        if (app->lines[0][0] == '\0') {
            app->setLineLocked(0, "9개 ECU 고장코드 스캔 버튼을 누르세요.");
        }
        pthread_mutex_unlock(&app->mx);
#endif
        app->refreshTelemetry();
        app->pushToHmi();
        if (!app->poll.active && app->plugin) {
            app->poll.active = true;
            app->plugin->post(&app->poll, kPollMs);
        }
    }
    return true;
}

bool onActRun1(void* obj, const bmw::Parcel&) {
    F11App* app = static_cast<F11App*>(obj);
#if F11_PLUGIN_MODE == 2
    spawnCmd(app, 2, "F11 9개 ECU 고장코드 스캔 중...");
#else
    (void)app;
#endif
    return true;
}

bool onConfirmYes(void* obj, const bmw::Parcel&) {
    F11App* app = static_cast<F11App*>(obj);
#if F11_PLUGIN_MODE == 1
    spawnCmd(app, 1, "DPF 강제 재생 요청 전송 중...");
#elif F11_PLUGIN_MODE == 2
    spawnCmd(app, 3, "고장코드 일괄 삭제 요청 중 (시동 OFF 확인)...");
#else
    (void)app;
#endif
    return true;
}

bool onConfirmNo(void*, const bmw::Parcel&) {
    return true;
}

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

    bmw::ActionDelegate focusDel = { app, &onMainFocus };
    app->plugin->addHandler(kStateMain, 1, focusDel);

#if F11_PLUGIN_MODE == 1 || F11_PLUGIN_MODE == 2
    bmw::ActionDelegate yesDel = { app, &onConfirmYes };
    bmw::ActionDelegate noDel = { app, &onConfirmNo };
    app->plugin->addHandler(kActConfirmYes, yesDel);
    app->plugin->addHandler(kActConfirmNo, noDel);
#endif
#if F11_PLUGIN_MODE == 2
    bmw::ActionDelegate run1Del = { app, &onActRun1 };
    app->plugin->addHandler(kActRun1, run1Del);
#endif

    g_f11Created = true;
    app->plugin->start();
    /* CRITICAL: AppFramework expects bmw::IPluginApp* (the bmw::PluginApp* itself), NOT wrapper F11App*! */
    return app->plugin;
}

void pluginDestroy(void* p) {
    if (!g_f11Created) return;
    F11App* app = &g_f11App;
    app->stopping = true;
    app->focused = false;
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
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {
    1, 0,
    kPluginName,
    "mulab1130-max",
    &pluginCreate,
    &pluginDestroy
};
}
