#ifndef PABL_HTTP_FETCH_H
#define PABL_HTTP_FETCH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *url;
    const char *out_path;        /* NULL for in-memory buffer mode (--stdout) */
    const char *expected_sha256; /* optional 64-hex SHA-256 checksum */
    uint64_t    min_size;
    uint64_t    max_size;
    int         timeout_sec;
    const char *ca_file;
    const char *ca_dir;
    int         disable_curl;
} pabl_http_fetch_opts_t;

typedef struct {
    uint64_t bytes;
    char     sha256_hex[65];
    char     engine[16]; /* "curl" or "native" */
    uint8_t *buf;        /* non-NULL when out_path == NULL; caller must free() */
} pabl_http_fetch_result_t;

int pabl_validate_http_url(const char *url, char *err, size_t err_sz);
int pabl_http_fetch_url(const pabl_http_fetch_opts_t *opts,
                        pabl_http_fetch_result_t *res,
                        char *err,
                        size_t err_sz);

#ifdef __cplusplus
}
#endif

#endif /* PABL_HTTP_FETCH_H */
