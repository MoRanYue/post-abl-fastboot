#define _GNU_SOURCE
#include "common.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    const char *tmp_path = "/tmp/pabl_test_misc_hint.bin";
    uint8_t orig[65536];
    for (size_t i = 0; i < sizeof(orig); i++) {
        orig[i] = (uint8_t)((i * 37U + 13U) & 0xFFU);
    }
    /* Plant sentinel signatures at 0x0000 (BCB), 0x1000 (PABL cfg), 0x8000 (VAB) */
    memcpy(orig + 0x0000, "bootonce-bootloader", 19);
    memcpy(orig + 0x1000, "PABL_SENTINEL_1000", 18);
    memcpy(orig + 0x8000, "VAB_SENTINEL_8000", 17);

    int fd = open(tmp_path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    assert(fd >= 0);
    assert(write(fd, orig, sizeof(orig)) == (ssize_t)sizeof(orig));
    fsync(fd);

    char err[256] = {0};
    pabl_update_hint_t out;
    int state = -99;

    /* 1. Uninitialized region (magic != PABU) -> EMPTY */
    assert(pabl_read_update_hint_fd(fd, &out, &state, err, sizeof(err)) == 0);
    assert(state == PABL_HINT_STATE_EMPTY);

    /* 2. Write hint and verify round-trip */
    pabl_update_hint_t in;
    memset(&in, 0, sizeof(in));
    in.flags = PABL_UPD_FLAG_ENABLED | PABL_UPD_FLAG_MODULE_UPD;
    in.latest_pabl_ver_code = 123U;
    in.dismissed_ver_code = 0U;
    in.latest_mod_ver_code = 124U;
    in.checked_unix_time = 1797350400U;
    snprintf(in.latest_pabl_ver_name, sizeof(in.latest_pabl_ver_name), "v0.4.0-rc1");
    snprintf(in.latest_mod_ver_name, sizeof(in.latest_mod_ver_name), "v0.4.0");
    assert(pabl_write_update_hint_fd(fd, &in, err, sizeof(err)) == 0);

    assert(pabl_read_update_hint_fd(fd, &out, &state, err, sizeof(err)) == 0);
    assert(state == PABL_HINT_STATE_VALID);
    assert(out.magic == PABL_UPD_MISC_MAGIC);
    assert(out.struct_version == PABL_UPD_MISC_VERSION);
    assert(out.flags == in.flags);
    assert(out.latest_pabl_ver_code == 123U);
    assert(out.dismissed_ver_code == 0U);
    assert(out.latest_mod_ver_code == 124U);
    assert(out.checked_unix_time == 1797350400U);
    assert(strcmp(out.latest_pabl_ver_name, "v0.4.0-rc1") == 0);
    assert(strcmp(out.latest_mod_ver_name, "v0.4.0") == 0);

    /* 3. Update dismiss field */
    in.dismissed_ver_code = 123U;
    assert(pabl_write_update_hint_fd(fd, &in, err, sizeof(err)) == 0);
    assert(pabl_read_update_hint_fd(fd, &out, &state, err, sizeof(err)) == 0);
    assert(state == PABL_HINT_STATE_VALID);
    assert(out.dismissed_ver_code == 123U);

    /* 4. Reject invalid version name */
    pabl_update_hint_t bad = in;
    snprintf(bad.latest_pabl_ver_name, sizeof(bad.latest_pabl_ver_name), "v0.4.0\"bad");
    assert(pabl_write_update_hint_fd(fd, &bad, err, sizeof(err)) != 0);

    /* 5. Verify bytes outside [0x2000 .. 0x207F] are completely untouched */
    uint8_t cur[65536];
    assert(pread(fd, cur, sizeof(cur), 0) == (ssize_t)sizeof(cur));
    assert(memcmp(cur, orig, PABL_UPD_MISC_OFFSET) == 0);
    assert(memcmp(cur + PABL_UPD_MISC_OFFSET + sizeof(pabl_update_hint_t),
                  orig + PABL_UPD_MISC_OFFSET + sizeof(pabl_update_hint_t),
                  sizeof(orig) - (PABL_UPD_MISC_OFFSET + sizeof(pabl_update_hint_t))) == 0);

    /* 6. Corrupt one byte inside hint -> CORRUPT */
    uint8_t byte_flip = cur[PABL_UPD_MISC_OFFSET + 12] ^ 0x01U;
    assert(pwrite(fd, &byte_flip, 1, PABL_UPD_MISC_OFFSET + 12) == 1);
    assert(pabl_read_update_hint_fd(fd, &out, &state, err, sizeof(err)) == 0);
    assert(state == PABL_HINT_STATE_CORRUPT);

    /* 7. Clear hint -> EMPTY and outside bytes still untouched */
    assert(pabl_clear_update_hint_fd(fd, err, sizeof(err)) == 0);
    assert(pabl_read_update_hint_fd(fd, &out, &state, err, sizeof(err)) == 0);
    assert(state == PABL_HINT_STATE_EMPTY);
    assert(pread(fd, cur, sizeof(cur), 0) == (ssize_t)sizeof(cur));
    assert(memcmp(cur, orig, PABL_UPD_MISC_OFFSET) == 0);
    assert(memcmp(cur + PABL_UPD_MISC_OFFSET + sizeof(pabl_update_hint_t),
                  orig + PABL_UPD_MISC_OFFSET + sizeof(pabl_update_hint_t),
                  sizeof(orig) - (PABL_UPD_MISC_OFFSET + sizeof(pabl_update_hint_t))) == 0);

    close(fd);
    unlink(tmp_path);
    printf("test_misc_hint: ALL PASSED\n");
    return 0;
}
