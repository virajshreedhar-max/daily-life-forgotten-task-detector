#define _POSIX_C_SOURCE 200809L

#include "http.h"
#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static const char *status_text(int code)
{
    switch (code) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        default: return "OK";
    }
}

int http_listen(int port, char *err, size_t errsz)
{
    /* A closed client socket must not kill the server. */
    signal(SIGPIPE, SIG_IGN);

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        snprintf(err, errsz, "socket(): %s", strerror(errno));
        return -1;
    }
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) < 0) {
        snprintf(err, errsz, "cannot bind port %d: %s", port, strerror(errno));
        close(fd);
        return -1;
    }
    if (listen(fd, 32) < 0) {
        snprintf(err, errsz, "listen(): %s", strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

static const char *find_header_start(const char *headers, const char *name, size_t namelen)
{
    const char *p = headers;
    while (p && *p) {
        const char *eol = strchr(p, '\n');
        if (eol) eol++; else eol = p + strlen(p);
        /* skip an optional leading CR/LF sequence */
        const char *line = p;
        if (strncmp(line, "\r\n", 2) == 0) return NULL;
        size_t i = 0;
        while (i < namelen && line + i < eol &&
               tolower((unsigned char)line[i]) == tolower((unsigned char)name[i]))
            i++;
        if (i == namelen && line + i < eol && line[i] == ':') return line + i + 1;
        p = eol;
    }
    return NULL;
}

const char *http_header(const HttpRequest *req, const char *name)
{
    static char value[512];
    if (!req || !name) return "";
    const char *v = find_header_start(req->headers, name, strlen(name));
    if (!v) return "";
    while (*v == ' ' || *v == '\t') v++;
    size_t i = 0;
    while (v[i] && v[i] != '\r' && v[i] != '\n' && i + 1 < sizeof value) {
        value[i] = v[i];
        i++;
    }
    value[i] = '\0';
    return value;
}

void http_reply(HttpResponse *res, int status, const char *ctype, const char *body, size_t len)
{
    if (!res) return;
    res->status = status;
    util_copy(res->content_type, sizeof res->content_type, ctype ? ctype : "text/plain; charset=utf-8");
    res->body = (char *)malloc(len + 1);
    if (!res->body) {
        res->status = 500;
        res->body_len = 0;
        return;
    }
    if (body && len) memcpy(res->body, body, len);
    res->body[len] = '\0';
    res->body_len = len;
}

void http_response_free(HttpResponse *res)
{
    if (!res) return;
    free(res->body);
    res->body = NULL;
    res->body_len = 0;
}

static int read_full(int fd, char *dst, size_t need)
{
    size_t got = 0;
    while (got < need) {
        ssize_t n = recv(fd, dst + got, need - got, 0);
        if (n <= 0) return 0;
        got += (size_t)n;
    }
    return 1;
}

static int parse_request(int fd, HttpRequest *req)
{
    char buf[16384];
    size_t total = 0;
    char *hdr_end = NULL;

    memset(req, 0, sizeof *req);
    while (total < sizeof buf - 1) {
        ssize_t n = recv(fd, buf + total, sizeof buf - 1 - total, 0);
        if (n <= 0) return 0;
        total += (size_t)n;
        buf[total] = '\0';
        hdr_end = strstr(buf, "\r\n\r\n");
        if (hdr_end) break;
        if (total > 16 * 1024) return 0;
    }
    if (!hdr_end) return 0;

    /* Request line: METHOD SP TARGET SP VERSION */
    char target[1024];
    if (sscanf(buf, "%7s %1023s", req->method, target) != 2) return 0;
    if (strlen(target) >= sizeof target) return 0;

    char *q = strchr(target, '?');
    if (q) {
        *q = '\0';
        util_copy(req->query, sizeof req->query, q + 1);
    }
    {
        char decoded[512];
        util_url_decode(target, decoded, sizeof decoded);
        util_copy(req->path, sizeof req->path, decoded);
    }

    size_t header_bytes = (size_t)(hdr_end - buf) + 4;
    size_t copy = header_bytes < sizeof req->headers - 1 ? header_bytes : sizeof req->headers - 1;
    memcpy(req->headers, buf, copy);
    req->headers[copy] = '\0';

    long content_length = 0;
    const char *cl = http_header(req, "Content-Length");
    if (cl && *cl) content_length = strtol(cl, NULL, 10);
    if (content_length < 0) return 0;
    if (content_length > HTTP_MAX_BODY) return -1;

    if (content_length > 0) {
        req->body = (char *)malloc((size_t)content_length + 1);
        if (!req->body) return 0;
        size_t already = total - header_bytes;
        if (already > (size_t)content_length) already = (size_t)content_length;
        if (already) memcpy(req->body, buf + header_bytes, already);
        if (already < (size_t)content_length &&
            !read_full(fd, req->body + already, (size_t)content_length - already))
            return 0;
        req->body[content_length] = '\0';
        req->body_len = (size_t)content_length;
    }
    return 1;
}

static void send_response(int fd, HttpResponse *res)
{
    char head[1024];
    int n = snprintf(head, sizeof head,
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: %s\r\n"
                     "Content-Length: %zu\r\n"
                     "Connection: close\r\n"
                     "X-Content-Type-Options: nosniff\r\n"
                     "%s"
                     "\r\n",
                     res->status, status_text(res->status),
                     res->content_type[0] ? res->content_type : "text/plain; charset=utf-8",
                     res->body_len,
                     res->extra_headers);
    if (n > 0) send(fd, head, (size_t)n, 0);
    if (res->body && res->body_len) {
        size_t sent = 0;
        while (sent < res->body_len) {
            ssize_t w = send(fd, res->body + sent, res->body_len - sent, 0);
            if (w <= 0) break;
            sent += (size_t)w;
        }
    }
}

void http_serve_forever(int listen_fd, HttpHandler handler, void *ctx)
{
    for (;;) {
        struct sockaddr_in peer;
        socklen_t plen = sizeof peer;
        int fd = accept(listen_fd, (struct sockaddr *)&peer, &plen);
        if (fd < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "[http] accept failed: %s\n", strerror(errno));
            continue;
        }

        HttpRequest req;
        HttpResponse res;
        memset(&res, 0, sizeof res);
        res.status = 200;

        static const char too_large[] = "{\"error\":\"Request body is too large.\"}";
        static const char malformed[] = "{\"error\":\"Malformed HTTP request.\"}";
        int parsed = parse_request(fd, &req);
        if (parsed == -1) {
            http_reply(&res, 413, "application/json; charset=utf-8",
                       too_large, strlen(too_large));
            send_response(fd, &res);
        } else if (!parsed) {
            http_reply(&res, 400, "application/json; charset=utf-8",
                       malformed, strlen(malformed));
            send_response(fd, &res);
        } else {
            handler(&req, &res, ctx);
            send_response(fd, &res);
        }

        free(req.body);
        http_response_free(&res);
        close(fd);
    }
}
