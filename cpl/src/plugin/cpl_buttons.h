#ifndef CPL_BUTTONS_H
#define CPL_BUTTONS_H
/* Configurable button-hook mappings loaded from CPLSET/buttons.txt (/mnt/hbdebug/cpl/buttons.txt).
 *
 * Plain freestanding C for gcc 3.3.5 C++ (SH4) and host C/C++ tests:
 * no libc stdio/stdlib/ctype dependencies, no dynamic allocation, no integer division/modulo,
 * and no large struct copies.
 *
 * File syntax (key=value per line; case-insensitive ASCII; # or ; starts a comment):
 *   menu=home
 *   option=cic_home
 *   media=now_playing
 *   radio=stock
 *   tel=phone
 *   nav=maps
 *   mfl_voice=siri
 *   mfl_tel=call
 *   mfl_skip=skip
 *   panel_skip=skip
 *   mfl_wheel=skip
 *   mfl_wheel_press=play_pause
 *   mfl_wheel_inverted=0   (1: scroll wheel up = next, down = previous)
 *   nav_outside=stock      (maps, now_playing, phone, music: NAV while a CarPlay session runs but CarPlay is not on
 *                           screen opens that CarPlay screen; stock: BMW navigation, as without a session)
 *
 * Missing entries keep their defaults. Invalid lines are reported via the optional
 * error callback without aborting parsing of valid lines. */

enum CplButtonId {
    CPL_BTN_MENU = 0,       /* iDrive MENU hardkey (TerminalUI key 1) */
    CPL_BTN_OPTION = 1,     /* iDrive OPTION hardkey (TerminalUI key 3) */
    CPL_BTN_MEDIA = 2,      /* iDrive CD / MEDIA hardkey (TerminalUI key 4) */
    CPL_BTN_RADIO = 3,      /* iDrive RADIO hardkey (TerminalUI key 5) */
    CPL_BTN_TEL = 4,        /* iDrive TEL hardkey (TerminalUI key 6) */
    CPL_BTN_NAV = 5,        /* iDrive NAV hardkey (TerminalUI key 7) */
    CPL_BTN_TUI_COUNT = 6,  /* first 6 entries are TerminalUI hardkeys */
    CPL_BTN_MFL_VOICE = 6,  /* steering-wheel voice / PTT button */
    CPL_BTN_MFL_TEL = 7,    /* steering-wheel telephone button */
    CPL_BTN_MFL_SKIP = 8,   /* steering-wheel skip rocker pair */
    CPL_BTN_PANEL_SKIP = 9, /* center-stack |<< >>| skip button pair */
    CPL_BTN_MFL_WHEEL = 10,       /* steering-wheel scroll wheel, turned (F-series, CRotarySteps) */
    CPL_BTN_MFL_WHEEL_PRESS = 11, /* steering-wheel scroll wheel, pushed (CRotaryPress) */
    CPL_BTN_COUNT = 12
};

enum CplButtonAction {
    CPL_ACT_STOCK = 0,       /* pass through to stock CIC */
    CPL_ACT_HOME = 1,        /* CarPlay Home (HID AC Home, down/up) */
    CPL_ACT_BACK = 2,        /* CarPlay Back (HID AC Back, down/up) */
    CPL_ACT_CIC_HOME = 3,    /* exit CarPlay display to CIC Main Menu (setActiveApp 15) */
    CPL_ACT_MAPS = 4,        /* AirPlay requestUI "maps:" */
    CPL_ACT_NOW_PLAYING = 5, /* AirPlay requestUI "nowplaying:" */
    CPL_ACT_PHONE = 6,       /* AirPlay requestUI "mobilephone:" */
    CPL_ACT_MUSIC = 7,       /* AirPlay requestUI "music:" */
    CPL_ACT_SIRI = 8,        /* AirPlay requestSiri down/up (+ 0x31 mic pre-request) */
    CPL_ACT_PLAY_PAUSE = 9,  /* HID Consumer Play/Pause */
    CPL_ACT_PLAY = 10,       /* HID Consumer Play */
    CPL_ACT_PAUSE = 11,      /* HID Consumer Pause */
    CPL_ACT_NEXT = 12,       /* HID Consumer Scan Next Track */
    CPL_ACT_PREV = 13,       /* HID Consumer Scan Previous Track */
    CPL_ACT_CALL = 14,       /* active -> Call End, ringing -> Call Accept, idle -> Phone */
    CPL_ACT_CALL_ONLY = 15,  /* active -> Call End, ringing -> Call Accept, idle -> stock CIC */
    CPL_ACT_CALL_ACCEPT = 16,/* HID Telephony Hook Switch */
    CPL_ACT_CALL_END = 17,   /* HID Telephony Drop */
    CPL_ACT_MUTE = 18,       /* HID Telephony Phone Mute */
    CPL_ACT_SKIP = 19,       /* 2-way track skip (mfl_skip / panel_skip / mfl_wheel only) */
    CPL_ACT_SELECT = 20,     /* CarPlay Select (the knob's push, down/up) */
    CPL_ACT_COUNT = 21
};

