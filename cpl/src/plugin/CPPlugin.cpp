/* CPPlugin: thin NOR-flash shim for wired/wireless CarPlay on BMW CIC HIGH (QNX 6.3.2, SH4).
 *
 * Lives on /mnt/EFS_RO/Hmi/data/ro/Plugins/CPL/CPPlugin.so so HmiMain always finds and
 * loads the plugin at boot regardless of HDD spin-up timing. Keeps only HmiMain's C++
 * PluginApp / Parcel / KeyMap glue, early-boot hooks (HMI ProcUnit capture, nosvs.on),
 * and a single dlopen/dlsym of cicplay_hmi_bind() from /mnt/hbdebug/cpl/libcicplay.so.
 *
 * All heavy HMI logic (IBA build profiles, display/audio/voice/L1 state machine,
 * key/PTT/Tel/TUI/GPS hooks and SH4 scanners, HSCT resolver, camera guard, auto-open
 * loop) lives in src/plugin/cpl_hmi.cpp inside libcicplay.so on HDD. */
namespace bmw {
class IDispatcher;
class Bundle;
class Parcel;
class Variant { public: unsigned int type() const; };
template <class K, class V> class Map {
public:
    void* getAssocAt(const K&, unsigned int&) const;
};
template <class T> class BasicString {
public:
    explicit BasicString(const T*);
    BasicString(const BasicString&);
    ~BasicString();
    const T* c_str() const;
    unsigned int length() const;
private:
    T* data;
};
/* Verified layout (AAPlugin): operator() == stub(object, parcel). object != 0. */
template <class R, class A1, class A2, class A3, class A4> class Delegate {
public:
    void* object;
    R (*stub)(void*, A1);
};
class PluginApp {
public:
    void updateModel(unsigned, int);
    PluginApp(IDispatcher&, BasicString<char>, const Bundle& dependencies, const Bundle& parameters);
    void addHandler(unsigned, const Delegate<bool, const Parcel&, void, void, void>&);
    void addHandler(unsigned, unsigned, const Delegate<bool, const Parcel&, void, void, void>&);
    /* addHandlerWithMap is not linked: older libAppFramework builds lack it (key_handlers()). */
    void updateModel(unsigned, const char*);
    void triggerEvent(unsigned);
private:
    unsigned int reserved[128];   /* deliberately oversized (native layout >= 268 B) */
};
}

#include "cpl_messages.h"
#ifndef CPL_HMI_HOST_TEST
#define CPL_I18N_SHIM_ONLY   /* only the button labels and the idle status here (NOR flash); libcicplay has the rest */
#endif
#include "cpl_i18n.h"
#include "cpl_paths.h"
#include "cpl_hmi_api.h"

/* QNX 6.3 libc (no C++ runtime headers available for this target). */
extern "C" {
int open(const char*, int, ...);
int write(int, const void*, unsigned int);
int close(int);
int read(int, void*, unsigned int);
int fsync(int);
int unlink(const char*);
int mkdir(const char*, int);
int access(const char*, int);
struct timespec { long tv_sec; long tv_nsec; };
int clock_gettime(int, struct timespec*);
int nanosleep(const struct timespec*, struct timespec*);
unsigned int sleep(unsigned int);
int pthread_create(int*, const void*, void* (*)(void*), void*);
int pthread_detach(int);
int pthread_join(int, void**);
int pthread_self(void);
int pthread_mutex_init(void*, const void*);
int pthread_mutex_lock(void*);
int pthread_mutex_unlock(void*);
void* dlopen(const char*, int);
void* dlsym(void*, const char*);
int spawnl(int, const char*, const char*, ...);
int waitpid(int, int*, int);
int kill(int, int);
int shm_open(const char*, int, ...);
void* mmap(void*, unsigned int, int, int, int, long);
int munmap(void*, unsigned int);
int* __get_errno_ptr(void);
}
#define errno (*__get_errno_ptr())
#define ESRCH 3
#define ECHILD 10
#define EINTR 4
#define P_NOWAIT 1
#define WNOHANG 0x0040
#define O_WRONLY 0x0001
#define O_APPEND 0x0008
#define O_CREAT  0x0100
#define O_TRUNC  0x0200

typedef char pointer_must_be_32_bits[sizeof(void*) == 4 ? 1 : -1];
typedef bmw::Delegate<bool, const bmw::Parcel&, void, void, void> Handler;
typedef char delegate_must_be_two_words[sizeof(Handler) == 8 ? 1 : -1];

