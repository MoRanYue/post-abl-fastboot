#include <android/binder_status.h>
#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#define PABL_SOCK_PATH "/dev/pabl_ota/otad.sock"
#define LOG_TAG "PablUeHook"

namespace ndk {
class ScopedAStatus {
public:
    explicit ScopedAStatus(AStatus *status = nullptr) : mStatus(status) {}
    ScopedAStatus(ScopedAStatus &&other) noexcept : mStatus(other.mStatus) {
        other.mStatus = nullptr;
    }
    ScopedAStatus &operator=(ScopedAStatus &&other) noexcept {
        if (this != &other) {
            if (mStatus) {
                AStatus_delete(mStatus);
            }
            mStatus = other.mStatus;
            other.mStatus = nullptr;
        }
        return *this;
    }
    ~ScopedAStatus() {
        if (mStatus) {
            AStatus_delete(mStatus);
            mStatus = nullptr;
        }
    }
    ScopedAStatus(const ScopedAStatus &) = delete;
    ScopedAStatus &operator=(const ScopedAStatus &) = delete;

private:
    AStatus *mStatus;
};
} // namespace ndk

static void kmsg_log(const char *msg)
{
    int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    if (fd >= 0) {
        (void)write(fd, msg, strlen(msg));
        close(fd);
    }
}

__attribute__((constructor)) static void pabl_hook_init(void)
{
    kmsg_log("pabl_ue_hook: loaded into update_engine\n");
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "pabl_ue_hook loaded");
}

static int request_migrate_slot(int32_t target_slot, char *err_buf, size_t err_sz)
{
    snprintf(err_buf, err_sz, "unknown migration failure");

    for (int attempt = 0; attempt < 50; attempt++) {
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            snprintf(err_buf, err_sz, "socket failed: %s", strerror(errno));
            return -1;
        }

        struct timeval tv;
        tv.tv_sec = 180;
        tv.tv_usec = 0;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", PABL_SOCK_PATH);

        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            char req[64];
            snprintf(req, sizeof(req), "MIGRATE %d\n", (int)target_slot);
            size_t len = strlen(req);
            if (write(fd, req, len) != (ssize_t)len) {
                snprintf(err_buf, err_sz, "write MIGRATE failed: %s", strerror(errno));
                close(fd);
                return -1;
            }

            char resp[512];
            size_t total = 0;
            while (total + 1 < sizeof(resp)) {
                ssize_t n = read(fd, resp + total, sizeof(resp) - 1 - total);
                if (n < 0) {
                    if (errno == EINTR) continue;
                    snprintf(err_buf, err_sz, "read MIGRATE response failed: %s", strerror(errno));
                    close(fd);
                    return -1;
                }
                if (n == 0) break;
                total += (size_t)n;
                if (memchr(resp, '\n', total) != nullptr) break;
            }
            resp[total] = '\0';
            close(fd);

            char *nl = strchr(resp, '\n');
            if (nl) *nl = '\0';

            if (strncmp(resp, "OK", 2) == 0) {
                return 0;
            }
            if (strncmp(resp, "ERR ", 4) == 0) {
                snprintf(err_buf, err_sz, "%s", resp + 4);
            } else if (resp[0] != '\0') {
                snprintf(err_buf, err_sz, "unexpected otad reply: %s", resp);
            } else {
                snprintf(err_buf, err_sz, "empty reply from pabl_otad");
            }
            return -1;
        }

        int saved_errno = errno;
        close(fd);
        if (saved_errno != ENOENT && saved_errno != ECONNREFUSED) {
            snprintf(err_buf, err_sz, "connect otad.sock failed: %s", strerror(saved_errno));
            return -1;
        }
        usleep(200000); /* 200ms * 50 = 10s */
    }

    snprintf(err_buf, err_sz, "timed out connecting to pabl_otad");
    return -1;
}

namespace aidl::android::hardware::boot {

struct BpBootControl {
    __attribute__((visibility("default")))
    ndk::ScopedAStatus setActiveBootSlot(int32_t in_slot);
};

ndk::ScopedAStatus BpBootControl::setActiveBootSlot(int32_t in_slot)
{
    char msg[512];
    char kmsg[640];

    snprintf(kmsg, sizeof(kmsg),
             "pabl_ue_hook: intercepted setActiveBootSlot(%d), starting PABL-FB migration\n",
             (int)in_slot);
    kmsg_log(kmsg);
    __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                        "Intercepted setActiveBootSlot(%d), starting PABL-FB migration",
                        (int)in_slot);

    if (request_migrate_slot(in_slot, msg, sizeof(msg)) != 0) {
        snprintf(kmsg, sizeof(kmsg),
                 "pabl_ue_hook: FAIL-CLOSED blocking setActiveBootSlot(%d): %s\n",
                 (int)in_slot, msg);
        kmsg_log(kmsg);
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG,
                            "FAIL-CLOSED blocking setActiveBootSlot(%d): %s",
                            (int)in_slot, msg);
        return ndk::ScopedAStatus(AStatus_fromServiceSpecificErrorWithMessage(-1, msg));
    }

    using RealFn = ndk::ScopedAStatus (*)(BpBootControl *, int32_t);
    auto real_fn = reinterpret_cast<RealFn>(
        dlsym(RTLD_NEXT, "_ZN4aidl7android8hardware4boot13BpBootControl17setActiveBootSlotEi"));
    if (!real_fn) {
        const char *derr = dlerror();
        snprintf(msg, sizeof(msg), "dlsym real setActiveBootSlot failed: %s",
                 derr ? derr : "unknown");
        kmsg_log("pabl_ue_hook: dlsym failed after migration\n");
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "%s", msg);
        return ndk::ScopedAStatus(AStatus_fromServiceSpecificErrorWithMessage(-2, msg));
    }

    kmsg_log("pabl_ue_hook: migration OK, forwarding setActiveBootSlot\n");
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                        "Migration OK, forwarding setActiveBootSlot(%d)", (int)in_slot);
    return real_fn(this, in_slot);
}

} // namespace aidl::android::hardware::boot
