#define _GNU_SOURCE
#include "common.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(cond)                                                               \
    do {                                                                          \
        if (!(cond)) {                                                            \
            fprintf(stderr, "FAIL at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
            return 1;                                                             \
        }                                                                         \
    } while (0)

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void put_le64(uint8_t *p, uint64_t v)
{
    for (int i = 0; i < 8; i++) {
        p[i] = (uint8_t)((v >> (i * 8)) & 0xFFU);
    }
}

static int pwrite_all(int fd, const void *buf, size_t len, uint64_t off)
{
    size_t done = 0;
    while (done < len) {
        ssize_t n = pwrite(fd, (const uint8_t *)buf + done, len - done, (off_t)(off + done));
        if (n <= 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static int init_sparse_disk(const char *path, uint64_t total_bytes)
{
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return -1;
    if (ftruncate(fd, (off_t)total_bytes) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static int write_gpt_header(int fd, uint64_t first_usable, uint64_t last_usable,
                            uint64_t part_entry_lba, uint32_t num_entries, uint32_t entry_size)
{
    uint8_t hdr[PABL_SECTOR_SIZE];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "EFI PART", 8);
    put_le32(hdr + 8, 0x00010000U);
    put_le32(hdr + 12, 92U);
    put_le64(hdr + 24, 1ULL);
    put_le64(hdr + 40, first_usable);
    put_le64(hdr + 48, last_usable);
    put_le64(hdr + 72, part_entry_lba);
    put_le32(hdr + 80, num_entries);
    put_le32(hdr + 84, entry_size);
    return pwrite_all(fd, hdr, sizeof(hdr), PABL_SECTOR_SIZE);
}

static int write_gpt_entry(int fd, uint64_t part_entry_lba, uint32_t entry_size,
                           uint32_t idx, const char *name,
                           uint64_t first_lba, uint64_t last_lba)
{
    uint8_t ent[128];
    memset(ent, 0, sizeof(ent));
    /* Non-zero type GUID */
    ent[0] = 0xAA;
    ent[1] = 0x55;
    ent[16] = (uint8_t)(idx + 1U);
    put_le64(ent + 32, first_lba);
    put_le64(ent + 40, last_lba);
    for (size_t i = 0; i < 36 && name[i] != '\0'; i++) {
        ent[56 + i * 2] = (uint8_t)name[i];
        ent[56 + i * 2 + 1] = 0;
    }
    return pwrite_all(fd, ent, sizeof(ent),
                      part_entry_lba * PABL_SECTOR_SIZE + (uint64_t)idx * entry_size);
}

int main(void)
{
    char disk[16];
    CHECK(pabl_extract_sd_parent_name("sde42", disk, sizeof(disk)) == 0);
    CHECK(strcmp(disk, "sde") == 0);
    CHECK(pabl_extract_sd_parent_name("sdf14", disk, sizeof(disk)) == 0);
    CHECK(strcmp(disk, "sdf") == 0);
    CHECK(pabl_extract_sd_parent_name("sdaa99", disk, sizeof(disk)) == 0);
    CHECK(strcmp(disk, "sdaa") == 0);
    CHECK(pabl_extract_sd_parent_name("sde", disk, sizeof(disk)) != 0);
    CHECK(pabl_extract_sd_parent_name("mmcblk0p1", disk, sizeof(disk)) != 0);
    CHECK(pabl_extract_sd_parent_name("", disk, sizeof(disk)) != 0);
    CHECK(pabl_extract_sd_parent_name("sde42", disk, 3) != 0);

    const char *tmp_path = "/tmp/pabl_test_lun4_gpt.bin";
    const uint64_t size_4g = 1048576ULL * PABL_SECTOR_SIZE;
    const uint64_t size_32m = 8192ULL * PABL_SECTOR_SIZE;
    char err[256] = {0};
    uint64_t got_sz = 0;

    /* 1. Valid 3-hole 4 GiB sparse LUN4 GPT -> PASS */
    int fd = init_sparse_disk(tmp_path, size_4g);
    CHECK(fd >= 0);
    CHECK(write_gpt_header(fd, 6ULL, 1048570ULL, 2ULL, 128U, 128U) == 0);
    CHECK(write_gpt_entry(fd, 2ULL, 128U, 0U, "boot_a", 100ULL, 200ULL) == 0);
    CHECK(write_gpt_entry(fd, 2ULL, 128U, 1U, "vbmeta_b", 138000ULL, 138015ULL) == 0);
    CHECK(pabl_validate_lun4_gpt_fd(fd, tmp_path, &got_sz, err, sizeof(err)) == 0);
    CHECK(got_sz == size_4g);
    close(fd);

    /* 2. Small 32 MiB LUN (simulating sde drifted onto LUN3/5) -> FAIL */
    fd = init_sparse_disk(tmp_path, size_32m);
    CHECK(fd >= 0);
    CHECK(write_gpt_header(fd, 6ULL, 8186ULL, 2ULL, 128U, 128U) == 0);
    CHECK(pabl_validate_lun4_gpt_fd(fd, tmp_path, &got_sz, err, sizeof(err)) != 0);
    close(fd);

    /* 3. Non-GPT / zeroed 4 GiB disk -> FAIL */
    fd = init_sparse_disk(tmp_path, size_4g);
    CHECK(fd >= 0);
    CHECK(pabl_validate_lun4_gpt_fd(fd, tmp_path, &got_sz, err, sizeof(err)) != 0);
    close(fd);

    /* 4. 4 GiB disk where super overlaps vbmeta_a hole (LBA 137946) -> FAIL */
    fd = init_sparse_disk(tmp_path, size_4g);
    CHECK(fd >= 0);
    CHECK(write_gpt_header(fd, 6ULL, 1048570ULL, 2ULL, 128U, 128U) == 0);
    CHECK(write_gpt_entry(fd, 2ULL, 128U, 0U, "super", 1000ULL, 500000ULL) == 0);
    CHECK(pabl_validate_lun4_gpt_fd(fd, tmp_path, &got_sz, err, sizeof(err)) != 0);
    close(fd);

    /* 5. Stock 4 GiB LUN4 GPT where hole partitions exist at exact LBAs -> PASS */
    fd = init_sparse_disk(tmp_path, size_4g);
    CHECK(fd >= 0);
    CHECK(write_gpt_header(fd, 6ULL, 1048570ULL, 2ULL, 128U, 128U) == 0);
    CHECK(write_gpt_entry(fd, 2ULL, 128U, 14U, "vbmeta_a", 137946ULL, 137961ULL) == 0);
    CHECK(write_gpt_entry(fd, 2ULL, 128U, 29U, "pvmfw_a", 217754ULL, 218009ULL) == 0);
    CHECK(write_gpt_entry(fd, 2ULL, 128U, 62U, "pvmfw_b", 428308ULL, 428563ULL) == 0);
    CHECK(pabl_validate_lun4_gpt_fd(fd, tmp_path, &got_sz, err, sizeof(err)) == 0);
    close(fd);

    /* 6. Shifted vbmeta_a entry (same name, wrong LBA range overlapping hole) -> FAIL */
    fd = init_sparse_disk(tmp_path, size_4g);
    CHECK(fd >= 0);
    CHECK(write_gpt_header(fd, 6ULL, 1048570ULL, 2ULL, 128U, 128U) == 0);
    CHECK(write_gpt_entry(fd, 2ULL, 128U, 14U, "vbmeta_a", 137940ULL, 137955ULL) == 0);
    CHECK(pabl_validate_lun4_gpt_fd(fd, tmp_path, &got_sz, err, sizeof(err)) != 0);
    close(fd);

    unlink(tmp_path);
    printf("test_lun4_gpt: ALL PASSED\n");
    return 0;
}
