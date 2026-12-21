#define _GNU_SOURCE
#include "http_fetch.h"
#include "common.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PABL_HTTP_MAX_URL_LEN   2048U
#define PABL_HTTP_MAX_REDIRECTS 10
#define PABL_HTTP_MAX_HDR_BYTES (64U * 1024U)
#define PABL_HTTP_IO_CHUNK      32768U
#define PABL_HTTP_DEF_TIMEOUT   120
#define PABL_HTTP_CONN_TIMEOUT  15

static void set_err(char *err, size_t err_sz, const char *fmt, ...)
{
    if (!err || err_sz == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, err_sz, fmt, ap);
    va_end(ap);
}

static int64_t mono_now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static int mkdir_p_local(const char *path, mode_t mode)
{
    char tmp[PATH_MAX];
    int n = snprintf(tmp, sizeof(tmp), "%s", path);
    if (n <= 0 || (size_t)n >= sizeof(tmp)) return -1;
    size_t len = (size_t)n;
    if (len > 1U && tmp[len - 1U] == '/') tmp[len - 1U] = '\0';

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, mode) != 0 && errno != EEXIST) {
                return -1;
            }
            *p = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int parse_sha256_hex_local(const char *hex, uint8_t out[32])
{
    if (!hex || strlen(hex) != 64U) return -1;
    for (size_t i = 0; i < 32U; i++) {
        int hi = hex_nibble(hex[i * 2U]);
        int lo = hex_nibble(hex[i * 2U + 1U]);
        if (hi < 0 || lo < 0) return -1;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return 0;
}

static char *trim_ascii(char *s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1U])) {
        s[--n] = '\0';
    }
    return s;
}

int pabl_validate_http_url(const char *url, char *err, size_t err_sz)
{
    if (!url || !url[0]) {
        set_err(err, err_sz, "URL is empty");
        return -1;
    }
    if (strncmp(url, "https://", 8) != 0 && strncmp(url, "http://", 7) != 0) {
        set_err(err, err_sz, "URL must start with https:// or http://");
        return -1;
    }
    size_t len = strlen(url);
    if (len >= PABL_HTTP_MAX_URL_LEN) {
        set_err(err, err_sz, "URL too long (max %u bytes)", PABL_HTTP_MAX_URL_LEN - 1U);
        return -1;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)url[i];
        if (c <= 0x20U || c >= 0x7FU || c == '"' || c == '\'' || c == '\\') {
            set_err(err, err_sz, "URL contains invalid character");
            return -1;
        }
    }
    return 0;
}

/* ==================== Unified streaming sink ==================== */

typedef struct {
    const char        *out_path;
    char               tmp_path[PATH_MAX];
    int                fd;
    uint8_t           *buf;
    size_t             buf_cap;
    uint64_t           total;
    uint64_t           min_size;
    uint64_t           max_size;
    int                has_exp_sha;
    uint8_t            exp_sha[32];
    pabl_sha256_ctx_t  sha_ctx;
    int                size_exceeded;
} fetch_sink_t;

static void sink_abort(fetch_sink_t *s)
{
    if (s->fd >= 0) {
        close(s->fd);
        s->fd = -1;
    }
    if (s->tmp_path[0]) {
        unlink(s->tmp_path);
        s->tmp_path[0] = '\0';
    }
    free(s->buf);
    s->buf = NULL;
    s->buf_cap = 0;
    s->total = 0;
}