enum CplButtonParseErr {
    CPL_BTN_ERR_NONE = 0,
    CPL_BTN_ERR_SYNTAX = 1,  /* line without '=' or empty key/value */
    CPL_BTN_ERR_BUTTON = 2,  /* unknown button name */
    CPL_BTN_ERR_ACTION = 3,  /* unknown action name */
    CPL_BTN_ERR_COMBO = 4    /* action not valid for this button (e.g. skip on single key) */
};

struct CplButtonConfig {
    unsigned char action[CPL_BTN_COUNT];
    unsigned char mfl_wheel_inverted;  /* 0: down = next (default), 1: up = next */
    unsigned char nav_outside;         /* NAV with CarPlay not on screen: CPL_ACT_STOCK, or a requestUI action */
};

struct CplButtonParseStats {
    unsigned applied;
    unsigned errors;
};

typedef void (*CplButtonErrFn)(void* ctx, unsigned line_no, int err,
                               const char* key, const char* val);

static char cpl_btn_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static int cpl_btn_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

static int cpl_btn_eq_ci(const char* a, unsigned alen, const char* b) {
    unsigned i = 0;
    for (; i < alen && b[i]; ++i) {
        if (cpl_btn_lower(a[i]) != b[i]) return 0;
    }
    return i == alen && b[i] == 0;
}

static void cpl_buttons_defaults(struct CplButtonConfig* cfg) {
    if (!cfg) return;
    cfg->action[CPL_BTN_MENU] = CPL_ACT_HOME;
    cfg->action[CPL_BTN_OPTION] = CPL_ACT_CIC_HOME;
    cfg->action[CPL_BTN_MEDIA] = CPL_ACT_NOW_PLAYING;
    cfg->action[CPL_BTN_RADIO] = CPL_ACT_STOCK;
    cfg->action[CPL_BTN_TEL] = CPL_ACT_PHONE;
    cfg->action[CPL_BTN_NAV] = CPL_ACT_MAPS;
    cfg->action[CPL_BTN_MFL_VOICE] = CPL_ACT_SIRI;
    cfg->action[CPL_BTN_MFL_TEL] = CPL_ACT_CALL;
    cfg->action[CPL_BTN_MFL_SKIP] = CPL_ACT_SKIP;
    cfg->action[CPL_BTN_PANEL_SKIP] = CPL_ACT_SKIP;
    cfg->action[CPL_BTN_MFL_WHEEL] = CPL_ACT_SKIP;
    cfg->action[CPL_BTN_MFL_WHEEL_PRESS] = CPL_ACT_PLAY_PAUSE;
    cfg->mfl_wheel_inverted = 0;
    cfg->nav_outside = CPL_ACT_STOCK;
}

static const char* cpl_button_name(int btn) {
    static const char* const kNames[CPL_BTN_COUNT] = {
        "menu", "option", "media", "radio", "tel", "nav",
        "mfl_voice", "mfl_tel", "mfl_skip", "panel_skip",
        "mfl_wheel", "mfl_wheel_press"
    };
    return (btn >= 0 && btn < CPL_BTN_COUNT) ? kNames[btn] : "?";
}

