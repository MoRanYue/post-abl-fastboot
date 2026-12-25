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

#define PABL_SOCK_PATH "/dev/pabl_ota/pabld.sock"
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
    bool isOk() const {
        return mStatus == nullptr || AStatus_isOk(mStatus);
    }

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

static void strip_hook_from_ld_preload(void)
{
    const char *preload = getenv("LD_PRELOAD");
    if (!preload || !preload[0]) {
        return;
    }
    const char *hook_path = "/system/lib64/libpabl_ue_hook.so";
    if (strcmp(preload, hook_path) == 0) {
        unsetenv("LD_PRELOAD");
        return;
    }

    size_t len = strlen(preload);
    char *copy = (char *)malloc(len + 1);
    char *filtered = (char *)malloc(len + 1);
    if (!copy || !filtered) {
        free(copy);
        free(filtered);
        return;
    }
    memcpy(copy, preload, len + 1);
    filtered[0] = '\0';

    /* Preserve any pre-existing colon/space-separated preload entries while stripping our hook
     * so update_engine postinstall child processes do not inherit a 64-bit system-only preload. */
    size_t flen = 0;
    char *p = copy;
    while (*p) {
        while (*p == ':' || *p == ' ' || *p == '\t') {
            p++;
        }
        if (!*p) {
            break;
        }
        char *start = p;
        while (*p && *p != ':' && *p != ' ' && *p != '\t') {
            p++;
        }
        if (*p) {
            *p++ = '\0';
        }
        if (strcmp(start, hook_path) == 0) {
            continue;
        }
        size_t tlen = strlen(start);
        if (flen > 0) {
            filtered[flen++] = ':';
        }
        memcpy(filtered + flen, start, tlen);
        flen += tlen;
        filtered[flen] = '\0';
    }

    if (flen == 0) {
        unsetenv("LD_PRELOAD");
    } else {
        setenv("LD_PRELOAD", filtered, 1);
    }
    free(copy);
    free(filtered);
}

__attribute__((constructor)) static void pabl_hook_init(void)
{
    strip_hook_from_ld_preload();
    kmsg_log("pabl_ue_hook: loaded into update_engine\n");
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "pabl_ue_hook loaded");
}

static int request_pabld_cmd(const char *cmd_line,
                             int timeout_sec,
                             int max_attempts,
                             char *err_buf,
                             size_t err_sz)
{
    if (err_buf && err_sz > 0) {
        snprintf(err_buf, err_sz, "unknown pabld request failure");
    }

    for (int attempt = 0; attempt < max_attempts; attempt++) {
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            if (err_buf && err_sz > 0) {
                snprintf(err_buf, err_sz, "socket failed: %s", strerror(errno));
            }
            return -1;
        }

        struct timeval tv;
        tv.tv_sec = timeout_sec;
        tv.tv_usec = 0;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", PABL_SOCK_PATH);

        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            size_t len = strlen(cmd_line);
            if (write(fd, cmd_line, len) != (ssize_t)len) {
                if (err_buf && err_sz > 0) {
                    snprintf(err_buf, err_sz, "write command failed: %s", strerror(errno));
                }
                close(fd);
                return -1;
            }

            char resp[512];
            size_t total = 0;
            while (total + 1 < sizeof(resp)) {
                ssize_t n = read(fd, resp + total, sizeof(resp) - 1 - total);
                if (n < 0) {
                    if (errno == EINTR) continue;
                    if (err_buf && err_sz > 0) {
                        snprintf(err_buf, err_sz, "read pabld response failed: %s", strerror(errno));
                    }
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
            if (err_buf && err_sz > 0) {
                if (strncmp(resp, "ERR ", 4) == 0) {
                    snprintf(err_buf, err_sz, "%s", resp + 4);
                } else if (resp[0] != '\0') {
                    snprintf(err_buf, err_sz, "unexpected pabld reply: %s", resp);
                } else {
                    snprintf(err_buf, err_sz, "empty reply from pabld");
                }
            }
            return -1;
        }

        int saved_errno = errno;
        close(fd);
        if (saved_errno != ENOENT && saved_errno != ECONNREFUSED) {
            if (err_buf && err_sz > 0) {
                snprintf(err_buf, err_sz, "connect pabld.sock failed: %s", strerror(saved_errno));
            }
            return -1;
        }
        usleep(200000); /* 200ms */
    }

    if (err_buf && err_sz > 0) {
        snprintf(err_buf, err_sz, "timed out connecting to pabld");
    }
    return -1;
}

namespace aidl::android::hardware::boot {

struct BpBootControl {
    __attribute__((visibility("default")))
    ndk::ScopedAStatus setActiveBootSlot(int32_t in_slot);