static int sink_open(fetch_sink_t *s, const pabl_http_fetch_opts_t *opts,
                     char *err, size_t err_sz)
{
    memset(s, 0, sizeof(*s));
    s->fd = -1;
    s->out_path = opts->out_path;
    s->min_size = opts->min_size;
    s->max_size = opts->max_size;
    pabl_sha256_init(&s->sha_ctx);

    if (opts->expected_sha256 && opts->expected_sha256[0]) {
        if (parse_sha256_hex_local(opts->expected_sha256, s->exp_sha) != 0) {
            set_err(err, err_sz, "invalid expected SHA-256 (must be 64 hex chars)");
            return -1;
        }
        s->has_exp_sha = 1;
    }

    if (s->out_path && s->out_path[0]) {
        char parent[PATH_MAX];
        if (snprintf(parent, sizeof(parent), "%s", s->out_path) >= (int)sizeof(parent)) {
            set_err(err, err_sz, "output path too long");
            return -1;
        }
        char *slash = strrchr(parent, '/');
        if (slash && slash != parent) {
            *slash = '\0';
            if (mkdir_p_local(parent, 0700) != 0) {
                set_err(err, err_sz, "mkdir %s failed: %s", parent, strerror(errno));
                return -1;
            }
        }
        int tn = snprintf(s->tmp_path, sizeof(s->tmp_path), "%s.tmp.%ld",
                          s->out_path, (long)getpid());
        if (tn <= 0 || (size_t)tn >= sizeof(s->tmp_path)) {
            s->tmp_path[0] = '\0';
            set_err(err, err_sz, "temporary output path too long");
            return -1;
        }
        s->fd = open(s->tmp_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (s->fd < 0) {
            s->tmp_path[0] = '\0';
            set_err(err, err_sz, "open %s failed: %s", s->out_path, strerror(errno));
            return -1;
        }
    }
    return 0;
}

static int sink_write(fetch_sink_t *s, const uint8_t *data, size_t len,
                      char *err, size_t err_sz)
{
    if (len == 0) return 0;
    if (s->max_size > 0 && (len > s->max_size || s->total > s->max_size - len)) {
        s->size_exceeded = 1;
        set_err(err, err_sz, "response exceeds max allowed size (%llu B)",
                (unsigned long long)s->max_size);
        return -1;
    }

    if (s->fd >= 0) {
        size_t off = 0;
        while (off < len) {
            ssize_t w = write(s->fd, data + off, len - off);
            if (w < 0) {
                if (errno == EINTR) continue;
                set_err(err, err_sz, "write failed: %s", strerror(errno));
                return -1;
            }
            off += (size_t)w;
        }
    } else {
        size_t need = (size_t)s->total + len;
        if (need < len) {
            set_err(err, err_sz, "buffer size overflow");
            return -1;
        }
        if (need > s->buf_cap) {
            size_t ncap = s->buf_cap ? s->buf_cap * 2U : 16384U;
            while (ncap < need) {
                if (ncap > SIZE_MAX / 2U) {
                    ncap = need;
                    break;
                }
                ncap *= 2U;
            }
            if (s->max_size > 0 && ncap > (size_t)s->max_size) {
                ncap = (size_t)s->max_size;
            }
            uint8_t *nb = (uint8_t *)realloc(s->buf, ncap);
            if (!nb) {
                set_err(err, err_sz, "out of memory buffering %zu bytes", ncap);
                return -1;
            }
            s->buf = nb;
            s->buf_cap = ncap;
        }
        memcpy(s->buf + s->total, data, len);
    }

    pabl_sha256_update(&s->sha_ctx, data, len);
    s->total += (uint64_t)len;
    return 0;
}

static int sink_commit(fetch_sink_t *s, pabl_http_fetch_result_t *res,
                       const char *engine, char *err, size_t err_sz)
{
    if (s->total < s->min_size) {
        set_err(err, err_sz, "downloaded size (%llu B) is below minimum (%llu B)",
                (unsigned long long)s->total, (unsigned long long)s->min_size);
        sink_abort(s);
        return -1;
    }

    uint8_t digest[32];
    pabl_sha256_final(&s->sha_ctx, digest);
    char hex[65];
    pabl_sha256_hex(digest, hex);

    if (s->has_exp_sha && memcmp(digest, s->exp_sha, 32) != 0) {
        char exp_hex[65];
        pabl_sha256_hex(s->exp_sha, exp_hex);
        set_err(err, err_sz, "SHA-256 mismatch (got %s, expected %s)", hex, exp_hex);
        sink_abort(s);
        return -1;
    }

    if (s->fd >= 0) {
        if (fsync(s->fd) != 0) {
            set_err(err, err_sz, "fsync failed: %s", strerror(errno));
            sink_abort(s);
            return -1;
        }
        if (close(s->fd) != 0) {
            s->fd = -1;
            set_err(err, err_sz, "close failed: %s", strerror(errno));
            sink_abort(s);
            return -1;
        }
        s->fd = -1;
        if (rename(s->tmp_path, s->out_path) != 0) {
            set_err(err, err_sz, "rename %s -> %s failed: %s",
                    s->tmp_path, s->out_path, strerror(errno));
            sink_abort(s);
            return -1;
        }
        s->tmp_path[0] = '\0';
        res->buf = NULL;
    } else {
        res->buf = s->buf;
        s->buf = NULL;
        s->buf_cap = 0;
    }

    res->bytes = s->total;
    snprintf(res->sha256_hex, sizeof(res->sha256_hex), "%s", hex);
    snprintf(res->engine, sizeof(res->engine), "%s", engine ? engine : "unknown");
    return 0;
}

/* ==================== URL & Proxy helpers ==================== */

typedef struct {
    int  is_https;
    char host[256];      /* without IPv6 brackets */
    int  is_ipv6;
    int  port;
    char port_str[16];
    char target[PABL_HTTP_MAX_URL_LEN]; /* path + optional ?query */
} parsed_url_t;

static int is_ip_literal(const char *host)
{
    struct in_addr a4;
    struct in6_addr a6;
    if (inet_pton(AF_INET, host, &a4) == 1) return 1;
    if (inet_pton(AF_INET6, host, &a6) == 1) return 1;
    return 0;
}

static int parse_url(const char *url, parsed_url_t *out, char *err, size_t err_sz)
{
    memset(out, 0, sizeof(*out));
    if (pabl_validate_http_url(url, err, err_sz) != 0) {
        return -1;
    }
    const char *p = NULL;
    if (strncmp(url, "https://", 8) == 0) {
        out->is_https = 1;
        out->port = 443;
        p = url + 8;
    } else {
        out->is_https = 0;
        out->port = 80;
        p = url + 7;
    }

    const char *end = strchr(p, '#');
    size_t rest_len = end ? (size_t)(end - p) : strlen(p);
    const char *slash = memchr(p, '/', rest_len);
    const char *qmark = memchr(p, '?', rest_len);
    const char *auth_end = p + rest_len;
    if (slash && slash < auth_end) auth_end = slash;
    if (qmark && qmark < auth_end) auth_end = qmark;

    size_t auth_len = (size_t)(auth_end - p);
    if (auth_len == 0) {
        set_err(err, err_sz, "URL is missing host");
        return -1;
    }
    const char *at = memchr(p, '@', auth_len);
    if (at) {
        set_err(err, err_sz, "URL userinfo is not supported");
        return -1;
    }

    const char *host_start = p;
    const char *host_end = auth_end;
    const char *port_start = NULL;

    if (*host_start == '[') {
        const char *rb = memchr(host_start, ']', auth_len);
        if (!rb) {
            set_err(err, err_sz, "unterminated IPv6 literal in URL");
            return -1;
        }
        out->is_ipv6 = 1;
        host_start++;
        host_end = rb;
        if (rb + 1 < auth_end) {
            if (rb[1] != ':') {
                set_err(err, err_sz, "invalid characters after IPv6 literal");
                return -1;
            }
            port_start = rb + 2;
        }
    } else {
        const char *colon = memchr(host_start, ':', auth_len);
        if (colon) {
            host_end = colon;
            port_start = colon + 1;
        }
    }

    size_t hlen = (size_t)(host_end - host_start);
    if (hlen == 0 || hlen >= sizeof(out->host)) {
        set_err(err, err_sz, "invalid URL hostname length");
        return -1;
    }
    memcpy(out->host, host_start, hlen);
    out->host[hlen] = '\0';

    if (port_start) {
        size_t plen = (size_t)(auth_end - port_start);
        if (plen == 0 || plen > 5U) {
            set_err(err, err_sz, "invalid URL port");
            return -1;
        }
        int port_val = 0;
        for (size_t i = 0; i < plen; i++) {
            if (!isdigit((unsigned char)port_start[i])) {
                set_err(err, err_sz, "invalid URL port");
                return -1;
            }
            port_val = port_val * 10 + (port_start[i] - '0');
        }
        if (port_val <= 0 || port_val > 65535) {
            set_err(err, err_sz, "URL port out of range");
            return -1;
        }
        out->port = port_val;
    }
    snprintf(out->port_str, sizeof(out->port_str), "%d", out->port);

    if (auth_end == p + rest_len) {
        snprintf(out->target, sizeof(out->target), "/");
    } else if (*auth_end == '?') {
        size_t qlen = (size_t)((p + rest_len) - auth_end);
        if (qlen + 2U > sizeof(out->target)) {
            set_err(err, err_sz, "URL query too long");
            return -1;
        }
        out->target[0] = '/';
        memcpy(out->target + 1, auth_end, qlen);
        out->target[1 + qlen] = '\0';
    } else {
        size_t tlen = (size_t)((p + rest_len) - auth_end);
        if (tlen + 1U > sizeof(out->target)) {
            set_err(err, err_sz, "URL path too long");
            return -1;
        }
        memcpy(out->target, auth_end, tlen);
        out->target[tlen] = '\0';
    }
    return 0;
}

static void normalize_url_path(char *path)
{
    if (!path || path[0] != '/') return;
    char *q = strchr(path, '?');
    char query[PABL_HTTP_MAX_URL_LEN];
    query[0] = '\0';
    if (q) {
        snprintf(query, sizeof(query), "%s", q);
        *q = '\0';
    }

    char out[PABL_HTTP_MAX_URL_LEN];
    size_t out_len = 0;
    size_t seg_starts[128];
    size_t seg_cnt = 0;
    int trailing_slash = 0;

    const char *p = path;
    while (*p == '/') p++;
    while (*p) {
        const char *start = p;
        while (*p && *p != '/') p++;
        size_t slen = (size_t)(p - start);
        trailing_slash = (*p == '/');
        while (*p == '/') p++;

        if (slen == 1U && start[0] == '.') {
            continue;
        }
        if (slen == 2U && start[0] == '.' && start[1] == '.') {
            if (seg_cnt > 0) {
                out_len = seg_starts[--seg_cnt];
            }
            continue;
        }
        if (out_len + 1U + slen >= sizeof(out)) {
            break;
        }
        if (seg_cnt < sizeof(seg_starts) / sizeof(seg_starts[0])) {
            seg_starts[seg_cnt++] = out_len;
        }
        out[out_len++] = '/';
        memcpy(out + out_len, start, slen);
        out_len += slen;
    }

    if (out_len == 0) {
        out[out_len++] = '/';
    } else if (trailing_slash && out_len + 1U < sizeof(out)) {
        out[out_len++] = '/';
    }
    out[out_len] = '\0';

    if (query[0]) {
        snprintf(path, PABL_HTTP_MAX_URL_LEN, "%s%s", out, query);
    } else {
        snprintf(path, PABL_HTTP_MAX_URL_LEN, "%s", out);
    }
}

static int resolve_redirect_url(const char *base_url, const parsed_url_t *base,
                                const char *location, char *out_url, size_t out_sz,
                                char *err, size_t err_sz)
{
    if (!location || !location[0]) {
        set_err(err, err_sz, "empty Location header in redirect");
        return -1;
    }
    char loc_copy[PABL_HTTP_MAX_URL_LEN];
    if (snprintf(loc_copy, sizeof(loc_copy), "%s", location) >= (int)sizeof(loc_copy)) {
        set_err(err, err_sz, "redirect URL too long");
        return -1;
    }
    char *loc = trim_ascii(loc_copy);
    char *hash = strchr(loc, '#');
    if (hash) *hash = '\0';

    if (strncmp(loc, "https://", 8) == 0 || strncmp(loc, "http://", 7) == 0) {
        if (snprintf(out_url, out_sz, "%s", loc) >= (int)out_sz) {
            set_err(err, err_sz, "redirect URL too long");
            return -1;
        }
    } else if (strncmp(loc, "//", 2) == 0) {
        if (snprintf(out_url, out_sz, "%s:%s", base->is_https ? "https" : "http", loc) >= (int)out_sz) {
            set_err(err, err_sz, "redirect URL too long");
            return -1;
        }
    } else {
        const char *scheme = base->is_https ? "https" : "http";
        int def_port = base->is_https ? 443 : 80;
        char origin[320];
        if (base->port == def_port) {
            snprintf(origin, sizeof(origin), "%s://%s%s%s", scheme,
                     base->is_ipv6 ? "[" : "", base->host, base->is_ipv6 ? "]" : "");
        } else {
            snprintf(origin, sizeof(origin), "%s://%s%s%s:%d", scheme,
                     base->is_ipv6 ? "[" : "", base->host, base->is_ipv6 ? "]" : "",
                     base->port);
        }
        char resolved_path[PABL_HTTP_MAX_URL_LEN];
        if (loc[0] == '/') {
            if (snprintf(resolved_path, sizeof(resolved_path), "%s", loc) >= (int)sizeof(resolved_path)) {
                set_err(err, err_sz, "redirect URL too long");
                return -1;
            }
        } else {
            char dir[PABL_HTTP_MAX_URL_LEN];
            snprintf(dir, sizeof(dir), "%s", base->target);
            char *q = strchr(dir, '?');
            if (q) *q = '\0';
            char *last_slash = strrchr(dir, '/');
            if (last_slash) {
                last_slash[1] = '\0';
            } else {
                snprintf(dir, sizeof(dir), "/");
            }
            if (snprintf(resolved_path, sizeof(resolved_path), "%s%s", dir, loc) >= (int)sizeof(resolved_path)) {
                set_err(err, err_sz, "redirect URL too long");
                return -1;
            }
        }
        normalize_url_path(resolved_path);
        if (snprintf(out_url, out_sz, "%s%s", origin, resolved_path) >= (int)out_sz) {
            set_err(err, err_sz, "redirect URL too long");
            return -1;
        }
    }

    (void)base_url;
    if (pabl_validate_http_url(out_url, err, err_sz) != 0) {
        return -1;
    }
    if (base->is_https && strncmp(out_url, "http://", 7) == 0) {
        set_err(err, err_sz, "refusing insecure HTTPS -> HTTP redirect downgrade");
        return -1;
    }
    return 0;
}

static int host_is_no_proxy(const char *host)
{
    if (!host || !host[0]) return 0;
    if (strcasecmp(host, "localhost") == 0 ||
        strcmp(host, "127.0.0.1") == 0 ||
        strcmp(host, "::1") == 0) {
        const char *np = getenv("no_proxy");
        if (!np || !np[0]) np = getenv("NO_PROXY");
        if (np && np[0]) {
            return 1;
        }
    }
    const char *np = getenv("no_proxy");
    if (!np || !np[0]) np = getenv("NO_PROXY");
    if (!np || !np[0]) return 0;

    char copy[512];
    snprintf(copy, sizeof(copy), "%s", np);
    char *saveptr = NULL;
    char *tok = strtok_r(copy, ",", &saveptr);
    while (tok) {
        char *t = trim_ascii(tok);
        if (strcmp(t, "*") == 0) return 1;
        if (t[0] == '.') t++;
        size_t hlen = strlen(host);
        size_t tlen = strlen(t);
        if (tlen > 0 && hlen >= tlen) {
            if (strcasecmp(host, t) == 0) return 1;
            if (hlen > tlen && host[hlen - tlen - 1U] == '.' &&
                strcasecmp(host + hlen - tlen, t) == 0) {
                return 1;
            }
        }
        tok = strtok_r(NULL, ",", &saveptr);
    }
    return 0;
}

#ifdef __ANDROID__
static void probe_android_global_proxy(char *out, size_t out_sz)
{
    out[0] = '\0';
    if (access("/system/bin/settings", X_OK) != 0) return;

    int pfd[2];
    if (pipe2(pfd, O_CLOEXEC) != 0) return;

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return;
    }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        int dn = open("/dev/null", O_WRONLY | O_CLOEXEC);
        if (dn >= 0) {
            dup2(dn, STDERR_FILENO);
            if (dn > STDERR_FILENO) close(dn);
        }
        close(pfd[1]);
        char *args[] = { "/system/bin/settings", "get", "global", "http_proxy", NULL };
        execv("/system/bin/settings", args);
        _exit(127);
    }
    close(pfd[1]);

    char buf[256];
    size_t len = 0;
    int64_t deadline = mono_now_ms() + 2000;
    while (len + 1U < sizeof(buf)) {
        int64_t rem = deadline - mono_now_ms();
        if (rem <= 0) {
            kill(pid, SIGKILL);
            break;
        }
        struct pollfd p = { pfd[0], POLLIN, 0 };
        int pr = poll(&p, 1, (int)rem);
        if (pr <= 0) {
            if (pr < 0 && errno == EINTR) continue;
            kill(pid, SIGKILL);
            break;
        }
        ssize_t n = read(pfd[0], buf + len, sizeof(buf) - 1U - len);
        if (n <= 0) break;
        len += (size_t)n;
    }
    buf[len] = '\0';
    close(pfd[0]);

    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) return;

    char *t = trim_ascii(buf);
    if (!t[0] || strcasecmp(t, "null") == 0 || strcmp(t, ":0") == 0) return;
    if (strncmp(t, "http://", 7) == 0 || strncmp(t, "https://", 8) == 0) {
        snprintf(out, out_sz, "%s", t);
    } else {
        snprintf(out, out_sz, "http://%s", t);
    }
}
#endif

