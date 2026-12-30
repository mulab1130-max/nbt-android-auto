// nbt_cluster - Android Auto turn-by-turn in the 6WB instrument cluster (version 2, 2026-11-08).
//
// The cluster draws the navigation graphics itself: the NBT remote-controls a graphics terminal in it over MOST
// (device 0x0101, FBlock 0x82 "HUDTerminal", inst 00; see docs/CLUSTER-HUDTERMINAL.md). Car-verified commands
// (OpType 6 StartResultAck, tx 4, payload = instance u16 + parameters):
//   204 [inst][0|1]                  visibility (0x17 = whole guidance area)
//   210 [inst][01 Latin-1 text 00]    text: 0x1A street (top line, right-aligned, ~15 chars), 0x1B distance (big,
//                                    ~5 chars), 0x1C unit (small, ~3 chars); a street outside Latin-1 as
//                                    [00 UTF-16BE text 00 00] (cluster_text.hpp)
//   21D [inst][item][03 filled | 02 line][n][n x (x i16, y i16)]   polygon / polyline (0x1F: junction-view plane, in
//                                    perspective, about 233 x 206, visible from y ~70 down)
//   21B [inst][colour 0..19]         colour of the following items
//   220 [inst]                       remove all items
//   227 [0x35][i32 value][i8 2]      distance bar
// Display logic (user, 2026-11-08, revised): bottom = the CURRENT step (AA step 0) as the big arrow, its distance as the
// bar (full from 1 km on, empty at the maneuver; no number). Top line = the FOLLOWING step (AA step 1): its street in
// 0x1A (the phone sends no distance for it, so 0x1B/0x1C stay empty).
// The iDrive navigation has priority: a HUDTerminal result that matches none of our own recent commands means the NBT
// draws a route itself; then nothing is sent until 20 s after its last activity.
// Reads /fs/ram3/nbt-aa-native/nav.state (written by the AA session from the phone's navigation status).
// usage: nbt_cluster [--seconds N]      Needs LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib (DSI library).
#include "most/client.hpp"
#include "cluster_text.hpp"
#include "cluster_arrows.hpp"
#include "cluster_detect.hpp"
#include "f11_speedcam.hpp"
#include "f11_hud_idle.hpp"
#include "f11_alert.hpp"
#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>