static const char* cpl_action_name(int act) {
    static const char* const kNames[CPL_ACT_COUNT] = {
        "stock", "home", "back", "cic_home",
        "maps", "now_playing", "phone", "music",
        "siri",
        "play_pause", "play", "pause", "next", "prev",
        "call", "call_only", "call_accept", "call_end", "mute",
        "skip", "select"
    };
    return (act >= 0 && act < CPL_ACT_COUNT) ? kNames[act] : "?";
}

/* Maps CIC TerminalUI key codes (1, 3, 4, 5, 6, 7) to CPL_BTN_*; -1 for other keys. */
static int cpl_button_from_tui_key(unsigned key) {
    switch (key) {
    case 1: return CPL_BTN_MENU;
    case 3: return CPL_BTN_OPTION;
    case 4: return CPL_BTN_MEDIA;
    case 5: return CPL_BTN_RADIO;
    case 6: return CPL_BTN_TEL;
    case 7: return CPL_BTN_NAV;
    default: return -1;
    }
}

/* Buttons that take a direction (next / previous) rather than one action: skip or stock only. */
static int cpl_button_is_skip_pair(int btn) {
    return btn == CPL_BTN_MFL_SKIP || btn == CPL_BTN_PANEL_SKIP || btn == CPL_BTN_MFL_WHEEL;
}

static int cpl_button_action_valid(int btn, int act) {
    if (btn < 0 || btn >= CPL_BTN_COUNT || act < 0 || act >= CPL_ACT_COUNT) return 0;
    if (cpl_button_is_skip_pair(btn)) {
        return act == CPL_ACT_STOCK || act == CPL_ACT_SKIP;
    }
    return act != CPL_ACT_SKIP;
}

/* nav_outside: stock, or an action that opens a CarPlay screen (requestUI). */
static int cpl_button_outside_valid(int act) {
    return act == CPL_ACT_STOCK || act == CPL_ACT_MAPS || act == CPL_ACT_NOW_PLAYING ||
           act == CPL_ACT_PHONE || act == CPL_ACT_MUSIC;
}

static int cpl_button_parse_id(const char* s, unsigned len) {
    if (cpl_btn_eq_ci(s, len, "menu")) return CPL_BTN_MENU;
    if (cpl_btn_eq_ci(s, len, "option")) return CPL_BTN_OPTION;
    if (cpl_btn_eq_ci(s, len, "media") || cpl_btn_eq_ci(s, len, "cd")) return CPL_BTN_MEDIA;
    if (cpl_btn_eq_ci(s, len, "radio")) return CPL_BTN_RADIO;
    if (cpl_btn_eq_ci(s, len, "tel")) return CPL_BTN_TEL;
    if (cpl_btn_eq_ci(s, len, "nav")) return CPL_BTN_NAV;
    if (cpl_btn_eq_ci(s, len, "mfl_voice") || cpl_btn_eq_ci(s, len, "ptt") ||
        cpl_btn_eq_ci(s, len, "voice")) return CPL_BTN_MFL_VOICE;
    if (cpl_btn_eq_ci(s, len, "mfl_tel")) return CPL_BTN_MFL_TEL;
    if (cpl_btn_eq_ci(s, len, "mfl_skip")) return CPL_BTN_MFL_SKIP;
    if (cpl_btn_eq_ci(s, len, "panel_skip")) return CPL_BTN_PANEL_SKIP;
    if (cpl_btn_eq_ci(s, len, "mfl_wheel") || cpl_btn_eq_ci(s, len, "wheel") ||
        cpl_btn_eq_ci(s, len, "thumbwheel")) return CPL_BTN_MFL_WHEEL;
    if (cpl_btn_eq_ci(s, len, "mfl_wheel_press") || cpl_btn_eq_ci(s, len, "wheel_press") ||
        cpl_btn_eq_ci(s, len, "thumbwheel_press")) return CPL_BTN_MFL_WHEEL_PRESS;
    return -1;
}