static void discover_proxy(const char *target_host, int is_https,
                           char *out_proxy, size_t out_sz, int *out_from_android)
{
    out_proxy[0] = '\0';
    if (out_from_android) *out_from_android = 0;
    if (host_is_no_proxy(target_host)) return;

    const char *env_val = NULL;
    if (is_https) {
        env_val = getenv("https_proxy");
        if (!env_val || !env_val[0]) env_val = getenv("HTTPS_PROXY");
    } else {
        env_val = getenv("http_proxy");
        if (!env_val || !env_val[0]) env_val = getenv("HTTP_PROXY");
    }
    if (!env_val || !env_val[0]) env_val = getenv("all_proxy");
    if (!env_val || !env_val[0]) env_val = getenv("ALL_PROXY");
    if (env_val && env_val[0]) {
        snprintf(out_proxy, out_sz, "%s", env_val);
        return;
    }

#ifdef __ANDROID__
    if (strcmp(target_host, "127.0.0.1") != 0 &&
        strcasecmp(target_host, "localhost") != 0 &&
        strcmp(target_host, "::1") != 0) {
        probe_android_global_proxy(out_proxy, out_sz);
        if (out_proxy[0] && out_from_android) {
            *out_from_android = 1;
        }
    }
#endif
}

/* ==================== Engine 1: curl subprocess ==================== */

static int find_curl_bin(char *out_path, size_t out_sz)
{
    static const char *const candidates[] = {
        "/system/bin/curl",
        "/vendor/bin/curl",
        "/system/xbin/curl",
        "/data/adb/ksu/bin/curl",
        "/data/adb/ap/bin/curl",
        "/data/adb/magisk/curl",
        "/usr/bin/curl",
        "/bin/curl",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        if (access(candidates[i], X_OK) == 0) {
            snprintf(out_path, out_sz, "%s", candidates[i]);
            return 0;
        }
    }
    const char *path_env = getenv("PATH");
    if (path_env && path_env[0]) {
        char copy[1024];
        snprintf(copy, sizeof(copy), "%s", path_env);
        char *saveptr = NULL;
        char *dir = strtok_r(copy, ":", &saveptr);
        while (dir) {
            if (dir[0]) {
                char cand[PATH_MAX];
                if (snprintf(cand, sizeof(cand), "%s/curl", dir) < (int)sizeof(cand) &&
                    access(cand, X_OK) == 0) {
                    snprintf(out_path, out_sz, "%s", cand);
                    return 0;
                }
            }
            dir = strtok_r(NULL, ":", &saveptr);
        }
    }
    return -1;
}

