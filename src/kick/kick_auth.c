/* Kick Vita — Native Authentication implementation */
#include "kick/kick_auth.h"
#include "app.h"
#include "log.h"
#include "net/http.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>

#ifdef __linux__
#define KICK_TOKEN_FILE vt_linux_data_path("token.txt")
#else
#define KICK_TOKEN_FILE KICK_DATA_DIR "/token.txt"
#endif

static KickAuthUser g_auth = {0};

static int fetch_user_profile(const char *token, volatile int *cancel_flag);

static void ensure_data_dir(void) {
    sceIoMkdir(KICK_DATA_DIR, 0777);
}

void kick_auth_init(void) {
    memset(&g_auth, 0, sizeof g_auth);
    ensure_data_dir();

    vt_io_lock();
    FILE *f = fopen(KICK_AUTH_PATH, "rb");
    if (!f) {
        vt_io_unlock();
        return;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 65536) {
        fclose(f);
        vt_io_unlock();
        return;
    }
    char *buf = malloc(sz + 1);
    if (!buf) {
        fclose(f);
        vt_io_unlock();
        return;
    }
    fread(buf, 1, sz, f);
    buf[sz] = '\0';
    fclose(f);
    vt_io_unlock();

    json_error_t jerr;
    json_t *root = json_loads(buf, 0, &jerr);
    free(buf);
    if (!root || !json_is_object(root)) {
        if (root) json_decref(root);
        return;
    }

    json_t *j_token = json_object_get(root, "token");
    json_t *j_user = json_object_get(root, "username");
    json_t *j_pic = json_object_get(root, "profile_pic");
    json_t *j_email = json_object_get(root, "email");
    json_t *j_id = json_object_get(root, "user_id");

    if (json_is_string(j_token)) {
        snprintf(g_auth.token, sizeof g_auth.token, "%s", json_string_value(j_token));
        g_auth.authenticated = 1;
        if (json_is_string(j_user))
            snprintf(g_auth.username, sizeof g_auth.username, "%s", json_string_value(j_user));
        if (json_is_string(j_pic))
            snprintf(g_auth.profile_pic, sizeof g_auth.profile_pic, "%s", json_string_value(j_pic));
        if (json_is_string(j_email))
            snprintf(g_auth.email, sizeof g_auth.email, "%s", json_string_value(j_email));
        if (json_is_integer(j_id))
            g_auth.user_id = (uint64_t)json_integer_value(j_id);
    }
    json_decref(root);

    if (!g_auth.authenticated) {
        kick_auth_load_token_file(NULL, 0);
    }
}

static void kick_auth_save(void) {
    ensure_data_dir();
    json_t *root = json_object();
    json_object_set_new(root, "token", json_string(g_auth.token));
    json_object_set_new(root, "username", json_string(g_auth.username));
    json_object_set_new(root, "email", json_string(g_auth.email));
    json_object_set_new(root, "profile_pic", json_string(g_auth.profile_pic));
    json_object_set_new(root, "user_id", json_integer((json_int_t)g_auth.user_id));

    char *dump = json_dumps(root, JSON_INDENT(2));
    json_decref(root);
    if (!dump) return;

    vt_io_lock();
    FILE *f = fopen(KICK_AUTH_PATH, "wb");
    if (f) {
        fputs(dump, f);
        fclose(f);
    }
    vt_io_unlock();
    free(dump);
}

int kick_auth_is_logged_in(void) {
    return g_auth.authenticated && g_auth.token[0] != '\0';
}

const KickAuthUser *kick_auth_get_user(void) {
    return &g_auth;
}

const char *kick_auth_get_token(void) {
    return kick_auth_is_logged_in() ? g_auth.token : NULL;
}

void kick_auth_logout(void) {
    memset(&g_auth, 0, sizeof g_auth);
    vt_io_lock();
    remove(KICK_AUTH_PATH);
    remove(KICK_TOKEN_FILE);
    vt_io_unlock();
}

