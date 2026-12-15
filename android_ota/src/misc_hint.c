#define _GNU_SOURCE
#include "common.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int pread_full(int fd, void *buf, size_t len, uint64_t off)
{
    uint8_t *p = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(fd, p + done, len - done, (off_t)(off + done));
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) {
            errno = EIO;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

static int pwrite_full(int fd, const void *buf, size_t len, uint64_t off)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pwrite(fd, p + done, len - done, (off_t)(off + done));
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) {
            errno = EIO;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

int pabl_validate_ver_name(const char *s, int allow_empty)
{
    if (!s) return -1;
    size_t len = strlen(s);
    if (len == 0) {
        return allow_empty ? 0 : -1;
    }
    if (len >= 32) {
        return -1;
    }
    for (size_t i = 0; i < len; i++) {
        uint8_t c = (uint8_t)s[i];
        if (c < 0x20U || c > 0x7EU || c == '"' || c == '\\') {
            return -1;
        }
    }
    return 0;
}

void pabl_sanitize_ver_name(char *s, size_t sz)
{
    if (!s || sz == 0) return;
    for (size_t i = 0; i < sz - 1; i++) {
        uint8_t c = (uint8_t)s[i];
        if (c == 0U) break;
        if (c < 0x20U || c > 0x7EU) {
            s[i] = '\0';
            break;
        }
    }
    s[sz - 1] = '\0';
}

int pabl_read_update_hint_fd(int fd, pabl_update_hint_t *out_hint, int *out_state,
                             char *err, size_t err_sz)
{
    if (out_state) *out_state = PABL_HINT_STATE_EMPTY;
    if (out_hint) memset(out_hint, 0, sizeof(*out_hint));
    if (fd < 0) {
        if (err && err_sz) snprintf(err, err_sz, "invalid fd");
        return -1;
    }

    uint8_t blk[PABL_UPD_MISC_BLOCK_SIZE];
    if (pread_full(fd, blk, sizeof(blk), PABL_UPD_MISC_OFFSET) != 0) {
        if (err && err_sz) {
            snprintf(err, err_sz, "pread misc+0x%llx failed: %s",
                     (unsigned long long)PABL_UPD_MISC_OFFSET, strerror(errno));
        }
        return -1;
    }

    pabl_update_hint_t h;
    memcpy(&h, blk, sizeof(h));

    if (h.magic != PABL_UPD_MISC_MAGIC) {
        if (out_state) *out_state = PABL_HINT_STATE_EMPTY;
        return 0;
    }

    if (h.struct_version != PABL_UPD_MISC_VERSION) {
        if (out_state) *out_state = PABL_HINT_STATE_CORRUPT;
        if (err && err_sz) {
            snprintf(err, err_sz, "unsupported hint version %u", h.struct_version);
        }
        return 0;
    }

    uint32_t calc_crc = pabl_crc32_update(0U, &h, offsetof(pabl_update_hint_t, crc32));
    if (calc_crc != h.crc32) {
        if (out_state) *out_state = PABL_HINT_STATE_CORRUPT;
        if (err && err_sz) {
            snprintf(err, err_sz, "hint CRC mismatch (got 0x%08x, expected 0x%08x)",
                     calc_crc, h.crc32);
        }
        return 0;
    }

    pabl_sanitize_ver_name(h.latest_pabl_ver_name, sizeof(h.latest_pabl_ver_name));
    pabl_sanitize_ver_name(h.latest_mod_ver_name, sizeof(h.latest_mod_ver_name));

    if (out_hint) *out_hint = h;
    if (out_state) *out_state = PABL_HINT_STATE_VALID;
    return 0;
}

int pabl_write_update_hint_fd(int fd, const pabl_update_hint_t *hint_in,
                              char *err, size_t err_sz)
{
    if (fd < 0 || !hint_in) {
        if (err && err_sz) snprintf(err, err_sz, "invalid argument");
        return -1;
    }
    if (pabl_validate_ver_name(hint_in->latest_pabl_ver_name, 1) != 0 ||
        pabl_validate_ver_name(hint_in->latest_mod_ver_name, 1) != 0) {
        if (err && err_sz) snprintf(err, err_sz, "invalid version name string");
        return -1;
    }

    uint8_t blk[PABL_UPD_MISC_BLOCK_SIZE];
    if (pread_full(fd, blk, sizeof(blk), PABL_UPD_MISC_OFFSET) != 0) {
        if (err && err_sz) {
            snprintf(err, err_sz, "pread misc+0x%llx failed: %s",
                     (unsigned long long)PABL_UPD_MISC_OFFSET, strerror(errno));
        }
        return -1;
    }

    pabl_update_hint_t h;
    memset(&h, 0, sizeof(h));
    h.magic = PABL_UPD_MISC_MAGIC;
    h.struct_version = PABL_UPD_MISC_VERSION;
    h.flags = hint_in->flags;
    h.latest_pabl_ver_code = hint_in->latest_pabl_ver_code;
    h.dismissed_ver_code = hint_in->dismissed_ver_code;
    h.latest_mod_ver_code = hint_in->latest_mod_ver_code;
    h.checked_unix_time = hint_in->checked_unix_time;
    snprintf(h.latest_pabl_ver_name, sizeof(h.latest_pabl_ver_name), "%s",
             hint_in->latest_pabl_ver_name);
    snprintf(h.latest_mod_ver_name, sizeof(h.latest_mod_ver_name), "%s",
             hint_in->latest_mod_ver_name);
    h.crc32 = pabl_crc32_update(0U, &h, offsetof(pabl_update_hint_t, crc32));

    memcpy(blk, &h, sizeof(h));
    if (pwrite_full(fd, blk, sizeof(blk), PABL_UPD_MISC_OFFSET) != 0) {
        if (err && err_sz) {
            snprintf(err, err_sz, "pwrite misc+0x%llx failed: %s",
                     (unsigned long long)PABL_UPD_MISC_OFFSET, strerror(errno));
        }
        return -1;
    }
    if (fsync(fd) != 0) {
        if (err && err_sz) {
            snprintf(err, err_sz, "fsync misc failed: %s", strerror(errno));
        }
        return -1;
    }

    pabl_update_hint_t verify;
    int state = PABL_HINT_STATE_EMPTY;
    if (pabl_read_update_hint_fd(fd, &verify, &state, err, err_sz) != 0 ||
        state != PABL_HINT_STATE_VALID ||
        memcmp(&verify, &h, sizeof(h)) != 0) {
        if (err && err_sz && err[0] == '\0') {
            snprintf(err, err_sz, "read-back verification mismatch");
        }
        return -1;
    }
    return 0;
}

int pabl_clear_update_hint_fd(int fd, char *err, size_t err_sz)
{
    if (fd < 0) {
        if (err && err_sz) snprintf(err, err_sz, "invalid fd");
        return -1;
    }

    uint8_t blk[PABL_UPD_MISC_BLOCK_SIZE];
    if (pread_full(fd, blk, sizeof(blk), PABL_UPD_MISC_OFFSET) != 0) {
        if (err && err_sz) {
            snprintf(err, err_sz, "pread misc+0x%llx failed: %s",
                     (unsigned long long)PABL_UPD_MISC_OFFSET, strerror(errno));
        }
        return -1;
    }

    memset(blk, 0, sizeof(pabl_update_hint_t));
    if (pwrite_full(fd, blk, sizeof(blk), PABL_UPD_MISC_OFFSET) != 0) {
        if (err && err_sz) {
            snprintf(err, err_sz, "pwrite misc+0x%llx failed: %s",
                     (unsigned long long)PABL_UPD_MISC_OFFSET, strerror(errno));
        }
        return -1;
    }
    if (fsync(fd) != 0) {
        if (err && err_sz) {
            snprintf(err, err_sz, "fsync misc failed: %s", strerror(errno));
        }
        return -1;
    }

    pabl_update_hint_t verify;
    int state = PABL_HINT_STATE_CORRUPT;
    if (pabl_read_update_hint_fd(fd, &verify, &state, err, err_sz) != 0 ||
        state != PABL_HINT_STATE_EMPTY) {
        if (err && err_sz && err[0] == '\0') {
            snprintf(err, err_sz, "clear verification failed");
        }
        return -1;
    }
    return 0;
}