/* Returns: 0 = ok, 1 = hard error (do not fallback), 2 = fallback to native */
static int fetch_via_curl(const pabl_http_fetch_opts_t *opts,
                          const parsed_url_t *purl,
                          pabl_http_fetch_result_t *res,
                          char *err, size_t err_sz)
{
    char curl_bin[PATH_MAX];
    if (find_curl_bin(curl_bin, sizeof(curl_bin)) != 0) {
        set_err(err, err_sz, "curl binary not found");
        return 2;
    }

    int timeout_sec = opts->timeout_sec > 0 ? opts->timeout_sec : PABL_HTTP_DEF_TIMEOUT;
    char timeout_str[16];
    snprintf(timeout_str, sizeof(timeout_str), "%d", timeout_sec);

    char proxy_url[512] = {0};
    int proxy_from_android = 0;
    discover_proxy(purl->host, purl->is_https, proxy_url, sizeof(proxy_url), &proxy_from_android);

    const char *capath_auto = NULL;
#ifdef __ANDROID__
    if ((!opts->ca_file || !opts->ca_file[0]) && (!opts->ca_dir || !opts->ca_dir[0])) {
        struct stat st;
        if (stat("/apex/com.android.conscrypt/cacerts", &st) == 0 && S_ISDIR(st.st_mode)) {
            capath_auto = "/apex/com.android.conscrypt/cacerts";
        } else if (stat("/system/etc/security/cacerts", &st) == 0 && S_ISDIR(st.st_mode)) {
            capath_auto = "/system/etc/security/cacerts";
        }
    }
#endif

    char *argv[32];
    int argc = 0;
    argv[argc++] = curl_bin;
    argv[argc++] = "-f";
    argv[argc++] = "-sS";
    argv[argc++] = "-L";
    argv[argc++] = "--max-redirs";
    argv[argc++] = "10";
    argv[argc++] = "--connect-timeout";
    argv[argc++] = "15";
    argv[argc++] = "--max-time";
    argv[argc++] = timeout_str;
    argv[argc++] = "--proto";
    argv[argc++] = "=http,https";
    argv[argc++] = "--proto-redir";
    argv[argc++] = "=http,https";
    argv[argc++] = "-H";
    argv[argc++] = "Cache-Control: no-cache";
    if (opts->ca_file && opts->ca_file[0]) {
        argv[argc++] = "--cacert";
        argv[argc++] = (char *)opts->ca_file;
    } else if (opts->ca_dir && opts->ca_dir[0]) {
        argv[argc++] = "--capath";
        argv[argc++] = (char *)opts->ca_dir;
    } else if (capath_auto) {
        argv[argc++] = "--capath";
        argv[argc++] = (char *)capath_auto;
    }
    if (proxy_from_android && proxy_url[0]) {
        argv[argc++] = "--proxy";
        argv[argc++] = proxy_url;
    }
    argv[argc++] = "--";
    argv[argc++] = (char *)opts->url;
    argv[argc] = NULL;

    fetch_sink_t sink;
    if (sink_open(&sink, opts, err, err_sz) != 0) {
        return 1;
    }

    int out_pipe[2], err_pipe[2];
    if (pipe2(out_pipe, O_CLOEXEC) != 0) {
        sink_abort(&sink);
        set_err(err, err_sz, "pipe2 failed: %s", strerror(errno));
        return 2;
    }
    if (pipe2(err_pipe, O_CLOEXEC) != 0) {
        close(out_pipe[0]);
        close(out_pipe[1]);
        sink_abort(&sink);
        set_err(err, err_sz, "pipe2 failed: %s", strerror(errno));
        return 2;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(out_pipe[0]);
        close(out_pipe[1]);
        close(err_pipe[0]);
        close(err_pipe[1]);
        sink_abort(&sink);
        set_err(err, err_sz, "fork failed: %s", strerror(errno));
        return 2;
    }
    if (pid == 0) {
        close(out_pipe[0]);
        close(err_pipe[0]);
        dup2(out_pipe[1], STDOUT_FILENO);
        dup2(err_pipe[1], STDERR_FILENO);
        close(out_pipe[1]);
        close(err_pipe[1]);
        int dn = open("/dev/null", O_RDONLY | O_CLOEXEC);
        if (dn >= 0) {
            dup2(dn, STDIN_FILENO);
            if (dn > STDERR_FILENO) close(dn);
        }
        execv(curl_bin, argv);
        _exit(127);
    }

    close(out_pipe[1]);
    close(err_pipe[1]);

    int out_open = 1, err_open = 1;
    int sink_failed = 0;
    char stderr_buf[512];
    size_t stderr_len = 0;
    uint8_t io_buf[PABL_HTTP_IO_CHUNK];
    int64_t deadline = mono_now_ms() + (int64_t)(timeout_sec + 10) * 1000LL;

    while (out_open || err_open) {
        struct pollfd pfds[2];
        int nfds = 0;
        int out_idx = -1, err_idx = -1;
        if (out_open) {
            out_idx = nfds;
            pfds[nfds].fd = out_pipe[0];
            pfds[nfds].events = POLLIN | POLLHUP | POLLERR;
            pfds[nfds].revents = 0;
            nfds++;
        }
        if (err_open) {
            err_idx = nfds;
            pfds[nfds].fd = err_pipe[0];
            pfds[nfds].events = POLLIN | POLLHUP | POLLERR;
            pfds[nfds].revents = 0;
            nfds++;
        }
        int64_t rem = deadline - mono_now_ms();
        if (rem <= 0) {
            kill(pid, SIGKILL);
            sink_failed = 1;
            set_err(err, err_sz, "curl timed out after %ds", timeout_sec);
            break;
        }
        int pr = poll(pfds, (nfds_t)nfds, (int)(rem > 1000 ? 1000 : rem));
        if (pr < 0) {
            if (errno == EINTR) continue;
            kill(pid, SIGKILL);
            sink_failed = 1;
            set_err(err, err_sz, "poll failed: %s", strerror(errno));
            break;
        }
        if (pr == 0) continue;

        if (out_idx >= 0 && pfds[out_idx].revents) {
            ssize_t n = read(out_pipe[0], io_buf, sizeof(io_buf));
            if (n > 0) {
                if (sink_write(&sink, io_buf, (size_t)n, err, err_sz) != 0) {
                    sink_failed = 1;
                    close(out_pipe[0]);
                    out_open = 0;
                    kill(pid, SIGKILL);
                }
            } else if (n == 0 || (n < 0 && errno != EINTR)) {
                close(out_pipe[0]);
                out_open = 0;
            }
        }
        if (err_idx >= 0 && pfds[err_idx].revents) {
            char tmp[256];
            ssize_t n = read(err_pipe[0], tmp, sizeof(tmp));
            if (n > 0) {
                size_t space = sizeof(stderr_buf) - 1U - stderr_len;
                size_t cp = (size_t)n < space ? (size_t)n : space;
                if (cp > 0) {
                    memcpy(stderr_buf + stderr_len, tmp, cp);
                    stderr_len += cp;
                }
            } else if (n == 0 || (n < 0 && errno != EINTR)) {
                close(err_pipe[0]);
                err_open = 0;
            }
        }
    }
    if (out_open) close(out_pipe[0]);
    if (err_open) close(err_pipe[0]);
    stderr_buf[stderr_len] = '\0';
    char *err_trim = trim_ascii(stderr_buf);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}

    if (sink_failed) {
        sink_abort(&sink);
        return 1;
    }

    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        return (sink_commit(&sink, res, "curl", err, err_sz) == 0) ? 0 : 1;
    }

    sink_abort(&sink);
    if (WIFSIGNALED(status)) {
        set_err(err, err_sz, "curl killed by signal %d%s%s",
                WTERMSIG(status), err_trim[0] ? ": " : "", err_trim);
        return 2;
    }

    int code = WEXITSTATUS(status);
    set_err(err, err_sz, "curl failed (exit %d)%s%s",
            code, err_trim[0] ? ": " : "", err_trim);

    /* Fallback only on local/TLS setup issues, never on HTTP 4xx/5xx (22). */
    if (code == 2 || code == 60 || code == 77 || code == 126 || code == 127) {
        return 2;
    }
    return 1;
}

/* ==================== Engine 2: Native HTTP/1.1 + dlopen TLS ==================== */

#ifdef __ANDROID__
typedef uint32_t pabl_ssl_err_t;
#else
typedef unsigned long pabl_ssl_err_t;
#endif

typedef struct {
    int   loaded;
    void *libcrypto;
    void *libssl;

    const void *(*TLS_client_method)(void);
    void       *(*SSL_CTX_new)(const void *method);
    void        (*SSL_CTX_free)(void *ctx);
    void        (*SSL_CTX_set_verify)(void *ctx, int mode, void *cb);
    int         (*SSL_CTX_load_verify_locations)(void *ctx, const char *cafile, const char *capath);
    int         (*SSL_CTX_set_default_verify_paths)(void *ctx);

    void       *(*SSL_new)(void *ctx);
    void        (*SSL_free)(void *ssl);
    int         (*SSL_set_fd)(void *ssl, int fd);
    int         (*SSL_connect)(void *ssl);
    int         (*SSL_read)(void *ssl, void *buf, int num);
    int         (*SSL_write)(void *ssl, const void *buf, int num);
    int         (*SSL_shutdown)(void *ssl);
    int         (*SSL_get_error)(const void *ssl, int ret);
    long        (*SSL_get_verify_result)(const void *ssl);
    void       *(*SSL_get0_param)(void *ssl);
    int         (*SSL_set_tlsext_host_name)(void *ssl, const char *name);
    long        (*SSL_ctrl)(void *ssl, int cmd, long larg, void *parg);
    int         (*SSL_set1_host)(void *ssl, const char *hostname);

    int         (*X509_VERIFY_PARAM_set1_host)(void *param, const char *name, size_t namelen);
    int         (*X509_VERIFY_PARAM_set1_ip_asc)(void *param, const char *ipasc);

    pabl_ssl_err_t (*ERR_get_error)(void);
    void           (*ERR_error_string_n)(pabl_ssl_err_t e, char *buf, size_t len);
} tls_api_t;