int kick_auth_tv_start(char *out_uuid, size_t uuid_cap,
                       char *out_key, size_t key_cap,
                       char *out_url, size_t url_cap) {
    if (!out_uuid || uuid_cap < 37 || !out_key || key_cap < 7 || !out_url || url_cap < 80) {
        return -1;
    }

    /* Seed pseudo-random with high-resolution Vita hardware timer and RTC */
    static int s_seeded = 0;
    if (!s_seeded) {
        srand((unsigned int)sceKernelGetProcessTimeLow());
        s_seeded = 1;
    }

    /* Generate UUIDv4: 16 bytes */
    uint8_t b[16];
    for (int i = 0; i < 16; i++) {
        uint32_t r = (uint32_t)rand() ^ sceKernelGetProcessTimeLow();
        b[i] = (uint8_t)(r & 0xFF);
    }
    b[6] = (b[6] & 0x0F) | 0x40; /* version 4 */
    b[8] = (b[8] & 0x3F) | 0x80; /* variant 1 */

    snprintf(out_uuid, uuid_cap,
             "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
             b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);

    /* Generate 6-digit numeric key from "0123456789" */
    for (int i = 0; i < 6; i++) {
        out_key[i] = '0' + (rand() % 10);
    }
    out_key[6] = '\0';

    /* Format QR Code URL matching official Kick TV app */
    snprintf(out_url, url_cap, "https://kick.com/tv/login?uuid=%s&code=%s", out_uuid, out_key);
    vt_log("kick_auth: generated TV Link URL: %s", out_url);
    return 0;
}

int kick_auth_tv_poll_once(const char *uuid, const char *key,
                           volatile int *cancel_flag,
                           char *err_msg, size_t err_msg_cap) {
    if (err_msg && err_msg_cap) err_msg[0] = '\0';
    if (!uuid || !*uuid || !key || !*key) {
        if (err_msg) snprintf(err_msg, err_msg_cap, "Parámetros inválidos");
        return -1;
    }

    char endpoint[256];
    snprintf(endpoint, sizeof endpoint, "https://kick.com/api/tv/link/authenticate/%s", uuid);

    json_t *req = json_object();
    json_object_set_new(req, "key", json_string(key));
    char *body = json_dumps(req, 0);
    json_decref(req);
    if (!body) return -1;

    const char *headers[] = {
        "Accept: application/json",
        "Content-Type: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        NULL
    };

    http_buf_t res_buf = {0};
    long status = 0;
    int ret = http_post(endpoint, "application/json", body, strlen(body), headers, cancel_flag, &res_buf, &status);
    free(body);

    if (ret < 0) {
        http_buf_free(&res_buf);
        return 0; /* Keep polling despite transient network glitch */
    }

    /* If user approved, Kick responds 200 with PostTvLinkAuthResponse {"token": "..."} */
    if (status == 200 && res_buf.data) {
        json_error_t jerr;
        json_t *root = json_loads(res_buf.data, 0, &jerr);
        if (root && json_is_object(root)) {
            json_t *j_tok = json_object_get(root, "token");
            if (json_is_string(j_tok)) {
                const char *tok = json_string_value(j_tok);
                snprintf(g_auth.token, sizeof g_auth.token, "%s", tok);
                g_auth.authenticated = 1;
                json_decref(root);
                http_buf_free(&res_buf);

                /* Fetch user profile to get username, email, avatar */
                fetch_user_profile(g_auth.token, cancel_flag);
                kick_auth_save();
                vt_log("kick_auth: TV link authorized! User: @%s", g_auth.username);
                return 1;
            }
            json_decref(root);
        }
    }

    http_buf_free(&res_buf);
    return 0; /* Still waiting for authorization */
}