static int cpl_button_parse_action(const char* s, unsigned len) {
    if (cpl_btn_eq_ci(s, len, "stock") || cpl_btn_eq_ci(s, len, "cic") ||
        cpl_btn_eq_ci(s, len, "off") || cpl_btn_eq_ci(s, len, "none")) return CPL_ACT_STOCK;
    if (cpl_btn_eq_ci(s, len, "home")) return CPL_ACT_HOME;
    if (cpl_btn_eq_ci(s, len, "back")) return CPL_ACT_BACK;
    if (cpl_btn_eq_ci(s, len, "cic_home")) return CPL_ACT_CIC_HOME;
    if (cpl_btn_eq_ci(s, len, "maps")) return CPL_ACT_MAPS;
    if (cpl_btn_eq_ci(s, len, "now_playing") || cpl_btn_eq_ci(s, len, "nowplaying")) return CPL_ACT_NOW_PLAYING;
    if (cpl_btn_eq_ci(s, len, "phone")) return CPL_ACT_PHONE;
    if (cpl_btn_eq_ci(s, len, "music")) return CPL_ACT_MUSIC;
    if (cpl_btn_eq_ci(s, len, "siri")) return CPL_ACT_SIRI;
    if (cpl_btn_eq_ci(s, len, "play_pause") || cpl_btn_eq_ci(s, len, "playpause")) return CPL_ACT_PLAY_PAUSE;
    if (cpl_btn_eq_ci(s, len, "play")) return CPL_ACT_PLAY;
    if (cpl_btn_eq_ci(s, len, "pause")) return CPL_ACT_PAUSE;
    if (cpl_btn_eq_ci(s, len, "next")) return CPL_ACT_NEXT;
    if (cpl_btn_eq_ci(s, len, "prev") || cpl_btn_eq_ci(s, len, "previous")) return CPL_ACT_PREV;
    if (cpl_btn_eq_ci(s, len, "call") || cpl_btn_eq_ci(s, len, "call_or_phone")) return CPL_ACT_CALL;
    if (cpl_btn_eq_ci(s, len, "call_only")) return CPL_ACT_CALL_ONLY;
    if (cpl_btn_eq_ci(s, len, "call_accept")) return CPL_ACT_CALL_ACCEPT;
    if (cpl_btn_eq_ci(s, len, "call_end")) return CPL_ACT_CALL_END;
    if (cpl_btn_eq_ci(s, len, "mute")) return CPL_ACT_MUTE;
    if (cpl_btn_eq_ci(s, len, "skip")) return CPL_ACT_SKIP;
    if (cpl_btn_eq_ci(s, len, "select")) return CPL_ACT_SELECT;
    return -1;
}

static int cpl_button_any_tui(const struct CplButtonConfig* cfg) {
    int i;
    if (!cfg) return 0;
    for (i = 0; i < CPL_BTN_TUI_COUNT; ++i) {
        if (cfg->action[i] != CPL_ACT_STOCK) return 1;
    }
    return cfg->nav_outside != CPL_ACT_STOCK;
}

static int cpl_button_has_cic_home(const struct CplButtonConfig* cfg) {
    int i;
    if (!cfg) return 0;
    for (i = 0; i < CPL_BTN_COUNT; ++i) {
        if (cfg->action[i] == CPL_ACT_CIC_HOME) return 1;
    }
    return 0;
}

/* Effective action for a TerminalUI hardkey, enforcing the CHmiApplicationManager safety rule:
 * if appmgr is unavailable, CIC Home cannot work and MENU stays stock CIC so the user can
 * never be stranded inside CarPlay without a CIC Home button. */
static int cpl_button_effective_tui(const struct CplButtonConfig* cfg, int btn, int appmgr_ok) {
    int act;
    if (!cfg || btn < 0 || btn >= CPL_BTN_TUI_COUNT) return CPL_ACT_STOCK;
    act = (int)cfg->action[btn];
    if (!appmgr_ok) {
        if (act == CPL_ACT_CIC_HOME) return CPL_ACT_STOCK;
        if (btn == CPL_BTN_MENU) return CPL_ACT_STOCK;
    }
    return act;
}

static void cpl_btn_copy_tok(char* dst, unsigned cap, const char* src, unsigned len) {
    unsigned i = 0;
    if (!cap) return;
    for (; i < len && i + 1 < cap; ++i) dst[i] = src[i];
    dst[i] = 0;
}