static tls_api_t g_tls;

static int load_sym_req(void *handle, const char *name, void *dst)
{
    void *sym = dlsym(handle, name);
    if (!sym) return -1;
    memcpy(dst, &sym, sizeof(sym));
    return 0;
}

static void load_sym_opt(void *handle, const char *name, void *dst)
{
    void *sym = dlsym(handle, name);
    if (sym) {
        memcpy(dst, &sym, sizeof(sym));
    }
}

static int ensure_tls_api(char *err, size_t err_sz)
{
    if (g_tls.loaded) return 0;

    static const char *const crypto_names[] = {
#ifdef __ANDROID__
        "/system/lib64/libcrypto.so",
        "libcrypto.so",
#else
        "libcrypto.so.3",
        "libcrypto.so.1.1",
        "libcrypto.so",
#endif
    };
    static const char *const ssl_names[] = {
#ifdef __ANDROID__
        "/system/lib64/libssl.so",
        "libssl.so",
#else
        "libssl.so.3",
        "libssl.so.1.1",
        "libssl.so",
#endif
    };

    memset(&g_tls, 0, sizeof(g_tls));
    for (size_t i = 0; i < sizeof(crypto_names) / sizeof(crypto_names[0]); i++) {
        g_tls.libcrypto = dlopen(crypto_names[i], RTLD_NOW | RTLD_GLOBAL);
        if (g_tls.libcrypto) break;
    }
    if (!g_tls.libcrypto) {
        set_err(err, err_sz, "dlopen libcrypto failed: %s", dlerror());
        return -1;
    }
    for (size_t i = 0; i < sizeof(ssl_names) / sizeof(ssl_names[0]); i++) {
        g_tls.libssl = dlopen(ssl_names[i], RTLD_NOW | RTLD_GLOBAL);
        if (g_tls.libssl) break;
    }
    if (!g_tls.libssl) {
        set_err(err, err_sz, "dlopen libssl failed: %s", dlerror());
        return -1;
    }

    if (load_sym_req(g_tls.libssl, "TLS_client_method", &g_tls.TLS_client_method) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_CTX_new", &g_tls.SSL_CTX_new) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_CTX_free", &g_tls.SSL_CTX_free) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_CTX_set_verify", &g_tls.SSL_CTX_set_verify) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_CTX_load_verify_locations", &g_tls.SSL_CTX_load_verify_locations) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_new", &g_tls.SSL_new) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_free", &g_tls.SSL_free) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_set_fd", &g_tls.SSL_set_fd) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_connect", &g_tls.SSL_connect) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_read", &g_tls.SSL_read) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_write", &g_tls.SSL_write) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_shutdown", &g_tls.SSL_shutdown) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_get_error", &g_tls.SSL_get_error) != 0 ||
        load_sym_req(g_tls.libssl, "SSL_get_verify_result", &g_tls.SSL_get_verify_result) != 0) {
        set_err(err, err_sz, "required libssl symbols missing");
        return -1;
    }

    load_sym_opt(g_tls.libssl, "SSL_CTX_set_default_verify_paths", &g_tls.SSL_CTX_set_default_verify_paths);
    load_sym_opt(g_tls.libssl, "SSL_get0_param", &g_tls.SSL_get0_param);
    load_sym_opt(g_tls.libssl, "SSL_set_tlsext_host_name", &g_tls.SSL_set_tlsext_host_name);
    load_sym_opt(g_tls.libssl, "SSL_ctrl", &g_tls.SSL_ctrl);
    load_sym_opt(g_tls.libssl, "SSL_set1_host", &g_tls.SSL_set1_host);

    load_sym_opt(g_tls.libcrypto, "X509_VERIFY_PARAM_set1_host", &g_tls.X509_VERIFY_PARAM_set1_host);
    load_sym_opt(g_tls.libcrypto, "X509_VERIFY_PARAM_set1_ip_asc", &g_tls.X509_VERIFY_PARAM_set1_ip_asc);
    load_sym_opt(g_tls.libcrypto, "ERR_get_error", &g_tls.ERR_get_error);
    load_sym_opt(g_tls.libcrypto, "ERR_error_string_n", &g_tls.ERR_error_string_n);

    g_tls.loaded = 1;
    return 0;
}

static void format_ssl_err(char *out, size_t out_sz)
{
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!g_tls.ERR_get_error || !g_tls.ERR_error_string_n) return;
    pabl_ssl_err_t e = g_tls.ERR_get_error();
    if (e != 0) {
        g_tls.ERR_error_string_n(e, out, out_sz);
    }
}

static void apply_sock_timeout(int fd, int64_t deadline_ms)
{
    int64_t rem = deadline_ms - mono_now_ms();
    if (rem < 500) rem = 500;
    if (rem > 30000) rem = 30000;
    struct timeval tv;
    tv.tv_sec = (time_t)(rem / 1000LL);
    tv.tv_usec = (suseconds_t)((rem % 1000LL) * 1000LL);
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

static int connect_tcp(const char *host, const char *port_str, int64_t deadline_ms,
                       char *err, size_t err_sz)
{
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = NULL;
    int grc = getaddrinfo(host, port_str, &hints, &res);
    if (grc != 0) {
        set_err(err, err_sz, "DNS lookup failed for %s: %s", host, gai_strerror(grc));
        return -1;
    }

    int last_errno = ECONNREFUSED;
    int sock = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        int64_t rem = deadline_ms - mono_now_ms();
        if (rem <= 0) {
            last_errno = ETIMEDOUT;
            break;
        }
        int fd = socket(ai->ai_family, ai->ai_socktype | SOCK_CLOEXEC, ai->ai_protocol);
        if (fd < 0) {
            last_errno = errno;
            continue;
        }
        int fl = fcntl(fd, F_GETFL, 0);
        if (fl >= 0) {
            (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
        }

        int rc = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc != 0 && errno == EINPROGRESS) {
            int64_t wait_ms = rem;
            if (wait_ms > (int64_t)PABL_HTTP_CONN_TIMEOUT * 1000LL) {
                wait_ms = (int64_t)PABL_HTTP_CONN_TIMEOUT * 1000LL;
            }
            struct pollfd p = { fd, POLLOUT, 0 };
            int pr;
            do {
                pr = poll(&p, 1, (int)wait_ms);
            } while (pr < 0 && errno == EINTR);
            if (pr > 0) {
                int so_err = 0;
                socklen_t slen = sizeof(so_err);
                if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &slen) == 0 && so_err == 0) {
                    rc = 0;
                } else {
                    last_errno = so_err ? so_err : errno;
                    rc = -1;
                }
            } else if (pr == 0) {
                last_errno = ETIMEDOUT;
                rc = -1;
            } else {
                last_errno = errno;
                rc = -1;
            }
        } else if (rc != 0) {
            last_errno = errno;
        }

        if (rc == 0) {
            if (fl >= 0) {
                (void)fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
            }
            apply_sock_timeout(fd, deadline_ms);
            sock = fd;
            break;
        }
        close(fd);
    }

    freeaddrinfo(res);
    if (sock < 0) {
        set_err(err, err_sz, "connect %s:%s failed: %s", host, port_str, strerror(last_errno));
    }
    return sock;
}

typedef struct {
    int      fd;
    void    *ssl;
    int64_t  deadline_ms;
    uint8_t  pushback[PABL_HTTP_IO_CHUNK];
    size_t   pb_pos;
    size_t   pb_len;
} net_conn_t;

static int net_write_all(net_conn_t *c, const void *buf, size_t len, char *err, size_t err_sz)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        if (mono_now_ms() >= c->deadline_ms) {
            set_err(err, err_sz, "request write timed out");
            return -1;
        }
        apply_sock_timeout(c->fd, c->deadline_ms);
        ssize_t n;
        if (c->ssl) {
            int chunk = (int)((len - off) > 16384U ? 16384U : (len - off));
            n = g_tls.SSL_write(c->ssl, p + off, chunk);
            if (n <= 0) {
                int serr = g_tls.SSL_get_error(c->ssl, (int)n);
                if (serr == 2 || serr == 3) continue;
                char sbuf[160];
                format_ssl_err(sbuf, sizeof(sbuf));
                set_err(err, err_sz, "TLS write failed%s%s", sbuf[0] ? ": " : "", sbuf);
                return -1;
            }
        } else {
            n = write(c->fd, p + off, len - off);
            if (n < 0) {
                if (errno == EINTR) continue;
                set_err(err, err_sz, "socket write failed: %s", strerror(errno));
                return -1;
            }
        }
        off += (size_t)n;
    }
    return 0;
}