    __attribute__((visibility("default")))
    ndk::ScopedAStatus setSlotAsUnbootable(int32_t in_slot);
};

ndk::ScopedAStatus BpBootControl::setSlotAsUnbootable(int32_t in_slot)
{
    char req[64];
    char msg[512];
    char kmsg[640];

    snprintf(req, sizeof(req), "PRE_OTA %d\n", (int)in_slot);
    snprintf(kmsg, sizeof(kmsg),
             "pabl_ue_hook: intercepted setSlotAsUnbootable(%d), running PRE_OTA hooks\n",
             (int)in_slot);
    kmsg_log(kmsg);
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                        "Intercepted setSlotAsUnbootable(%d), running PRE_OTA hooks",
                        (int)in_slot);

    if (request_pabld_cmd(req, 180, 50, msg, sizeof(msg)) != 0) {
        snprintf(kmsg, sizeof(kmsg),
                 "pabl_ue_hook: FAIL-CLOSED blocking setSlotAsUnbootable(%d): %s\n",
                 (int)in_slot, msg);
        kmsg_log(kmsg);
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG,
                            "FAIL-CLOSED blocking setSlotAsUnbootable(%d): %s",
                            (int)in_slot, msg);
        return ndk::ScopedAStatus(AStatus_fromServiceSpecificErrorWithMessage(-1, msg));
    }

    using RealUnbootableFn = ndk::ScopedAStatus (*)(BpBootControl *, int32_t);
    auto real_fn = reinterpret_cast<RealUnbootableFn>(
        dlsym(RTLD_NEXT, "_ZN4aidl7android8hardware4boot13BpBootControl19setSlotAsUnbootableEi"));
    if (!real_fn) {
        const char *derr = dlerror();
        snprintf(msg, sizeof(msg), "dlsym real setSlotAsUnbootable failed: %s",
                 derr ? derr : "unknown");
        kmsg_log("pabl_ue_hook: dlsym setSlotAsUnbootable failed\n");
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "%s", msg);
        return ndk::ScopedAStatus(AStatus_fromServiceSpecificErrorWithMessage(-2, msg));
    }

    return real_fn(this, in_slot);
}

ndk::ScopedAStatus BpBootControl::setActiveBootSlot(int32_t in_slot)
{
    char req[64];
    char msg[512];
    char kmsg[640];

    snprintf(req, sizeof(req), "MIGRATE %d\n", (int)in_slot);
    snprintf(kmsg, sizeof(kmsg),
             "pabl_ue_hook: intercepted setActiveBootSlot(%d), starting PABL-FB migration\n",
             (int)in_slot);
    kmsg_log(kmsg);
    __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                        "Intercepted setActiveBootSlot(%d), starting PABL-FB migration",
                        (int)in_slot);

    if (request_pabld_cmd(req, 240, 50, msg, sizeof(msg)) != 0) {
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
    ndk::ScopedAStatus st = real_fn(this, in_slot);
    if (st.isOk()) {
        char post_req[64];
        snprintf(post_req, sizeof(post_req), "POST_SWITCH %d\n", (int)in_slot);
        (void)request_pabld_cmd(post_req, 3, 2, nullptr, 0);
    }
    return st;
}

} // namespace aidl::android::hardware::boot

extern "C" __attribute__((visibility("default")))
void *_ZN7android6binder20LazyServiceRegistrar11getInstanceEv(void)
{
    using GetInstFn = void *(*)(void);
    using ForcePersistFn = void (*)(void *, bool);
    static int g_persisted = 0;

    auto real_get_inst = reinterpret_cast<GetInstFn>(
        dlsym(RTLD_NEXT, "_ZN7android6binder20LazyServiceRegistrar11getInstanceEv"));
    if (!real_get_inst) {
        kmsg_log("pabl_ue_hook: dlsym LazyServiceRegistrar::getInstance failed\n");
        return nullptr;
    }

    void *inst = real_get_inst();
    if (inst && __atomic_exchange_n(&g_persisted, 1, __ATOMIC_ACQ_REL) == 0) {
        auto real_force_persist = reinterpret_cast<ForcePersistFn>(
            dlsym(RTLD_NEXT, "_ZN7android6binder20LazyServiceRegistrar12forcePersistEb"));
        if (real_force_persist) {
            real_force_persist(inst, true);
            kmsg_log("pabl_ue_hook: enabled LazyServiceRegistrar::forcePersist(true)\n");
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                                "Enabled LazyServiceRegistrar::forcePersist(true)");
        } else {
            kmsg_log("pabl_ue_hook: dlsym forcePersist failed\n");
        }
    }
    return inst;
}
