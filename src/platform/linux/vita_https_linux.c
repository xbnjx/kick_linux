#include <vita_https.h>
#include "net/http.h"
#include <stdlib.h>
#include <string.h>

struct VitaHttpsClient {
    vita_https_client_config_t cfg;
};

vita_https_client_t *vita_https_client_create(const vita_https_client_config_t *cfg) {
    vita_https_client_t *c = calloc(1, sizeof(vita_https_client_t));
    if (c && cfg) c->cfg = *cfg;
    return c;
}

void vita_https_client_destroy(vita_https_client_t *client) {
    free(client);
}

int vita_https_perform(vita_https_client_t *client, const vita_https_request_t *req, vita_https_response_t *resp) {
    (void)client;
    if (!req || !resp) return -1;
    memset(resp, 0, sizeof(*resp));
    http_buf_t buf = {0};
    long status = 0;
    int r = http_get(req->url, req->headers, req->cancel_flag, &buf, &status);
    resp->status_code = status;
    if (req->write && buf.data && buf.len > 0) {
        req->write(buf.data, buf.len, req->write_opaque);
        http_buf_free(&buf);
    } else {
        resp->body = buf.data;
        resp->body_len = buf.len;
    }
    return r;
}

void vita_https_response_free(vita_https_response_t *resp) {
    if (!resp) return;
    free(resp->body);
    resp->body = NULL;
    resp->body_len = 0;
}

int vita_https_open_range_stream(vita_https_client_t *client, const char *url, volatile int *cancel_flag, vita_https_range_stream_t *out) {
    (void)client; (void)url; (void)cancel_flag; (void)out;
    return -1;
}