static ssize_t net_read_raw(net_conn_t *c, uint8_t *buf, size_t cap, char *err, size_t err_sz)
{
    if (c->pb_pos < c->pb_len) {
        size_t avail = c->pb_len - c->pb_pos;
        size_t cp = avail < cap ? avail : cap;
        memcpy(buf, c->pushback + c->pb_pos, cp);
        c->pb_pos += cp;
        if (c->pb_pos == c->pb_len) {
            c->pb_pos = 0;
            c->pb_len = 0;
        }
        return (ssize_t)cp;
    }
    for (;;) {
        if (mono_now_ms() >= c->deadline_ms) {
            set_err(err, err_sz, "network read timed out");
            return -1;
        }
        apply_sock_timeout(c->fd, c->deadline_ms);
        ssize_t n;
        if (c->ssl) {
            int req = (int)(cap > 16384U ? 16384U : cap);
            n = g_tls.SSL_read(c->ssl, buf, req);
            if (n > 0) return n;
            int serr = g_tls.SSL_get_error(c->ssl, (int)n);
            if (serr == 6 /* SSL_ERROR_ZERO_RETURN */) return 0;
            if (serr == 2 || serr == 3) continue;
            char sbuf[160];
            format_ssl_err(sbuf, sizeof(sbuf));
            set_err(err, err_sz, "TLS read failed%s%s", sbuf[0] ? ": " : "", sbuf);
            return -1;
        } else {
            n = read(c->fd, buf, cap);
            if (n < 0) {
                if (errno == EINTR) continue;
                set_err(err, err_sz, "socket read failed: %s", strerror(errno));
                return -1;
            }
            return n;
        }
    }
}

static int net_read_http_headers(net_conn_t *c, char **out_hdr, size_t *out_len,
                                 char *err, size_t err_sz)
{
    size_t cap = 4096U;
    size_t len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        set_err(err, err_sz, "oom reading HTTP headers");
        return -1;
    }

    for (;;) {
        uint8_t tmp[2048];
        ssize_t n = net_read_raw(c, tmp, sizeof(tmp), err, err_sz);
        if (n <= 0) {
            free(buf);
            if (n == 0) set_err(err, err_sz, "unexpected EOF while reading HTTP headers");
            return -1;
        }
        if (len + (size_t)n + 1U > cap) {
            size_t ncap = cap * 2U;
            if (ncap > PABL_HTTP_MAX_HDR_BYTES) ncap = PABL_HTTP_MAX_HDR_BYTES;
            if (len + (size_t)n + 1U > ncap) {
                free(buf);
                set_err(err, err_sz, "HTTP response headers exceed %u bytes",
                        PABL_HTTP_MAX_HDR_BYTES);
                return -1;
            }
            char *nb = (char *)realloc(buf, ncap);
            if (!nb) {
                free(buf);
                set_err(err, err_sz, "oom growing HTTP header buffer");
                return -1;
            }
            buf = nb;
            cap = ncap;
        }
        memcpy(buf + len, tmp, (size_t)n);
        len += (size_t)n;
        buf[len] = '\0';

        char *sep = strstr(buf, "\r\n\r\n");
        size_t sep_len = 4U;
        if (!sep) {
            sep = strstr(buf, "\n\n");
            sep_len = 2U;
        }
        if (sep) {
            size_t hdr_len = (size_t)(sep - buf);
            size_t extra = len - (hdr_len + sep_len);
            if (extra > 0) {
                if (extra > sizeof(c->pushback)) {
                    free(buf);
                    set_err(err, err_sz, "header pushback overflow");
                    return -1;
                }
                memcpy(c->pushback, sep + sep_len, extra);
                c->pb_pos = 0;
                c->pb_len = extra;
            }
            buf[hdr_len] = '\0';
            *out_hdr = buf;
            *out_len = hdr_len;
            return 0;
        }
    }
}

static int net_read_line(net_conn_t *c, char *line, size_t cap, char *err, size_t err_sz)
{
    size_t len = 0;
    while (len + 1U < cap) {
        uint8_t ch;
        ssize_t n = net_read_raw(c, &ch, 1, err, err_sz);
        if (n <= 0) {
            if (n == 0) set_err(err, err_sz, "unexpected EOF in chunked body");
            return -1;
        }
        if (ch == '\n') {
            if (len > 0 && line[len - 1U] == '\r') len--;
            line[len] = '\0';
            return 0;
        }
        line[len++] = (char)ch;
    }
    set_err(err, err_sz, "chunked line too long");
    return -1;
}

static int net_read_chunked_to_sink(net_conn_t *c, fetch_sink_t *sink,
                                    char *err, size_t err_sz)
{
    char line[128];
    uint8_t buf[PABL_HTTP_IO_CHUNK];

    for (;;) {
        if (net_read_line(c, line, sizeof(line), err, err_sz) != 0) return -1;
        char *semi = strchr(line, ';');
        if (semi) *semi = '\0';
        char *t = trim_ascii(line);
        if (!t[0]) {
            set_err(err, err_sz, "malformed chunk size line");
            return -1;
        }
        char *endp = NULL;
        errno = 0;
        unsigned long long csz = strtoull(t, &endp, 16);
        if (errno != 0 || endp == t || *endp != '\0') {
            set_err(err, err_sz, "invalid chunk size '%s'", t);
            return -1;
        }
        if (csz == 0) {
            /* Drain optional trailers until empty line */
            while (net_read_line(c, line, sizeof(line), err, err_sz) == 0) {
                if (line[0] == '\0') break;
            }
            return 0;
        }
        uint64_t rem = (uint64_t)csz;
        while (rem > 0) {
            size_t want = rem > sizeof(buf) ? sizeof(buf) : (size_t)rem;
            ssize_t n = net_read_raw(c, buf, want, err, err_sz);
            if (n <= 0) {
                if (n == 0) set_err(err, err_sz, "unexpected EOF inside HTTP chunk");
                return -1;
            }
            if (sink_write(sink, buf, (size_t)n, err, err_sz) != 0) return -1;
            rem -= (uint64_t)n;
        }
        if (net_read_line(c, line, sizeof(line), err, err_sz) != 0) return -1;
        if (line[0] != '\0') {
            set_err(err, err_sz, "missing CRLF after HTTP chunk");
            return -1;
        }
    }
}

static int parse_http_headers(char *hdr_buf, int *out_status,
                              char *out_location, size_t loc_sz,
                              int *out_chunked, int *out_has_cl,
                              uint64_t *out_cl, char *err, size_t err_sz)
{
    *out_status = 0;
    *out_chunked = 0;
    *out_has_cl = 0;
    *out_cl = 0;
    if (out_location && loc_sz > 0) out_location[0] = '\0';

    char *line = hdr_buf;
    char *nl = strchr(line, '\n');
    if (nl) *nl = '\0';
    size_t slen = strlen(line);
    if (slen > 0 && line[slen - 1U] == '\r') line[slen - 1U] = '\0';

    if (strncmp(line, "HTTP/1.", 7) != 0) {
        set_err(err, err_sz, "invalid HTTP status line: %.64s", line);
        return -1;
    }
    const char *sp = strchr(line, ' ');
    if (!sp) {
        set_err(err, err_sz, "malformed HTTP status line");
        return -1;
    }
    while (*sp == ' ') sp++;
    int status = atoi(sp);
    if (status < 100 || status > 599) {
        set_err(err, err_sz, "invalid HTTP status code: %d", status);
        return -1;
    }
    *out_status = status;

    while (nl) {
        line = nl + 1;
        nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        size_t llen = strlen(line);
        if (llen > 0 && line[llen - 1U] == '\r') line[llen - 1U] = '\0';
        if (!line[0]) continue;

        char *colon = strchr(line, ':');
        if (!colon) continue;
        *colon = '\0';
        char *key = trim_ascii(line);
        char *val = trim_ascii(colon + 1);

        if (strcasecmp(key, "Location") == 0 && out_location && loc_sz > 0) {
            snprintf(out_location, loc_sz, "%s", val);
        } else if (strcasecmp(key, "Transfer-Encoding") == 0) {
            if (strcasestr(val, "chunked") != NULL) {
                *out_chunked = 1;
            }
        } else if (strcasecmp(key, "Content-Length") == 0) {
            char *endp = NULL;
            errno = 0;
            unsigned long long cl = strtoull(val, &endp, 10);
            if (errno == 0 && endp != val && *endp == '\0') {
                *out_has_cl = 1;
                *out_cl = (uint64_t)cl;
            }
        }
    }
    return 0;
}

