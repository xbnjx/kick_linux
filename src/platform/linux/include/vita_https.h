#ifndef VITA_HTTPS_H
#define VITA_HTTPS_H

#include <stddef.h>
#include <stdint.h>

typedef struct VitaHttpsClient vita_https_client_t;
typedef struct VitaHttpsClient VitaHttpsClient;

typedef struct vita_https_client_config {
    const char *user_agent;
    const char *ca_bundle_path;
    void (*log_cb)(const char *msg, void *userdata);
    void *log_userdata;
    int connect_timeout_ms;
    int request_timeout_ms;
    int persistent_connection;
    int verify_peer;
} vita_https_client_config_t;
typedef vita_https_client_config_t VitaHttpsClientConfig;

typedef struct vita_https_request {
    const char *url;
    const char *method;
    const char *const *headers;
    const void *body;
    size_t body_len;
    size_t (*write)(const void *data, size_t size, void *opaque);
    void *write_opaque;
    volatile int *cancel_flag;
} vita_https_request_t;
typedef vita_https_request_t VitaHttpsRequest;

typedef struct vita_https_response {
    long status_code;
    char *body;
    size_t body_len;
} vita_https_response_t;
typedef vita_https_response_t VitaHttpsResponse;

typedef struct vita_https_range_stream {
    void *opaque;
    int (*read)(void *opaque, void *buf, size_t size);
    int64_t (*seek)(void *opaque, int64_t offset, int whence);
    void (*close)(void *opaque);
    int64_t size;
} vita_https_range_stream_t;
typedef vita_https_range_stream_t VitaHttpsStream;

vita_https_client_t *vita_https_client_create(const vita_https_client_config_t *cfg);
void vita_https_client_destroy(vita_https_client_t *client);
int vita_https_perform(vita_https_client_t *client, const vita_https_request_t *req, vita_https_response_t *resp);
void vita_https_response_free(vita_https_response_t *resp);
int vita_https_open_range_stream(vita_https_client_t *client, const char *url, volatile int *cancel_flag, vita_https_range_stream_t *out);

#endif
