#define _GNU_SOURCE
#include "common.h"

#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static void kmsg_log(const char *msg)
{
    int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    if (fd >= 0) {
        (void)write(fd, msg, strlen(msg));
        close(fd);
    }
}

static int request_prepare_ns(pid_t pid)
{
    for (int attempt = 0; attempt < 150; attempt++) {
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            return -1;
        }
        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", PABL_SOCK_PATH);

        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            char req[64];
            snprintf(req, sizeof(req), "PREPARE_NS %d\n", (int)pid);
            size_t len = strlen(req);
            if (write(fd, req, len) != (ssize_t)len) {
                close(fd);
                return -1;
            }
            char resp[256];
            ssize_t n = read(fd, resp, sizeof(resp) - 1);
            close(fd);
            if (n > 0) {
                resp[n] = '\0';
                if (strncmp(resp, "OK", 2) == 0) {
                    return 0;
                }
            }
            return -1;
        }
        close(fd);
        usleep(100000); /* 100ms, up to 15s */
    }
    return -1;
}

int main(int argc, char **argv)
{
    (void)argc;
    if (unshare(CLONE_NEWNS) != 0) {
        kmsg_log("pabl_ue_shim: unshare(CLONE_NEWNS) failed\n");
    } else if (mount(NULL, "/", NULL, MS_REC | MS_SLAVE, NULL) != 0) {
        kmsg_log("pabl_ue_shim: mount MS_SLAVE failed\n");
    } else if (request_prepare_ns(getpid()) == 0) {
        kmsg_log("pabl_ue_shim: private block namespace prepared\n");
    } else {
        kmsg_log("pabl_ue_shim: pabl_otad PREPARE_NS failed or timed out (failing open)\n");
    }

    const char *prev_preload = getenv("LD_PRELOAD");
    if (prev_preload && prev_preload[0] != '\0') {
        size_t need = strlen(PABL_HOOK_SO_PATH) + 1 + strlen(prev_preload) + 1;
        char *combined = (char *)malloc(need);
        if (combined) {
            snprintf(combined, need, "%s:%s", PABL_HOOK_SO_PATH, prev_preload);
            setenv("LD_PRELOAD", combined, 1);
            free(combined);
        } else {
            setenv("LD_PRELOAD", PABL_HOOK_SO_PATH, 1);
        }
    } else {
        setenv("LD_PRELOAD", PABL_HOOK_SO_PATH, 1);
    }

    const char *real_bin = (access(PABL_REAL_UE_PATH, X_OK) == 0)
                               ? PABL_REAL_UE_PATH
                               : "/system/bin/update_engine";
    execv(real_bin, argv);

    kmsg_log("pabl_ue_shim: execv real update_engine failed\n");
    return 127;
}