static void cpl_buttons_parse(const char* buf, unsigned len, struct CplButtonConfig* cfg,
                              struct CplButtonParseStats* stats,
                              CplButtonErrFn on_err, void* err_ctx) {
    unsigned pos = 0, line_no = 0;
    cpl_buttons_defaults(cfg);
    if (stats) { stats->applied = 0; stats->errors = 0; }
    if (!buf || !cfg) return;
    /* Strip UTF-8 BOM if present (common from Windows text editors). */
    if (len >= 3 && (unsigned char)buf[0] == 0xef &&
        (unsigned char)buf[1] == 0xbb && (unsigned char)buf[2] == 0xbf) {
        pos = 3;
    }
    while (pos < len) {
        unsigned start = pos, end, cur, eq;
        unsigned k0, k1, v0, v1;
        char kbuf[32], vbuf[32];
        int btn, act;
        ++line_no;
        while (pos < len && buf[pos] != '\n') ++pos;
        end = pos;
        if (pos < len && buf[pos] == '\n') ++pos;
        /* Strip comments starting at '#' or ';'. */
        for (cur = start; cur < end; ++cur) {
            if (buf[cur] == '#' || buf[cur] == ';') { end = cur; break; }
        }
        /* Trim leading and trailing whitespace. */
        while (start < end && cpl_btn_is_space(buf[start])) ++start;
        while (end > start && cpl_btn_is_space(buf[end - 1])) --end;
        if (start == end) continue;
        /* Split on first '='. */
        eq = start;
        while (eq < end && buf[eq] != '=') ++eq;
        if (eq == end) {
            if (stats) ++stats->errors;
            if (on_err) {
                cpl_btn_copy_tok(kbuf, sizeof kbuf, buf + start, end - start);
                on_err(err_ctx, line_no, CPL_BTN_ERR_SYNTAX, kbuf, "");
            }
            continue;
        }
        k0 = start; k1 = eq;
        while (k1 > k0 && cpl_btn_is_space(buf[k1 - 1])) --k1;
        v0 = eq + 1; v1 = end;
        while (v0 < v1 && cpl_btn_is_space(buf[v0])) ++v0;
        if (k0 == k1 || v0 == v1) {
            if (stats) ++stats->errors;
            if (on_err) {
                cpl_btn_copy_tok(kbuf, sizeof kbuf, buf + k0, k1 - k0);
                cpl_btn_copy_tok(vbuf, sizeof vbuf, buf + v0, v1 - v0);
                on_err(err_ctx, line_no, CPL_BTN_ERR_SYNTAX, kbuf, vbuf);
            }
            continue;
        }
        if (cpl_btn_eq_ci(buf + k0, k1 - k0, "mfl_wheel_inverted")) {
            int on = cpl_btn_eq_ci(buf + v0, v1 - v0, "1");
            if (!on && !cpl_btn_eq_ci(buf + v0, v1 - v0, "0")) {
                if (stats) ++stats->errors;
                if (on_err) {
                    cpl_btn_copy_tok(kbuf, sizeof kbuf, buf + k0, k1 - k0);
                    cpl_btn_copy_tok(vbuf, sizeof vbuf, buf + v0, v1 - v0);
                    on_err(err_ctx, line_no, CPL_BTN_ERR_ACTION, kbuf, vbuf);
                }
                continue;
            }
            cfg->mfl_wheel_inverted = (unsigned char)on;
            if (stats) ++stats->applied;
            continue;
        }
        if (cpl_btn_eq_ci(buf + k0, k1 - k0, "nav_outside")) {
            act = cpl_button_parse_action(buf + v0, v1 - v0);
            if (act < 0 || !cpl_button_outside_valid(act)) {
                if (stats) ++stats->errors;
                if (on_err) {
                    cpl_btn_copy_tok(kbuf, sizeof kbuf, buf + k0, k1 - k0);
                    cpl_btn_copy_tok(vbuf, sizeof vbuf, buf + v0, v1 - v0);
                    on_err(err_ctx, line_no, act < 0 ? CPL_BTN_ERR_ACTION : CPL_BTN_ERR_COMBO, kbuf, vbuf);
                }
                continue;
            }
            cfg->nav_outside = (unsigned char)act;
            if (stats) ++stats->applied;
            continue;
        }
        btn = cpl_button_parse_id(buf + k0, k1 - k0);
        if (btn < 0) {
            if (stats) ++stats->errors;
            if (on_err) {
                cpl_btn_copy_tok(kbuf, sizeof kbuf, buf + k0, k1 - k0);
                cpl_btn_copy_tok(vbuf, sizeof vbuf, buf + v0, v1 - v0);
                on_err(err_ctx, line_no, CPL_BTN_ERR_BUTTON, kbuf, vbuf);
            }
            continue;
        }
        act = cpl_button_parse_action(buf + v0, v1 - v0);
        if (act < 0) {
            if (stats) ++stats->errors;
            if (on_err) {
                cpl_btn_copy_tok(kbuf, sizeof kbuf, buf + k0, k1 - k0);
                cpl_btn_copy_tok(vbuf, sizeof vbuf, buf + v0, v1 - v0);
                on_err(err_ctx, line_no, CPL_BTN_ERR_ACTION, kbuf, vbuf);
            }
            continue;
        }
        if (!cpl_button_action_valid(btn, act)) {
            if (stats) ++stats->errors;
            if (on_err) {
                cpl_btn_copy_tok(kbuf, sizeof kbuf, buf + k0, k1 - k0);
                cpl_btn_copy_tok(vbuf, sizeof vbuf, buf + v0, v1 - v0);
                on_err(err_ctx, line_no, CPL_BTN_ERR_COMBO, kbuf, vbuf);
            }
            continue;
        }
        cfg->action[btn] = (unsigned char)act;
        if (stats) ++stats->applied;
    }
}

