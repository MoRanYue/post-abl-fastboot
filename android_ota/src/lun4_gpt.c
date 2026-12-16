#define _GNU_SOURCE
#include "common.h"

#include <ctype.h>
#include <errno.h>
#include <linux/fs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

static uint32_t read_le32(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t read_le64(const uint8_t *p)
{
    return ((uint64_t)p[0]) |
           ((uint64_t)p[1] << 8) |
           ((uint64_t)p[2] << 16) |
           ((uint64_t)p[3] << 24) |
           ((uint64_t)p[4] << 32) |
           ((uint64_t)p[5] << 40) |
           ((uint64_t)p[6] << 48) |
           ((uint64_t)p[7] << 56);
}

static int pread_full(int fd, void *buf, size_t len, uint64_t off)
{
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(fd, (uint8_t *)buf + done, len - done, (off_t)(off + done));
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) {
            errno = ENODATA;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

int pabl_extract_sd_parent_name(const char *part_base, char *out_disk, size_t out_sz)
{
    if (!part_base || !out_disk || out_sz == 0) {
        return -1;
    }
    if (part_base[0] != 's' || part_base[1] != 'd') {
        return -1;
    }
    size_t i = 2;
    while (part_base[i] >= 'a' && part_base[i] <= 'z') {
        i++;
    }
    if (i <= 2 || part_base[i] == '\0') {
        return -1;
    }
    size_t disk_len = i;
    while (part_base[i] != '\0') {
        if (!isdigit((unsigned char)part_base[i])) {
            return -1;
        }
        i++;
    }
    if (disk_len >= out_sz) {
        return -1;
    }
    memcpy(out_disk, part_base, disk_len);
    out_disk[disk_len] = '\0';
    return 0;
}

int pabl_validate_lun4_gpt_fd(int fd, const char *dev_path, uint64_t *out_disk_sz,
                              char *err, size_t err_sz)
{
    const char *label = (dev_path && dev_path[0]) ? dev_path : "<fd>";
    if (err && err_sz > 0) err[0] = '\0';

    struct stat st;
    if (fstat(fd, &st) != 0) {
        if (err && err_sz > 0) {
            snprintf(err, err_sz, "fstat %s failed: %s", label, strerror(errno));
        }
        return -1;
    }

    uint64_t disk_sz = 0;
    if (S_ISBLK(st.st_mode)) {
        uint64_t bsz = 0;
        if (ioctl(fd, BLKGETSIZE64, &bsz) != 0) {
            if (err && err_sz > 0) {
                snprintf(err, err_sz, "BLKGETSIZE64 %s failed: %s", label, strerror(errno));
            }
            return -1;
        }
        disk_sz = bsz;
    } else {
        disk_sz = (uint64_t)st.st_size;
    }

    if (disk_sz < 2ULL * PABL_SECTOR_SIZE) {
        if (err && err_sz > 0) {
            snprintf(err, err_sz, "disk %s too small (%llu B)", label, (unsigned long long)disk_sz);
        }
        return -1;
    }

    for (size_t i = 0; i < PABL_GPT_HOLE_COUNT; i++) {
        const pabl_gpt_hole_def_t *h = &PABL_GPT_HOLES[i];
        uint64_t end_lba = h->first_lba + h->num_lbas;
        uint64_t end_byte = end_lba * PABL_SECTOR_SIZE;
        if (disk_sz < end_byte) {
            if (err && err_sz > 0) {
                snprintf(err, err_sz,
                         "disk %s (%llu B) too small for GPT hole %s (requires >= %llu B)",
                         label, (unsigned long long)disk_sz, h->name, (unsigned long long)end_byte);
            }
            return -1;
        }
    }

    uint8_t hdr[92];
    if (pread_full(fd, hdr, sizeof(hdr), PABL_SECTOR_SIZE) != 0) {
        if (err && err_sz > 0) {
            snprintf(err, err_sz, "read GPT header on %s failed: %s",
                     label, (errno == ENODATA) ? "unexpected EOF" : strerror(errno));
        }
        return -1;
    }
    if (memcmp(hdr, "EFI PART", 8) != 0) {
        if (err && err_sz > 0) {
            snprintf(err, err_sz, "missing GPT header on %s", label);
        }
        return -1;
    }

    uint32_t hdr_size = read_le32(hdr + 12);
    uint64_t first_usable = read_le64(hdr + 40);
    uint64_t last_usable = read_le64(hdr + 48);
    uint64_t part_entry_lba = read_le64(hdr + 72);
    uint32_t num_entries = read_le32(hdr + 80);
    uint32_t entry_size = read_le32(hdr + 84);

    if (hdr_size < 92U || hdr_size > PABL_SECTOR_SIZE ||
        first_usable > last_usable ||
        num_entries < 1U || num_entries > 1024U ||
        entry_size < 128U || entry_size > 4096U) {
        if (err && err_sz > 0) {
            snprintf(err, err_sz,
                     "invalid GPT geometry on %s (hdr_sz=%u usable=%llu..%llu entries=%ux%u)",
                     label, hdr_size, (unsigned long long)first_usable,
                     (unsigned long long)last_usable, num_entries, entry_size);
        }
        return -1;
    }

    for (size_t i = 0; i < PABL_GPT_HOLE_COUNT; i++) {
        const pabl_gpt_hole_def_t *h = &PABL_GPT_HOLES[i];
        uint64_t h_first = h->first_lba;
        uint64_t h_last = h->first_lba + h->num_lbas - 1ULL;
        if (h_first < first_usable || h_last > last_usable) {
            if (err && err_sz > 0) {
                snprintf(err, err_sz,
                         "GPT hole %s (LBA %llu..%llu) outside usable range (%llu..%llu) on %s",
                         h->name, (unsigned long long)h_first, (unsigned long long)h_last,
                         (unsigned long long)first_usable, (unsigned long long)last_usable, label);
            }
            return -1;
        }
    }

    uint64_t arr_bytes = (uint64_t)num_entries * (uint64_t)entry_size;
    if (part_entry_lba > disk_sz / PABL_SECTOR_SIZE) {
        if (err && err_sz > 0) {
            snprintf(err, err_sz, "GPT entry table LBA %llu out of range on %s",
                     (unsigned long long)part_entry_lba, label);
        }
        return -1;
    }
    uint64_t arr_off = part_entry_lba * PABL_SECTOR_SIZE;
    if (arr_off > disk_sz || arr_bytes > disk_sz - arr_off) {
        if (err && err_sz > 0) {
            snprintf(err, err_sz, "GPT entry table (%llu B @ %llu) out of bounds on %s",
                     (unsigned long long)arr_bytes, (unsigned long long)arr_off, label);
        }
        return -1;
    }

    uint8_t *entries = malloc((size_t)arr_bytes);
    if (!entries) {
        if (err && err_sz > 0) {
            snprintf(err, err_sz, "oom allocating %llu B for GPT entries",
                     (unsigned long long)arr_bytes);
        }
        return -1;
    }
    if (pread_full(fd, entries, (size_t)arr_bytes, arr_off) != 0) {
        free(entries);
        if (err && err_sz > 0) {
            snprintf(err, err_sz, "read GPT entry table on %s failed: %s",
                     label, (errno == ENODATA) ? "unexpected EOF" : strerror(errno));
        }
        return -1;
    }

    for (uint32_t e = 0; e < num_entries; e++) {
        const uint8_t *ent = entries + (size_t)e * entry_size;
        int type_zero = 1;
        for (size_t k = 0; k < 16; k++) {
            if (ent[k] != 0) {
                type_zero = 0;
                break;
            }
        }
        if (type_zero) continue;

        uint64_t e_first = read_le64(ent + 32);
        uint64_t e_last = read_le64(ent + 40);
        if (e_last < e_first) continue;

        for (size_t i = 0; i < PABL_GPT_HOLE_COUNT; i++) {
            const pabl_gpt_hole_def_t *h = &PABL_GPT_HOLES[i];
            uint64_t h_first = h->first_lba;
            uint64_t h_last = h->first_lba + h->num_lbas - 1ULL;
            if (e_last < h_first || e_first > h_last) {
                continue;
            }

            char ename[37];
            size_t nlen = 0;
            for (size_t u = 0; u < 36; u++) {
                uint16_t ch = (uint16_t)ent[56 + u * 2] |
                              ((uint16_t)ent[56 + u * 2 + 1] << 8);
                if (ch == 0) break;
                ename[nlen++] = (ch < 0x80U) ? (char)ch : '?';
            }
            ename[nlen] = '\0';

            if (strcmp(ename, h->name) == 0 && e_first == h_first && e_last == h_last) {
                continue;
            }

            if (err && err_sz > 0) {
                snprintf(err, err_sz,
                         "GPT hole %s (LBA %llu..%llu) overlaps partition '%s' (LBA %llu..%llu) on %s",
                         h->name, (unsigned long long)h_first, (unsigned long long)h_last,
                         ename[0] ? ename : "<unnamed>",
                         (unsigned long long)e_first, (unsigned long long)e_last, label);
            }
            free(entries);
            return -1;
        }
    }

    free(entries);
    if (out_disk_sz) *out_disk_sz = disk_sz;
    return 0;
}