static void *create_ssl_ctx(const pabl_http_fetch_opts_t *opts, char *err, size_t err_sz)
{
    if (ensure_tls_api(err, err_sz) != 0) return NULL;
    const void *meth = g_tls.TLS_client_method();
    if (!meth) {
        set_err(err, err_sz, "TLS_client_method returned NULL");
        return NULL;
    }
    void *ctx = g_tls.SSL_CTX_new(meth);
    if (!ctx) {
        char sbuf[160];
        format_ssl_err(sbuf, sizeof(sbuf));
        set_err(err, err_sz, "SSL_CTX_new failed%s%s", sbuf[0] ? ": " : "", sbuf);
        return NULL;
    }
    g_tls.SSL_CTX_set_verify(ctx, 1 /* SSL_VERIFY_PEER */, NULL);

    int loaded_ca = 0;
    if (opts->ca_file && opts->ca_file[0]) {
        if (g_tls.SSL_CTX_load_verify_locations(ctx, opts->ca_file, NULL) != 1) {
            g_tls.SSL_CTX_free(ctx);
            set_err(err, err_sz, "failed to load CA file: %s", opts->ca_file);
            return NULL;
        }
        loaded_ca = 1;
    } else if (opts->ca_dir && opts->ca_dir[0]) {
        if (g_tls.SSL_CTX_load_verify_locations(ctx, NULL, opts->ca_dir) != 1) {
            g_tls.SSL_CTX_free(ctx);
            set_err(err, err_sz, "failed to load CA directory: %s", opts->ca_dir);
            return NULL;
        }
        loaded_ca = 1;
    } else {
#ifdef __ANDROID__
        static const char *const ca_dirs[] = {
            "/apex/com.android.conscrypt/cacerts",
            "/system/etc/security/cacerts",
            "/data/misc/user/0/cacerts-added",
        };
        for (size_t i = 0; i < sizeof(ca_dirs) / sizeof(ca_dirs[0]); i++) {
            struct stat st;
            if (stat(ca_dirs[i], &st) == 0 && S_ISDIR(st.st_mode)) {
                if (g_tls.SSL_CTX_load_verify_locations(ctx, NULL, ca_dirs[i]) == 1) {
                    loaded_ca = 1;
                }
            }
        }
#endif
        if (!loaded_ca && g_tls.SSL_CTX_set_default_verify_paths) {
            if (g_tls.SSL_CTX_set_default_verify_paths(ctx) == 1) {
                loaded_ca = 1;
            }
        }
    }

    if (!loaded_ca) {
        g_tls.SSL_CTX_free(ctx);
        set_err(err, err_sz, "no usable system CA certificate store found");
        return NULL;
    }
    return ctx;
}

static void *tls_handshake(void *ctx, int fd, const char *host, int64_t deadline_ms,
                           char *err, size_t err_sz)
{
    void *ssl = g_tls.SSL_new(ctx);
    if (!ssl) {
        set_err(err, err_sz, "SSL_new failed");
        return NULL;
    }

    int is_ip = is_ip_literal(host);
    if (!is_ip) {
        if (g_tls.SSL_set_tlsext_host_name) {
            (void)g_tls.SSL_set_tlsext_host_name(ssl, host);
        } else if (g_tls.SSL_ctrl) {
            /* SSL_CTRL_SET_TLSEXT_HOSTNAME = 55 */
            (void)g_tls.SSL_ctrl(ssl, 55, 0, (void *)host);
        }
    }

    int verify_set = 0;
    if (g_tls.SSL_get0_param) {
        void *param = g_tls.SSL_get0_param(ssl);
        if (param) {
            if (is_ip && g_tls.X509_VERIFY_PARAM_set1_ip_asc) {
                if (g_tls.X509_VERIFY_PARAM_set1_ip_asc(param, host) == 1) {
                    verify_set = 1;
                }
            } else if (!is_ip && g_tls.X509_VERIFY_PARAM_set1_host) {
                if (g_tls.X509_VERIFY_PARAM_set1_host(param, host, strlen(host)) == 1) {
                    verify_set = 1;
                }
            }
        }
    }
    if (!verify_set && !is_ip && g_tls.SSL_set1_host) {
        if (g_tls.SSL_set1_host(ssl, host) == 1) {
            verify_set = 1;
        }
    }
    if (!verify_set) {
        g_tls.SSL_free(ssl);
        set_err(err, err_sz, "TLS library does not support hostname/IP verification");
        return NULL;
    }

    if (g_tls.SSL_set_fd(ssl, fd) != 1) {
        g_tls.SSL_free(ssl);
        set_err(err, err_sz, "SSL_set_fd failed");
        return NULL;
    }

    apply_sock_timeout(fd, deadline_ms);
    int rc = g_tls.SSL_connect(ssl);
    if (rc != 1) {
        long vres = g_tls.SSL_get_verify_result(ssl);
        char sbuf[160];
        format_ssl_err(sbuf, sizeof(sbuf));
        g_tls.SSL_free(ssl);
        if (vres != 0) {
            set_err(err, err_sz, "TLS certificate verification failed (code %ld)%s%s",
                    vres, sbuf[0] ? ": " : "", sbuf);
        } else {
            set_err(err, err_sz, "TLS handshake failed%s%s", sbuf[0] ? ": " : "", sbuf);
        }
        return NULL;
    }

    long vres = g_tls.SSL_get_verify_result(ssl);
    if (vres != 0) {
        g_tls.SSL_free(ssl);
        set_err(err, err_sz, "TLS certificate verify result error (code %ld)", vres);
        return NULL;
    }
    return ssl;
}