namespace {

/* IDs must match CPPlugin.xml. */
enum {
    ACTION_BACK_MAIN = 303,
    ACTION_CONNECT = 381, ACTION_DISCONNECT = 387,
    MODEL_STATUS = 382,
    MODEL_GAP = 386,         /* the blank line between the buttons and the status */
    MODEL_BTN_FIRST = 440,   /* 440..442: button labels, in CPL_W_BTN_* order */
    ACTION_SET_FIRST = 520, ACTION_SET_COUNT = 28,   /* 520..547: Settings and its pages (cicplay_hmi_settings) */
    ACTION_SET2_FIRST = 700, ACTION_SET2_COUNT = 6,  /* 700..705: two more rows and their pages, after them */
    PAGE_MAIN = 20, PAGE_MAIN_FIRST = 21,
    CP_SCREEN = 410, CP_KEYS = 411,
    CP_EVENT_VISIBLE = 11, CP_PARAM_VISIBLE = 23,
    TUI_EVENT_VIDEOCHANNEL = 6,
    EVENT_OPEN_CP = 402, EVENT_MAIN = 406,
    DATA_LOCATION = 430, DATA_LANGUAGE = 431
};

#ifdef CPL_HMI_HOST_TEST
/* Host unit test of the display state machine: include the real HMI runtime
 * in the same translation unit so all scenarios can inspect internal state while
 * still exercising the cpl_hmi_host / cpl_hmi_ops C ABI boundary. */
#include "cpl_hmi.cpp"
#endif
#include "ptt_stock.h"

/* ---------------- minimal shim helpers (NOR flash) ---------------- */
static unsigned int sh_put_int(char* buf, unsigned int pos, int v) {
    char tmp[12]; unsigned int n = 0;
    unsigned int u = v < 0 ? (unsigned int)(-v) : (unsigned int)v;
    if (v < 0) buf[pos++] = '-';
    do { tmp[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n) buf[pos++] = tmp[--n];
    return pos;
}
static unsigned int sh_put_str(char* buf, unsigned int pos, const char* s) {
    while (*s) buf[pos++] = *s++;
    return pos;
}
static long sh_mono_ms() {
    struct timespec t; clock_gettime(2 /* CLOCK_MONOTONIC */, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}
static int sh_file_exists(const char* p) { return access(p, 0) == 0; }
static int sh_touch(const char* p, int sync) {
    int f = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (f < 0) return 0;
    if (sync) { write(f, "1\n", 2); fsync(f); }
    close(f); return 1;
}

#ifdef CPL_HMI_HOST_TEST
#define sh_logs g_logs
#else
static volatile int sh_logs = 0;
#endif
static int sh_clog(const char* s) {
    if (!sh_logs) return 1;
    int f = open(CPL_LOGDIR "/plugin.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (f < 0) return 1;
    char t[24]; unsigned k = sh_put_int(t, 0, (int)sh_mono_ms()); t[k++] = ' '; write(f, t, k);
    unsigned n = 0; while (s[n]) ++n;
    write(f, s, n); write(f, "\n", 1); close(f);
    return 1;
}
static void sh_clog_val(const char* tag, int value) {
    if (!sh_logs) return;
    char b[112]; unsigned n = sh_put_str(b, 0, tag); n = sh_put_str(b, n, "="); n = sh_put_int(b, n, value); b[n] = 0; sh_clog(b);
}

/* ---------------- UI & PluginApp bridge ---------------- */
static bmw::PluginApp* sh_app = 0;
static unsigned long sh_ui_mtx[16];
static volatile int sh_ui_ready = 0;
static int sh_hmi_tid = -1;
static void* sh_hmi_pu = 0;
static unsigned long sh_hmi_pu_fn = 0;

struct ShUiGuard {
    int locked;
    ShUiGuard() : locked(0) { if (sh_ui_ready && pthread_self() != sh_hmi_tid) { pthread_mutex_lock(sh_ui_mtx); locked = 1; } }
    ~ShUiGuard() { if (locked) pthread_mutex_unlock(sh_ui_mtx); }
};
/* ---------------- page texts: UTF-8 in, UTF-16 out ---------------- */
/* Translated texts are UTF-8 (cpl_i18n.h), but updateModel(unsigned, const char*) shows each byte as one Latin-1
 * character. So texts go out through updateModel(unsigned, const BasicString<unsigned short>&); it and the string's
 * constructor and destructor are HmiMain exports, found with dlsym (sh_wide_init). If one is missing (sh_wide_ok 0),
 * texts go out as Latin-1, with the letters it lacks (Polish) written without their accents (sh_latin). */
typedef void (*WideCtor)(void* self, const unsigned short* text);
typedef void (*WideDtor)(void* self);
typedef void (*WideUpdate)(bmw::PluginApp* app, unsigned model, const void* text);
static WideCtor sh_wide_ctor = 0;
static WideDtor sh_wide_dtor = 0;
static WideUpdate sh_wide_update = 0;
static int sh_wide_ok = 0;
static void sh_wide_init(void* self) {
    sh_wide_ctor = (WideCtor)dlsym(self, "_ZN3bmw11BasicStringItEC1EPKt");
    sh_wide_dtor = (WideDtor)dlsym(self, "_ZN3bmw11BasicStringItED1Ev");
    sh_wide_update = (WideUpdate)dlsym(self, "_ZN3bmw9PluginApp11updateModelEjRKNS_11BasicStringItEE");
    sh_wide_ok = sh_wide_ctor && sh_wide_dtor && sh_wide_update;
}
/* UTF-8 -> UTF-16 units (2- and 3-byte sequences; nothing of ours is outside the BMP). A byte that does not start a
 * complete sequence is taken as the Latin-1 character it is. */
static void sh_widen(const char* text, unsigned short* out, unsigned cap) {
    const unsigned char* s = reinterpret_cast<const unsigned char*>(text);
    unsigned n = 0;
    while (*s && n + 1 < cap) {
        unsigned c = *s++;
        unsigned tail = (c & 0xe0u) == 0xc0u ? 1 : (c & 0xf0u) == 0xe0u ? 2 : 0;
        unsigned v = c & (0x3fu >> tail), k = 0;
        while (k < tail && (s[k] & 0xc0u) == 0x80u) v = (v << 6) | (s[k++] & 0x3fu);
        if (tail && k == tail) { c = v; s += tail; }
        out[n++] = (unsigned short)c;
    }
    out[n] = 0;
}
/* One UTF-16 unit as Latin-1; Polish letters lose their accent, the settings pages' bullet becomes '*'. */
static char sh_latin(unsigned short c) {
    static const unsigned short kFrom[17] = {0x104, 0x105, 0x106, 0x107, 0x118, 0x119, 0x141, 0x142, 0x143, 0x144,
                                             0x15a, 0x15b, 0x179, 0x17a, 0x17b, 0x17c, 0x2022};
    static const char kTo[] = "AaCcEeLlNnSsZzZz*";
    if (c < 0x100) return (char)c;
    for (int i = 0; i < 17; ++i)
        if (c == kFrom[i]) return kTo[i];
    return '?';
}
static void sh_ui(void* a, unsigned m, const char* v) {
    if (!a) return;
    bmw::PluginApp* app = static_cast<bmw::PluginApp*>(a);
    if (!v) v = "";
    unsigned short w[400];
    int wide = sh_wide_ok;
    sh_widen(v, w, sizeof w / sizeof w[0]);
    if (!wide) {
        char b[sizeof w / sizeof w[0]];
        unsigned n = 0;
        do b[n] = sh_latin(w[n]); while (w[n++]);
        ShUiGuard g;
        app->updateModel(m, b);
        return;
    }
    union { void* p; unsigned long margin[4]; } str;   /* the string object is one pointer; the rest is margin */
    ShUiGuard g;                                        /* made, sent and freed under the same lock */
    sh_wide_ctor(&str, w);
    sh_wide_update(app, m, &str);
    sh_wide_dtor(&str);
}

/* ---------------- page language (cpl_i18n.h) ---------------- */
static volatile int sh_lang = CPL_LANG_EN;   /* column, from the CIC's mmi.language */
static int sh_cic_lang = 0;                  /* the mmi.language number, 0 until one is read */
static void sh_buttons(void* a) {
    for (int i = 0; i < 3; ++i) {   /* CPL_W_BTN_CONNECT.. in model order */
        char b[64];
        b[cpl_word_put(b, 0, sizeof b, CPL_W_BTN_CONNECT + i, sh_lang)] = 0;
        sh_ui(a, MODEL_BTN_FIRST + i, b);
    }
    sh_ui(a, MODEL_GAP, " ");
}
static void sh_trigger_event(void* a, unsigned e) {
    if (a) static_cast<bmw::PluginApp*>(a)->triggerEvent(e);
}
static int sh_spawn(void* (*fn)(void*)) {
    int tid = 0; int rc = pthread_create(&tid, 0, fn, 0);
    if (rc == 0) pthread_detach(tid);
    return rc;
}
static void sh_add(bmw::PluginApp* app, unsigned id, bool (*stub)(void*, const bmw::Parcel&)) {
    Handler h; h.object = app; h.stub = stub; app->addHandler(id, h);
}

/* ---------------- GPS RHMI data-model glue ---------------- */
typedef void (*AddDataUpdateHandler)(bmw::PluginApp*, unsigned, const Handler&);
typedef void (*ActivateDataUpdate)(bmw::PluginApp*, unsigned, bool);
typedef bool (*ReadWString)(const bmw::Parcel*, void*);
typedef void (*WStringFn)(void*);
typedef const unsigned short* (*WStringCStr)(const void*);
static struct { ActivateDataUpdate activate; ReadWString read; WStringFn ctor, dtor; WStringCStr c_str; int ok; } g_vd;

/* An update read as text (readWString), narrowed to char: 1, or 0 if it could not be read. */
static int sh_parcel_text(const bmw::Parcel& parcel, char* text, unsigned cap) {
    unsigned ws[4] = {0, 0, 0, 0};
    unsigned n = 0;
    g_vd.ctor(ws);
    const unsigned short* w = g_vd.read(&parcel, ws) ? g_vd.c_str(ws) : 0;
    for (; w && w[n] && n + 1 < cap; ++n) text[n] = (char)w[n];
    text[n] = 0;
    g_vd.dtor(ws);
    return w != 0;
}

static void sh_language_request(void* app);
/* From libcicplay's Connect (HMI thread), also the one auto-open makes, where no page has been opened yet. */
static void sh_location_activate(void* app) {
    sh_language_request(app);
    if (g_vd.ok && app) g_vd.activate(static_cast<bmw::PluginApp*>(app), DATA_LOCATION, true);
}

/* ---------------- libcicplay HMI runtime binding ---------------- */
static const cpl_hmi_ops* sh_hmi = 0;
typedef void (*HmiLangFn)(int);
typedef void (*HmiStatusFn)(void*, const char*);
typedef int (*HmiSettingsFn)(void*, int);
static HmiLangFn sh_hmi_lang = 0;       /* libcicplay's cicplay_hmi_lang (optional export) */
static HmiStatusFn sh_hmi_status = 0;   /* libcicplay's cicplay_hmi_status (optional export) */
static HmiSettingsFn sh_hmi_settings = 0;   /* libcicplay's cicplay_hmi_settings (optional export) */
static const char* sh_own_status = 0;   /* the shim's last own status text (English) while libcicplay is not loaded */
/* A status text of the shim's own. With libcicplay loaded it goes through it: translated there (the shim has no room
 * for those texts), and kept there as the newest status line, so a language change cannot bring back an older one. */
static void sh_status(void* app, const char* en) {
    if (sh_hmi_status) { sh_hmi_status(app, en); return; }
    sh_own_status = en;
    sh_ui(app, MODEL_STATUS, en);
}
static unsigned long sh_lib_mtx[16];
static int sh_lib_ready = 0;
static volatile int g_ao_quit = 0;

/* The status line while libcicplay is not loaded: the shim's own last text, or that it waits. */
static void sh_status_pre(void* app) {
    char b[64];
    b[cpl_word_put(b, 0, sizeof b, CPL_W_IDLE, sh_lang)] = 0;
    sh_ui(app, MODEL_STATUS, sh_own_status ? sh_own_status : b);
}

typedef const cpl_hmi_ops* (*HmiBindFn)(const cpl_hmi_host*);

static int load_hmi(void* app) {
    if (sh_lib_ready) pthread_mutex_lock(sh_lib_mtx);
    int ok = sh_hmi != 0;
    if (!ok) {
        cpl_hmi_host host;
        host.version = CPL_HMI_API_VERSION;
        host.app = sh_app ? (void*)sh_app : app;
        host.hmi_tid = sh_hmi_tid;
        host.hmi_pu = sh_hmi_pu;
        host.hmi_pu_fn = sh_hmi_pu_fn;
        host.logs_on = sh_logs;
        host.ui = &sh_ui;
        host.trigger_event = &sh_trigger_event;
        host.location_activate = &sh_location_activate;
#ifdef CPL_HMI_HOST_TEST
        const cpl_hmi_ops* ops = cicplay_hmi_bind(&host);
        if (ops && ops->version == CPL_HMI_API_VERSION) {
            sh_hmi_lang = &cicplay_hmi_lang; sh_hmi_status = &cicplay_hmi_status; sh_hmi = ops; ok = 1;
        }
#else
        if (!sh_file_exists(CPL_LIB)) { sh_clog("install: " CPL_LIB " missing"); sh_status(app, CPL_MSG_LIB_MISSING); }
        else {
            void* h = dlopen(CPL_LIB, 2 /* RTLD_NOW */);
            if (!h) { sh_clog("install: dlopen " CPL_LIB " failed"); sh_status(app, CPL_MSG_LIB_LOAD_FAILED); }
            else {
                HmiBindFn bind = (HmiBindFn)dlsym(h, "cicplay_hmi_bind");
                const cpl_hmi_ops* ops = bind ? bind(&host) : 0;
                if (ops && ops->version == CPL_HMI_API_VERSION) {
                    sh_hmi_lang = (HmiLangFn)dlsym(h, "cicplay_hmi_lang");
                    sh_hmi_status = (HmiStatusFn)dlsym(h, "cicplay_hmi_status");
                    sh_hmi_settings = (HmiSettingsFn)dlsym(h, "cicplay_hmi_settings");
                    sh_hmi = ops; ok = 1;   /* last: onLanguage and onSetting use the three as soon as it is set */
                }
                else { sh_clog("install: libcicplay's cicplay_hmi_bind missing or another API version"); sh_status(app, CPL_MSG_LIB_INCOMPATIBLE); }
            }
        }
#endif
        if (ok) {
            if (sh_hmi_status && sh_own_status) sh_hmi_status(0, sh_own_status);   /* libcicplay takes over the line */
            if (sh_hmi_lang && sh_cic_lang) sh_hmi_lang(sh_cic_lang);
        }
    }
    if (sh_lib_ready) pthread_mutex_unlock(sh_lib_mtx);
    return ok;
}

#ifdef CPL_HMI_HOST_TEST
/* Host test helper: bind CPPlugin's shim callbacks to cpl_hmi without clobbering
 * the test fixture's fake HmiMain profile or fake libcicplay pointers. */
static void hmi_test_bind(bmw::PluginApp* a) {
    sh_app = a;
    sh_hmi_tid = g_hmi_tid;
    sh_logs = g_logs;
    g_host.version = CPL_HMI_API_VERSION;
    g_host.app = a;
    g_host.hmi_tid = g_hmi_tid;
    g_host.hmi_pu = 0;
    g_host.hmi_pu_fn = 0;
    g_host.logs_on = g_logs;
    g_host.ui = &sh_ui;
    g_host.trigger_event = &sh_trigger_event;
    g_host.location_activate = &sh_location_activate;
    sh_hmi = &kHmiOps;
}
#endif

/* ---------------- early HMI ProcUnit capture (on HMI thread at cpl_create) ---------------- */
/* Known IbaCurrentPU addresses across all supported HmiMain profiles (iba_profiles.h);
 * all share the exact 32-byte prologue of kIbaMarshalSigs[0]. Capturing the HMI thread's
 * ProcUnit here lets auto-open marshal Connect later without touching NOR flash for full
 * profile tables; cpl_hmi.cpp still verifies all 24 fingerprints before using it. */
static void capture_hmi_pu() {
    static const unsigned char kPuSig[32] = {
        0x86,0x2f,0xc6,0x2f,0xe6,0x2f,0x22,0x4f,0x12,0xc7,0x12,0xdc,0x0c,0x3c,0x12,0xd1,
        0x03,0x01,0xf3,0x6e,0x08,0x20,0x09,0x8d,0x00,0xe8,0x03,0x64,0x0f,0xd0,0xce,0x05
    };
    static const unsigned long kPuAddrs[] = {
        0x08d5c528UL, /* 9283417A (E9x) */
        0x08d5b544UL, /* B1107-501-1121A */
        0x08d5c930UL, /* B1107-501-1123S (F30), B1107-501-1123Q (Build 41) */
        0x08d330f8UL, /* B1103-500-1048A (C16A) */
        0x08d5b568UL, /* B1107-501-1123B (F10) */
        0x08c5c818UL, /* B1009-500-1019C */
        0x08d67328UL, /* B1203-490-1135A (9278067A, China) */
        0x08d67decUL, /* B1203-490-1143A (E89 China) */
        0x08d5bc28UL, /* B1107-501-1123C (F-series Japan) */
        0x08d68464UL, /* B1203-490-1215A (F-series China) */
        0x08d5514cUL, /* L5 B1107-501-1121A (Rolls-Royce) */
        0x08d61e90UL, /* L5 B1203-490-1207A (Rolls-Royce China) */
        0x08c5c450UL, /* B1009-500-1023BJ */
        0x08c5b7c0UL, /* B1009-500-1023C */
        0x08d331c4UL, /* B1103-500-1049A */
        0x08c5c454UL, /* B1009-500-1023AJ */
        0x08c5b7c4UL, /* B1009-500-1023B */
        0x08d5be30UL, /* B1107-501-1123I */
        0x08aa2d50UL, /* B1003-500-0947B */
    };
    typedef void* (*CurPuFn)();
    for (unsigned i = 0; i < sizeof kPuAddrs / sizeof kPuAddrs[0]; ++i) {
        const unsigned char* p = (const unsigned char*)kPuAddrs[i];
        unsigned j = 0;
        for (; j < 32 && p[j] == kPuSig[j]; ++j) {}
        if (j == 32) {
            sh_hmi_pu = ((CurPuFn)kPuAddrs[i])();
            sh_hmi_pu_fn = kPuAddrs[i];
            return;
        }
    }
}

/* ---------------- iDrive Map / Parcel unpacking -> cpl_hmi ---------------- */
typedef bmw::Map<unsigned, bmw::Variant> KeyMap;
typedef bmw::Delegate<bool, const KeyMap&, void, void, void> KeyHandler;
typedef bool (*ParcelReadU8)(const bmw::Parcel*, unsigned char&);
typedef unsigned (*ParcelAvail)(const bmw::Parcel*);
static ParcelReadU8 g_parcel_u8 = 0;
static ParcelAvail g_parcel_avail = 0;

static int map_bool(const KeyMap* map, unsigned key, int* out) {
    if (!map || reinterpret_cast<const unsigned*>(map)[1] == 0) return 0;
    unsigned hash = 0;
    const unsigned char* node = static_cast<const unsigned char*>(map->getAssocAt(key, hash));
    if (!node) return 0;
    const bmw::Variant* value = reinterpret_cast<const bmw::Variant*>(node + 12);
    const unsigned* container = *reinterpret_cast<const unsigned* const*>(value);
    if (!container || value->type() != 19) return 0;
    *out = reinterpret_cast<const unsigned char*>(container)[4] != 0;
    return 1;
}
static void key_sample(int focus, const KeyMap* map) {
    if (!sh_hmi) return;
    unsigned values[16], valid = 0;
    for (unsigned i = 0; i < 16; ++i) values[i] = 0;
    if (map && reinterpret_cast<const unsigned*>(map)[1] != 0) {
        for (unsigned i = 0; i < 16; ++i) {
            unsigned hash = 0;
            const unsigned char* node = static_cast<const unsigned char*>(map->getAssocAt(i, hash));
            if (!node) continue;
            const bmw::Variant* value = reinterpret_cast<const bmw::Variant*>(node + 12);
            const unsigned* container = *reinterpret_cast<const unsigned* const*>(value);
            if (!container) continue;
            unsigned type = value->type();
            if (type == 16 || type == 19) {
                values[i] = type == 19 ? reinterpret_cast<const unsigned char*>(container)[4] : container[1];
                if ((i == 11 && type == 16) || ((i == 4 || i == 12 || i == 13) && type == 19)) valid |= 1u << i;
            }
        }
    }
    if (!focus) sh_hmi->on_keys(values, valid);
    else {
        int has_val = (valid & (1u << 4)) != 0;
        sh_hmi->on_focus(has_val ? (values[4] != 0) : -1, has_val);
    }
}
static bool onKeys(void*, const KeyMap& map) { key_sample(0, &map); return false; }
static bool onFocus(void*, const KeyMap& map) { key_sample(1, &map); return false; }
static bool onVisible(void*, const KeyMap& map) {
    int vis = -1; map_bool(&map, CP_PARAM_VISIBLE, &vis);
    if (sh_hmi) sh_hmi->on_visible(vis);
    return false;
}
static bool onKeysParcel(void*, const bmw::Parcel& p) {
    unsigned values[16], valid = 0;
    for (unsigned i = 0; i < 16; ++i) values[i] = 0;
    unsigned avail = g_parcel_avail ? g_parcel_avail(&p) : 0;
    unsigned char b[6];
    int ok = g_parcel_u8 && avail == 6;
    for (unsigned i = 0; ok && i < 6; ++i) ok = g_parcel_u8(&p, b[i]);
    if (ok) {
        values[13] = b[0] != 0; values[12] = b[1] != 0;
        values[11] = ((unsigned)b[2] << 24) | ((unsigned)b[3] << 16) | ((unsigned)b[4] << 8) | b[5];
        valid = 7u << 11;
    } else if (avail == 4) {
        unsigned char s4[4]; unsigned k = 0;
        while (g_parcel_u8 && k < 4 && g_parcel_u8(&p, s4[k])) ++k;
        if (k == 4) sh_clog_val("TUI skip event on 411, type", (int)(((unsigned)s4[0] << 24) | ((unsigned)s4[1] << 16) | ((unsigned)s4[2] << 8) | s4[3]));
        return false;
    } else sh_clog_val("key parcel not decoded, bytes", (int)avail);
    if (sh_hmi) sh_hmi->on_keys(values, valid);
    return false;
}
static bool onFocusParcel(void*, const bmw::Parcel& p) {
    int gained = -1; unsigned char b = 0;
    if (g_parcel_u8 && g_parcel_avail && g_parcel_avail(&p) == 1 && g_parcel_u8(&p, b)) gained = b != 0;
    if (sh_logs) sh_clog_val("focus event, gained (-1 not known)", gained);
    if (sh_hmi) sh_hmi->on_focus(gained, 0);
    return false;
}
static bool onVisibleParcel(void*, const bmw::Parcel& p) {
    int vis = -1; unsigned char b = 0;
    if (g_parcel_u8 && g_parcel_avail && g_parcel_avail(&p) == 1 && g_parcel_u8(&p, b)) vis = b != 0;
    if (sh_hmi) sh_hmi->on_visible(vis);
    return false;
}
static unsigned parcel_bytes(const bmw::Parcel& p, unsigned char* b, unsigned cap, char* hex, unsigned hexcap) {
    unsigned avail = g_parcel_avail ? g_parcel_avail(&p) : 0, n = 0;
    while (g_parcel_u8 && n < avail && n < cap && g_parcel_u8(&p, b[n])) ++n;
    static const char hx[] = "0123456789abcdef";
    unsigned k = 0;
    for (unsigned i = 0; i < n && k + 4 < hexcap; ++i) { hex[k++] = hx[b[i] >> 4]; hex[k++] = hx[b[i] & 15]; hex[k++] = ' '; }
    hex[k] = 0;
    return n;
}
static bool onTuiVideoParcel(void*, const bmw::Parcel& p) {
    if (!sh_logs) return false;
    unsigned char b[16]; char hex[64];
    parcel_bytes(p, b, sizeof b, hex, sizeof hex);
    char t[112]; unsigned k = sh_put_str(t, 0, "TUI video channel event (HmiMain's own TUI video, not ours): ");
    k = sh_put_str(t, k, hex); t[k] = 0; sh_clog(t);
    return false;
}

/* ---------------- mmi.language (RHMI request model 431) ---------------- */
/* Registered and read like vehicle.location (onLocation). Asked for when the page opens, on Connect (also auto-open's)
 * and on the settings buttons, until a number has come; the CIC then sends it again whenever the language is changed. */
typedef bool (*ReadU32)(const bmw::Parcel*, unsigned*);
static ReadU32 sh_read_u32 = 0;
static int sh_lang_model = 0;   /* 1 handler added */
/* The number in an update: readUInt32 first; if that is missing or gives nothing, the update read as text (as
 * vehicle.location is) with the number in decimal digits. */
static bool onLanguage(void* obj, const bmw::Parcel& parcel) {
    static int logged_unreadable = 0;
    unsigned cic = 0;
    if (!sh_read_u32 || !sh_read_u32(&parcel, &cic) || !cic) {
        char t[8];
        cic = 0;
        if (g_vd.ok && sh_parcel_text(parcel, t, sizeof t))
            for (const char* d = t; *d >= '0' && *d <= '9'; ++d) cic = cic * 10 + (unsigned)(*d - '0');
    }
    if (!cic) {
        if (!logged_unreadable) { logged_unreadable = 1; sh_clog("mmi.language unreadable"); }
        return true;
    }
    if ((int)cic == sh_cic_lang) return true;
    sh_cic_lang = (int)cic;
    sh_lang = cpl_lang_from_cic((int)cic);
    sh_clog_val("mmi.language", (int)cic);
    sh_clog_val("page language (0 en, 1 de, 2 fr, 3 it, 4 es, 5 nl, 6 pt, 7 pl)", sh_lang);
    if (!obj) return true;
    sh_buttons(obj);
    if (!sh_hmi) sh_status_pre(obj);
    else if (sh_hmi_lang) sh_hmi_lang((int)cic);   /* libcicplay re-sends the settings pages and the newest status */
    sh_clog_val("page texts sent again, UTF-16", sh_wide_ok);
    return true;
}
/* HMI thread. A request can go unanswered (at CIC start the page may open before HmiMain has the value), so it is made
 * again, at least 2 s later and 12 times at most. The first is repeated as it is; from the third on the model is
 * switched off first, in case HmiMain ignores a request for one that is on. Never once a number has come. */
static void sh_language_request(void* app) {
    static int tries = 0;
    static long last_ms = 0;
    if (!sh_lang_model || sh_cic_lang || !app || tries >= 12) return;
    long now = sh_mono_ms();
    if (tries && (unsigned long)(now - last_ms) < 2000UL) return;
    last_ms = now;
    ++tries;
    sh_clog_val("mmi.language: none yet, asked for, try", tries);
    bmw::PluginApp* a = static_cast<bmw::PluginApp*>(app);
    if (tries > 2) g_vd.activate(a, DATA_LANGUAGE, false);
    g_vd.activate(a, DATA_LANGUAGE, true);
}

static void sh_page_open(void* obj) {
    sh_language_request(obj);
    sh_clog_val("page opened, in language", sh_lang);
    sh_buttons(obj);
    if (sh_hmi) sh_hmi->on_page_open(obj); else sh_status_pre(obj);
}
static bool onPageFocus(void* obj, const KeyMap&) { sh_page_open(obj); return false; }
static bool onPageParcel(void* obj, const bmw::Parcel&) { sh_page_open(obj); return false; }

/* ---------------- RHMI buttons & location ---------------- */
static bool onConnect(void* obj, const bmw::Parcel&) {
    sh_language_request(obj);
    if (load_hmi(obj)) sh_hmi->on_connect(obj);
    return true;
}
static bool onDisconnect(void* obj, const bmw::Parcel&) {
    if (sh_hmi) sh_hmi->on_disconnect(obj);
    return true;
}
/* Logging on or off, for the settings page (onSetting). */
static void sh_logs_toggle(void* obj) {
    if (sh_logs) {
        unlink(CPL_LOGS_ON); sh_logs = 0;
    } else {
        mkdir(CPL_LOGDIR, 0755);
        if (sh_touch(CPL_LOGS_ON, 0)) {
            sh_logs = 1;
            sh_clog("=== logs ON, CPPlugin " CPL_VERSION " ===");
        }
    }
    if (sh_hmi) sh_hmi->on_logs(obj, sh_logs);   /* redraws the settings list and returns to it */
}
/* The Settings button and its pages (CPPlugin.xml 520..547, then 700..705 as 28..33): all of it in libcicplay
 * (cicplay_hmi_settings), loaded here as Connect does. Each action's handler object is its own byte of sh_set_obj, so
 * one stub tells them apart. */
static unsigned char sh_set_obj[ACTION_SET_COUNT + ACTION_SET2_COUNT];
static bool onSetting(void* obj, const bmw::Parcel&) {
    void* app = sh_app;
    if (!app) return true;
    sh_language_request(app);
    if (!load_hmi(app)) return true;   /* load_hmi has put the reason in the status line */
    if (sh_hmi_settings && sh_hmi_settings(app, (int)((unsigned char*)obj - sh_set_obj)) == 1) sh_logs_toggle(app);
    return true;
}
static bool onLocation(void*, const bmw::Parcel& parcel) {
    char text[64];
    if (sh_parcel_text(parcel, text, sizeof text) && sh_hmi) sh_hmi->on_location(text);
    return true;
}

static void key_handlers(bmw::PluginApp* app) {
    typedef void (*AddMap)(bmw::PluginApp*, unsigned, const KeyHandler&);
    typedef void (*AddMapSub)(bmw::PluginApp*, unsigned, unsigned, const KeyHandler&);
    void* self = dlopen(0, 2);
    if (self) {
        g_parcel_u8 = (ParcelReadU8)dlsym(self, "_ZNK3bmw6Parcel9readUInt8ERh");
        g_parcel_avail = (ParcelAvail)dlsym(self, "_ZNK3bmw6Parcel9dataAvailEv");
    }
    { Handler t; t.object = app;
      t.stub = &onTuiVideoParcel; app->addHandler(CP_SCREEN, TUI_EVENT_VIDEOCHANNEL, t); }
    AddMap add_map = self ? (AddMap)dlsym(self, "_ZN3bmw9PluginApp17addHandlerWithMapEjRKNS_8DelegateIbRKNS_3MapIjNS_7VariantEEEvvvEE") : 0;
    AddMapSub add_map_sub = self ? (AddMapSub)dlsym(self, "_ZN3bmw9PluginApp17addHandlerWithMapEjjRKNS_8DelegateIbRKNS_3MapIjNS_7VariantEEEvvvEE") : 0;
    if (add_map && add_map_sub) {
        KeyHandler keys = {app, &onKeys}, focus = {app, &onFocus}, vis = {app, &onVisible}, page = {app, &onPageFocus};
        add_map(app, CP_KEYS, keys);
        add_map_sub(app, CP_SCREEN, 1, focus);
        add_map_sub(app, CP_SCREEN, CP_EVENT_VISIBLE, vis);
        add_map_sub(app, PAGE_MAIN, 1, page);
        add_map_sub(app, PAGE_MAIN_FIRST, 1, page);
        sh_clog("key handlers: addHandlerWithMap");
        return;
    }
    Handler h; h.object = app;
    h.stub = &onKeysParcel; app->addHandler(CP_KEYS, h);
    h.stub = &onFocusParcel; app->addHandler(CP_SCREEN, 1, h);
    h.stub = &onVisibleParcel; app->addHandler(CP_SCREEN, CP_EVENT_VISIBLE, h);
    h.stub = &onPageParcel; app->addHandler(PAGE_MAIN, 1, h); app->addHandler(PAGE_MAIN_FIRST, 1, h);
    sh_clog_val("key handlers: Parcel (no addHandlerWithMap), readers found", g_parcel_u8 && g_parcel_avail);
}

static void location_init(bmw::PluginApp* app) {
    void* self = dlopen(0, 2);
    AddDataUpdateHandler addh = 0;
    if (self) {
        addh = (AddDataUpdateHandler)dlsym(self, "_ZN3bmw9PluginApp20addDataUpdateHandlerEjRKNS_8DelegateIbRKNS_6ParcelEvvvEE");
        g_vd.activate = (ActivateDataUpdate)dlsym(self, "_ZN3bmw9PluginApp18activateDataUpdateEjb");
        g_vd.read = (ReadWString)dlsym(self, "_ZNK3bmw6Parcel11readWStringERNS_11BasicStringItEE");
        g_vd.ctor = (WStringFn)dlsym(self, "_ZN3bmw11BasicStringItEC1Ev");
        g_vd.dtor = (WStringFn)dlsym(self, "_ZN3bmw11BasicStringItED1Ev");
        g_vd.c_str = (WStringCStr)dlsym(self, "_ZNK3bmw11BasicStringItE5c_strEv");
        sh_read_u32 = (ReadU32)dlsym(self, "_ZNK3bmw6Parcel10readUInt32ERj");
        sh_wide_init(self);
    }
    if (addh && g_vd.activate && g_vd.read && g_vd.ctor && g_vd.dtor && g_vd.c_str) {
        Handler h; h.object = app; h.stub = &onLocation;
        addh(app, DATA_LOCATION, h);
        g_vd.ok = 1;
    }
    if (addh && g_vd.activate && (sh_read_u32 || g_vd.ok)) {
        Handler h; h.object = app; h.stub = &onLanguage;
        addh(app, DATA_LANGUAGE, h);
        sh_lang_model = 1;
    }
    sh_clog_val("GPS, mmi.language, UTF-16", g_vd.ok * 100 + sh_lang_model * 10 + sh_wide_ok);
}

/* ---------------- HmiMain's voice-key handler, remembered before another plugin hooks it ---------------- */
/* AAPlugin hooks the voice key at its first Connect (autoconnect, ~10 s after its create) and keeps it; a CarPlay
 * session (wireless: well after that) then finds AAPlugin's hook in the entry and needs HmiMain's handler from
 * CPL_PTT_STOCK to go in front of it (cpl_hmi.cpp mfl_btn_install). The entry is read at create, where nothing has
 * hooked it yet (only a value in HmiMain's text is kept), and the file is written from the auto-open thread (no file
 * I/O on the HMI thread for it). Nothing is written to HmiMain; libcicplay checks the handler with ptt_scan before
 * using it. */
static const unsigned long* g_ptt_vt = 0;
static unsigned long g_ptt_h = 0;
static void ptt_stock_capture(void* self) {
    const unsigned long* vt = self ? (const unsigned long*)dlsym(self, CPL_PTT_VTABLE_SYM) : 0;
    unsigned long h = vt ? vt[8] : 0;                       /* vtable symbol + 32 bytes */
    if (vt && stock_code_ptr(h)) { g_ptt_vt = vt; g_ptt_h = h; }
}
static int ptt_stock_write() {
    if (!g_ptt_vt) return 1;
    if (!stock_save(CPL_PTT_STOCK, g_ptt_vt, g_ptt_h)) return 0;
    sh_clog_val("voice key: HmiMain's handler remembered", (int)g_ptt_h);
    g_ptt_vt = 0;
    return 1;
}

/* ---------------- early-boot nosvs.on + auto-open thread ---------------- */
/* Runs at ~9-10 s after boot (before CPL_AUTO_DELAY_S and well before iSpeech starts). */
static void nosvs_apply() {
    if (!sh_file_exists(CPL_NOSVS_ON)) return;
    if (!sh_file_exists(CPL_AUXSRC)) { sh_clog("nosvs.on: auxsrc not on the CIC"); return; }
    int pid = spawnl(P_NOWAIT, CPL_AUXSRC, CPL_AUXSRC, "nosvs", (char*)0);
    if (pid <= 0) { sh_clog_val("nosvs.on: auxsrc nosvs spawn failed, pid", pid); return; }
    sh_clog_val("nosvs.on: auxsrc nosvs spawned, pid", pid);
    long t0 = sh_mono_ms();
    int st = -1;
    while (!g_ao_quit) {
        int r = waitpid(pid, &st, WNOHANG);
        if (r == pid) {
            sh_clog_val("nosvs.on: auxsrc nosvs status", st);
            sh_clog_val("nosvs.on: auxsrc nosvs ms", (int)(sh_mono_ms() - t0));
            return;
        }
        if (r < 0) { sh_clog("nosvs.on: waitpid failed"); return; }
        if (sh_mono_ms() - t0 > 10000L) { sh_clog("nosvs.on: auxsrc nosvs did not end in 10 s"); return; }
        struct timespec ts = { 0, 100000000L };
        nanosleep(&ts, 0);
    }
}

static void* ao_thread(void*) {
    int ptt_ok = ptt_stock_write();
    nosvs_apply();
    for (int i = 0; i < CPL_AUTO_DELAY_S && !g_ao_quit; ++i) {
        sleep(1);
        if (!ptt_ok) ptt_ok = ptt_stock_write();           /* /mnt/hbdebug not there yet */
    }
    if (g_ao_quit || !sh_app) return 0;
    int waiting = 0, crash_logged = 0, lib_failed = 0;
    while (!g_ao_quit && sh_app && !sh_hmi) {
        int crash = sh_file_exists(CPL_AUTO_MARK);
        int off = sh_file_exists(CPL_AUTO_OFF);
        if (crash && !crash_logged) {
            crash_logged = 1;
            sh_clog("auto-open: autostart.run left by an unfinished automatic start -> off");
        }
        if (!crash && !off && !lib_failed) {
            if (!sh_file_exists(CPL_IO_USB)) {
                if (!waiting) { waiting = 1; sh_clog("auto-open: waiting for io-usb"); }
            } else {
                waiting = 0;
                if (load_hmi(0)) break;
                lib_failed = 1;
                sh_clog("auto-open: libcicplay not usable");
            }
        } else waiting = 0;
        sleep(1);
    }
    if (!g_ao_quit && sh_app && sh_hmi) sh_hmi->ao_loop(&g_ao_quit);
    return 0;
}

} /* anonymous namespace */

extern "C" void* cpl_create(bmw::IDispatcher& dispatcher, const char* name,
                            const bmw::Bundle& dependencies, const bmw::Bundle& parameters) {
    if (!name || !*name) return 0;
    bmw::PluginApp* app = new bmw::PluginApp(dispatcher, bmw::BasicString<char>(name), dependencies, parameters);
    if (!app) return 0;
    sh_logs = sh_file_exists(CPL_LOGS_ON);
    if (sh_logs) mkdir(CPL_LOGDIR, 0755);   /* not there before the first Connect: the lines below would be lost */
    sh_add(app, ACTION_CONNECT, &onConnect);
    sh_add(app, ACTION_DISCONNECT, &onDisconnect);
    for (int i = 0; i < ACTION_SET_COUNT + ACTION_SET2_COUNT; ++i) {
        Handler h; h.object = &sh_set_obj[i]; h.stub = &onSetting;
        app->addHandler(i < ACTION_SET_COUNT ? ACTION_SET_FIRST + i : ACTION_SET2_FIRST + i - ACTION_SET_COUNT, h);
    }
    key_handlers(app);
    ptt_stock_capture(dlopen(0, 2));
    location_init(app);
    sh_hmi_tid = pthread_self();
    sh_ui_ready = (pthread_mutex_init(sh_ui_mtx, 0) == 0);
    sh_lib_ready = (pthread_mutex_init(sh_lib_mtx, 0) == 0);
    unlink(CPL_ROUTE_LOCK);   /* left by an HmiMain that died while CarPlay held the route */
    sh_app = app;
    capture_hmi_pu();
    g_ao_quit = 0;
    sh_spawn(&ao_thread);     /* runs nosvs_apply(), then sleeps CPL_AUTO_DELAY_S */
    return app;
}

extern "C" void cpl_destroy(void* app) {
    if (!app) return;
    g_ao_quit = 1;
    if (sh_hmi) sh_hmi->destroy();
    sh_app = 0;
    typedef void (*DeletingDestructor)(void*);
    DeletingDestructor* nativeVtable = *reinterpret_cast<DeletingDestructor**>(app);
    nativeVtable[1](app);     /* native deleting destructor: framework allocator + cleanup */
}

extern "C" {
struct CicPluginAppInfo {
    unsigned int opaque[3];
    void* (*create)(bmw::IDispatcher&, const char*, const bmw::Bundle&, const bmw::Bundle&);
    void (*destroy)(void*);
};
typedef char descriptor_must_be_20_bytes[sizeof(CicPluginAppInfo) == 20 ? 1 : -1];
CicPluginAppInfo pluginAppInfo = {{0, 0, 0}, &cpl_create, &cpl_destroy};
}
