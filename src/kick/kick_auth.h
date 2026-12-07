/* Kick Vita — Native Authentication (Email & Password, OTP/2FA support).
 * Strictly isolated: Zero Google dependencies, zero external tracker calls. */
#ifndef KICK_AUTH_H
#define KICK_AUTH_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    KICK_AUTH_SUCCESS = 0,
    KICK_AUTH_ERR_CREDENTIALS = -1,
    KICK_AUTH_NEED_2FA = -2,
    KICK_AUTH_ERR_NETWORK = -3,
    KICK_AUTH_ERR_UNKNOWN = -4
} KickAuthStatus;

typedef struct KickAuthUser {
    int authenticated;
    uint64_t user_id;
    char username[64];
    char email[128];
    char profile_pic[512];
    char token[1024]; /* Bearer token */
} KickAuthUser;

/* Initialize auth state from persistent storage (ux0:data/KickVita/auth.json). */
void kick_auth_init(void);

/* Check if user is currently logged in. */
int kick_auth_is_logged_in(void);

/* Get current authenticated user info. */
const KickAuthUser *kick_auth_get_user(void);

/* Get Bearer token string or NULL if not logged in. */
const char *kick_auth_get_token(void);

/* Log in with email and password. If 2FA is needed, returns KICK_AUTH_NEED_2FA.
 * If otp_code is provided (or NULL for initial attempt), it completes 2FA. */
KickAuthStatus kick_auth_login(const char *email, const char *password,
                              const char *otp_code,
                              volatile int *cancel_flag,
                              char *err_msg, size_t err_msg_cap);

/* Log in directly with a Kick Bearer / Session token (bypasses Cloudflare / Kasada 429). */
KickAuthStatus kick_auth_login_with_token(const char *token,
                                         volatile int *cancel_flag,
                                         char *err_msg, size_t err_msg_cap);

/* Load token from ux0:data/KickVita/token.txt if it exists. */
int kick_auth_load_token_file(char *err_msg, size_t err_msg_cap);

/* Generate TV login parameters: random UUIDv4 and 6-digit numeric key.
 * Formats url as: https://kick.com/tv/login?uuid=%s&code=%s */
int kick_auth_tv_start(char *out_uuid, size_t uuid_cap,
                       char *out_key, size_t key_cap,
                       char *out_url, size_t url_cap);

/* Poll Kick TV link authentication endpoint once.
 * Returns 1 on success (token received & user profile fetched),
 * 0 if still waiting / pending,
 * -1 on fatal error. */
int kick_auth_tv_poll_once(const char *uuid, const char *key,
                           volatile int *cancel_flag,
                           char *err_msg, size_t err_msg_cap);

/* Startup verification: checks auth.json, token.txt, or cookie.txt.
 * Returns 1 if session is valid, -1 if token exists but is invalid, 0 if no session found. */
int kick_auth_verify_startup_session(char *status_msg, size_t msg_cap);

/* Log out and purge saved credentials. */
void kick_auth_logout(void);

#endif