static int fetch_via_native(const pabl_http_fetch_opts_t *opts,
                            pabl_http_fetch_result_t *res,
                            char *err, size_t err_sz)
{
    int timeout_sec = opts->timeout_sec > 0 ? opts->timeout_sec : PABL_HTTP_DEF_TIMEOUT;
    int64_t deadline_ms = mono_now_ms() + (int64_t)timeout_sec * 1000LL;
    void *ssl_ctx = NULL;

    char cur_url[PABL_HTTP_MAX_URL_LEN];
    if (snprintf(cur_url, sizeof(cur_url), "%s", opts->url) >= (int)sizeof(cur_url)) {
        set_err(err, err_sz, "URL too long");
        return -1;
    }

    for (int hop = 0; hop <= PABL_HTTP_MAX_REDIRECTS; hop++) {
        parsed_url_t purl;
        if (parse_url(cur_url, &purl, err, err_sz) != 0) {
            if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
            return -1;
        }

        if (purl.is_https && !ssl_ctx) {
            ssl_ctx = create_ssl_ctx(opts, err, err_sz);
            if (!ssl_ctx) return -1;
        }

        char proxy_url[512] = {0};
        discover_proxy(purl.host, purl.is_https, proxy_url, sizeof(proxy_url), NULL);
        int use_proxy = 0;
        parsed_url_t proxy_parsed;
        if (proxy_url[0]) {
            char perr[128];
            if (parse_url(proxy_url, &proxy_parsed, perr, sizeof(perr)) == 0 && !proxy_parsed.is_https) {
                use_proxy = 1;
            }
        }

        const char *dial_host = use_proxy ? proxy_parsed.host : purl.host;
        const char *dial_port = use_proxy ? proxy_parsed.port_str : purl.port_str;
        int fd = connect_tcp(dial_host, dial_port, deadline_ms, err, err_sz);
        if (fd < 0) {
            if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
            return -1;
        }

        net_conn_t conn;
        memset(&conn, 0, sizeof(conn));
        conn.fd = fd;
        conn.deadline_ms = deadline_ms;

        if (use_proxy && purl.is_https) {
            char connect_req[512];
            int cn = snprintf(connect_req, sizeof(connect_req),
                              "CONNECT %s%s%s:%d HTTP/1.1\r\nHost: %s%s%s:%d\r\n\r\n",
                              purl.is_ipv6 ? "[" : "", purl.host, purl.is_ipv6 ? "]" : "", purl.port,
                              purl.is_ipv6 ? "[" : "", purl.host, purl.is_ipv6 ? "]" : "", purl.port);
            if (cn <= 0 || (size_t)cn >= sizeof(connect_req) ||
                net_write_all(&conn, connect_req, (size_t)cn, err, err_sz) != 0) {
                close(fd);
                if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
                return -1;
            }
            char *phdr = NULL;
            size_t phdr_len = 0;
            if (net_read_http_headers(&conn, &phdr, &phdr_len, err, err_sz) != 0) {
                close(fd);
                if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
                return -1;
            }
            int pstatus = 0, pchunk = 0, phas_cl = 0;
            uint64_t pcl = 0;
            int prc = parse_http_headers(phdr, &pstatus, NULL, 0, &pchunk, &phas_cl, &pcl, err, err_sz);
            free(phdr);
            if (prc != 0 || pstatus < 200 || pstatus >= 300) {
                set_err(err, err_sz, "HTTP proxy CONNECT failed (status %d)", pstatus);
                close(fd);
                if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
                return -1;
            }
            conn.pb_pos = 0;
            conn.pb_len = 0;
        }

        if (purl.is_https) {
            conn.ssl = tls_handshake(ssl_ctx, fd, purl.host, deadline_ms, err, err_sz);
            if (!conn.ssl) {
                close(fd);
                g_tls.SSL_CTX_free(ssl_ctx);
                return -1;
            }
        }

        char host_hdr[288];
        int def_port = purl.is_https ? 443 : 80;
        if (purl.port == def_port) {
            snprintf(host_hdr, sizeof(host_hdr), "%s%s%s",
                     purl.is_ipv6 ? "[" : "", purl.host, purl.is_ipv6 ? "]" : "");
        } else {
            snprintf(host_hdr, sizeof(host_hdr), "%s%s%s:%d",
                     purl.is_ipv6 ? "[" : "", purl.host, purl.is_ipv6 ? "]" : "", purl.port);
        }

        char req[PABL_HTTP_MAX_URL_LEN + 512];
        const char *req_target = (use_proxy && !purl.is_https) ? cur_url : purl.target;
        int rn = snprintf(req, sizeof(req),
                          "GET %s HTTP/1.1\r\n"
                          "Host: %s\r\n"
                          "User-Agent: pabld-fetch/1.0\r\n"
                          "Accept: */*\r\n"
                          "Accept-Encoding: identity\r\n"
                          "Cache-Control: no-cache\r\n"
                          "Connection: close\r\n\r\n",
                          req_target, host_hdr);
        if (rn <= 0 || (size_t)rn >= sizeof(req) ||
            net_write_all(&conn, req, (size_t)rn, err, err_sz) != 0) {
            if (conn.ssl) { g_tls.SSL_shutdown(conn.ssl); g_tls.SSL_free(conn.ssl); }
            close(fd);
            if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
            return -1;
        }

        char *hdr_buf = NULL;
        size_t hdr_len = 0;
        if (net_read_http_headers(&conn, &hdr_buf, &hdr_len, err, err_sz) != 0) {
            if (conn.ssl) { g_tls.SSL_shutdown(conn.ssl); g_tls.SSL_free(conn.ssl); }
            close(fd);
            if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
            return -1;
        }

        int status = 0, is_chunked = 0, has_cl = 0;
        uint64_t content_len = 0;
        char location[PABL_HTTP_MAX_URL_LEN];
        int hrc = parse_http_headers(hdr_buf, &status, location, sizeof(location),
                                     &is_chunked, &has_cl, &content_len, err, err_sz);
        free(hdr_buf);
        if (hrc != 0) {
            if (conn.ssl) { g_tls.SSL_shutdown(conn.ssl); g_tls.SSL_free(conn.ssl); }
            close(fd);
            if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
            return -1;
        }

        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            if (conn.ssl) { g_tls.SSL_shutdown(conn.ssl); g_tls.SSL_free(conn.ssl); }
            close(fd);
            if (hop >= PABL_HTTP_MAX_REDIRECTS) {
                if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
                set_err(err, err_sz, "too many HTTP redirects (> %d)", PABL_HTTP_MAX_REDIRECTS);
                return -1;
            }
            char next_url[PABL_HTTP_MAX_URL_LEN];
            if (resolve_redirect_url(cur_url, &purl, location, next_url, sizeof(next_url),
                                     err, err_sz) != 0) {
                if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
                return -1;
            }
            snprintf(cur_url, sizeof(cur_url), "%s", next_url);
            continue;
        }

        if (status != 200) {
            if (conn.ssl) { g_tls.SSL_shutdown(conn.ssl); g_tls.SSL_free(conn.ssl); }
            close(fd);
            if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
            set_err(err, err_sz, "HTTP %d", status);
            return -1;
        }

        if (has_cl && opts->max_size > 0 && content_len > opts->max_size) {
            if (conn.ssl) { g_tls.SSL_shutdown(conn.ssl); g_tls.SSL_free(conn.ssl); }
            close(fd);
            if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
            set_err(err, err_sz, "Content-Length (%llu B) exceeds max allowed size (%llu B)",
                    (unsigned long long)content_len, (unsigned long long)opts->max_size);
            return -1;
        }

        fetch_sink_t sink;
        if (sink_open(&sink, opts, err, err_sz) != 0) {
            if (conn.ssl) { g_tls.SSL_shutdown(conn.ssl); g_tls.SSL_free(conn.ssl); }
            close(fd);
            if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
            return -1;
        }

        int body_rc = 0;
        if (is_chunked) {
            body_rc = net_read_chunked_to_sink(&conn, &sink, err, err_sz);
        } else {
            uint8_t buf[PABL_HTTP_IO_CHUNK];
            uint64_t got = 0;
            while (!has_cl || got < content_len) {
                size_t want = sizeof(buf);
                if (has_cl && (content_len - got) < want) {
                    want = (size_t)(content_len - got);
                }
                ssize_t n = net_read_raw(&conn, buf, want, err, err_sz);
                if (n < 0) {
                    body_rc = -1;
                    break;
                }
                if (n == 0) {
                    if (has_cl && got < content_len) {
                        set_err(err, err_sz, "truncated HTTP body (%llu / %llu B)",
                                (unsigned long long)got, (unsigned long long)content_len);
                        body_rc = -1;
                    }
                    break;
                }
                if (sink_write(&sink, buf, (size_t)n, err, err_sz) != 0) {
                    body_rc = -1;
                    break;
                }
                got += (uint64_t)n;
            }
        }

        if (conn.ssl) { g_tls.SSL_shutdown(conn.ssl); g_tls.SSL_free(conn.ssl); }
        close(fd);
        if (ssl_ctx) {
            g_tls.SSL_CTX_free(ssl_ctx);
            ssl_ctx = NULL;
        }

        if (body_rc != 0) {
            sink_abort(&sink);
            return -1;
        }
        return sink_commit(&sink, res, "native", err, err_sz);
    }

    if (ssl_ctx) g_tls.SSL_CTX_free(ssl_ctx);
    set_err(err, err_sz, "too many HTTP redirects");
    return -1;
}

/* ==================== Public entry point ==================== */

int pabl_http_fetch_url(const pabl_http_fetch_opts_t *opts,
                        pabl_http_fetch_result_t *res,
                        char *err,
                        size_t err_sz)
{
    if (!opts || !res || !opts->url) {
        set_err(err, err_sz, "invalid fetch arguments");
        return -1;
    }
    memset(res, 0, sizeof(*res));
    if (err && err_sz > 0) err[0] = '\0';

    (void)signal(SIGPIPE, SIG_IGN);

    parsed_url_t purl;
    if (parse_url(opts->url, &purl, err, err_sz) != 0) {
        return -1;
    }

    if (!opts->disable_curl) {
        char curl_err[512] = {0};
        int crc = fetch_via_curl(opts, &purl, res, curl_err, sizeof(curl_err));
        if (crc == 0) {
            return 0;
        }
        if (crc == 1) {
            set_err(err, err_sz, "%s", curl_err[0] ? curl_err : "curl download failed");
            return -1;
        }
        /* crc == 2: fallback to native engine */
        char nat_err[512] = {0};
        if (fetch_via_native(opts, res, nat_err, sizeof(nat_err)) == 0) {
            return 0;
        }
        set_err(err, err_sz, "%s (fallback after: %s)",
                nat_err[0] ? nat_err : "native download failed",
                curl_err[0] ? curl_err : "curl unavailable");
        return -1;
    }

    return fetch_via_native(opts, res, err, err_sz);
}
