/* Kick Vita — interface language catalog and persistent choice */
#include "ui/strings.h"
#include "store.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <string.h>

#include "app.h"
#include "log.h"

static VtLangChoice g_choice = VT_LANG_EN;

static int is_valid_choice(VtLangChoice c) {
    return c > VT_LANG_AUTO && c < VT_LANG_CHOICE_COUNT;
}

static VtLangChoice effective(void) {
    return is_valid_choice(g_choice) ? g_choice : VT_LANG_EN;
}

int kick_is_en(void) {
    return effective() == VT_LANG_EN;
}

int kick_is_pt(void) {
    return effective() == VT_LANG_PT;
}

const char *kick_tr(const char *es, const char *en, const char *pt) {
    VtLangChoice c = effective();
    if (c == VT_LANG_ES) return es ? es : (en ? en : "");
    if (c == VT_LANG_EN) return en ? en : (es ? es : "");
    if (c == VT_LANG_PT && pt) return pt;
    const char *tr = kick_i18n_lookup(c, en);
    if (tr) return tr;
    return en ? en : (es ? es : "");
}

const char *vt_str(VtStringId id) {
    VtLangChoice c = effective();
    const char *s = vt_str_in(c, id);
    if (s) return s;
    const char *en = vt_str_in(VT_LANG_EN, id);
    if (en) {
        const char *tr = kick_i18n_lookup(c, en);
        if (tr) return tr;
        return en;
    }
    s = vt_str_in(VT_LANG_ES, id);
    return s ? s : "";
}

/* Interface language display labels (each in its own language) */
const char *vt_lang_label(VtLangChoice choice) {
    switch (choice) {
    case VT_LANG_DE:    return "Deutsch";
    case VT_LANG_AR:    return "العربية";
    case VT_LANG_BN:    return "বাংলা";
    case VT_LANG_ZH_TW: return "繁體中文";
    case VT_LANG_ZH_CN: return "简体中文";
    case VT_LANG_KO:    return "한국어";
    case VT_LANG_ES:    return "Español";
    case VT_LANG_FR:    return "Français";
    case VT_LANG_HI:    return "हिन्दी";
    case VT_LANG_ID:    return "Bahasa Indonesia";
    case VT_LANG_EN:    return "English";
    case VT_LANG_IT:    return "Italiano";
    case VT_LANG_JA:    return "日本語";
    case VT_LANG_PT:    return "Português";
    case VT_LANG_RU:    return "Русский";
    case VT_LANG_UR:    return "اردو";
    default:            return "English";
    }
}

const char *vt_lang_effective_label(void) {
    return vt_lang_label(effective());
}

VtLangChoice vt_lang_choice(void) { return effective(); }

void vt_lang_load(void) {
    kick_store_load();
    const char *al = kick_store_get_app_lang();
    g_choice = VT_LANG_EN;
    if (al && *al) {
        for (int i = VT_LANG_AUTO + 1; i < VT_LANG_CHOICE_COUNT; i++) {
            const char *code = vt_lang_code((VtLangChoice)i);
            if (code && strcmp(al, code) == 0) {
                g_choice = (VtLangChoice)i;
                break;
            }
        }
    }
    vt_log("lang: choice=%s effective=%s", vt_lang_code(g_choice),
           vt_lang_code(effective()));
}

void vt_lang_set_choice(VtLangChoice choice) {
    g_choice = is_valid_choice(choice) ? choice : VT_LANG_EN;

    kick_store_set_app_lang(vt_lang_code(g_choice));

    vt_io_lock();
    sceIoMkdir(KICK_DATA_DIR, 0777);
    SceUID fd = sceIoOpen(KICK_LANG_PATH,
                          SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd >= 0) {
        char c = (char)('0' + (int)g_choice);
        sceIoWrite(fd, &c, 1);
        sceIoClose(fd);
    }
    vt_io_unlock();
    vt_log("lang set: choice=%s effective=%s", vt_lang_code(g_choice),
           vt_lang_code(effective()));
}