static int fetch_user_profile(const char *token, volatile int *cancel_flag) {
    char auth_header[1200];
    snprintf(auth_header, sizeof auth_header, "Authorization: Bearer %s", token);
    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        auth_header,
        NULL
    };
    http_buf_t buf = {0};
    long status = 0;
    int ret = http_get("https://kick.com/api/v1/user", headers, cancel_flag, &buf, &status);
    int ok = 0;
    if (ret == 0 && status == 200 && buf.data) {
        json_error_t jerr;
        json_t *root = json_loads(buf.data, 0, &jerr);
        if (root && json_is_object(root)) {
            json_t *j_id = json_object_get(root, "id");
            json_t *j_user = json_object_get(root, "username");
            json_t *j_email = json_object_get(root, "email");
            json_t *j_pic = json_object_get(root, "profile_pic");
            if (json_is_integer(j_id)) g_auth.user_id = (uint64_t)json_integer_value(j_id);
            if (json_is_string(j_user)) snprintf(g_auth.username, sizeof g_auth.username, "%s", json_string_value(j_user));
            if (json_is_string(j_email)) snprintf(g_auth.email, sizeof g_auth.email, "%s", json_string_value(j_email));
            if (json_is_string(j_pic)) snprintf(g_auth.profile_pic, sizeof g_auth.profile_pic, "%s", json_string_value(j_pic));
            json_decref(root);
            ok = 1;
        }
    }
    http_buf_free(&buf);
    return ok ? 0 : -1;
}

KickAuthStatus kick_auth_login(const char *email, const char *password,
                              const char *otp_code,
                              volatile int *cancel_flag,
                              char *err_msg, size_t err_msg_cap) {
    if (err_msg && err_msg_cap) err_msg[0] = '\0';
    if (!email || !*email || !password || !*password) {
        if (err_msg) snprintf(err_msg, err_msg_cap, "Email/Password required");
        return KICK_AUTH_ERR_CREDENTIALS;
    }

    /* Step 1: Optional kick-token-provider check */
    char valid_from_name[128] = {0};
    char valid_from_val[1024] = {0};
    char name_field[128] = {0};

    http_buf_t tp_buf = {0};
    long tp_status = 0;
    const char *tp_headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        NULL
    };
    if (http_get("https://kick.com/kick-token-provider", tp_headers, cancel_flag, &tp_buf, &tp_status) == 0 &&
        tp_status == 200 && tp_buf.data) {
        json_error_t jerr;
        json_t *tp = json_loads(tp_buf.data, 0, &jerr);
        if (tp && json_is_object(tp)) {
            json_t *j_vfn = json_object_get(tp, "validFromFieldName");
            json_t *j_evf = json_object_get(tp, "encryptedValidFrom");
            json_t *j_nfn = json_object_get(tp, "nameFieldName");
            if (json_is_string(j_vfn)) snprintf(valid_from_name, sizeof valid_from_name, "%s", json_string_value(j_vfn));
            if (json_is_string(j_evf)) snprintf(valid_from_val, sizeof valid_from_val, "%s", json_string_value(j_evf));
            if (json_is_string(j_nfn)) snprintf(name_field, sizeof name_field, "%s", json_string_value(j_nfn));
            json_decref(tp);
        }
    }
    http_buf_free(&tp_buf);

    /* Step 2: Build /mobile/login request */
    json_t *req = json_object();
    json_object_set_new(req, "email", json_string(email));
    json_object_set_new(req, "password", json_string(password));
    json_object_set_new(req, "isMobileRequest", json_true());

    if (otp_code && *otp_code) {
        json_object_set_new(req, "one_time_password", json_string(otp_code));
    }
    if (valid_from_name[0] && valid_from_val[0]) {
        json_object_set_new(req, valid_from_name, json_string(valid_from_val));
    }
    if (name_field[0]) {
        json_object_set_new(req, name_field, json_string(""));
    }

    char *body = json_dumps(req, 0);
    json_decref(req);
    if (!body) return KICK_AUTH_ERR_UNKNOWN;

    const char *login_headers[] = {
        "Accept: application/json, text/plain, */*",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        NULL
    };

    http_buf_t res_buf = {0};
    long status = 0;
    int ret = http_post("https://kick.com/mobile/login", "application/json",
                        body, strlen(body), login_headers, cancel_flag, &res_buf, &status);
    free(body);

    if (ret < 0) {
        if (err_msg) snprintf(err_msg, err_msg_cap, "Network error");
        http_buf_free(&res_buf);
        return KICK_AUTH_ERR_NETWORK;
    }

    json_error_t jerr;
    json_t *res_root = res_buf.data ? json_loads(res_buf.data, 0, &jerr) : NULL;

    if (res_root && json_is_object(res_root)) {
        json_t *j_2fa = json_object_get(res_root, "2fa_required");
        json_t *j_otp = json_object_get(res_root, "otp_required");
        if ((json_is_boolean(j_2fa) && json_is_true(j_2fa)) ||
            (json_is_boolean(j_otp) && json_is_true(j_otp))) {
            json_decref(res_root);
            http_buf_free(&res_buf);
            return KICK_AUTH_NEED_2FA;
        }

        json_t *j_tok = json_object_get(res_root, "token");
        if (json_is_string(j_tok)) {
            snprintf(g_auth.token, sizeof g_auth.token, "%s", json_string_value(j_tok));
            snprintf(g_auth.email, sizeof g_auth.email, "%s", email);
            g_auth.authenticated = 1;
            json_decref(res_root);
            http_buf_free(&res_buf);

            /* Fetch username and avatar */
            fetch_user_profile(g_auth.token, cancel_flag);
            kick_auth_save();
            return KICK_AUTH_SUCCESS;
        }

        json_t *j_msg = json_object_get(res_root, "message");
        if (json_is_string(j_msg) && err_msg) {
            snprintf(err_msg, err_msg_cap, "%s", json_string_value(j_msg));
        }
        json_decref(res_root);
    }

    http_buf_free(&res_buf);
    if (status == 429) {
        if (err_msg) snprintf(err_msg, err_msg_cap, "Error 429: Cloudflare bloqueó login directo. Usa 'Ingresar Token' o token.txt");
        return KICK_AUTH_ERR_NETWORK;
    }
    if (status == 401 || status == 422) {
        if (err_msg && !err_msg[0]) snprintf(err_msg, err_msg_cap, "Credenciales inválidas");
        return KICK_AUTH_ERR_CREDENTIALS;
    }
    if (err_msg && !err_msg[0]) snprintf(err_msg, err_msg_cap, "Error: HTTP %ld", status);
    return KICK_AUTH_ERR_UNKNOWN;
}

