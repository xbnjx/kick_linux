#include "net/http.h"
#include "log.h"

#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>

void http_buf_free(http_buf_t *buf) {
    if (!buf) return;
    free(buf->data);
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t total = size * nmemb;
    http_buf_t *buf = (http_buf_t *)userdata;
    if (buf->len + total + 1 > buf->cap) {
        size_t new_cap = (buf->cap == 0) ? 4096 : buf->cap * 2;
        while (new_cap < buf->len + total + 1) new_cap *= 2;
        char *nb = realloc(buf->data, new_cap);
        if (!nb) return 0;
        buf->data = nb;
        buf->cap = new_cap;
    }
    memcpy(buf->data + buf->len, ptr, total);
    buf->len += total;
    buf->data[buf->len] = '\0';
    return total;
}

static int progress_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow,
                       curl_off_t ultotal, curl_off_t ulnow) {
    (void)dltotal; (void)dlnow; (void)ultotal; (void)ulnow;
    volatile int *cancel_flag = (volatile int *)clientp;
    if (cancel_flag && *cancel_flag) return 1;
    return 0;
}

int http_init(void) {
    return (curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK) ? 0 : -1;
}

void http_shutdown(void) {
    curl_global_cleanup();
}

int http_connected(void) {
    return 1;
}

static int http_do(const char *method, const char *url, const char *content_type,
                   const void *body, size_t body_len,
                   const char *const *extra_headers,
                   volatile int *cancel_flag, http_buf_t *out, long *status) {
    if (out) memset(out, 0, sizeof(*out));
    if (status) *status = 0;

    CURL *curl = curl_easy_init();
    if (!curl) return -1;

    struct curl_slist *headers = NULL;
    if (content_type && content_type[0]) {
        char ct_hdr[256];
        snprintf(ct_hdr, sizeof(ct_hdr), "Content-Type: %s", content_type);
        headers = curl_slist_append(headers, ct_hdr);
    }
    if (extra_headers) {
        for (int i = 0; extra_headers[i]; i++) {
            headers = curl_slist_append(headers, extra_headers[i]);
        }
    }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (X11; Linux x86_64) KickLinux/1.0");
    if (headers) curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

    if (strcmp(method, "POST") == 0) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body ? body : "");
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body_len);
    } else if (strcmp(method, "DELETE") == 0) {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    }

    if (out) {
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, out);
    }
    if (cancel_flag) {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress_cb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, (void *)cancel_flag);
    }

    CURLcode res = curl_easy_perform(curl);
    if (status) {
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        *status = code;
    }

    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        vt_log("http_do %s %s failed: %s", method, url, curl_easy_strerror(res));
        return -1;
    }
    if (out && !out->data) {
        out->data = calloc(1, 1);
    }
    return 0;
}

int http_post(const char *url, const char *content_type, const void *body,
              size_t body_len, const char *const *extra_headers,
              volatile int *cancel_flag, http_buf_t *out, long *status) {
    return http_do("POST", url, content_type, body, body_len, extra_headers, cancel_flag, out, status);
}

int http_get(const char *url, const char *const *extra_headers,
             volatile int *cancel_flag, http_buf_t *out, long *status) {
    return http_do("GET", url, NULL, NULL, 0, extra_headers, cancel_flag, out, status);
}

int http_delete(const char *url, const char *const *extra_headers,
                volatile int *cancel_flag, http_buf_t *out, long *status) {
    return http_do("DELETE", url, NULL, NULL, 0, extra_headers, cancel_flag, out, status);
}

char *http_escape(const char *text) {
    if (!text) return strdup("");
    CURL *curl = curl_easy_init();
    if (!curl) return strdup(text);
    char *esc = curl_easy_escape(curl, text, 0);
    char *ret = esc ? strdup(esc) : strdup(text);
    if (esc) curl_free(esc);
    curl_easy_cleanup(curl);
    return ret;
}