namespace {
volatile sig_atomic_t g_stop = 0;
void onSignal(int) { g_stop = 1; }
long long nowMs() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

const uint16_t kKombi = 0x0101;
const uint8_t kFb = 0x82;
const unsigned kIconA = 0x18, kIconB = 0x19;         // RoadIcon bitmap areas, 305 x 44 (the top line)
const unsigned kLanes = 0x23, kLanesAlt = 0x24;     // flat strip at the bottom, 283 x 40: lane row
const unsigned kArea = 0x17, kStreet = 0x1a, kDist = 0x1b, kUnit = 0x1c, kDraw = 0x1f, kOther = 0x20, kBar = 0x35;
// 6WA (extended black-panel cluster, car 2026-12-09): flat 2D arrow double-buffer (0x05/0x06, ~48..124 x 37..107),
// big distance (0x03), small unit (0x04), overall container (0x01); no street, road shield, lanes or distance bar.
struct ClusterLayout {
    unsigned area, dist, unit, drawA, drawB, street, bar;
};
const ClusterLayout k6wa = { 0x01, 0x03, 0x04, 0x05, 0x06, 0, 0 };
// F15 windscreen HUD, captured on the car with an iDrive route active.
const ClusterLayout kF15Hud = { 0x01, 0x10, 0x0D, 0x04, 0x05, 0x0C, 0x13 };
bool g_6wa = false;
// 6WA + windscreen HUD (F31, discussion 38): the factory navigation draws the HUD arrow into a second double-buffer
// 0x07/0x08 inside the same 82/00; the iDrive "HUD navigation" setting decides which display renders: ON = HUD shows
// 0x07/0x08 and the cluster's nav area stays blank, OFF = cluster shows 0x05/0x06. The factory always draws both pairs.
// ImageGetSize (C04) answers op=F 05 on this cluster, so the HUD geometry comes from the factory's own HUD polygons
// (a left turn: stem x 60, y 73 -> 36, arm to x 39, head tip x 33, top y 29): the 6WA cluster arrow (box x 48..124,
// y 37..107, centre ~86,72) is scaled by g_hudScale around that centre onto the HUD centre g_hudCx/g_hudCy.
// From Tobias-vdp-mlm's patch in discussion 38, not yet run in a car, so off unless asked for: --6wa-hud turns it on
// (nbt-aa-boot.sh: when $P/hud-6wa exists), --hud S,CX,CY also sets the geometry (the file's one line, if any).
const unsigned k6waHudA = 0x07, k6waHudB = 0x08;
// The HUD's texts (F10 2013, 6WA + HUD, car 2026-12-13: a label "Txx" written into each of 0x09..0x12 with fkt 210 and
// shown with 204 while the CarPlay arrow was in the HUD): 0x0C is the small top line (the street), 0x10 the big
// distance, 0x0D the small unit to its right. 0x09..0x0B refuse text (op 9); 0x0E, 0x0F, 0x11 and 0x12 take it (op D)
// but nothing was seen in the HUD. The top line showed 21 characters ("ETA 31 MIN - SONG NAM" of a longer text), the unit
// field 4 ("LIMI" of "LIMIT"). 0x13 is the distance bar: 227 [00 13][00 00 00 80][02] was accepted (op D) and a
// vertical bar appeared left of the arrow; its scale is not measured yet, so the bar is not sent. 0x14..0x16 exist but
// are no texts (error 06), 0x17 and up do not exist (error 07), nor does the 6WB's bar 0x35.
const unsigned k6waHudStreet = 0x0C, k6waHudDist = 0x10, k6waHudUnit = 0x0D;
const int k6waHudCols = 21;   // the top line's width (above); the 6WB's street field has 15
bool g_hud = false;
double g_hudScale = 0.63, g_hudCx = 60, g_hudCy = 51;
const double k6waCx = 86, k6waCy = 72;
bool g_xf = false;                                   // polyline(): map the 6WA cluster geometry onto the HUD surface
volatile int g_probeFktDone = 0, g_probeFktHasC01 = 0, g_probeC04 = -1, g_probeC04Op = -1;
volatile long long g_probeC04T = -1;                 // when the C04 answer came (ms), for the log
uint8_t g_probeFktRaw[64]; size_t g_probeFktLen = 0;   // the FktIDs answer as it came, for the log
const uint8_t kColour = 0x02;                        // white in the palette test
const uint8_t kLaneGrey = 0x0e;                      // grey in the palette test (lanes not to take)
const uint8_t kLaneLine = 0x03;                      // lane outlines
const uint8_t kLine = 0x06;                          // outline width (219): 0x16 was far too thick (car 2026-11-08)
const char* const kNav = "/fs/ram3/nbt-aa-native/nav.state";
const char* const kAaState = "/fs/ram3/nbt-aa-state";
const char* const kF11Overlay = "/fs/ram3/nbt-f11-diag-overlay";
const char* const kTripFile = "/fs/ram3/nbt-aa-trip";
const char* const kCamIncludeC = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/cam-include-c";
const char* const kNoticeTsPath = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/notice.ts";
const char* const kNoticeOffPath = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/notice-off";
const char* const kHudIdleOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-idle-off";
const char* const kHudEtaOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-eta-off";
const char* const kHud3dOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-3d-off";
const char* const kHudSlabOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-slab-off";
const char* const kHudInvertOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-invert-off";
const char* const kHudColdOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-cold-off";
const char* const kHudDpfOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-dpf-off";
const char* const kHudPaletteFile = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-palette";
const char* const kHudPaletteTest = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-palette-test";
const char* const kHeadlightsFile = "/fs/ram3/nbt-aa-headlights";
const char* const kGearFile = "/fs/ram3/nbt-aa-gear";
const char* const kLastHeadingFile = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/last-heading";

struct HudPalette {
    uint8_t white;
    uint8_t orange;
    uint8_t dimDay;
    uint8_t dimNight;
    uint8_t north;
    uint8_t pointer;
    // Car-verified F11 6WA+HUD daytime palette (headlights OFF, 2026-12-22):
    // 0 = white, 2 = orange, 13 = translucent white/grey, 3 = translucent orange. No green exists in 0..19.
    HudPalette() : white(0x00), orange(0x02), dimDay(0x0D), dimNight(0x03), north(0x02), pointer(0x02) {}
};

uint8_t clampPaletteIdx(int v) {
    if (v < 0) return 0;
    if (v > 19) return 19;
    return (uint8_t)v;
}

HudPalette readHudPalette() {
    HudPalette p;
    FILE* f = fopen(kHudPaletteFile, "r");
    if (!f) return p;
    int w = 0, o = 0, dd = 0, dn = 0, nt = 0, pt = 0;
    const int n = fscanf(f, "%d,%d,%d,%d,%d,%d", &w, &o, &dd, &dn, &nt, &pt);
    if (n >= 4) {
        p.white = clampPaletteIdx(w);
        p.orange = clampPaletteIdx(o);
        p.dimDay = clampPaletteIdx(dd);
        p.dimNight = clampPaletteIdx(dn);
        p.north = (n >= 5) ? clampPaletteIdx(nt) : p.orange;
        p.pointer = (n >= 6) ? clampPaletteIdx(pt) : p.white;
    }
    fclose(f);
    return p;
}

pthread_mutex_t g_vehMx = PTHREAD_MUTEX_INITIALIZER;
unsigned g_vehAddr = 0, g_vehInst = 0;
bool g_vehAsk = false;
int g_mostDayNight = -1;      // 0 = day, 1 = night, -1 = not yet received/valid
int g_mostDayNightRaw = -1;
int g_mostDimmerRaw = -1;     // diagnostic passive tap of 05/222 Dimmer

void onMostInfo(uint32_t id, const uint8_t* p, uint32_t len, void*) {
    if (id != 0xC0000001u || len < 4) return;
    const uint32_t n = nbt::most::rdLe32(p);
    unsigned addr = 0, inst = 0;
    bool have = false;
    for (uint32_t i = 0; i < n && 4 + i * 4 + 4 <= len; ++i) {
        const unsigned a = nbt::most::rdLe16(p + 4 + i * 4);
        const unsigned key = nbt::most::rdLe16(p + 6 + i * 4);
        if ((key >> 8) != 0x05) continue;
        const unsigned ins = key & 0xff;
        if (!have || ins == 0x00) {
            addr = a;
            inst = ins;
            have = true;
            if (ins == 0x00) break;
        }
    }
    if (!have) return;
    pthread_mutex_lock(&g_vehMx);
    if (addr != g_vehAddr || inst != g_vehInst) {
        g_vehAddr = addr;
        g_vehInst = inst;
        g_vehAsk = true;
    }
    pthread_mutex_unlock(&g_vehMx);
}

int readMostDayNightRaw() {
    pthread_mutex_lock(&g_vehMx);
    const int raw = g_mostDayNightRaw;
    pthread_mutex_unlock(&g_vehMx);
    return raw;
}

// Car day/night: prefer MOST 05/C31 DayNight_ChangeOver (1 = day, 2 = night),
// falling back to /fs/ram3/nbt-aa-headlights until a valid MOST value arrives.
// Returns 1 = night, 0 = day, -1 = unknown.
int readCarNight() {
    pthread_mutex_lock(&g_vehMx);
    const int dn = g_mostDayNight;
    pthread_mutex_unlock(&g_vehMx);
    if (dn >= 0) return dn;
    char b[96];
    FILE* hf = fopen(kHeadlightsFile, "r");
    if (!hf) return -1;
    const size_t n = fread(b, 1, sizeof(b) - 1, hf);
    fclose(hf);
    if (n == 0) return -1;
    b[n] = 0;
    const char* p = strstr(b, "\"headlights\":");
    if (!p) return -1;
    p += 13;
    if (*p < '0' || *p > '9') return -1;
    return atoi(p) != 0 ? 1 : 0;
}

// Periodic non-commercial freeware notice: fires once every 90-150 days (randomized) for 8 s when HUD is idle.
bool freewareNoticeActive(long long nowMs) {
    static bool checked = false;
    static long long showUntil = 0;
    if (!checked && nowMs > 30000) {
        checked = true;
        if (access(kNoticeOffPath, F_OK) == 0) return false;
        const long long nowSec = (long long)time(0);
        if (nowSec > 1700000000LL) {
            long long dueSec = 0;
            FILE* f = fopen(kNoticeTsPath, "r");
            if (f) {
                if (fscanf(f, "%lld", &dueSec) != 1) dueSec = 0;
                fclose(f);
            }
            srand((unsigned)(nowSec ^ (long long)getpid()));
            if (dueSec <= 0) {
                // First run: schedule first notice 60..120 days from now
                const long long nextDue = nowSec + (long long)(60 + (rand() % 61)) * 86400LL;
                FILE* out = fopen(kNoticeTsPath, "w");
                if (out) { fprintf(out, "%lld\n", nextDue); fclose(out); }
            } else if (nowSec >= dueSec) {
                showUntil = nowMs + 8000;
                const long long nextDue = nowSec + (long long)(90 + (rand() % 61)) * 86400LL;
                FILE* out = fopen(kNoticeTsPath, "w");
                if (out) { fprintf(out, "%lld\n", nextDue); fclose(out); }
            }
        }
    }
    return showUntil > 0 && nowMs < showUntil;
}

nbt::most::Client g_most;

void vehicleDayNightIfNeeded() {
    if (g_most.state() != nbt::most::kUp) return;
    const unsigned me = g_most.deviceId();
    if (!me) return;
    pthread_mutex_lock(&g_vehMx);
    const bool ask = g_vehAsk && g_vehAddr;
    const unsigned addr = g_vehAddr, inst = g_vehInst;
    if (ask) g_vehAsk = false;
    pthread_mutex_unlock(&g_vehMx);
    if (!ask) return;
    nbt::most::Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0;
    m.dst = (uint16_t)addr; m.src = (uint16_t)me; m.fblock = 0x05; m.inst = (uint8_t)inst; m.hdrTag = 0xFFFFu;
    m.fkt = 0x001; m.opType = 0x0;
    const uint8_t reg[5] = { 0x01, (uint8_t)(me >> 8), (uint8_t)me, 0x0C, 0x31 };
    m.data.assign(reg, reg + 5);
    bool ok = g_most.send(m);
    m.fkt = 0xC31; m.opType = 0x1;
    m.data.clear();
    ok = g_most.send(m) && ok;
    printf("[cluster] Vehicle 05/%02X at %04X: DayNight_ChangeOver (0xC31) notify+Get: %s\n", inst, addr, ok ? "sent" : "FAILED");
}

// ---- own commands vs. the iDrive navigation's ----------------------------------------------------------------------
struct Pending { uint16_t fkt; uint8_t inst0, inst1; long long t; bool used; };
Pending g_pend[128];
unsigned g_pendNext = 0;
pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
volatile long long g_bmwUntil = 0;
volatile int g_carMin = -1;                          // the car's clock, minutes of the day (on-board computer, below)
volatile long long g_carMinAt = 0;
volatile unsigned g_bmwResults = 0;

bool g_probe = false;                                // --bmp: log every HUDTerminal answer
void put16(std::vector<uint8_t>& b, int v) { b.push_back((uint8_t)((v >> 8) & 0xff)); b.push_back((uint8_t)(v & 0xff)); }
void send(uint16_t fkt, const std::vector<uint8_t>& data, uint32_t tx = 4) {
    nbt::most::Msg m;
    m.txType = tx; m.varTag = 1; m.varVal = 0;      // HUDTerminal: transmission type 4, TXControl 0 (as the NBT sets it)
    m.dst = kKombi; m.src = 0; m.fblock = kFb; m.inst = 0; m.fkt = fkt; m.opType = 6; m.hdrTag = 0xFFFFu;
    m.data = data;
    pthread_mutex_lock(&g_mx);
    Pending& p = g_pend[g_pendNext++ % 128];
    p.fkt = fkt; p.inst0 = data.size() > 0 ? data[0] : 0; p.inst1 = data.size() > 1 ? data[1] : 0; p.t = nowMs(); p.used = false;
    pthread_mutex_unlock(&g_mx);
    g_most.send(m);
    usleep((fkt == 0x21Du && g_6wa) ? 5000 : 15000);   // faster 6WA polygon bursts while keeping 15 ms pacing elsewhere
}
// results of the cluster go to the NBT's own client; we see them on the tap. One that matches none of our commands of
// the last 8 s = the iDrive navigation draws.
// --bench: time from sending an ImageAddBitmap to its answer
volatile unsigned g_benchInst = 0; volatile int g_benchOp = -1; volatile long long g_benchT = 0;
void onMsg(const nbt::most::View& m, nbt::most::MsgClass cls, void*) {
    if (m.fblock == 0x05 && m.fkt == 0xC31) {
        if (m.op == 0xC && m.len >= 1) {
            const int v = (int)m.data[0];
            bool changed = false;
            pthread_mutex_lock(&g_vehMx);
            if (v != g_mostDayNightRaw) {
                g_mostDayNightRaw = v;
                changed = true;
            }
            if (v == 1) g_mostDayNight = 0;
            else if (v == 2) g_mostDayNight = 1;
            pthread_mutex_unlock(&g_vehMx);
            if (changed)
                printf("[cluster] MOST 05/C31 DayNight_ChangeOver=%d (src=%04X inst=%02X)\n",
                       v, (unsigned)m.src, (unsigned)m.inst);
        } else if (m.op == 0xF || m.op == 0x9) {
            static bool errLogged = false;
            if (!errLogged) {
                errLogged = true;
                printf("[cluster] MOST 05/C31 error op=%X (src=%04X inst=%02X)\n",
                       (unsigned)m.op, (unsigned)m.src, (unsigned)m.inst);
            }
        }
    }
    if (m.fblock == 0x05 && m.fkt == 0x222 && m.op == 0xC && m.len >= 1) {
        const int v = (int)m.data[0];
        bool changed = false;
        pthread_mutex_lock(&g_vehMx);
        if (v != g_mostDimmerRaw) {
            g_mostDimmerRaw = v;
            changed = true;
        }
        pthread_mutex_unlock(&g_vehMx);
        if (changed)
            printf("[cluster] MOST 05/222 Dimmer=%u (src=%04X inst=%02X)\n",
                   (unsigned)v, (unsigned)m.src, (unsigned)m.inst);
    }
    if (m.fblock == 0xE0 && m.src == kKombi && m.fkt == 0x515 && m.op == 0xC && m.len >= 5 && m.data[3] < 24 && m.data[4] < 60) {
        g_carMinAt = nowMs(); g_carMin = m.data[3] * 60 + m.data[4];   // the car's clock, for the arrival time
    }
    if (m.fblock == kFb && m.src == kKombi && m.fkt == 0x000 && m.op == 0xC && !g_probeFktDone) {
        g_probeFktHasC01 = cdetect::listsC01(m.data, m.len) ? 1 : 0;   // a 6WA lists C01 too (cluster_detect.hpp)
        g_probeFktLen = m.len < sizeof(g_probeFktRaw) ? m.len : sizeof(g_probeFktRaw);
        memcpy(g_probeFktRaw, m.data, g_probeFktLen);
        g_probeFktDone = 1;
    }
    if (m.fblock == kFb && m.src == kKombi && m.fkt == 0xC04 && cdetect::c04Answer(m.op) >= 0 && g_probeC04 < 0) {
        g_probeC04 = cdetect::c04Answer(m.op);   // ErrorAck (9) too: discussion 38 (cluster_detect.hpp)
        g_probeC04T = nowMs();
    }
    if (m.fblock == kFb && m.src == kKombi && m.fkt == 0xC04 && g_probeC04Op < 0)   // any answer's op, for the log: two
        g_probeC04Op = m.op;   // 6WA cars (JayJay3071/nbt-android-auto #104, #108) were detected as 6WB with C04(17)=-1
    if (g_benchInst && m.fblock == kFb && m.fkt == 0xC05) {
        if (cls == nbt::most::kTxStatus) printf("[bench] transmit status %u\n", (unsigned)m.varVal);
        else if (m.src == kKombi && m.len >= 2 && (unsigned)((m.data[0] << 8) | m.data[1]) == g_benchInst && g_benchOp < 0) {
            g_benchT = nowMs(); g_benchOp = m.op;
        }
    }
    if (g_probe && m.fblock == kFb && m.src == kKombi && (m.fkt >= 0xC00 || m.fkt == 0x300 || m.op != 0xD)) {
        char hex[100] = ""; size_t o = 0;
        for (size_t i = 0; i < m.len && i < 24; ++i) o += snprintf(hex + o, sizeof(hex) - o, "%02X ", m.data[i]);
        printf("[bmp] answer fkt %03X op %X tx %u len %u: %s\n", m.fkt, m.op, m.txType, (unsigned)m.len, hex);
    }
    if (m.fblock == kFb && m.src == kKombi && m.op == 0xF && m.fkt != 0xC04) {
        static long long lastErrLog = 0;
        const long long te = nowMs();
        if (te - lastErrLog > 1000) {
            lastErrLog = te;
            char hex[80] = ""; size_t o = 0;
            for (size_t i = 0; i < m.len && i < 16 && o + 4 < sizeof(hex); ++i)
                o += snprintf(hex + o, sizeof(hex) - o, "%02X ", m.data[i]);
            printf("[cluster] ErrorAck fkt %03X len %u: %s\n", m.fkt, (unsigned)m.len, hex);
        }
    }
    if (m.fblock != kFb || m.src != kKombi || m.op != 0xD) return;
    const long long t = nowMs();
    bool ours = false;
    pthread_mutex_lock(&g_mx);
    for (unsigned i = 0; i < 128 && !ours; ++i) {
        Pending& p = g_pend[i];
        if (!p.used && p.fkt == m.fkt && t - p.t < 8000 && (m.len < 2 || (m.data[0] == p.inst0 && m.data[1] == p.inst1))) {
            p.used = true; ours = true;
        }
    }
    pthread_mutex_unlock(&g_mx);
    if (!ours) {
        // the iDrive navigation draws in bursts (polygons 21D, buffer swaps 20E, cursor C06, bar 227): only several foreign
        // drawing results within 3 s count (car 2026-11-08: single stray results made v2 yield wrongly)
        static long long first = 0; static unsigned count = 0;
        const bool drawing = m.fkt == 0x21D || m.fkt == 0x20E || m.fkt == 0xC06 || m.fkt == 0x227 || m.fkt == 0xC09;
        if (t - first > 3000) { first = t; count = 0; }
        if (drawing) ++count;
        static long long lastLog = 0;
        if (t - lastLog > 1000) {
            lastLog = t;
            printf("[cluster] foreign result fkt %03X len %u: %02X %02X %02X %02X (count %u)\n", m.fkt, (unsigned)m.len,
                   m.len > 0 ? m.data[0] : 0, m.len > 1 ? m.data[1] : 0, m.len > 2 ? m.data[2] : 0, m.len > 3 ? m.data[3] : 0, count);
        }
        if (count >= 4) { g_bmwUntil = t + 20000; ++g_bmwResults; }
    }
}

void visible(unsigned inst, bool on) { std::vector<uint8_t> b; put16(b, inst); b.push_back(on ? 1 : 0); send(0x204, b); }
void swapInst(unsigned oldInst, unsigned newInst) { std::vector<uint8_t> b; put16(b, oldInst); put16(b, newInst); send(0x20E, b); }
void clearInst(unsigned inst) { std::vector<uint8_t> b; put16(b, inst); send(0x220, b); }
void colour(unsigned inst, uint8_t c) { std::vector<uint8_t> b; put16(b, inst); b.push_back(c); send(0x21B, b); }
void lineWidth(unsigned inst, uint8_t w) { std::vector<uint8_t> b; put16(b, inst); b.push_back(w); send(0x219, b); }
void bar(int value, unsigned inst = kBar) {
    std::vector<uint8_t> b; put16(b, inst);
    b.push_back(0); b.push_back(0); b.push_back((uint8_t)(value >> 8)); b.push_back((uint8_t)value);   // i32 value
    b.push_back(2); send(0x227, b);
}
void text(unsigned inst, const std::string& iso) {
    std::vector<uint8_t> b; put16(b, inst); b.push_back(1);          // 01: the 6WB shows Latin-1 (car 2026-12-13: š, Ž wrong; cluster_text.hpp)
    for (size_t i = 0; i < iso.size(); ++i) b.push_back((uint8_t)iso[i]);
    b.push_back(0); send(0x210, b);
}
// the street: coding, text and end as ctext::street() made them. One in UTF-16 goes after an empty ISO text, so a
// cluster that refuses UTF-16 shows no street rather than the one before (not car-tested: cluster_text.hpp).
void streetText(unsigned inst, const std::string& coded, bool clearFirst = true) {
    static bool said = false;
    if (ctext::wide(coded)) {
        if (!said) { printf("[cluster] street outside Latin-1: sent in UTF-16\n"); said = true; }
        if (clearFirst) text(inst, "");
    }
    std::vector<uint8_t> b; put16(b, inst); b.insert(b.end(), coded.begin(), coded.end()); send(0x210, b);
}

// 6WA HUD: empty and hide the three texts (k6waHudStreet), so nothing of ours stays in the HUD after the guidance
void hideHudTexts() {
    text(0x02, ""); visible(0x02, false);
    text(k6waHudStreet, ""); text(k6waHudDist, ""); text(k6waHudUnit, "");
    visible(k6waHudStreet, false); visible(k6waHudDist, false); visible(k6waHudUnit, false);
}

// F15/F11 HUD text uses MOST encoding 0 (UTF-16BE). Fit by display columns (Hangul/CJK = 2 cols) so Korean road names never clip.
void hudText(unsigned inst, const std::string& utf8) {
    const std::vector<unsigned> cps = ctext::fitStreet(ctext::codePoints(utf8), k6waHudCols);
    std::vector<uint8_t> b; put16(b, inst); b.push_back(0);
    for (size_t i = 0; i < cps.size(); ++i) put16(b, (int)cps[i]);
    put16(b, 0); send(0x210, b);
}

// everything of ours in a 6WA layout but its area (the caller hides that last, after the HUD mirror)
void hide6wa(const ClusterLayout& layout, bool barShown) {
    if (layout.street) {
        hudText(layout.street, ""); hudText(layout.dist, ""); hudText(layout.unit, "");
        visible(layout.street, false);
    }
    if (barShown && layout.bar) visible(layout.bar, false);
    visible(layout.dist, false); visible(layout.unit, false);
    clearInst(layout.drawA); clearInst(layout.drawB);
}

// ---- arrow geometry: outline of a thick path with an arrow head (plane 0x1F, y grows downwards) ----------------------
typedef carrow::Pt Pt;
unsigned g_item = 0x80;
unsigned g_inst = kDraw;                             // instance the polygons go to
void polyline(const std::vector<Pt>& p, int type) {
    std::vector<uint8_t> b; put16(b, g_inst); put16(b, g_item++); b.push_back((uint8_t)type); b.push_back((uint8_t)p.size());
    for (size_t i = 0; i < p.size(); ++i) {
        int x = p[i].x, y = p[i].y;
        if (g_xf) {   // 6WA cluster geometry -> HUD surface (see k6waHudA)
            x = (int)floor((x - k6waCx) * g_hudScale + g_hudCx + 0.5);
            y = (int)floor((y - k6waCy) * g_hudScale + g_hudCy + 0.5);
        }
        put16(b, x); put16(b, y);
    }
    send(0x21D, b);
}
// ---- the maneuver arrows: cluster_arrows.hpp makes the polygons, fitted into the display's box ----------------------
Pt P(double x, double y) { Pt p; p.x = (int)floor(x + 0.5); p.y = (int)floor(y + 0.5); return p; }
void polyline(const carrow::Shape& s) {
    std::vector<Pt> p;
    for (size_t i = 0; i < s.p.size(); ++i) p.push_back(P(s.p[i].x, s.p[i].y));
    polyline(p, s.type);
}
void drawManeuver(const carrow::Style& st, int type, bool hasAngle, long long angle, const std::string& exits = "") {
    const std::vector<carrow::Poly> v = carrow::maneuver(type, hasAngle, angle, exits, st);
    for (size_t i = 0; i < v.size(); ++i) polyline(v[i].p, v[i].type);
}

// Draws 3D perspective filled polygons into g_inst, emitting 21B colour switches between dim and main roles.
bool drawManeuver3d(const carrow::Style& st, int type, bool hasAngle, long long angle,
                    uint8_t mainCol, uint8_t dimCol, bool sendMainCol, bool withSlab = true) {
    const std::vector<carrow::Poly3D> v = carrow::maneuver3d(type, hasAngle, angle, st, withSlab);
    int curRole = -1;
    bool sentAnyColour = false;
    for (size_t i = 0; i < v.size(); ++i) {
        const int role = (int)v[i].role;
        if (role != curRole) {
            if (role == (int)carrow::kRoleDim) {
                colour(g_inst, dimCol);
                sentAnyColour = true;
            } else if (sendMainCol || curRole == (int)carrow::kRoleDim) {
                colour(g_inst, mainCol);
                sentAnyColour = true;
            }
            curRole = role;
        }
        polyline(v[i].p, v[i].type);
    }
    return sentAnyColour;
}

// Unified cached reader for /fs/ram3/f11-most-live (replaces 2x fopen per 40ms loop).
// Uses stat(mtime, size) + 150ms throttle; TTL expiry is still evaluated against `now` every call.
struct MostLiveSnapshot {
    bool valid;
    long long dpfStamp;
    f11hud::DpfHudSample dpf;
    long long driveStamp;
    f11hud::ColdSample cold;
    f11alert::AlertExtraSample extra;
    long long tjaStamp;
    int tjaRaw;
    bool hasTjaRaw;
    bool tjaBool;
    MostLiveSnapshot() : valid(false), dpfStamp(0), driveStamp(0), tjaStamp(0), tjaRaw(0), hasTjaRaw(false), tjaBool(false) {}
};

void refreshMostLiveCache(long long now, MostLiveSnapshot& cache) {
    static long long sLastCheckMs = -1;
    static time_t sLastMtime = 0;
    static off_t sLastSize = -1;
    if (sLastCheckMs >= 0 && now >= sLastCheckMs && now - sLastCheckMs < 150) {
        return;
    }
    sLastCheckMs = now;
    struct stat st;
    if (stat("/fs/ram3/f11-most-live", &st) != 0) {
        cache = MostLiveSnapshot();
        sLastMtime = 0;
        sLastSize = -1;
        return;
    }
    if (cache.valid && st.st_mtime == sLastMtime && st.st_size == sLastSize) {
        return;
    }
    FILE* mf = fopen("/fs/ram3/f11-most-live", "r");
    if (!mf) return;
    sLastMtime = st.st_mtime;
    sLastSize = st.st_size;
    MostLiveSnapshot next;
    next.valid = true;
    char line[600];
    int rowIdx = 0;
    while (fgets(line, sizeof(line), mf) && rowIdx < 4) {
        long long stamp = 0;
        const char* sp = strchr(line, ' ');
        if (sp && sscanf(line, "%lld", &stamp) == 1 && stamp > 0) {
            const char* js = sp + 1;
            if (rowIdx == 0) {
                if (f11hud::parseDpfLiveJson(js, next.dpf)) next.dpfStamp = stamp;
            } else if (rowIdx == 1 || strstr(js, "\"drive_mask\":")) {
                if (strstr(js, "\"drive_mask\":")) {
                    f11hud::parseDriveLiveJson(js, next.cold);
                    f11alert::parseDriveExtraJson(js, next.extra);
                    next.driveStamp = stamp;
                }
            } else if (rowIdx == 3) {
                next.tjaStamp = stamp;
                const char* raw = strstr(js, "\"tja_raw\":");
                if (raw) {
                    next.hasTjaRaw = true;
                    next.tjaRaw = atoi(raw + 10);
                    next.tjaBool = (next.tjaRaw == 0x21);
                } else {
                    next.hasTjaRaw = false;
                    next.tjaBool = (strstr(js, "\"tja\":1") != 0);
                }
            }
        }
        ++rowIdx;
    }
    fclose(mf);
    cache = next;
}

bool readTjaFromCache(const MostLiveSnapshot& cache, long long now, bool& explicitOff) {
    explicitOff = false;
    if (cache.valid && cache.tjaStamp > 0 && cache.tjaStamp <= now && now - cache.tjaStamp <= 5000) {
        if (cache.hasTjaRaw) {
            explicitOff = (cache.tjaRaw != 0x20 && cache.tjaRaw != 0x21);
            return cache.tjaRaw == 0x21;
        }
        return cache.tjaBool;
    }
    static long long sLastOverlayCheckMs = -1;
    static bool sOverlayTja = false;
    if (sLastOverlayCheckMs >= 0 && now >= sLastOverlayCheckMs && now - sLastOverlayCheckMs < 500) {
        return sOverlayTja;
    }
    sLastOverlayCheckMs = now;
    sOverlayTja = false;
    struct stat st;
    if (stat(kF11Overlay, &st) != 0) return false;
    if (time(0) - st.st_mtime > 10) return false;
    FILE* fp = fopen(kF11Overlay, "r");
    if (!fp) return false;
    char buf[512];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = 0;
    const char* p = strstr(buf, "tja=");
    sOverlayTja = (p && atoi(p + 4) > 0);
    return sOverlayTja;
}

f11hud::ColdSample readColdFromCache(const MostLiveSnapshot& cache, long long now) {
    if (!cache.valid || cache.driveStamp <= 0) return f11hud::ColdSample();
    if (cache.driveStamp - now > 2000LL || now - cache.driveStamp > 10000LL) return f11hud::ColdSample();
    return cache.cold;
}

f11hud::DpfHudSample readDpfFromCache(const MostLiveSnapshot& cache, long long now) {
    if (!cache.valid || cache.dpfStamp <= 0) return f11hud::DpfHudSample();
    if (cache.dpfStamp - now > 2000LL || now - cache.dpfStamp > 15000LL) return f11hud::DpfHudSample();
    return cache.dpf;
}

void fillRect(int x0, int y0, int x1, int y1) {
    std::vector<Pt> r;
    r.push_back(P(x0, y0)); r.push_back(P(x1, y0)); r.push_back(P(x1, y1)); r.push_back(P(x0, y1));
    polyline(r, 3);
}

// OEM camcorder-style speed camera icon from thick FILLED polygons only (type 3):
// rounded-square frame + camcorder body + right lens cone + left stub + "++" inside body.
// Cluster box x 48..124, y 37..107.
void drawCamIcon6wa() {
    // 1) Outer rounded-square frame (x 50..122, y 39..105, 5 px bars + chamfered corner quads)
    fillRect(58, 39, 114, 44);   // top
    fillRect(58, 100, 114, 105); // bottom
    fillRect(50, 47, 55, 97);    // left
    fillRect(117, 47, 122, 97);  // right
    {
        std::vector<Pt> q;
        q.push_back(P(50, 47)); q.push_back(P(58, 39)); q.push_back(P(61, 43)); q.push_back(P(54, 50));
        polyline(q, 3); // top-left bevel
        q.clear();
        q.push_back(P(114, 39)); q.push_back(P(122, 47)); q.push_back(P(118, 50)); q.push_back(P(111, 43));
        polyline(q, 3); // top-right bevel
        q.clear();
        q.push_back(P(50, 97)); q.push_back(P(54, 94)); q.push_back(P(61, 101)); q.push_back(P(58, 105));
        polyline(q, 3); // bottom-left bevel
        q.clear();
        q.push_back(P(122, 97)); q.push_back(P(114, 105)); q.push_back(P(111, 101)); q.push_back(P(118, 94));
        polyline(q, 3); // bottom-right bevel
    }
    // 2) Left stub
    fillRect(58, 68, 64, 76);
    // 3) Inner camcorder body outline (x 64..98, y 59..85, 4 px bars)
    fillRect(64, 59, 98, 63);
    fillRect(64, 81, 98, 85);
    fillRect(64, 59, 68, 85);
    fillRect(94, 59, 98, 85);
    // 4) Right lens cone frame (x 98..112, y 60..84)
    {
        std::vector<Pt> topCone;
        topCone.push_back(P(98, 66)); topCone.push_back(P(112, 60));
        topCone.push_back(P(112, 64)); topCone.push_back(P(98, 70));
        polyline(topCone, 3);
        std::vector<Pt> botCone;
        botCone.push_back(P(98, 74)); botCone.push_back(P(112, 80));
        botCone.push_back(P(112, 84)); botCone.push_back(P(98, 78));
        polyline(botCone, 3);
    }
    fillRect(108, 60, 112, 84);
    // 5) Two "+" crosshairs inside body (centres 74,72 and 88,72; 9x3 + 3x9 filled rects)
    fillRect(70, 71, 79, 74);
    fillRect(73, 68, 76, 77);
    fillRect(84, 71, 93, 74);
    fillRect(87, 68, 90, 77);
}
bool drawAlertIcon6wa(f11alert::AlertId id, uint8_t normalCol, uint8_t warnCol) {
    const std::vector<f11hud::Poly> polys = f11alert::alertIconPolys(id);
    int curRole = -1;
    bool sentAny = false;
    for (size_t i = 0; i < polys.size(); ++i) {
        const int role = (int)polys[i].role;
        if (role != curRole) {
            colour(g_inst, role == (int)f11hud::kIdleNorth ? warnCol : normalCol);
            sentAny = true;
            curRole = role;
        }
        std::vector<Pt> pts;
        for (size_t j = 0; j < polys[i].p.size(); ++j) pts.push_back(P(polys[i].p[j].x, polys[i].p[j].y));
        polyline(pts, 3);
    }
    return sentAny;
}

f11alert::AlertConfig readAlertConfig() {
    static const char* const kBase = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/";
    f11alert::AlertConfig cfg;
    char path[128];
    snprintf(path, sizeof(path), "%salert-vol", kBase);
    FILE* f = fopen(path, "r");
    if (f) {
        int v = cfg.volPct;
        if (fscanf(f, "%d", &v) == 1) {
            if (v < 0) v = 0;
            if (v > 100) v = 100;
            cfg.volPct = v;
        }
        fclose(f);
    }
    cfg.enWarmup = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-warmup-off", F_OK) != 0);
    cfg.enColdLoad = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-coldload-off", F_OK) != 0);
    cfg.enLowVolt = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-lowvolt-off", F_OK) != 0);
    cfg.enOverspeed = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-overspeed-off", F_OK) != 0);
    cfg.enDpfStartEnd = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-dpf-off", F_OK) != 0);
    cfg.enTja = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-tja-off", F_OK) != 0);
    cfg.enOvertemp = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-overtemp-off", F_OK) != 0);
    cfg.enDpfPark = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-dpfpark-off", F_OK) != 0);
    cfg.enTurboCooldown = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-cooldown-off", F_OK) != 0);
    cfg.enDpfSoon = (access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/alert-dpfsoon-off", F_OK) != 0);
    return cfg;
}

void emitAlertSound(int toneId, int volPct) {
    if (toneId <= 0 || volPct <= 0) return;
    static long sAlertSeq = 1;
    // Share sequence space with aa_entry_plugin preview writes by reading current seq if present.
    FILE* rf = fopen("/fs/ram3/nbt-f11-alert", "r");
    if (rf) {
        long cur = 0;
        if (fscanf(rf, "%ld", &cur) == 1 && cur >= sAlertSeq) sAlertSeq = cur + 1;
        fclose(rf);
    }
    const char* tmp = "/fs/ram3/nbt-f11-alert.tmp";
    FILE* wf = fopen(tmp, "w");
    if (!wf) return;
    fprintf(wf, "%ld %d %d\n", sAlertSeq++, toneId, volPct);
    fclose(wf);
    rename(tmp, "/fs/ram3/nbt-f11-alert");
}

bool drawIdleGearTape6wa(const std::string& gear, bool hasHeading, double headingDeg, bool tjaActive,
                         bool coldIcon, bool coldAlert,
                         uint8_t normalCol, uint8_t northCol, uint8_t ptrCol, bool sendNormal) {
    const std::vector<f11hud::Poly> polys = f11hud::gearTapePolys(gear, hasHeading, headingDeg, tjaActive, coldIcon, coldAlert);
    int curRole = -1;
    bool sentAny = false;
    for (size_t i = 0; i < polys.size(); ++i) {
        const int role = (int)polys[i].role;
        if (role != curRole) {
            if (role == (int)f11hud::kIdleNorth) {
                colour(g_inst, northCol); sentAny = true;
            } else if (role == (int)f11hud::kIdlePointer) {
                colour(g_inst, ptrCol); sentAny = true;
            } else if (sendNormal || curRole != -1) {
                colour(g_inst, normalCol); sentAny = true;
            }
            curRole = role;
        }
        std::vector<Pt> pts;
        for (size_t j = 0; j < polys[i].p.size(); ++j) pts.push_back(P(polys[i].p[j].x, polys[i].p[j].y));
        polyline(pts, 3);
    }
    return sentAny;
}
void detectCluster() {
    nbt::most::Msg q;
    q.txType = 0; q.varTag = 1; q.varVal = 0;
    q.dst = kKombi; q.src = 0; q.fblock = kFb; q.inst = 0; q.fkt = 0x000; q.opType = 1; q.hdrTag = 0xFFFFu;
    g_most.send(q);
    std::vector<uint8_t> b; put16(b, kArea); b.push_back(1);
    const long long tq = nowMs();
    send(0xC04, b);
    // a 6WA answers this C04 with op=F 05 only ~3.3 s later; the old 2 s wait gave up before that (cluster_detect.hpp)
    while (cdetect::waiting(g_probeFktDone != 0, g_probeC04, nowMs() - tq) && !g_stop) usleep(cdetect::kStepMs * 1000);
    if (cdetect::is6wa(g_probeFktDone != 0, g_probeFktHasC01 != 0, g_probeC04)) g_6wa = true;
    printf("[cluster] detected %s (FktIDs=%d C01=%d C04(17)=%d, its op %d, after %lld ms)\n",
           g_6wa ? "6WA" : "6WB", g_probeFktDone, g_probeFktHasC01, g_probeC04, g_probeC04Op,
           g_probeC04T < 0 ? -1LL : (long long)(g_probeC04T - tq));
    // its bytes: a 6WA lists C01 as well (C01-C0A or C00-C07), so its C04 answer decides (cluster_detect.hpp)
    printf("[cluster] FktIDs answer, %u bytes:", (unsigned)g_probeFktLen);
    for (size_t i = 0; i < g_probeFktLen; ++i) printf(" %02X", g_probeFktRaw[i]);
    printf("\n");
}
// ---- lane row at the bottom of the plane: one small filled arrow per lane, the lane(s) to take bright ----------------
struct Lane { int shape; bool take; };
std::vector<Lane> parseLanes(const std::string& s) {      // "4h,1o,1o"
    std::vector<Lane> v;
    size_t i = 0;
    while (i < s.size()) {
        size_t e = s.find(',', i); if (e == std::string::npos) e = s.size();
        if (e > i) { Lane l; l.shape = atoi(s.c_str() + i); l.take = s[e - 1] == 'h'; v.push_back(l); }
        i = e + 1;
    }
    return v;
}
// lane row in the flat strip 0x23 (283 x 40) right above the cluster's info line, where the iDrive navigation shows its
// lanes (car 2026-11-08, frame test). One lane: filled = a lane to take, outline only = the others (grey was invisible).
void smallArrow(double cx, double angDeg, bool uturnLeft, bool uturnRight, bool take) {
    const double base = 35, knee = 21;
    std::vector<carrow::V> p; p.push_back(carrow::mk(cx, base));
    if (uturnLeft || uturnRight) {
        const double s = uturnLeft ? -1 : 1;
        p.push_back(carrow::mk(cx, 14)); p.push_back(carrow::mk(cx + s * 10, 14)); p.push_back(carrow::mk(cx + s * 10, 20));
    } else if (angDeg == 0) p.push_back(carrow::mk(cx, 14));
    else { const carrow::V k = carrow::mk(cx, knee); p.push_back(k); p.push_back(carrow::at(k, angDeg, 7)); }
    polyline(carrow::arrow(p, 3, 8, 7, take ? 3 : 2));
}
void drawLanes(const std::vector<Lane>& lanes) {
    static const double ang[10] = { 0, 0, -45, 45, -90, 90, -135, 135, 0, 0 };
    const double step = 30, x0 = 141 - step * (lanes.size() - 1) / 2.0;
    g_inst = kLanes; g_item = 0x80;
    clearInst(kLanes); colour(kLanes, kColour); lineWidth(kLanes, kLaneLine);
    for (size_t i = 0; i < lanes.size() && i < 9; ++i) {
        int sh = lanes[i].shape; if (sh < 0 || sh > 9) sh = 1;
        smallArrow(x0 + i * step, ang[sh], sh == 8, sh == 9, lanes[i].take);
    }
    g_inst = kDraw;
}

// ---- on-board computer: arrival time and distance to the destination -------------------------------------------------
// Car trace 2026-12-14 (BMW route to a destination 226 km away): while it guides, iDrive's navigation sends two Status
// messages of its FBlock 52 every 2 s; sent straight to the cluster from our own device they fill the on-board
// computer's "arrival time" and "distance to destination" and unlock those fields (car 2026-12-14: 44 km, 11:11 shown):
//   D10 [dist m u32][02][hour][minute][00 02]              no route: ff ff ff ff 02 fd fd 00 00
//   467 [00 02][dist m u32][dist m u32][minutes u16][00]   no route: 00 00, then eleven ff
// The arrival time is the car's own clock plus the phone's seconds to arrival. The clock: the cluster's Status of
// FBlock E0 fkt 515 [00 00][?][hour][minute]... (several a second; 21:08 and 21:12 matched the trace's times).
// The file cluster.noeta in the settings folder switches this off.
bool g_etaOn = false;
const bool g_noEta = access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster.noeta", F_OK) == 0;
void sendNav52(uint16_t fkt, const std::vector<uint8_t>& data) {
    nbt::most::Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0;
    m.dst = kKombi; m.src = 0; m.fblock = 0x52; m.inst = 0; m.fkt = fkt; m.opType = 0xC; m.hdrTag = 0xFFFFu;
    m.data = data;
    g_most.send(m);
    usleep(15000);
}
void put32(std::vector<uint8_t>& b, long long v) { put16(b, (int)((v >> 16) & 0xffff)); put16(b, (int)(v & 0xffff)); }
void sendEta(long long destM, long long etaS) {
    const long long min = (etaS + 30) / 60;
    const int arrive = (int)((g_carMin + (nowMs() - g_carMinAt) / 60000 + min) % 1440);
    std::vector<uint8_t> a, b;
    put32(a, destM); a.push_back(2); a.push_back((uint8_t)(arrive / 60)); a.push_back((uint8_t)(arrive % 60)); put16(a, 2);
    put16(b, 2); put32(b, destM); put32(b, destM); put16(b, min > 0xffff ? 0xffff : (int)min); b.push_back(0);
    sendNav52(0xD10, a); sendNav52(0x467, b);
    g_etaOn = true;
}
void clearEta() {
    static const uint8_t a[9] = { 0xff, 0xff, 0xff, 0xff, 0x02, 0xfd, 0xfd, 0x00, 0x00 };
    std::vector<uint8_t> b(13, 0xff); b[0] = b[1] = 0;
    sendNav52(0xD10, std::vector<uint8_t>(a, a + 9)); sendNav52(0x467, b);
    g_etaOn = false;
}

struct Nav { long long seq, destM, etaS; int status, type, unit, type2, speedLimit; long long angle, dist; bool hasAngle; long mtime; std::string distText, road, road2, lanes, exits; };
bool readNav(Nav& n) {
    struct stat st;
    if (stat(kNav, &st) != 0) return false;
    FILE* f = fopen(kNav, "r");
    if (!f) return false;
    n = Nav(); n.seq = 0; n.status = n.type = n.unit = n.speedLimit = 0; n.type2 = -1; n.angle = 0; n.dist = -1; n.hasAngle = false; n.mtime = (long)st.st_mtime;
    n.destM = n.etaS = -1;
    char line[300];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        if (!strncmp(line, "seq=", 4)) n.seq = atoll(line + 4);
        else if (!strncmp(line, "status=", 7)) n.status = atoi(line + 7);
        else if (!strncmp(line, "type=", 5)) n.type = atoi(line + 5);
        else if (!strncmp(line, "angle=", 6)) n.angle = atoll(line + 6);
        else if (!strncmp(line, "has_angle=", 10)) n.hasAngle = atoi(line + 10) != 0;
        else if (!strncmp(line, "dist_m=", 7)) n.dist = atoll(line + 7);
        else if (!strncmp(line, "dist_text=", 10)) n.distText = line + 10;
        else if (!strncmp(line, "unit=", 5)) n.unit = atoi(line + 5);
        else if (!strncmp(line, "road=", 5)) n.road = line + 5;
        else if (!strncmp(line, "type2=", 6)) n.type2 = atoi(line + 6);
        else if (!strncmp(line, "road2=", 6)) n.road2 = line + 6;
        else if (!strncmp(line, "lanes=", 6)) n.lanes = line + 6;
        else if (!strncmp(line, "exits=", 6)) n.exits = line + 6;
        else if (!strncmp(line, "dest_m=", 7)) n.destM = atoll(line + 7);
        else if (!strncmp(line, "eta_s=", 6)) n.etaS = atoll(line + 6);
    }
    fclose(f);
    return true;
}
bool aaRunning() {
    FILE* f = fopen(kAaState, "r");
    if (!f) return false;
    char buf[160]; size_t n = fread(buf, 1, sizeof(buf) - 1, f); fclose(f); buf[n] = 0;
    return strstr(buf, "state=running") != 0;
}
std::string unitText(int u) {
    switch (u) { case 1: return "m"; case 2: case 3: return "km"; case 4: case 5: return "mi"; case 6: return "ft"; case 7: return "yd"; default: return ""; }
}

// ---- road shields as bitmaps ------------------------------------------------------------------------------------------
// ImageAddBitmap C05 into the RoadIcon areas 0x18/0x19 = the whole top line, 305 x 44 (ImageGetSize result [inst]
// [01][w u16][h u16]; car 2026-11-08: a 49 x 44 picture came out as a striped band; the size must match exactly). Format NBT_RLE32 ("Bosch", file type 1),
// from the guidance viewer's CGVRLE32Compressor (NavigationGuidanceViewer_NV 0x80f0972): packets
//   [0x80 | n][A R G B]          n (2..127) times this pixel
//   [n][n x (A R G B)]           n (1..127) single pixels
// row after row without breaks, the stream zero-padded to a multiple of 8 bytes (always at least 1 byte of padding).
const int kIconW = 305, kIconH = 44;
const uint32_t kClear = 0x00000000, kBlue = 0xFF00579C, kYellow = 0xFFFFC000, kWhite = 0xFFFFFFFF, kBlack = 0xFF000000;
// byte order on the wire A B G R (car 2026-11-08: A R G B turned the blue shield brown)
void putArgb(std::vector<uint8_t>& o, uint32_t c) { o.push_back(c >> 24); o.push_back(c); o.push_back(c >> 8); o.push_back(c >> 16); }
void flushLit(std::vector<uint8_t>& o, std::vector<uint32_t>& lit) {
    if (lit.empty()) return;
    o.push_back((uint8_t)lit.size());
    for (size_t i = 0; i < lit.size(); ++i) putArgb(o, lit[i]);
    lit.clear();
}
std::vector<uint8_t> rle32(const std::vector<uint32_t>& px) {
    std::vector<uint8_t> o;
    std::vector<uint32_t> lit;
    size_t i = 0;
    while (i < px.size()) {
        size_t n = 1;
        while (i + n < px.size() && px[i + n] == px[i] && n < 127) ++n;
        if (n >= 2) { flushLit(o, lit); o.push_back((uint8_t)(0x80 | n)); putArgb(o, px[i]); }
        else { lit.push_back(px[i]); if (lit.size() == 127) flushLit(o, lit); }
        i += n;
    }
    flushLit(o, lit);
    const size_t pad = 8 - o.size() % 8;
    o.insert(o.end(), pad, 0);
    return o;
}
// ---- smooth drawing for the top-line picture (user 2026-11-10: the 5x7 pixel digits looked coarse) -------------------
// Everything is anti-aliased by coverage = distance to the shape edge. Edge pixels are blended over black and kept
// opaque (the cluster background behind the top line is black; partial alpha is not proven on the cluster).
uint32_t mixArgb(uint32_t a, uint32_t b, double t) {             // t = 0 -> a, 1 -> b
    if (t <= 0) return a; if (t >= 1) return b;
    uint32_t r = 0xFF000000;
    for (int sh = 0; sh < 24; sh += 8) {
        const double ca = (a >> sh) & 0xff, cb = (b >> sh) & 0xff;
        r |= (uint32_t)(ca + (cb - ca) * t + 0.5) << sh;
    }
    return r;
}
void blendPx(std::vector<uint32_t>& px, int x, int y, uint32_t c, double cover) {
    if (x < 0 || x >= kIconW || y < 0 || y >= kIconH || cover <= 0) return;
    uint32_t& d = px[y * kIconW + x];
    const uint32_t under = (d >> 24) ? d : 0xFF000000;              // transparent counts as the black background
    d = mixArgb(under, c, cover > 1 ? 1 : cover);
}
double lineDist(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    double t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0; if (t < 0) t = 0; if (t > 1) t = 1;
    const double qx = ax + t * dx - px, qy = ay + t * dy - py;
    return sqrt(qx * qx + qy * qy);
}
// stroke digits in a 4 x 8 box (polylines, -1 separates strokes), modelled on the DIN road-sign figures
const double* strokes(char c, int& n) {
    static const double d0[] = { 1,0, 3,0, 4,1.2, 4,6.8, 3,8, 1,8, 0,6.8, 0,1.2, 1,0 };
    static const double d1[] = { 0.8,1.8, 2.6,0, 2.6,8 };
    static const double d2[] = { 0,1.6, 1,0, 3,0, 4,1.2, 4,2.9, 0,8, 4.2,8 };
    static const double d3[] = { 0,1.2, 1,0, 3,0, 4,1.1, 4,2.9, 3,3.9, 1.6,3.9, -1,-1, 3,3.9, 4,5, 4,6.9, 3,8, 1,8, 0,6.8 };
    static const double d4[] = { 3.2,8, 3.2,0, 0,5.6, 4.3,5.6 };
    static const double d5[] = { 4,0, 0.6,0, 0.2,3.7, 1.4,3.3, 3,3.3, 4,4.4, 4,6.9, 3,8, 1,8, 0,6.9 };
    static const double d6[] = { 3.6,0.2, 2.6,0, 1.4,0, 0,1.8, 0,6.8, 1,8, 3,8, 4,6.8, 4,5, 3,3.9, 1,3.9, 0,5 };
    static const double d7[] = { 0,0, 4.1,0, 1.4,8 };
    static const double d8[] = { 1,3.9, 0,2.9, 0,1.1, 1,0, 3,0, 4,1.1, 4,2.9, 3,3.9, 1,3.9, 0,5, 0,6.9, 1,8, 3,8, 4,6.9, 4,5, 3,3.9 };
    static const double d9[] = { 0.4,7.8, 1.4,8, 2.6,8, 4,6.2, 4,1.2, 3,0, 1,0, 0,1.2, 0,3, 1,4.1, 3,4.1, 4,3 };
    static const double* t[10] = { d0, d1, d2, d3, d4, d5, d6, d7, d8, d9 };
    static const int s[10] = { sizeof(d0), sizeof(d1), sizeof(d2), sizeof(d3), sizeof(d4), sizeof(d5), sizeof(d6), sizeof(d7),
                               sizeof(d8), sizeof(d9) };
    if (c < '0' || c > '9') { n = 0; return 0; }
    n = s[c - '0'] / (int)sizeof(double) / 2;
    return t[c - '0'];
}
// a number centred at (cx, cy), digit height h px, stroke width sw px
void drawNumber(std::vector<uint32_t>& px, const std::string& num, double cx, double cy, double h, double sw, uint32_t ink) {
    const double sc = h / 8.0, dw = 4 * sc, gap = sc * 1.6;
    const double total = num.size() * dw + (num.size() > 1 ? (num.size() - 1) * gap : 0);
    double x0 = cx - total / 2;
    for (size_t k = 0; k < num.size(); ++k, x0 += dw + gap) {
        int n = 0; const double* p = strokes(num[k], n);
        if (!p) continue;
        const int bx0 = (int)floor(x0 - sw), bx1 = (int)ceil(x0 + dw + sw), by0 = (int)floor(cy - h / 2 - sw), by1 = (int)ceil(cy + h / 2 + sw);
        for (int y = by0; y <= by1; ++y)
            for (int x = bx0; x <= bx1; ++x) {
                double best = 1e9;
                for (int i = 0; i + 1 < n; ++i) {
                    if (p[2 * i] < 0 || p[2 * i + 2] < 0) continue;
                    const double dd = lineDist(x + 0.5, y + 0.5, x0 + p[2 * i] * sc, cy - h / 2 + p[2 * i + 1] * sc,
                                               x0 + p[2 * i + 2] * sc, cy - h / 2 + p[2 * i + 3] * sc);
                    if (dd < best) best = dd;
                }
                blendPx(px, x, y, ink, sw / 2 + 0.5 - best);
            }
    }
}
// signed distance to a rounded rectangle (negative inside)
double roundRectDist(double x, double y, double x0, double y0, double x1, double y1, double r) {
    const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
    const double qx = fabs(x - cx) - hx, qy = fabs(y - cy) - hy;
    const double ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return sqrt(ox * ox + oy * oy) + (qx > qy ? (qx < 0 ? qx : 0) : (qy < 0 ? qy : 0)) - r;
}
// autobahn: white number on blue with a white rim; bundesstraße: black number on yellow with a black rim
std::vector<uint32_t> shield(bool autobahn, const std::string& number) {
    std::vector<uint32_t> px(kIconW * kIconH, kClear);
    const double x0 = 1.5, x1 = 53.5, y0 = 5.5, y1 = 38.5, r = 6;  // 52 x 33 sign at the left end of the line
    const uint32_t fill = autobahn ? kBlue : kYellow, ink = autobahn ? kWhite : kBlack;
    for (int y = 0; y < kIconH; ++y)
        for (int x = 0; x < 60; ++x) {
            const double d = roundRectDist(x + 0.5, y + 0.5, x0, y0, x1, y1, r);
            if (d > 0.5) continue;
            blendPx(px, x, y, ink, 0.5 - d);                         // outer edge of the rim
            const double di = roundRectDist(x + 0.5, y + 0.5, x0 + 2.2, y0 + 2.2, x1 - 2.2, y1 - 2.2, r - 2.2);
            if (di < 0.5) blendPx(px, x, y, fill, 0.5 - di);         // inside the rim
        }
    const double h = number.size() > 2 ? 17 : 19;
    drawNumber(px, number, (x0 + x1) / 2, (y0 + y1) / 2, h, number.size() > 2 ? 2.6 : 3.0, ink);
    return px;
}
// speed limit sign (red ring, white disc, black number) into an existing top-line picture, centre x = cx
const uint32_t kRed = 0xFFE01010;
void speedSign(std::vector<uint32_t>& px, int cx, int limit) {
    const double cy = 22, ro = 20.5, ri = 15.2;
    for (int y = 0; y < kIconH; ++y)
        for (int x = cx - 22; x <= cx + 22; ++x) {
            const double d = sqrt((x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy));
            if (d > ro + 0.5) continue;
            blendPx(px, x, y, kRed, ro + 0.5 - d);
            if (d < ri + 0.5) blendPx(px, x, y, kWhite, ri + 0.5 - d);
        }
    char num[8]; snprintf(num, sizeof(num), "%d", limit);
    drawNumber(px, num, cx, cy, strlen(num) > 2 ? 13 : 15, strlen(num) > 2 ? 2.4 : 2.8, kBlack);
}
// the whole top-line picture: road shield at the left, speed limit sign next to it (either may be missing)
std::vector<uint32_t> topLine(const std::string& sh, int limit) {
    std::vector<uint32_t> px = sh.empty() ? std::vector<uint32_t>(kIconW * kIconH, kClear) : shield(sh[0] == 'A', sh.substr(1));
    if (limit > 0) speedSign(px, sh.empty() ? 23 : 80, limit);
    return px;
}// ImageAddBitmap, layout found on the car 2026-11-08 (ResultAck [inst][bitmapId][p5]; a wrong 4th byte = ErrorAck 06 04):
//   [inst u16][x u16][y u16][file type 1][1][0][bitmap id][RLE32 data]   on transmission type 0 (tx 4 gets no answer)
uint8_t g_bmpId = 0;
void addBitmap(unsigned inst, const std::vector<uint8_t>& rle) {
    std::vector<uint8_t> b; put16(b, inst); put16(b, 0); put16(b, 0);
    g_bmpId = (uint8_t)(g_bmpId % 200 + 1);
    b.push_back(1); b.push_back(1); b.push_back(0); b.push_back(g_bmpId);
    b.insert(b.end(), rle.begin(), rle.end());
    send(0xC05, b, 1);                                // tx 1 = asynchronous channel: tx 0 fails above ~6 KB (ErrorAck 0C)
}
// "A 66", "A66 Frankfurt", "Richtung B 40" -> "A66" / "B40"; "" if the road carries no motorway/federal road number
std::string roadShield(const std::string& s) {
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != 'A' && s[i] != 'B') continue;
        if (i > 0 && (isalnum((unsigned char)s[i - 1]) || (unsigned char)s[i - 1] >= 0x80)) continue;
        size_t j = i + 1;
        if (j < s.size() && s[j] == ' ') ++j;
        size_t k = j;
        while (k < s.size() && k - j < 4 && isdigit((unsigned char)s[k])) ++k;
        if (k == j || k - j > 3) continue;
        if (k < s.size() && (isalnum((unsigned char)s[k]) || (unsigned char)s[k] >= 0x80)) continue;
        return std::string(1, s[i]) + s.substr(j, k - j);
    }
    return "";
}
// "A 66 Frankfurt" -> "Frankfurt" when the shield shows the number
std::string withoutShield(const std::string& road, const std::string& sh) {
    std::string spaced = sh.substr(0, 1) + " " + sh.substr(1);
    std::string r = road; size_t p = r.find(spaced); size_t l = spaced.size();
    if (p == std::string::npos) { p = r.find(sh); l = sh.size(); }
    if (p == std::string::npos) return road;
    r.erase(p, l);
    while (!r.empty() && (r[0] == ' ' || r[0] == '-' || r[0] == ',' || r[0] == '/')) r.erase(0, 1);
    while (!r.empty() && (r[r.size() - 1] == ' ' || r[r.size() - 1] == '-')) r.erase(r.size() - 1);
    return r;
}
// probe variants for the C05 parameter layout (the controller's records: u16 u16 u16 u8 u8 u8 u8 Stream)
void bmpProbe(int variant, unsigned inst, bool autobahn, const std::string& number, uint8_t id) {
    std::vector<uint8_t> rle = rle32(shield(autobahn, number));
    printf("[bmp] variant %d inst %02X %s %s: %u bytes RLE\n", variant, inst, autobahn ? "A" : "B", number.c_str(), (unsigned)rle.size());
    if (variant == 0) {                                 // ImageGetSize: u16 inst, u8 file type
        std::vector<uint8_t> b; put16(b, inst); b.push_back(1); send(0xC04, b); return;
    }
    std::vector<uint8_t> b; put16(b, inst);
    switch (variant) {
        case 1: case 2: put16(b, 0); put16(b, 0); b.push_back(id); b.push_back(1); b.push_back(kIconW); b.push_back(kIconH); break;
        case 3: case 4: put16(b, kIconW); put16(b, kIconH); b.push_back(id); b.push_back(1); b.push_back(0); b.push_back(0); break;
        case 5: case 6: put16(b, 0); put16(b, 0); b.push_back(id); b.push_back(1); b.push_back(kIconW); b.push_back(kIconH);
                put16(b, (int)rle.size()); break;
        // car 2026-11-08: variant 2 -> ErrorAck 06 (parameter out of range) 04 (4th parameter); tx 4 gets no answer
        case 8: put16(b, 0); put16(b, 0); b.push_back(1); b.push_back(id); b.push_back(kIconW); b.push_back(kIconH); break;
        case 10: put16(b, 0); put16(b, 0); b.push_back(1); b.push_back(1); b.push_back(kIconW); b.push_back(kIconH); break;
        case 12: put16(b, 0); put16(b, 0); b.push_back(0); b.push_back(1); b.push_back(kIconW); b.push_back(kIconH); break;
        case 14: put16(b, kIconW); put16(b, kIconH); b.push_back(1); b.push_back(1); b.push_back(0); b.push_back(0); break;
    }
    b.insert(b.end(), rle.begin(), rle.end());
    visible(kArea, true); visible(inst, true);
    send(0xC05, b, variant % 2 ? 4 : 0);                // odd: control channel (tx 4), even: tx 0 like the NBT's results
}
// ---- bitmap throughput benchmark (2026-11-09: could a map picture reach the cluster fast enough?) --------------------
// map-like test picture on a transparent background: detail 0 = route line + position mark, 1 = + six roads,
// 2 = + two filled areas; shift moves everything (a new frame)
double segDist(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    double t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0; if (t < 0) t = 0; if (t > 1) t = 1;
    const double qx = ax + t * dx - px, qy = ay + t * dy - py;
    return sqrt(qx * qx + qy * qy);
}
std::vector<uint32_t> mapPicture(int w, int h, int detail, int shift) {
    std::vector<uint32_t> px(w * h, kClear);
    const uint32_t road = 0xFFB0B0B0, route = 0xFF2A7FFF, park = 0xFF2E6B3A, water = 0xFF1E4F8F;
    const double s = shift;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t c = kClear;
            if (detail >= 2) {
                if ((x - 40 - s) * (x - 40 - s) + (y - 35) * (y - 35) < 28 * 28) c = park;
                if (x > w - 60 + s && y > h - 45) c = water;
            }
            if (detail >= 1) {
                static const double r[6][4] = { { 0, 30, 1, 60 }, { 0, 110, 1, 95 }, { 0.2, 0, 0.3, 1 }, { 0.75, 0, 0.6, 1 }, { 0, 150, 0.9, 0 }, { 0.5, 0, 1, 120 } };
                for (int i = 0; i < 6; ++i) {
                    const double ax = r[i][0] <= 1 ? r[i][0] * w : r[i][0], ay = r[i][1] <= 1 ? r[i][1] * h : r[i][1];
                    const double bx = r[i][2] <= 1 ? r[i][2] * w : r[i][2], by = r[i][3] <= 1 ? r[i][3] * h : r[i][3];
                    if (segDist(x, y, ax + s, ay, bx + s, by) < 1.5) c = road;
                }
            }
            if (segDist(x, y, w * 0.5 + s, h - 1, w * 0.5 + s, h * 0.55) < 3 || segDist(x, y, w * 0.5 + s, h * 0.55, w * 0.8 + s, h * 0.15) < 3) c = route;
            if (segDist(x, y, w * 0.5 + s, h - 14, w * 0.5 + s, h - 14) < 6) c = kWhite;
            px[y * w + x] = c;
        }
    return px;
}
// coarse vertical bars over the whole picture: a picture with many runs (size test)
std::vector<uint32_t> barsPicture(int w, int h, int period) {
    std::vector<uint32_t> px(w * h, kClear);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if ((x / period) % 2) px[y * w + x] = (y / 8) % 2 ? kYellow : kBlue;
    return px;
}
// sends one bitmap and waits for the cluster's answer; returns the time in ms, -1 = no answer
long benchSend(const char* label, unsigned inst, const std::vector<uint32_t>& px, uint32_t tx, long timeoutMs) {
    std::vector<uint8_t> rle = rle32(px);
    std::vector<uint8_t> b; put16(b, inst); put16(b, 0); put16(b, 0);
    g_bmpId = (uint8_t)(g_bmpId % 200 + 1);
    b.push_back(1); b.push_back(1); b.push_back(0); b.push_back(g_bmpId);
    b.insert(b.end(), rle.begin(), rle.end());
    if (b.size() > 60000) { printf("[bench] %s: %u bytes, too big, skipped\n", label, (unsigned)b.size()); return -1; }
    g_benchOp = -1; g_benchInst = inst;
    const long long t0 = nowMs();
    send(0xC05, b, tx);
    while (g_benchOp < 0 && nowMs() - t0 < timeoutMs && !g_stop) usleep(5000);
    const long ms = g_benchOp < 0 ? -1 : (long)(g_benchT - t0);
    if (ms < 0) printf("[bench] %s: inst %02X tx %u, %u bytes -> NO ANSWER in %ld ms\n", label, inst, (unsigned)tx, (unsigned)b.size(), timeoutMs);
    else printf("[bench] %s: inst %02X tx %u, %u bytes -> op %X after %ld ms (%ld bytes/s)\n", label, inst, (unsigned)tx,
                (unsigned)b.size(), g_benchOp, ms, ms > 0 ? (long)(b.size() * 1000 / ms) : 0);
    g_benchInst = 0;
    return g_benchOp == 0xD ? ms : -1;
}
void bench() {
    g_probe = true;
    visible(kArea, true); visible(kIconA, true);
    // 1) the known-good area 0x18 (305 x 44): small, medium and larger pictures on the control channel
    benchSend("top line, shield", kIconA, topLine("A66", 0), 0, 8000);
    benchSend("top line, shield + sign", kIconA, topLine("A66", 50), 0, 8000);
    benchSend("top line, bars 32", kIconA, barsPicture(kIconW, kIconH, 32), 0, 12000);
    benchSend("top line, bars 12", kIconA, barsPicture(kIconW, kIconH, 12), 0, 20000);
    // 2) the same small picture on the asynchronous (packet) channel
    benchSend("top line, shield, async", kIconA, topLine("A66", 0), 1, 4000);
    usleep(500000);
    benchSend("top line, shield again", kIconA, topLine("A66", 0), 0, 8000);
    // 3) does a drawing area (221 x 158) take a bitmap at all?
    const unsigned areas[2] = { 0x21, 0x1F };
    for (int a = 0; a < 2 && !g_stop; ++a) {
        clearInst(areas[a]); visible(areas[a], true);
        if (benchSend("map area, route only", areas[a], mapPicture(221, 158, 0, 0), 0, 15000) < 0) { visible(areas[a], false); continue; }
        usleep(1500000);
        benchSend("map area, route + roads", areas[a], mapPicture(221, 158, 1, 0), 0, 25000);
        usleep(1500000);
        // 4) three frames in a row = the frame rate a moving map would get
        const long long t0 = nowMs(); int ok = 0;
        for (int i = 1; i <= 3 && !g_stop; ++i) if (benchSend("map frame", areas[a], mapPicture(221, 158, 1, i * 6), 0, 25000) >= 0) ++ok;
        const long long dt = nowMs() - t0;
        printf("[bench] area %02X: %d of 3 frames in %lld ms = %.2f frames/s\n", areas[a], ok, dt, dt > 0 ? ok * 1000.0 / dt : 0.0);
        usleep(3000000);
        clearInst(areas[a]); visible(areas[a], false);
    }
    visible(kIconA, false); visible(kIconB, false); visible(kArea, false);
    printf("[bench] done\n");
}
// second run (car 2026-11-10): on tx 0 bitmaps above ~6 KB end with ErrorAck 0C (segmentation error) - same on the
// asynchronous channel (tx 1)? Map-area pictures of growing size, then three frames, all on tx 1.
void bench2() {
    g_probe = false;
    const unsigned a = 0x21;
    visible(kArea, true); clearInst(a); visible(a, true);
    benchSend("async, route only", a, mapPicture(221, 158, 0, 0), 1, 8000);
    usleep(800000);
    benchSend("async, route + roads", a, mapPicture(221, 158, 1, 0), 1, 15000);
    usleep(800000);
    benchSend("async, route + roads + areas", a, mapPicture(221, 158, 2, 0), 1, 15000);
    usleep(800000);
    benchSend("async, bars 16", a, barsPicture(221, 158, 16), 1, 20000);
    usleep(800000);
    const long long t0 = nowMs(); int ok = 0;
    for (int i = 1; i <= 3 && !g_stop; ++i) if (benchSend("async map frame", a, mapPicture(221, 158, 1, i * 6), 1, 15000) >= 0) ++ok;
    const long long dt = nowMs() - t0;
    printf("[bench] async: %d of 3 frames in %lld ms = %.2f frames/s\n", ok, dt, dt > 0 ? ok * 1000.0 / dt : 0.0);
    usleep(2000000);
    clearInst(a); visible(a, false); visible(kArea, false);
    printf("[bench] done\n");
}
// --mapdemo N (user request 2026-11-10: see what a map in the cluster looks like): the simple test map in the middle
// area 0x21, moving, as fast as the cluster takes it (asynchronous channel), for N seconds
void mapDemo(long seconds, unsigned a) {
    // exact area sizes (ImageGetSize): a bitmap must match them
    const int w = a == 0x1D || a == 0x1E ? 145 : a == 0x23 || a == 0x24 ? 283 : 221;
    const int h = a == 0x1D || a == 0x1E ? 44 : a == 0x23 || a == 0x24 ? 40 : 158;
    if (a == 0x1F) visible(0x20, false);
    if (a == 0x21) visible(0x22, false);
    visible(kArea, true); clearInst(a); visible(a, true);
    printf("[mapdemo] area %02X %dx%d\n", a, w, h);
    const long long t0 = nowMs(); int frames = 0, shift = 0;
    while (!g_stop && nowMs() - t0 < seconds * 1000LL) {
        if (benchSend("map demo", a, mapPicture(w, h, 2, shift), 1, 5000) >= 0) ++frames;
        shift = (shift + 4) % 60;
    }
    const long long dt = nowMs() - t0;
    printf("[mapdemo] %d frames in %lld ms = %.2f frames/s\n", frames, dt, dt > 0 ? frames * 1000.0 / dt : 0.0);
    clearInst(a); visible(a, false); visible(kArea, false);
}
}