KickAuthStatus kick_auth_login_with_token(const char *token,
                                         volatile int *cancel_flag,
                                         char *err_msg, size_t err_msg_cap) {
    if (err_msg && err_msg_cap) err_msg[0] = '\0';
    if (!token || !*token) {
        if (err_msg) snprintf(err_msg, err_msg_cap, "Token vacío");
        return KICK_AUTH_ERR_CREDENTIALS;
    }

    const char *p = token;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (strncmp(p, "Bearer ", 7) == 0) p += 7;
    while (*p == ' ') p++;

    char cleaned[1024] = {0};
    snprintf(cleaned, sizeof cleaned, "%s", p);
    size_t len = strlen(cleaned);
    while (len > 0 && (cleaned[len - 1] == ' ' || cleaned[len - 1] == '\r' || cleaned[len - 1] == '\n')) {
        cleaned[--len] = '\0';
    }

    if (len < 10) {
        if (err_msg) snprintf(err_msg, err_msg_cap, "Token demasiado corto");
        return KICK_AUTH_ERR_CREDENTIALS;
    }

    if (fetch_user_profile(cleaned, cancel_flag) == 0 && g_auth.username[0]) {
        snprintf(g_auth.token, sizeof g_auth.token, "%s", cleaned);
        g_auth.authenticated = 1;
        kick_auth_save();
        return KICK_AUTH_SUCCESS;
    }

    if (err_msg) snprintf(err_msg, err_msg_cap, "Token inválido o expirado");
    return KICK_AUTH_ERR_CREDENTIALS;
}