/* buf (a buttons.txt) into out with every "key=..." line made "key=value" (spaces allowed around the key, any case;
 * the line's own ending kept, a comment after its value dropped), or "key=value" added at the end when no line has the
 * key. Every other byte is kept. key: lower case. Returns the length written to out, or -1 when out (cap) is too small. */
static int cpl_buttons_set_line(const char* buf, unsigned len, const char* key, const char* value,
                                char* out, unsigned cap) {
    unsigned pos = 0, n = 0, klen = 0, vlen = 0, i;
    int found = 0;
    while (key[klen]) ++klen;
    while (value[vlen]) ++vlen;
    if (!buf) len = 0;
    while (pos < len) {
        unsigned start = pos, eol, k, m;
        int match = 0;
        while (pos < len && buf[pos] != '\n') ++pos;
        if (pos < len) ++pos;                               /* pos: just after this line's '\n' */
        eol = pos;
        if (eol > start && buf[eol - 1] == '\n') --eol;
        if (eol > start && buf[eol - 1] == '\r') --eol;     /* [eol, pos): the line ending, kept as it was */
        k = start;
        if (start == 0 && len >= 3 && (unsigned char)buf[0] == 0xef && (unsigned char)buf[1] == 0xbb &&
            (unsigned char)buf[2] == 0xbf) k = 3;           /* UTF-8 BOM */
        while (k < eol && (buf[k] == ' ' || buf[k] == '\t')) ++k;
        if (eol - k > klen && cpl_btn_eq_ci(buf + k, klen, key)) {
            for (m = k + klen; m < eol && (buf[m] == ' ' || buf[m] == '\t'); ++m) {}
            match = m < eol && buf[m] == '=';
        }
        if (!match) {
            if (n + (pos - start) > cap) return -1;
            for (i = start; i < pos; ++i) out[n++] = buf[i];
            continue;
        }
        found = 1;
        if (n + (k - start) + klen + 1 + vlen + (pos - eol) > cap) return -1;
        for (i = start; i < k; ++i) out[n++] = buf[i];      /* a BOM, the indentation */
        for (i = 0; i < klen; ++i) out[n++] = key[i];
        out[n++] = '=';
        for (i = 0; i < vlen; ++i) out[n++] = value[i];
        for (i = eol; i < pos; ++i) out[n++] = buf[i];
    }
    if (!found) {
        int nl = n > 0 && out[n - 1] != '\n';
        if (n + (unsigned)nl + klen + 1 + vlen + 1 > cap) return -1;
        if (nl) out[n++] = '\n';
        for (i = 0; i < klen; ++i) out[n++] = key[i];
        out[n++] = '=';
        for (i = 0; i < vlen; ++i) out[n++] = value[i];
        out[n++] = '\n';
    }
    return (int)n;
}

#endif
