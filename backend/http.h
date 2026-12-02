#ifndef HTTP_H
#define HTTP_H

#include <stddef.h>

#define HTTP_MAX_BODY (256 * 1024)

typedef struct {
    char method[8];
    char path[512];
    char query[1024];
    char *body;              /* NUL terminated, may be NULL */
    size_t body_len;
    char headers[8192];
} HttpRequest;

typedef struct {
    int status;
    char content_type[80];
    char *body;              /* owned by the response; freed after sending */
    size_t body_len;
    char extra_headers[512];
} HttpResponse;

typedef void (*HttpHandler)(const HttpRequest *req, HttpResponse *res, void *ctx);

int http_listen(int port, char *err, size_t errsz);
void http_serve_forever(int listen_fd, HttpHandler handler, void *ctx);
const char *http_header(const HttpRequest *req, const char *name);
void http_response_free(HttpResponse *res);
void http_reply(HttpResponse *res, int status, const char *ctype, const char *body, size_t len);

#endif /* HTTP_H */