#ifdef __linux__
#define KICK_COOKIE_FILE vt_linux_data_path("cookie.txt")
#else
#define KICK_COOKIE_FILE "ux0:data/KickVita/cookie.txt"
#endif

static int parse_token_from_string(const char *raw, char *out, size_t out_cap) {
    if (!raw || !*raw || !out || out_cap < 16) return -1;
    const char *p = strstr(raw, "Bearer ");
    if (p) {
        p += 7;
    } else {
        p = strstr(raw, "token=");
        if (p) p += 6;
        else p = raw;
    }
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '"' || *p == '\'') p++;
    size_t i = 0;
    while (p[i] && p[i] != ';' && p[i] != '&' && p[i] != ' ' && p[i] != '\r' && p[i] != '\n' && p[i] != '"' && p[i] != '\'' && i < out_cap - 1) {
        out[i] = p[i];
        i++;
    }
    out[i] = '\0';
    return (i >= 10) ? 0 : -1;
}

int kick_auth_verify_startup_session(char *status_msg, size_t msg_cap) {
    if (status_msg && msg_cap) status_msg[0] = '\0';

    char candidate_token[1024] = {0};

    /* 1. Check existing auth token from auth.json */
    if (g_auth.token[0]) {
        snprintf(candidate_token, sizeof candidate_token, "%s", g_auth.token);
    }

    /* 2. Check token.txt */
    if (!candidate_token[0]) {
        vt_io_lock();
        FILE *f = fopen(KICK_TOKEN_FILE, "r");
        if (f) {
            char tbuf[1024] = {0};
            if (fgets(tbuf, sizeof tbuf, f)) {
                parse_token_from_string(tbuf, candidate_token, sizeof candidate_token);
            }
            fclose(f);
        }
        vt_io_unlock();
    }

    /* 3. Check cookie.txt */
    if (!candidate_token[0]) {
        vt_io_lock();
        FILE *f = fopen(KICK_COOKIE_FILE, "r");
        if (f) {
            char cbuf[2048] = {0};
            size_t n = fread(cbuf, 1, sizeof cbuf - 1, f);
            cbuf[n] = '\0';
            parse_token_from_string(cbuf, candidate_token, sizeof candidate_token);
            fclose(f);
        }
        vt_io_unlock();
    }

    /* If no token found at all */
    if (!candidate_token[0]) {
        if (status_msg) snprintf(status_msg, msg_cap, "Sin sesión encontrada");
        return 0;
    }

    /* Verify candidate token online with Kick API */
    volatile int cancel = 0;
    if (fetch_user_profile(candidate_token, &cancel) == 0 && g_auth.username[0]) {
        snprintf(g_auth.token, sizeof g_auth.token, "%s", candidate_token);
        g_auth.authenticated = 1;
        kick_auth_save();
        if (status_msg) snprintf(status_msg, msg_cap, "Sesión activa: @%s", g_auth.username);
        return 1;
    }

    /* Token exists but is invalid/expired */
    kick_auth_logout();
    if (status_msg) snprintf(status_msg, msg_cap, "El token no es válido");
    return -1;
}

int kick_auth_load_token_file(char *err_msg, size_t err_msg_cap) {
    vt_io_lock();
    FILE *f = fopen(KICK_TOKEN_FILE, "r");
    if (!f) {
        vt_io_unlock();
        if (err_msg && err_msg_cap) snprintf(err_msg, err_msg_cap, "No existe ux0:data/KickVita/token.txt");
        return -1;
    }
    char buf[1024] = {0};
    if (!fgets(buf, sizeof buf, f)) {
        fclose(f);
        vt_io_unlock();
        if (err_msg && err_msg_cap) snprintf(err_msg, err_msg_cap, "token.txt está vacío");
        return -1;
    }
    fclose(f);
    vt_io_unlock();

    volatile int cancel = 0;
    KickAuthStatus st = kick_auth_login_with_token(buf, &cancel, err_msg, err_msg_cap);
    return (st == KICK_AUTH_SUCCESS) ? 0 : -1;
}