int main(int argc, char** argv) {
    long seconds = 0;
    bool demo = false, frames = false, doBench = false, doBench2 = false, doMapDemo = false; unsigned mapInst = 0x21;
    int forceCluster = 0;   // 0 auto, 1 = 6WA, 2 = 6WB, 3 = F15 HUD
    int bmpVariant = -1; unsigned bmpInst = 0x18; std::string bmpRoad = "A66";
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atol(argv[++i]);
        else if (!strcmp(argv[i], "--6wa")) forceCluster = 1;
        else if (!strcmp(argv[i], "--6wb")) forceCluster = 2;
        else if (!strcmp(argv[i], "--6wa-hud")) g_hud = true;   // 6WA: mirror the arrow into the HUD buffers 0x07/0x08
        else if (!strcmp(argv[i], "--hud") && i + 1 < argc) {    // --hud S,CX,CY  e.g. --hud 0.63,60,51 (tuning on the car)
            double s = 0, cx = 0, cy = 0;
            if (sscanf(argv[++i], "%lf,%lf,%lf", &s, &cx, &cy) == 3 && s > 0) { g_hudScale = s; g_hudCx = cx; g_hudCy = cy; }
            else printf("[cluster] --hud wants S,CX,CY (e.g. 0.63,60,51), kept %.2f,%.0f,%.0f\n", g_hudScale, g_hudCx, g_hudCy);
            g_hud = true;
        }
        else if (!strcmp(argv[i], "--f15-hud")) forceCluster = 3;
        else if (!strcmp(argv[i], "--frames")) frames = true;   // test frames in the drawing areas 0x1D, 0x21, 0x23
        else if (!strcmp(argv[i], "--bench")) doBench = true;
        else if (!strcmp(argv[i], "--bench2")) doBench2 = true;
        else if (!strcmp(argv[i], "--mapdemo")) doMapDemo = true;   // with --seconds
        else if (!strcmp(argv[i], "--mapinst") && i + 1 < argc) mapInst = (unsigned)strtoul(argv[++i], 0, 16);   // bitmap throughput test (car parked, no route)
        else if (!strcmp(argv[i], "--demo")) demo = true;   // fixed test data instead of the phone (with --seconds)
        else if (!strcmp(argv[i], "--bmp") && i + 3 < argc) {   // --bmp VARIANT INST(hex) ROAD   e.g. --bmp 1 18 A66
            bmpVariant = atoi(argv[++i]); bmpInst = (unsigned)strtoul(argv[++i], 0, 16); bmpRoad = argv[++i];
        }
        else { fprintf(stderr, "usage: %s [--6wa | --6wb | --f15-hud] [--seconds N] | --bmp VARIANT INST ROAD\n", argv[0]); return 2; }
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGTERM, onSignal); signal(SIGINT, onSignal); signal(SIGPIPE, SIG_IGN);
    g_most.setInfoTap(&onMostInfo, NULL);
    if (!g_most.setTap(&onMsg, NULL) || !g_most.start("NBTPROJ_CLUSTER")) return 3;
    for (int w = 0; w < 50 && g_most.state() != nbt::most::kUp && !g_stop; ++w) usleep(100000);
    if (g_most.state() != nbt::most::kUp) { printf("[cluster] MOST link not up\n"); return 3; }
    printf("[cluster] v2 up, own device 0x%04X\n", g_most.deviceId());
    if (forceCluster == 1) { g_6wa = true; printf("[cluster] forced 6WA\n"); }
    else if (forceCluster == 2) { g_6wa = false; printf("[cluster] forced 6WB\n"); }
    else if (forceCluster == 3) { g_6wa = true; printf("[cluster] forced F15 HUD\n"); }
    else detectCluster();
    const ClusterLayout& layout = forceCluster == 3 ? kF15Hud : k6wa;
    if (forceCluster == 3) g_hud = false;
    if (g_6wa) printf("[cluster] 6WA HUD mirror %s (scale %.2f, centre %.0f,%.0f)\n", g_hud ? "on" : "off", g_hudScale, g_hudCx, g_hudCy);
    if (doBench) { bench(); fflush(stdout); _exit(0); }
    if (doBench2) { bench2(); fflush(stdout); _exit(0); }
    if (doMapDemo) { mapDemo(seconds ? seconds : 40, mapInst); fflush(stdout); _exit(0); }
    if (frames) {
        // frame around each area (sizes from ImageGetSize) + a mark: 0x21 an X, 0x23 a middle line, 0x1D nothing inside
        g_probe = true;
        struct F { unsigned inst, w, h; int mark; } fs[3] = { { 0x21, 221, 158, 1 }, { 0x23, 283, 40, 2 }, { 0x1D, 145, 44, 0 } };
        visible(kArea, true);
        for (int i = 0; i < 3; ++i) {
            const F& f = fs[i];
            g_inst = f.inst; g_item = 0x80;
            clearInst(f.inst); colour(f.inst, kColour); lineWidth(f.inst, kLine);
            // frame 5 px inside (car 2026-11-08: lines on the very edge are cut off) + 1/2/3 filled squares in the middle
            const int m = 5;
            std::vector<Pt> r; r.push_back(P(m, m)); r.push_back(P(f.w - 1 - m, m)); r.push_back(P(f.w - 1 - m, f.h - 1 - m));
            r.push_back(P(m, f.h - 1 - m)); r.push_back(P(m, m));
            polyline(r, 2);
            const int count = f.mark == 1 ? 1 : f.mark == 2 ? 2 : 3, sz = 12;
            for (int q = 0; q < count; ++q) {
                const int cx = (int)f.w / 2 + (q - (count - 1) / 2.0) * (sz + 8), cy = (int)f.h / 2;
                std::vector<Pt> s; s.push_back(P(cx - sz / 2, cy - sz / 2)); s.push_back(P(cx + sz / 2, cy - sz / 2));
                s.push_back(P(cx + sz / 2, cy + sz / 2)); s.push_back(P(cx - sz / 2, cy + sz / 2));
                polyline(s, 3);
            }
            visible(f.inst, true);
        }
        printf("[frames] drawn, holding %ld s\n", seconds ? seconds : 60);
        for (long i = 0; i < (seconds ? seconds : 60) * 10 && !g_stop; ++i) usleep(100000);
        for (int i = 0; i < 3; ++i) { clearInst(fs[i].inst); visible(fs[i].inst, false); }
        visible(kArea, false);
        printf("[frames] done\n"); fflush(stdout); _exit(0);
    }
    if (bmpVariant >= 0) {
        g_probe = true;
        const bool autobahn = bmpRoad.size() > 1 && bmpRoad[0] == 'A';
        bmpProbe(bmpVariant, bmpInst, autobahn, bmpRoad.substr(1), (uint8_t)(0x40 + bmpVariant));
        for (int i = 0; i < 40 && !g_stop; ++i) usleep(100000);
        printf("[bmp] done\n"); fflush(stdout); _exit(0);
    }

    f11cam::SpeedCamEngine camEngine;
    camEngine.loadDb();
    const bool camIncludeC = (access(kCamIncludeC, F_OK) == 0);
    bool hudIdleOff = (access(kHudIdleOff, F_OK) == 0);
    bool hudEtaOff = (access(kHudEtaOff, F_OK) == 0);
    bool hud3dOff = (access(kHud3dOff, F_OK) == 0);
    bool hudSlabOff = (access(kHudSlabOff, F_OK) == 0);
    bool hudInvertOff = (access(kHudInvertOff, F_OK) == 0);
    bool palTest = (access(kHudPaletteTest, F_OK) == 0);
    bool hudColdOff = (access(kHudColdOff, F_OK) == 0);
    bool hudDpfOff = (access(kHudDpfOff, F_OK) == 0);
    MostLiveSnapshot mostCache;
    bool lastDpfActiveLog = false;
    HudPalette pal = readHudPalette();
    int carNight = readCarNight();
    long long lastCfgPoll = 0;
    long long lastHighSpeedMs = -1;
    bool colorSent = false;
    int drawnStyleKey = -1;
    bool drawnTja = false;
    bool lastTjaLog = false;
    bool lastTjaHoldLog = false;
    f11hud::TjaLatch tjaLatch;
    bool drawnColdIcon = false;
    bool drawnColdAlert = false;
    int lastColdLevel = -1;
    f11hud::ColdTracker coldTracker;
    f11alert::AlertEngine alertEngine;
    f11alert::AlertConfig alertCfg = readAlertConfig();
    alertEngine.reset(nowMs());
    double savedHdg = 0.0;
    bool haveSavedHdg = f11hud::readLastHeadingFile(kLastHeadingFile, savedHdg);
    double lastPersistedHdg = savedHdg;
    bool hasPersistedHdg = haveSavedHdg;
    long long lastPersistedMs = 0;
    if (haveSavedHdg) printf("[cluster] restored last heading %.1f deg\n", savedHdg);

    const long long t0 = nowMs();
    bool shown = false, barShown = false;
    unsigned cur6waBuf = layout.drawB;   // 6WA: next draw goes into the other buffer, then 20E swaps to it
    unsigned curHudBuf = k6waHudB;    // 6WA HUD: the same with 0x07/0x08
    int drawn = -1000; long long drawnAngle = -999; std::string drawnExits, drawnLanes;
    std::string shownStreet = "\x01", shownDist = "\x01", shownUnit = "\x01", shownShield;
    int lastBar = -1; unsigned lastBmw = 0;
    // 6WA HUD: a Check Control (seatbelt, coolant, fuel reserve) takes over the HUD, and when it ends the HUD shows "0"
    // in the street and distance slots and a small orange arrow until the next manoeuvre (F10 6WA + HUD, car 2026-12-13,
    // #53; the cluster's "foreign result fkt 210 ... 0C" is the car's own HUD code writing the top line then). Everything
    // was only sent on a change, so while nothing changed nothing put it back: with the HUD on (hud-6wa), the arrow and
    // the texts go again every k6waRefreshMs, whether or not they changed (double-buffered, no flicker).
    const long long k6waRefreshMs = 10000;
    const long long kArrowDebounceMs = 350;
    const long long kCompassDebounceMs = 400;
    long long lastRefresh = 0;
    long long lastArrowDraw = 0;
    long long camStart = -1;
    f11cam::CameraHit lastCam;
    f11hud::HudCountdown turnCountdown, camCountdown;
    int previousTurn = -1;
    std::string previousRoad;
    long long lastNavSeq = -1, navRxMs = -1, lastNavRawDist = -1, lastNavMtime = -1;
    int lastNavType = -1, lastNavUnit = -1;
    std::string lastNavRoad, lastNavRawText;
    long long lastHudDistSendMs = 0;
    const long long kHudDistMinIntervalMs = 200;
    long long lastTjaText = -1;
    long long warningStart = -1;
    std::string pagedRoad;
    long long pageStart = 0;
    bool wasRoadVisible = false;
    std::string etaCycleRoad;
    long long etaCycleStart = 0;
    std::string drawnGear;
    while (!g_stop && (!seconds || nowMs() - t0 < seconds * 1000LL)) {
        const long long t = nowMs();
        if (lastCfgPoll == 0 || t - lastCfgPoll >= 1000) {
            lastCfgPoll = t;
            hudIdleOff = (access(kHudIdleOff, F_OK) == 0);
            hudEtaOff = (access(kHudEtaOff, F_OK) == 0);
            hud3dOff = (access(kHud3dOff, F_OK) == 0);
            hudSlabOff = (access(kHudSlabOff, F_OK) == 0);
            hudInvertOff = (access(kHudInvertOff, F_OK) == 0);
            hudColdOff = (access(kHudColdOff, F_OK) == 0);
            hudDpfOff = (access(kHudDpfOff, F_OK) == 0);
            palTest = (access(kHudPaletteTest, F_OK) == 0);
            alertCfg = readAlertConfig();
            pal = readHudPalette();
            carNight = readCarNight();
            vehicleDayNightIfNeeded();
        }
        camEngine.pollUsbSync(t);
        camEngine.pollUbxDevice(t);
        camEngine.pollTripFile(kTripFile, t);
        if (camEngine.speedKmh() >= 70.0) lastHighSpeedMs = t;
        const bool isHighway = (lastHighSpeedMs >= 0 && t - lastHighSpeedMs <= 15000);
        Nav n;
        bool haveNav;
        if (demo) {                                       // keep right onto the motorway, 2 of 4 lanes, counting down
            n = Nav(); haveNav = true; n.mtime = (long)time(0); n.destM = n.etaS = -1;
            n.status = 1; n.type = 4; n.hasAngle = false; n.angle = 0; n.unit = 1; n.type2 = -1;
            n.dist = 800 - ((t - t0) / 1000 * 25) % 800;
            char d[16]; snprintf(d, sizeof(d), "%lld", n.dist); n.distText = d;
            n.road = ((t - t0) / 20000) % 2 ? "B 40 Fulda" : "A 66 Frankfurt";   // shield changes every 20 s
            n.lanes = "1o,1o,3h,3h"; n.speedLimit = 50;
        } else haveNav = readNav(n);
        const bool fresh = haveNav && time(0) - n.mtime < 180;   // keep arrow during long traffic stops (status=0/2 still clears immediately)
        const bool bmw = t < g_bmwUntil;
        if (g_bmwResults != lastBmw) { if (!bmw || shown) printf("[cluster] iDrive navigation draws: yielding\n"); lastBmw = g_bmwResults; }
        const int gearCode = f11hud::readGearFile(kGearFile);
        const bool inParkGear = (gearCode == 3 || gearCode == 15);
        const bool inDriveGear = (gearCode >= 4 && gearCode <= 12); // D, D1..D8 only (blocks P/R/N/ignition-only)
        if (!bmw) refreshMostLiveCache(t, mostCache);
        bool explicitOff = false;
        const bool rawTja = !bmw && inDriveGear && readTjaFromCache(mostCache, t, explicitOff);
        double curSpdKmh = 0.0;
        const bool hasSpd = camEngine.freshSpeed(t, curSpdKmh);
        const bool tja = tjaLatch.update(rawTja, !bmw && inDriveGear && !explicitOff, curSpdKmh, hasSpd, t);
        if (!demo && fresh) {
            const bool seqAdvanced = (n.seq > 0 && n.seq != lastNavSeq);
            const bool contentChanged = (n.seq == 0 && (n.mtime != lastNavMtime || n.dist != lastNavRawDist ||
                n.distText != lastNavRawText || n.type != lastNavType || n.unit != lastNavUnit || n.road != lastNavRoad));
            if (navRxMs < 0 || seqAdvanced || contentChanged) {
                navRxMs = t;
                lastNavSeq = n.seq;
                lastNavMtime = n.mtime;
                lastNavRawDist = n.dist;
                lastNavRawText = n.distText;
                lastNavType = n.type;
                lastNavUnit = n.unit;
                lastNavRoad = n.road;
            }
        } else {
            navRxMs = -1;
            lastNavSeq = -1;
        }
        if (!demo && !bmw && g_6wa && g_hud && navRxMs >= 0 &&
            hasSpd && !n.distText.empty() && (n.status == 1 || n.status == 3)) {
            const long long elapsedMs = (t >= navRxMs) ? (t - navRxMs) : 0;
            const int origUnit = n.unit;
            f11hud::NavHudDist pred = f11hud::predictNavHudDist(n.type, origUnit, n.dist, n.distText, curSpdKmh, elapsedMs);
            const long long clamped = turnCountdown.update(n.dist, pred.meters,
                previousTurn == n.type && previousRoad == n.road);
            if (clamped != pred.meters) {
                pred = f11hud::formatNavHudDist(clamped, origUnit);
            }
            previousTurn = n.type;
            previousRoad = n.road;
            n.dist = pred.meters;
            n.unit = pred.unit;
            n.distText = pred.text;
        } else previousTurn = -1;
        if (tja != lastTjaLog || tjaLatch.holding != lastTjaHoldLog) {
            lastTjaLog = tja;
            lastTjaHoldLog = tjaLatch.holding;
            printf("[cluster] tja=%d (raw=%d hold=%d spd=%.1f hasSpd=%d)\n",
                   (int)tja, (int)rawTja, (int)tjaLatch.holding, curSpdKmh, (int)hasSpd);
        }
        const f11hud::ColdSample coldSample = (!bmw && !hudColdOff) ? readColdFromCache(mostCache, t) : f11hud::ColdSample();
        const f11hud::DpfHudSample dpfSample = (!bmw && !hudDpfOff) ? readDpfFromCache(mostCache, t) : f11hud::DpfHudSample();
        const bool dpfRegenActive = dpfSample.valid && dpfSample.active;
        if (dpfRegenActive != lastDpfActiveLog) {
            lastDpfActiveLog = dpfRegenActive;
            printf("[cluster] dpf regen=%d soot=%.1fg egt=%.0fC park=%d\n",
                   (int)dpfRegenActive, dpfSample.sootG, dpfSample.egtC, (int)inParkGear);
        }
        const f11hud::ColdLevel coldLevel = coldTracker.update(coldSample, t, !bmw && !hudColdOff);
        if ((int)coldLevel != lastColdLevel) {
            lastColdLevel = (int)coldLevel;
            printf("[cluster] cold level=%d valid=%d cool=%d(%d) oil=%.1f(%d) rpm=%.0f boost=%.2f\n",
                   (int)coldLevel, (int)coldSample.valid,
                   coldSample.coolantC, (int)coldSample.hasCoolant,
                   coldSample.oilC, (int)coldSample.hasOil,
                   coldSample.rpm, coldSample.boostBar);
        }
        const bool wantColdWarm = (coldLevel == f11hud::kColdWarming);
        const bool wantColdIcon = (!tja && (coldLevel == f11hud::kColdWarming || coldLevel == f11hud::kColdOverload));
        const bool wantColdAlert = (coldLevel == f11hud::kColdOverload);
        f11cam::CameraHit cam = !bmw ? camEngine.query(t, camIncludeC) : f11cam::CameraHit();
        cam.dist_m = (int)camCountdown.update(cam.raw_dist_m, cam.dist_m,
            hasSpd && cam.active && lastCam.active && cam.cam_type != 6 &&
            cam.cam_type == lastCam.cam_type && cam.lat_e6 == lastCam.lat_e6 && cam.lon_e6 == lastCam.lon_e6);
        if (!cam.active || !cam.over_limit) warningStart = -1;
        else if (warningStart < 0) warningStart = t;
        const bool warningPhase = warningStart >= 0 && ((t - warningStart) / 1000) % 2 == 0;
        const bool wantNav = !bmw && fresh && (n.status == 1 || n.status == 3) && (demo || aaRunning());
        bool freeNotice = false;
        std::string camToast = !bmw ? camEngine.syncToast(t) : std::string();
        if (camToast.empty() && !bmw && !wantNav && !cam.active && freewareNoticeActive(t)) {
            freeNotice = true;
            camToast = "\xEB\xAC\xB4\xEB\xA3\x8C\xEB\xB0\xB0\xED\x8F\xAC\xED\x8C\x90, \xEC\x9C\xA0\xEB\xA3\x8C\xEC\x9E\x91\xEC\x97\x85\xEA\xB8\x88\xEC\xA7\x80"; // 무료배포판, 유료작업금지
        }
        // Start the first camera phase when the line becomes available,
        // including after a turn. Do not use the wall-clock phase.
        if (!cam.active || !camToast.empty() || (wantNav && n.dist >= 0 && n.dist <= 80))
            camStart = -1;
        else if (camStart < 0 || lastCam.lat_e6 != cam.lat_e6 ||
                 lastCam.lon_e6 != cam.lon_e6 || lastCam.cam_type != cam.cam_type)
            camStart = t;
        lastCam = cam;
        double gpsHdg = 0.0;
        const bool haveGpsHdg = camEngine.heading(gpsHdg);
        if (haveGpsHdg) {
            savedHdg = gpsHdg;
            haveSavedHdg = true;
            if (f11hud::shouldPersistHeading(gpsHdg, hasPersistedHdg, lastPersistedHdg, t, lastPersistedMs, camEngine.speedKmh())) {
                if (f11hud::writeLastHeadingFile(kLastHeadingFile, gpsHdg)) {
                    hasPersistedHdg = true;
                    lastPersistedHdg = gpsHdg;
                    lastPersistedMs = t;
                }
            }
        }
        const bool haveIdleHdg = haveGpsHdg || haveSavedHdg;
        const double idleHdgDeg = haveGpsHdg ? gpsHdg : savedHdg;
        const bool nearTurn = wantNav && n.dist >= 0 && n.dist <= 80;
        const bool hasEtaInfo = wantNav && !hudEtaOff && n.destM >= 0 && n.destM < 20000000 && n.etaS >= 0 && g_carMin >= 0;
        if (!wantNav || nearTurn || cam.active || (!hasEtaInfo && !wantColdWarm) || n.road != etaCycleRoad) {
            etaCycleRoad = wantNav ? n.road : std::string();
            etaCycleStart = t;
        }
        const bool wantPalTest = !bmw && palTest && g_6wa && g_hud;
        const bool wantCamOnly = !wantNav && !wantPalTest && (cam.active || !camToast.empty()) && g_6wa && g_hud;
        const bool wantIdleOnly = !bmw && !wantNav && !wantPalTest && !wantCamOnly && g_6wa && g_hud && !hudIdleOff;
        // R5 10-event vehicle alerts (chime + large 6WA HUD icon; never overrides imminent <80m turns)
        f11alert::AlertId firedAlert = f11alert::kAlertNone;
        if (!bmw) {
            f11alert::AlertInputs ain;
            ain.cold = coldSample;
            ain.extra = (mostCache.valid && mostCache.driveStamp > 0 && t >= mostCache.driveStamp && t - mostCache.driveStamp <= 10000LL)
                        ? mostCache.extra : f11alert::AlertExtraSample();
            ain.dpf = dpfSample;
            ain.coldLevel = coldLevel;
            ain.tjaValid = mostCache.valid && mostCache.tjaStamp > 0 && t >= mostCache.tjaStamp && t - mostCache.tjaStamp <= 5000LL;
            ain.tjaActive = tja;
            ain.inParkGear = inParkGear;
            ain.camOverLimit = cam.active && cam.over_limit;
            ain.speedLimitKmh = (int)cam.speed_kmh;
            firedAlert = alertEngine.update(ain, alertCfg, t);
            if (firedAlert != f11alert::kAlertNone) {
                printf("[cluster] alert fired id=%d vol=%d text=%s\n",
                       (int)firedAlert, alertCfg.volPct, alertEngine.banner.topText.c_str());
                if (alertCfg.volPct > 0) emitAlertSound((int)firedAlert, alertCfg.volPct);
            }
        }
        const bool wantAlertIcon = !bmw && g_6wa && g_hud && !wantPalTest && !nearTurn && alertEngine.bannerActive(t);
        const std::string idleGear = wantIdleOnly ? std::string(f11hud::gearLabel(gearCode)) : std::string();
        const bool want = wantNav || wantPalTest || wantCamOnly || wantIdleOnly || wantAlertIcon;
        if (want && !shown) {
            printf("[cluster] show (%s %s)\n", g_6wa ? "6WA" : "6WB",
                   wantPalTest ? "HUD palette test" : (wantCamOnly ? "speed camera HUD active" :
                   (wantIdleOnly ? "idle clock+gear+tape HUD active" : "navigation active")));
            if (g_6wa) {
                clearInst(layout.drawA); clearInst(layout.drawB);
                if (g_hud) {
                    clearInst(k6waHudA); clearInst(k6waHudB);
                    visible(0x02, true);
                    visible(k6waHudStreet, true);
                }
                visible(layout.area, true); visible(layout.dist, true); visible(layout.unit, true);   // 0x01 gates the HUD too
                if (layout.street) visible(layout.street, true);
                cur6waBuf = layout.drawB; curHudBuf = k6waHudB;
            } else {
                visible(kOther, false); clearInst(kDraw);
                visible(kLanesAlt, false); clearInst(kLanes);
                visible(kArea, true); visible(kDraw, true); visible(kLanes, true);
                visible(kStreet, true); visible(kDist, true); visible(kUnit, true);
            }
            shown = true; drawn = -1000; lastBar = -1; barShown = false; drawnLanes = "\x01";
            shownStreet = shownDist = shownUnit = "\x01"; shownShield.clear(); lastRefresh = t; lastArrowDraw = 0;
            wasRoadVisible = false; drawnGear.clear(); drawnStyleKey = -1; drawnTja = false;
            drawnColdIcon = false; drawnColdAlert = false;
        }
        if (want && shown) {
            const int palIdx = (int)((t / 3000) % 20);
            const bool invertArrow = wantNav && !hudInvertOff && carNight >= 0 && carrow::shouldInvertColor(n.type, n.dist, isHighway);
            const uint8_t normalCol = (carNight == 1) ? pal.orange : pal.white;
            const uint8_t idleNorthCol = (carNight == 1) ? pal.white : pal.north;
            const uint8_t idlePtrCol = (carNight == 1) ? pal.white : pal.pointer;
            const uint8_t mainCol = wantPalTest ? (uint8_t)palIdx
                : (invertArrow ? ((carNight == 1) ? pal.white : pal.orange) : normalCol);
            const uint8_t dimCol = wantPalTest ? (uint8_t)palIdx
                : ((carNight == 1 || invertArrow) ? pal.dimNight : pal.dimDay);
            const bool sendMainCol = wantPalTest || (carNight >= 0) || colorSent;
            const int styleKey = wantPalTest ? (1000000 + palIdx)
                : (((hud3dOff ? 0 : 1) << 28) | ((hudSlabOff ? 0 : 1) << 27) | ((sendMainCol ? 1 : 0) << 29) |
                   ((int)mainCol << 20) | ((int)dimCol << 15) |
                   ((int)idleNorthCol << 10) | ((int)idlePtrCol << 5) | (int)pal.orange);

            const bool showNavCamIcon = g_6wa && g_hud && !wantPalTest && !wantAlertIcon &&
                f11hud::navCamIconPhase(wantNav, cam.active, nearTurn, camStart >= 0 ? (t - camStart) : -1);
            const int big = wantPalTest ? -2004
                : (wantAlertIcon ? (-2010 - (int)alertEngine.banner.id)
                : ((wantCamOnly || showNavCamIcon) ? (freeNotice ? -2002 : -2001)
                : (wantIdleOnly ? -2003 : n.type))); // -2010-id = alert icon, -2004 = pal test, -2001 = cam, -2002 = freeware notice, -2003 = idle clock+gear+tape(+tja)
            const long long ang = (wantIdleOnly && !wantAlertIcon)
                ? (haveIdleHdg ? (((long long)floor(f11hud::normDeg(idleHdgDeg) + 0.5)) % 360) : -999)
                : ((!wantPalTest && !wantAlertIcon && !wantCamOnly && !showNavCamIcon && n.hasAngle) ? n.angle : -999);
            const std::string exits = (wantPalTest || wantAlertIcon || wantCamOnly || showNavCamIcon || wantIdleOnly) ? std::string() : n.exits;
            if (g_6wa) {
                const bool idleStay = (big == -2003 && drawn == -2003);
                const bool gearChanged = idleStay && (idleGear != drawnGear);
                const bool tjaChanged = idleStay && (tja != drawnTja);
                const bool coldChanged = idleStay && (wantColdIcon != drawnColdIcon || wantColdAlert != drawnColdAlert);
                const bool styleChanged = (styleKey != drawnStyleKey);
                const bool hdgChanged = idleStay &&
                    (((ang >= 0) != (drawnAngle >= 0)) ||
                     (ang >= 0 && drawnAngle >= 0 && f11hud::angleDiffDeg((double)ang, (double)drawnAngle) >= 2.0));
                const bool changed = idleStay ? (gearChanged || tjaChanged || coldChanged || styleChanged || hdgChanged)
                                              : (big != drawn || ang != drawnAngle || exits != drawnExits || styleChanged);
                const bool due = g_hud && t - lastRefresh >= k6waRefreshMs;   // the re-send after a Check Control (above)
                const long long debounceMs = (idleStay && !gearChanged && !tjaChanged && !coldChanged && !styleChanged) ? kCompassDebounceMs : kArrowDebounceMs;
                const bool urgent = gearChanged || tjaChanged || coldChanged || (big != drawn);
                const bool debounceOk = (drawn == -1000) || urgent || (t - lastArrowDraw >= debounceMs);
                if (due) {
                    lastRefresh = t;
                    shownDist = shownUnit = shownStreet = "\x01";
                    visible(layout.area, true);
                    if (!layout.street) {
                        visible(0x02, true); visible(k6waHudStreet, true);
                    }
                    visible(layout.dist, true); visible(layout.unit, true);
                } else if (big != drawn && (wantCamOnly || showNavCamIcon || wantNav || wantPalTest)) {
                    visible(layout.area, true);
                }
                // Send text and distance before the slower vector buffer swap.
                std::string dist;
                std::string unit;
                if (wantPalTest) {
                    char pb[16];
                    snprintf(pb, sizeof(pb), "%02d", palIdx);
                    dist = "PAL"; unit = pb;
                } else if (wantAlertIcon) {
                    dist = alertEngine.banner.distTag;
                    unit = alertEngine.banner.unitTag;
                } else if (wantCamOnly || showNavCamIcon) {
                    if (freeNotice) { dist = "FREE"; unit = ""; }
                    else if (!camToast.empty()) { dist = "DB"; unit = "OK"; }
                    else { f11cam::SpeedCamEngine::formatDist(cam.dist_m, dist, unit); }
                } else if (wantIdleOnly) {
                    if (haveIdleHdg) {
                        dist = f11hud::cardinal8(idleHdgDeg);
                        unit = f11hud::formatAngle(idleHdgDeg, true);
                    } else {
                        dist = "--";
                        unit = "";
                    }
                } else {
                    dist = n.distText;
                    for (size_t i = 0; i < dist.size(); ++i) if (dist[i] == ',') dist[i] = '.';
                    if (dist.size() > 4) dist = dist.substr(0, 4);
                    unit = unitText(n.unit);
                }
                const bool unitChanged = (unit != shownUnit);
                const bool distChanged = (dist != shownDist);
                const bool allowDistSend = due || (big != drawn) || unitChanged || lastHudDistSendMs == 0 ||
                    (t - lastHudDistSendMs >= kHudDistMinIntervalMs);
                if (distChanged && allowDistSend) {
                    if (layout.street) hudText(layout.dist, dist);
                    else text(layout.dist, dist);
                    shownDist = dist;
                    lastHudDistSendMs = t;
                }
                if (unitChanged) {
                    if (layout.street) hudText(layout.unit, unit);
                    else text(layout.unit, unit);
                    shownUnit = unit;
                }
                std::string roadText;
                bool roadVisible = false;
                if (wantPalTest) {
                    char pb[40];
                    snprintf(pb, sizeof(pb), "PALETTE IDX %d", palIdx);
                    roadText = pb;
                } else if (wantAlertIcon) {
                    roadText = alertEngine.banner.topText;
                } else if (freeNotice) {
                    roadVisible = !layout.street;
                    roadText = layout.street
                        ? "\xEB\xAC\xB4\xEB\xA3\x8C\xEB\xB0\xB0\xED\x8F\xAC \xEC\x9C\xA0\xEB\xA3\x8C\xEA\xB8\x88\xEC\xA7\x80" // 무료배포 유료금지 (17 cols <= 21)
                        : camToast; // 무료배포판, 유료작업금지 -> roadPage alternates 10 cols / 12 cols
                } else if (!camToast.empty()) {
                    roadText = camToast;
                } else if (wantIdleOnly) {
                    if (dpfRegenActive && inParkGear) {
                        roadText = f11hud::formatDpfRegenLine(dpfSample, true);
                    } else if (coldLevel == f11hud::kColdOverload) {
                        roadText = f11hud::coldAlertText();
                    } else if (dpfRegenActive && f11hud::dpfRegenAlertPhase(t)) {
                        roadText = f11hud::formatDpfRegenLine(dpfSample, false);
                    } else if (coldLevel == f11hud::kColdWarmReady) {
                        roadText = f11hud::coldWarmReadyText();
                    } else if (coldLevel == f11hud::kColdWarming && f11hud::idleColdTempPhase(t)) {
                        roadText = f11hud::formatColdTempLine(coldSample);
                    } else {
                        roadText = f11hud::formatDateTime(time(0), g_carMin, t, g_carMinAt);
                    }
                } else if (wantCamOnly || showNavCamIcon) {
                    // The distance is already in the large field below.
                    roadText = f11cam::SpeedCamEngine::formatHudTopLine(cam, false, warningPhase, tja);
                } else if (cam.active && (n.dist < 0 || n.dist > 80)) {
                    // During AA nav: camera 300..80 m fixed on the top line; farther out it alternates with the street (3 s each).
                    // Turn arrow/dist stay intact; a turn within 80 m always gets the street line back.
                    const bool altStreet = f11cam::showStreetPhase(cam, t - camStart, !n.road.empty());
                    if (altStreet) {
                        roadVisible = true;
                        roadText = n.road;
                    } else {
                        roadText = f11cam::SpeedCamEngine::formatHudTopLine(cam, true, warningPhase, tja);
                    }
                } else if (!nearTurn && coldLevel == f11hud::kColdOverload) {
                    roadText = f11hud::coldAlertText();
                } else if (!nearTurn && dpfRegenActive && (inParkGear || f11hud::dpfRegenAlertPhase(t))) {
                    roadText = f11hud::formatDpfRegenLine(dpfSample, inParkGear);
                } else if (!nearTurn && coldLevel == f11hud::kColdWarmReady) {
                    roadText = f11hud::coldWarmReadyText();
                } else {
                    // Mostly road name, brief remaining distance, ETA, date/time (and cold temp when warming up); road-only within 80 m of a turn.
                    const f11hud::NavTopMode topMode = f11hud::navTopMode(t - etaCycleStart, !n.road.empty(), hasEtaInfo, n.dist, wantColdWarm);
                    if (topMode == f11hud::kTopRemainDist) {
                        roadText = f11hud::formatRemainingDist(n.destM);
                    } else if (topMode == f11hud::kTopEta) {
                        roadText = f11hud::formatEta(n.etaS, g_carMin, t, g_carMinAt);
                        if (tja) roadText = f11hud::compactEta(roadText);
                    } else if (topMode == f11hud::kTopDateTime) {
                        roadText = f11hud::formatDateTime(time(0), g_carMin, t, g_carMinAt);
                    } else if (topMode == f11hud::kTopColdTemp) {
                        roadText = f11hud::formatColdTempLine(coldSample);
                    } else {
                        roadVisible = true;
                        roadText = n.road;
                    }
                }
                // TJA is independent of the rotating content, including camera warning flashes.
                const bool pinTja = tja && !wantPalTest;
                // Refresh static TJA text before a five-second HUD timeout, without redrawing the graphic.
                if (pinTja && (lastTjaText < 0 || t - lastTjaText >= 3000)) {
                    shownStreet.clear();
                    lastTjaText = t;
                } else if (!pinTja) lastTjaText = -1;
                if (!roadVisible || layout.street) roadText = f11hud::formatTopLine(roadText, pinTja);
                if (layout.street) {   // F15 HUD layout: the street in its own top line
                    if (roadText != shownStreet) { hudText(layout.street, roadText); shownStreet = roadText; }
                } else if (g_hud) {   // F11 6WA+HUD: send Korean/UTF-16BE street to both 0x0C and 0x02 (observed in F11 boot log)
                    if (roadVisible && (!wasRoadVisible || pagedRoad != roadText)) {
                        pagedRoad = roadText;
                        pageStart = t;
                    }
                    wasRoadVisible = roadVisible;
                    const std::string street = roadVisible
                        ? ctext::roadPage(roadText, (unsigned)((t - pageStart) / 1000), pinTja ? 17 : 20, pinTja)
                        : ctext::street(roadText, k6waHudCols);
                    if (street != shownStreet) {
                        // F11 6WA HUD supports UTF-16BE natively; skip blank ISO pre-clear to avoid empty-page flicker.
                        streetText(k6waHudStreet, street, false);
                        if (!roadVisible && camStart >= 0 && !wantIdleOnly && !wantPalTest)
                            printf("[cluster] 6WA CAM HUD send mono_ms=%lld dist=%dm nav=%d\n",
                                   nowMs(), cam.dist_m, (int)wantNav);
                        streetText(0x02, street, false);
                        shownStreet = street;
                    }
                }
                if ((changed && debounceOk) || due) {
                    // F11 6WA+HUD car-verified: 0x05/0x06 renders the main large white arrow; 0x07/0x08 caused a small orange duplicate.
                    const unsigned nextBuf = (cur6waBuf == layout.drawA) ? layout.drawB : layout.drawA;
                    const bool takeNew = (big != drawn || (changed && debounceOk));
                    const long long idleAng = takeNew ? ang : drawnAngle;
                    const std::string drawGear = takeNew ? idleGear : drawnGear;
                    const bool drawTja = takeNew ? tja : drawnTja;
                    const bool drawColdIcon = takeNew ? wantColdIcon : drawnColdIcon;
                    const bool drawColdAlert = takeNew ? wantColdAlert : drawnColdAlert;
                    if (changed) {
                        if (wantPalTest) printf("[cluster] 6WA palette test idx=%d (buf %02X)\n", palIdx, nextBuf);
                        else if (wantCamOnly && freeNotice) printf("[cluster] 6WA freeware notice (buf %02X)\n", nextBuf);
                        else if (wantCamOnly || showNavCamIcon) printf("[cluster] 6WA CAM vector icon (%dm, spd=%u, nav=%d, tja=%d, buf %02X)\n", cam.dist_m, (unsigned)cam.speed_kmh, (int)wantNav, (int)tja, nextBuf);
                        else if (wantIdleOnly) printf("[cluster] 6WA idle gear=%s hdg=%lld tja=%d night=%d col=%u north=%u dn=%d (buf %02X)\n",
                                                      idleGear.c_str(), ang, (int)tja, carNight, (unsigned)normalCol, (unsigned)idleNorthCol, readMostDayNightRaw(), nextBuf);
                        else printf("[cluster] 6WA arrow: type %d (%lld m, %s, night=%d inv=%d col=%u dim=%u, buf %02X)\n",
                                    big, n.dist, hud3dOff ? "2D" : "3D", carNight, (int)invertArrow, (unsigned)mainCol, (unsigned)dimCol, nextBuf);
                    }
                    g_inst = nextBuf; g_item = 0;
                    clearInst(nextBuf);
                    if (wantPalTest) {
                        colour(nextBuf, (uint8_t)palIdx);
                        colorSent = true;
                        drawManeuver3d(carrow::style6wa(), 8, false, 0, (uint8_t)palIdx, (uint8_t)palIdx, false);
                    } else if (wantAlertIcon) {
                        if (drawAlertIcon6wa(alertEngine.banner.id, normalCol, pal.orange))
                            colorSent = true;
                    } else if (wantCamOnly || showNavCamIcon) {
                        if (!freeNotice) {
                            colour(nextBuf, pal.orange); colorSent = true;
                            drawCamIcon6wa();
                        }
                    } else if (wantIdleOnly) {
                        if (drawIdleGearTape6wa(drawGear, idleAng >= 0, (double)(idleAng >= 0 ? idleAng : 0),
                                                drawTja, drawColdIcon, drawColdAlert,
                                                normalCol, idleNorthCol, idlePtrCol, true))
                            colorSent = true;
                    } else if (!hud3dOff) {
                        if (drawManeuver3d(carrow::style6wa(), big, n.hasAngle, n.angle, mainCol, dimCol, sendMainCol, !hudSlabOff))
                            colorSent = true;
                    } else {
                        if (sendMainCol) { colour(nextBuf, mainCol); colorSent = true; }
                        drawManeuver(carrow::style6wa(), big, n.hasAngle, n.angle, n.exits);
                    }
                    swapInst(cur6waBuf, nextBuf);
                    usleep(30000);   // let cluster/HUD commit the swapped buffer before wiping the old one
                    clearInst(cur6waBuf);
                    cur6waBuf = nextBuf;
                    g_inst = kDraw;
                    if (takeNew) {
                        drawn = big; drawnAngle = ang; drawnExits = exits;
                        drawnGear = wantIdleOnly ? idleGear : std::string();
                        drawnTja = wantIdleOnly ? tja : false;
                        drawnColdIcon = wantIdleOnly ? wantColdIcon : false;
                        drawnColdAlert = wantIdleOnly ? wantColdAlert : false;
                        drawnStyleKey = styleKey;
                        lastArrowDraw = t;
                    }
                }
                if (layout.bar) {   // F15 HUD layout: the same countdown as the 6WB's bar (carrow::barValue)
                    const int v = (wantPalTest || wantCamOnly || wantIdleOnly) ? -1 : carrow::barValue(n.dist);
                    if (v >= 0) {
                        if (lastBar < 0 || abs(v - lastBar) >= 4 || (v == 0 && lastBar != 0)) { bar(v, layout.bar); lastBar = v; }
                        if (!barShown) { visible(layout.bar, true); barShown = true; }
                    } else if (barShown) { visible(layout.bar, false); barShown = false; lastBar = -1; }
                }
            } else {
                // the arrow is redrawn only when it changes: a new lane row alone used to clear and redraw it too
                if (big != drawn || ang != drawnAngle || n.exits != drawnExits) {
                    printf("[cluster] big arrow: type %d (%lld m), next: type %d '%s'\n", big, n.dist, n.type2, n.road2.c_str());
                    clearInst(kDraw); g_item = 0x80;
                    colour(kDraw, kColour); lineWidth(kDraw, kLine);
                    drawManeuver(carrow::style6wb(), big, n.hasAngle, n.angle, n.exits);
                    drawn = big; drawnAngle = ang; drawnExits = n.exits;
                }
                if (n.lanes != drawnLanes) {
                    const std::vector<Lane> lanes = parseLanes(n.lanes);
                    if (!lanes.empty()) { printf("[cluster] lanes %s\n", n.lanes.c_str()); drawLanes(lanes); }
                    else clearInst(kLanes);
                    drawnLanes = n.lanes;
                }
                // top line: street and distance of the current step (user 2026-11-08: the following step later)
                std::string street = ctext::street(n.road);   // coding, text and end (cluster_text.hpp)
                std::string dist = n.distText;
                // the cluster's big distance font has no comma (car 2026-11-10: "5,4" showed as "5 4"), the point works
                for (size_t i = 0; i < dist.size(); ++i) if (dist[i] == ',') dist[i] = '.';
                if (dist.size() > 5) dist = dist.substr(0, 5);
                std::string unit = unitText(n.unit);
                // road shield (A = blue, B = yellow) in both RoadIcon areas when the step's road carries a number
                std::string sh = roadShield(n.road);
                if (sh.empty()) sh = roadShield(n.road2);
                // speed limit: Android Auto sends none; only the demo has one so far (sign drawn into the same picture)
                char key[32]; snprintf(key, sizeof(key), "%s|%d", sh.c_str(), n.speedLimit);
                if (key != shownShield) {
                    if (!sh.empty() || n.speedLimit > 0) {
                        std::vector<uint8_t> rle = rle32(topLine(sh, n.speedLimit));
                        printf("[cluster] top-line picture %s (%u bytes)\n", key, (unsigned)rle.size());
                        addBitmap(kIconA, rle); addBitmap(kIconB, rle);
                        visible(kIconA, true); visible(kIconB, true);
                    } else { visible(kIconA, false); visible(kIconB, false); }
                    shownShield = key;
                }
                if (!sh.empty()) street = ctext::street(withoutShield(n.road, sh));
                if (street != shownStreet) { streetText(kStreet, street); shownStreet = street; }
                if (dist != shownDist) { text(kDist, dist); shownDist = dist; }
                if (unit != shownUnit) { text(kUnit, unit); shownUnit = unit; }
                // distance bar: a countdown over the last 300 m (carrow::barValue), no bar further out
                const int v = carrow::barValue(n.dist);
                if (v >= 0) {
                    if (lastBar < 0 || abs(v - lastBar) >= 4) { bar(v); lastBar = v; }
                    if (!barShown) { visible(kBar, true); barShown = true; }
                } else if (barShown) { visible(kBar, false); barShown = false; lastBar = -1; }
            }
        }
        if (!want && shown) {
            if (!bmw) {
                printf("[cluster] hide\n");
                if (g_6wa) {
                    hide6wa(layout, barShown);
                    if (g_hud) { clearInst(k6waHudA); clearInst(k6waHudB); hideHudTexts(); }
                    visible(layout.area, false);
                } else {
                    clearInst(kDraw); text(kStreet, ""); text(kDist, ""); text(kUnit, "");
                    visible(kIconA, false); visible(kIconB, false); clearInst(kLanes); visible(kLanes, false);
                    visible(kBar, false); visible(kArea, false);
                }
            } else printf("[cluster] handing the cluster to the iDrive navigation\n");
            shown = false;
        }
        // on-board computer: every 2 s like iDrive's navigation; its own route keeps its own values
        static long long etaAt = 0;
        const bool eta = wantNav && n.destM >= 0 && n.destM < 20000000 && n.etaS >= 0 && g_carMin >= 0 && !g_noEta;
        if (eta && t - etaAt >= 2000) {
            if (!g_etaOn) printf("[cluster] on-board computer: %lld m, %lld s to the destination\n", n.destM, n.etaS);
            sendEta(n.destM, n.etaS); etaAt = t;
        } else if (!eta && g_etaOn) {
            if (bmw) g_etaOn = false; else { printf("[cluster] on-board computer: cleared\n"); clearEta(); }
        }
        usleep(40000);
    }
    if (shown && !(nowMs() < g_bmwUntil)) {
        if (g_6wa) {
            hide6wa(layout, barShown);
            if (g_hud) { clearInst(k6waHudA); clearInst(k6waHudB); hideHudTexts(); }
            visible(layout.area, false);
        } else {
            clearInst(kDraw); text(kStreet, ""); text(kDist, ""); text(kUnit, ""); visible(kIconA, false); visible(kIconB, false);
            clearInst(kLanes); visible(kLanes, false); visible(kBar, false); visible(kArea, false);
        }
        usleep(300000);
    }
    if (g_etaOn && !(nowMs() < g_bmwUntil)) clearEta();
    if (haveSavedHdg && (!hasPersistedHdg || f11hud::angleDiffDeg(savedHdg, lastPersistedHdg) >= 2.0))
        f11hud::writeLastHeadingFile(kLastHeadingFile, savedHdg);
    printf("[cluster] end\n");
    fflush(stdout);
    _exit(0);
}
