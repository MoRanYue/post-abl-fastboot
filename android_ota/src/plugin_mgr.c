#define _GNU_SOURCE
#include "plugin_mgr.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static pabl_plugin_log_fn_t g_plugin_log_fn = NULL;

void pabl_plugin_set_logger(pabl_plugin_log_fn_t fn)
{
    g_plugin_log_fn = fn;
}

static void pm_log(const char *level, const char *fmt, ...)
{
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_plugin_log_fn) {
        g_plugin_log_fn(level, "%s", buf);
    } else {
        fprintf(stderr, "[plugin_mgr][%s] %s\n", level, buf);
    }
}

static int pm_mkdir_p(const char *path, mode_t mode)
{
    char tmp[PATH_MAX];
    if (!path || !path[0]) return -1;
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }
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

static char *pm_trim_ws(char *s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) {
        s[--n] = '\0';
    }
    return s;
}

static int64_t pm_monotonic_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static const char *const kEventNames[PABL_EVT_COUNT] = {
    "shadow_prepare",
    "boot_completed",
    "config_reload",
    "ue_hook_ready",
    "ota_pre_start",
    "ota_pre_migrate",
    "ota_post_migrate",
    "ota_slot_switched",
    "ota_migrate_failed",
    "ota_reset",
    "shutdown"
};

const char *pabl_event_name(pabl_event_id_t ev)
{
    if ((int)ev < 0 || ev >= PABL_EVT_COUNT) {
        return "unknown";
    }
    return kEventNames[ev];
}

int pabl_event_from_name(const char *name, pabl_event_id_t *out_ev)
{
    if (!name || !name[0]) return -1;
    for (int i = 0; i < PABL_EVT_COUNT; i++) {
        if (strcmp(name, kEventNames[i]) == 0) {
            if (out_ev) *out_ev = (pabl_event_id_t)i;
            return 0;
        }
    }
    return -1;
}

int pabl_event_is_gate(pabl_event_id_t ev)
{
    return (ev == PABL_EVT_OTA_PRE_START ||
            ev == PABL_EVT_OTA_PRE_MIGRATE ||
            ev == PABL_EVT_OTA_POST_MIGRATE);
}

const char *pabl_plugin_source_name(pabl_plugin_source_t src)
{
    switch (src) {
    case PABL_PLUGIN_SRC_MODULE: return "module";
    case PABL_PLUGIN_SRC_USER: return "user";
    case PABL_PLUGIN_SRC_USER_OVERRIDE: return "user_override";
    default: return "unknown";
    }
}

const char *pabl_failure_policy_name(pabl_failure_policy_t pol)
{
    return (pol == PABL_FAIL_OPEN) ? "fail_open" : "fail_closed";
}

void pabl_plugin_paths_init(pabl_plugin_paths_t *paths, const char *pabl_bin_opt)
{
    if (!paths) return;
    memset(paths, 0, sizeof(*paths));

    const char *env_mod = getenv("PABL_MOD_DIR");
    const char *env_data = getenv("PABL_DATA_DIR");
    const char *env_run = getenv("PABL_RUN_DIR");
    const char *env_test = getenv("PABL_HOST_TEST");

    snprintf(paths->mod_dir, sizeof(paths->mod_dir), "%s",
             (env_mod && env_mod[0]) ? env_mod : PABL_MOD_DIR_DEFAULT);
    snprintf(paths->data_dir, sizeof(paths->data_dir), "%s",
             (env_data && env_data[0]) ? env_data : PABL_DATA_DIR);
    snprintf(paths->run_dir, sizeof(paths->run_dir), "%s",
             (env_run && env_run[0]) ? env_run : PABL_RUN_DIR);

    if (pabl_bin_opt && pabl_bin_opt[0]) {
        snprintf(paths->pabl_bin, sizeof(paths->pabl_bin), "%s", pabl_bin_opt);
    } else {
        char self_exe[PATH_MAX] = {0};
        ssize_t n = readlink("/proc/self/exe", self_exe, sizeof(self_exe) - 1);
        if (n > 0) {
            self_exe[n] = '\0';
            snprintf(paths->pabl_bin, sizeof(paths->pabl_bin), "%s", self_exe);
        } else {
            snprintf(paths->pabl_bin, sizeof(paths->pabl_bin), "%s/pabld", paths->run_dir);
        }
    }

#ifdef __ANDROID__
    paths->host_test_mode = (env_test && strcmp(env_test, "1") == 0) ? 1 : 0;
#else
    paths->host_test_mode = (env_test && strcmp(env_test, "0") == 0) ? 0 : 1;
#endif
}

int pabl_plugin_id_valid(const char *id)
{
    if (!id || !id[0]) return 0;
    size_t len = strlen(id);
    if (len < 1 || len > 48) return 0;
    if (!(islower((unsigned char)id[0]) || isdigit((unsigned char)id[0]))) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)id[i];
        if (!(islower(c) || isdigit(c) || c == '_' || c == '-')) {
            return 0;
        }
    }
    return 1;
}

int pabl_plugin_part_name_valid(const char *part)
{
    if (!part || !part[0]) return 0;
    size_t len = strlen(part);
    if (len < 1 || len > 31) return 0;
    if (!isalnum((unsigned char)part[0])) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)part[i];
        if (!(isalnum(c) || c == '_')) return 0;
    }
    if (len >= 2 && (strcmp(part + len - 2, "_a") == 0 || strcmp(part + len - 2, "_b") == 0)) {
        return 0;
    }
    return 1;
}

int pabl_plugin_code_valid(const char *code)
{
    if (!code || !code[0]) return 0;
    size_t len = strlen(code);
    if (len < 1 || len > 32) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)code[i];
        if (!(isupper(c) || isdigit(c) || c == '_' || c == '-')) return 0;
    }
    return 1;
}

void pabl_plugin_sanitize_line(const char *in, char *out, size_t out_sz)
{
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!in) return;
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < out_sz; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '\r' || c == '\n' || c == '\t') {
            if (j > 0 && out[j - 1] != ' ') {
                out[j++] = ' ';
            }
            continue;
        }
        if (c < 0x20 || c == 0x7F) {
            continue;
        }
        out[j++] = (char)c;
    }
    while (j > 0 && out[j - 1] == ' ') j--;
    out[j] = '\0';
}

static int parse_events_csv(const char *csv, uint32_t *out_mask, char *err, size_t err_sz)
{
    uint32_t mask = 0;
    if (!csv || !csv[0]) {
        if (err && err_sz) snprintf(err, err_sz, "empty events list");
        return -1;
    }
    char copy[512];
    snprintf(copy, sizeof(copy), "%s", csv);
    char *saveptr = NULL;
    char *tok = strtok_r(copy, ",", &saveptr);
    while (tok) {
        char *t = pm_trim_ws(tok);
        if (*t) {
            pabl_event_id_t ev;
            if (pabl_event_from_name(t, &ev) != 0) {
                if (err && err_sz) snprintf(err, err_sz, "unknown event '%s'", t);
                return -1;
            }
            mask |= PABL_EVT_BIT(ev);
        }
        tok = strtok_r(NULL, ",", &saveptr);
    }
    if (mask == 0) {
        if (err && err_sz) snprintf(err, err_sz, "no valid events configured");
        return -1;
    }
    if (out_mask) *out_mask = mask;
    return 0;
}

static int parse_managed_parts_csv(const char *csv, pabl_plugin_desc_t *p, char *err, size_t err_sz)
{
    p->managed_part_count = 0;
    if (!csv || !csv[0]) return 0;
    char copy[256];
    snprintf(copy, sizeof(copy), "%s", csv);
    char *saveptr = NULL;
    char *tok = strtok_r(copy, ",", &saveptr);
    while (tok) {
        char *t = pm_trim_ws(tok);
        if (*t) {
            if (!pabl_plugin_part_name_valid(t)) {
                if (err && err_sz) snprintf(err, err_sz, "invalid managed_partition '%s'", t);
                return -1;
            }
            if (p->managed_part_count < PABL_MAX_PLUGIN_MANAGED_PARTS) {
                int dup = 0;
                for (size_t i = 0; i < p->managed_part_count; i++) {
                    if (strcmp(p->managed_parts[i], t) == 0) {
                        dup = 1;
                        break;
                    }
                }
                if (!dup) {
                    snprintf(p->managed_parts[p->managed_part_count],
                             sizeof(p->managed_parts[p->managed_part_count]), "%s", t);
                    p->managed_part_count++;
                }
            }
        }
        tok = strtok_r(NULL, ",", &saveptr);
    }
    return 0;
}

static int validate_entry_path_and_perms(const pabl_plugin_paths_t *paths, pabl_plugin_desc_t *p)
{
    if (!p->entry_rel[0] || p->entry_rel[0] == '/' || strstr(p->entry_rel, "..") != NULL) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                 "unsafe entry path '%s'", p->entry_rel);
        return -1;
    }

    char dir_real[PATH_MAX];
    if (!realpath(p->dir_path, dir_real)) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                 "cannot resolve plugin dir: %s", strerror(errno));
        return -1;
    }

    char cand[PATH_MAX];
    int n = snprintf(cand, sizeof(cand), "%s/%s", dir_real, p->entry_rel);
    if (n <= 0 || (size_t)n >= sizeof(cand)) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason), "entry path too long");
        return -1;
    }

    char entry_real[PATH_MAX];
    if (!realpath(cand, entry_real)) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                 "entry '%s' missing or unresolvable", p->entry_rel);
        return -1;
    }

    size_t dlen = strlen(dir_real);
    if (strncmp(entry_real, dir_real, dlen) != 0 || entry_real[dlen] != '/') {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                 "entry symlink escapes plugin dir");
        return -1;
    }

    struct stat dst, est;
    if (stat(dir_real, &dst) != 0 || stat(entry_real, &est) != 0) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                 "stat failed: %s", strerror(errno));
        return -1;
    }
    if (!S_ISREG(est.st_mode)) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason), "entry is not a regular file");
        return -1;
    }
    if ((est.st_mode & 0111) == 0) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason), "entry is not executable");
        return -1;
    }
    if ((dst.st_mode & 0022) != 0 || (est.st_mode & 0022) != 0) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                 "insecure permissions (group/other writable)");
        return -1;
    }
    if (!paths->host_test_mode && (dst.st_uid != 0 || est.st_uid != 0)) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                 "insecure ownership (must be root)");
        return -1;
    }

    snprintf(p->entry_abs, sizeof(p->entry_abs), "%s", entry_real);
    return 0;
}

static void apply_override_file(const pabl_plugin_paths_t *paths, pabl_plugin_desc_t *p)
{
    char ov_path[PATH_MAX];
    snprintf(ov_path, sizeof(ov_path), "%s/plugin_overrides/%s.conf", paths->data_dir, p->id);
    FILE *fp = fopen(ov_path, "r");
    if (!fp) return;

    p->has_override = 1;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        char *s = pm_trim_ws(line);
        if (!*s || *s == '#') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = pm_trim_ws(s);
        char *v = pm_trim_ws(eq + 1);
        if (strcmp(k, "enabled") == 0) {
            p->enabled = (atoi(v) != 0) ? 1 : 0;
        } else if (strcmp(k, "failure_policy") == 0) {
            if (strcmp(v, "fail_open") == 0) p->failure_policy = PABL_FAIL_OPEN;
            else if (strcmp(v, "fail_closed") == 0) p->failure_policy = PABL_FAIL_CLOSED;
        } else if (strcmp(k, "allow_degrade") == 0) {
            p->allow_degrade = (atoi(v) != 0) ? 1 : 0;
        } else if (strcmp(k, "timeout_sec") == 0) {
            int t = atoi(v);
            if (t >= 1 && t <= 90) p->timeout_sec = t;
        } else if (strcmp(k, "priority") == 0) {
            int pr = atoi(v);
            if (pr >= 0 && pr <= 999) p->priority = pr;
        }
    }
    fclose(fp);
}

static int load_plugin_dir(const pabl_plugin_paths_t *paths,
                           const char *id,
                           const char *dir_path,
                           pabl_plugin_source_t source,
                           pabl_plugin_desc_t *p)
{
    memset(p, 0, sizeof(*p));
    snprintf(p->id, sizeof(p->id), "%s", id);
    snprintf(p->name, sizeof(p->name), "%s", id);
    snprintf(p->version, sizeof(p->version), "0.0.0");
    snprintf(p->entry_rel, sizeof(p->entry_rel), "hook.sh");
    snprintf(p->dir_path, sizeof(p->dir_path), "%s", dir_path);
    p->source = source;
    p->enabled = 1;
    p->priority = 500;
    p->timeout_sec = 30;
    p->failure_policy = PABL_FAIL_CLOSED;
    p->allow_degrade = 1;

    char conf_path[PATH_MAX];
    snprintf(conf_path, sizeof(conf_path), "%s/plugin.conf", dir_path);
    FILE *fp = fopen(conf_path, "r");
    if (!fp) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason), "missing plugin.conf");
        p->valid = 0;
        return -1;
    }

    int api_ver = 0;
    int events_seen = 0;
    char events_raw[512] = {0};
    char managed_raw[256] = {0};
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        char *s = pm_trim_ws(line);
        if (!*s || *s == '#') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = pm_trim_ws(s);
        char *v = pm_trim_ws(eq + 1);

        if (strcmp(k, "api_version") == 0) {
            api_ver = atoi(v);
        } else if (strcmp(k, "name") == 0) {
            pabl_plugin_sanitize_line(v, p->name, sizeof(p->name));
        } else if (strcmp(k, "version") == 0) {
            pabl_plugin_sanitize_line(v, p->version, sizeof(p->version));
        } else if (strcmp(k, "description") == 0) {
            pabl_plugin_sanitize_line(v, p->description, sizeof(p->description));
        } else if (strcmp(k, "enabled") == 0) {
            p->enabled = (atoi(v) != 0) ? 1 : 0;
        } else if (strcmp(k, "priority") == 0) {
            int pr = atoi(v);
            if (pr < 0) pr = 0;
            if (pr > 999) pr = 999;
            p->priority = pr;
        } else if (strcmp(k, "events") == 0) {
            events_seen = 1;
            snprintf(events_raw, sizeof(events_raw), "%s", v);
        } else if (strcmp(k, "entry") == 0 && *v) {
            snprintf(p->entry_rel, sizeof(p->entry_rel), "%s", v);
        } else if (strcmp(k, "timeout_sec") == 0) {
            int t = atoi(v);
            if (t < 1) t = 1;
            if (t > 90) t = 90;
            p->timeout_sec = t;
        } else if (strcmp(k, "failure_policy") == 0) {
            if (strcmp(v, "fail_open") == 0) p->failure_policy = PABL_FAIL_OPEN;
            else if (strcmp(v, "fail_closed") == 0) p->failure_policy = PABL_FAIL_CLOSED;
            else {
                fclose(fp);
                snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                         "invalid failure_policy '%s'", v);
                p->valid = 0;
                return -1;
            }
        } else if (strcmp(k, "allow_degrade") == 0) {
            p->allow_degrade = (atoi(v) != 0) ? 1 : 0;
        } else if (strcmp(k, "managed_partitions") == 0) {
            snprintf(managed_raw, sizeof(managed_raw), "%s", v);
        }
    }
    fclose(fp);

    if (api_ver != (int)PABL_PLUGIN_API_VERSION) {
        snprintf(p->invalid_reason, sizeof(p->invalid_reason),
                 "unsupported api_version=%d (expected %u)", api_ver, PABL_PLUGIN_API_VERSION);
        p->valid = 0;
        return -1;
    }

    if (!events_seen ||
        parse_events_csv(events_raw, &p->event_mask, p->invalid_reason, sizeof(p->invalid_reason)) != 0) {
        if (!p->invalid_reason[0]) {
            snprintf(p->invalid_reason, sizeof(p->invalid_reason), "missing events in plugin.conf");
        }
        p->valid = 0;
        return -1;
    }

    if (parse_managed_parts_csv(managed_raw, p, p->invalid_reason, sizeof(p->invalid_reason)) != 0) {
        p->valid = 0;
        return -1;
    }

    apply_override_file(paths, p);

    if (validate_entry_path_and_perms(paths, p) != 0) {
        p->valid = 0;
        return -1;
    }

    p->valid = 1;
    return 0;
}

static int cmp_plugin_desc(const void *a, const void *b)
{
    const pabl_plugin_desc_t *pa = (const pabl_plugin_desc_t *)a;
    const pabl_plugin_desc_t *pb = (const pabl_plugin_desc_t *)b;
    if (pa->priority != pb->priority) {
        return (pa->priority < pb->priority) ? -1 : 1;
    }
    return strcmp(pa->id, pb->id);
}

static void scan_plugins_root(const pabl_plugin_paths_t *paths,
                              const char *root_dir,
                              int is_user_root,
                              pabl_plugin_desc_t *out,
                              size_t *inout_cnt,
                              size_t max_out)
{
    DIR *d = opendir(root_dir);
    if (!d) return;

    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (!pabl_plugin_id_valid(de->d_name)) {
            pm_log("WARN", "ignoring plugin directory with invalid id '%s' under %s",
                   de->d_name, root_dir);
            continue;
        }

        char pdir[PATH_MAX];
        snprintf(pdir, sizeof(pdir), "%s/%s", root_dir, de->d_name);
        struct stat st;
        if (stat(pdir, &st) != 0 || !S_ISDIR(st.st_mode)) {
            continue;
        }

        char conf_p[PATH_MAX];
        snprintf(conf_p, sizeof(conf_p), "%s/plugin.conf", pdir);
        if (access(conf_p, F_OK) != 0) {
            continue;
        }

        ssize_t existing = -1;
        for (size_t i = 0; i < *inout_cnt; i++) {
            if (strcmp(out[i].id, de->d_name) == 0) {
                existing = (ssize_t)i;
                break;
            }
        }

        pabl_plugin_source_t src = is_user_root
                                       ? (existing >= 0 ? PABL_PLUGIN_SRC_USER_OVERRIDE
                                                        : PABL_PLUGIN_SRC_USER)
                                       : PABL_PLUGIN_SRC_MODULE;

        pabl_plugin_desc_t cand;
        (void)load_plugin_dir(paths, de->d_name, pdir, src, &cand);

        if (existing >= 0) {
            out[existing] = cand;
        } else if (*inout_cnt < max_out) {
            out[*inout_cnt] = cand;
            (*inout_cnt)++;
        } else {
            pm_log("WARN", "plugin limit (%zu) reached; ignoring '%s'", max_out, de->d_name);
        }
    }
    closedir(d);
}

size_t pabl_plugin_discover(const pabl_plugin_paths_t *paths,
                            pabl_plugin_desc_t *out,
                            size_t max_out)
{
    if (!paths || !out || max_out == 0) return 0;
    size_t cnt = 0;

    char mod_plugins[PATH_MAX];
    snprintf(mod_plugins, sizeof(mod_plugins), "%s/%s", paths->mod_dir, PABL_MOD_PLUGINS_SUBDIR);
    char user_plugins[PATH_MAX];
    snprintf(user_plugins, sizeof(user_plugins), "%s/plugins", paths->data_dir);

    scan_plugins_root(paths, mod_plugins, 0, out, &cnt, max_out);
    scan_plugins_root(paths, user_plugins, 1, out, &cnt, max_out);

    if (cnt > 1) {
        qsort(out, cnt, sizeof(out[0]), cmp_plugin_desc);
    }
    return cnt;
}

int pabl_plugin_set_override_enabled(const pabl_plugin_paths_t *paths,
                                     const char *plugin_id,
                                     int enabled,
                                     char *err,
                                     size_t err_sz)
{
    if (!paths || !pabl_plugin_id_valid(plugin_id)) {
        if (err && err_sz) snprintf(err, err_sz, "invalid plugin id '%s'", plugin_id ? plugin_id : "");
        return -1;
    }

    char ov_dir[PATH_MAX];
    snprintf(ov_dir, sizeof(ov_dir), "%s/plugin_overrides", paths->data_dir);
    if (pm_mkdir_p(ov_dir, 0700) != 0) {
        if (err && err_sz) snprintf(err, err_sz, "mkdir %s failed: %s", ov_dir, strerror(errno));
        return -1;
    }

    char ov_path[PATH_MAX];
    char tmp_path[PATH_MAX];
    snprintf(ov_path, sizeof(ov_path), "%s/%s.conf", ov_dir, plugin_id);
    snprintf(tmp_path, sizeof(tmp_path), "%s/%s.conf.tmp", ov_dir, plugin_id);

    int out_fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (out_fd < 0) {
        if (err && err_sz) snprintf(err, err_sz, "open %s failed: %s", tmp_path, strerror(errno));
        return -1;
    }

    int replaced = 0;
    FILE *in = fopen(ov_path, "r");
    if (in) {
        char line[512];
        while (fgets(line, sizeof(line), in)) {
            char tmp_l[512];
            snprintf(tmp_l, sizeof(tmp_l), "%s", line);
            char *t = pm_trim_ws(tmp_l);
            if (strncmp(t, "enabled=", 8) == 0) {
                dprintf(out_fd, "enabled=%d\n", enabled ? 1 : 0);
                replaced = 1;
            } else {
                size_t len = strlen(line);
                (void)write(out_fd, line, len);
                if (len > 0 && line[len - 1] != '\n') {
                    (void)write(out_fd, "\n", 1);
                }
            }
        }
        fclose(in);
    }
    if (!replaced) {
        dprintf(out_fd, "enabled=%d\n", enabled ? 1 : 0);
    }
    (void)fsync(out_fd);
    close(out_fd);

    if (rename(tmp_path, ov_path) != 0) {
        int e = errno;
        unlink(tmp_path);
        if (err && err_sz) snprintf(err, err_sz, "rename %s failed: %s", ov_path, strerror(e));
        return -1;
    }
    return 0;
}

int pabl_plugin_is_part_managed(const pabl_plugin_desc_t *plugins,
                                size_t count,
                                const char *part_base,
                                char *owner_out,
                                size_t owner_sz)
{
    if (!plugins || !part_base || !part_base[0]) return 0;
    for (size_t i = 0; i < count; i++) {
        if (!plugins[i].valid || !plugins[i].enabled) continue;
        for (size_t j = 0; j < plugins[i].managed_part_count; j++) {
            if (strcmp(plugins[i].managed_parts[j], part_base) == 0) {
                if (owner_out && owner_sz) {
                    snprintf(owner_out, owner_sz, "%s", plugins[i].id);
                }
                return 1;
            }
        }
    }
    return 0;
}

static void upsert_meta(pabl_plugin_kv_t *arr, size_t *cnt, const char *key, const char *val)
{
    if (!arr || !cnt || !key || !key[0]) return;
    char kclean[48];
    char vclean[192];
    pabl_plugin_sanitize_line(key, kclean, sizeof(kclean));
    pabl_plugin_sanitize_line(val ? val : "", vclean, sizeof(vclean));
    if (!kclean[0]) return;
    for (size_t i = 0; i < strlen(kclean); i++) {
        unsigned char c = (unsigned char)kclean[i];
        if (!(isalnum(c) || c == '_' || c == '-')) return;
    }

    for (size_t i = 0; i < *cnt; i++) {
        if (strcmp(arr[i].key, kclean) == 0) {
            snprintf(arr[i].val, sizeof(arr[i].val), "%s", vclean);
            return;
        }
    }
    if (*cnt < PABL_MAX_PLUGIN_META) {
        snprintf(arr[*cnt].key, sizeof(arr[*cnt].key), "%s", kclean);
        snprintf(arr[*cnt].val, sizeof(arr[*cnt].val), "%s", vclean);
        (*cnt)++;
    }
}

int pabl_plugin_write_state(const pabl_plugin_paths_t *paths,
                            const char *plugin_id,
                            const pabl_plugin_state_snap_t *snap)
{
    if (!paths || !pabl_plugin_id_valid(plugin_id) || !snap) return -1;
    char st_dir[PATH_MAX];
    snprintf(st_dir, sizeof(st_dir), "%s/plugin_state", paths->run_dir);
    if (pm_mkdir_p(st_dir, 0700) != 0) return -1;

    char dst[PATH_MAX];
    char tmp[PATH_MAX];
    snprintf(dst, sizeof(dst), "%s/%s.state", st_dir, plugin_id);
    snprintf(tmp, sizeof(tmp), "%s/%s.state.tmp", st_dir, plugin_id);

    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return -1;

    char s_clean[16], e_clean[32], c_clean[48], m_clean[256];
    pabl_plugin_sanitize_line(snap->status[0] ? snap->status : "IDLE", s_clean, sizeof(s_clean));
    pabl_plugin_sanitize_line(snap->last_event, e_clean, sizeof(e_clean));
    pabl_plugin_sanitize_line(snap->code, c_clean, sizeof(c_clean));
    pabl_plugin_sanitize_line(snap->message, m_clean, sizeof(m_clean));

    dprintf(fd, "status=%s\nlast_event=%s\ncode=%s\nmessage=%s\nupdated_at=%lld\n",
            s_clean, e_clean, c_clean, m_clean, (long long)snap->updated_at);
    for (size_t i = 0; i < snap->meta_count && i < PABL_MAX_PLUGIN_META; i++) {
        char k[48], v[192];
        pabl_plugin_sanitize_line(snap->metas[i].key, k, sizeof(k));
        pabl_plugin_sanitize_line(snap->metas[i].val, v, sizeof(v));
        if (k[0]) {
            dprintf(fd, "meta.%s=%s\n", k, v);
        }
    }
    close(fd);
    if (rename(tmp, dst) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

int pabl_plugin_read_state(const pabl_plugin_paths_t *paths,
                           const char *plugin_id,
                           pabl_plugin_state_snap_t *snap)
{
    if (!paths || !pabl_plugin_id_valid(plugin_id) || !snap) return -1;
    memset(snap, 0, sizeof(*snap));
    snprintf(snap->status, sizeof(snap->status), "IDLE");

    char dst[PATH_MAX];
    snprintf(dst, sizeof(dst), "%s/plugin_state/%s.state", paths->run_dir, plugin_id);
    FILE *fp = fopen(dst, "r");
    if (!fp) return -1;

    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        char *s = pm_trim_ws(line);
        if (!*s) continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = s;
        const char *v = eq + 1;
        if (strcmp(k, "status") == 0) {
            pabl_plugin_sanitize_line(v, snap->status, sizeof(snap->status));
        } else if (strcmp(k, "last_event") == 0) {
            pabl_plugin_sanitize_line(v, snap->last_event, sizeof(snap->last_event));
        } else if (strcmp(k, "code") == 0) {
            pabl_plugin_sanitize_line(v, snap->code, sizeof(snap->code));
        } else if (strcmp(k, "message") == 0) {
            pabl_plugin_sanitize_line(v, snap->message, sizeof(snap->message));
        } else if (strcmp(k, "updated_at") == 0) {
            snap->updated_at = strtoll(v, NULL, 10);
        } else if (strncmp(k, "meta.", 5) == 0 && k[5] != '\0') {
            upsert_meta(snap->metas, &snap->meta_count, k + 5, v);
        }
    }
    fclose(fp);
    return 0;
}

int pabl_plugin_record_external_report(const pabl_plugin_paths_t *paths,
                                       const char *plugin_id,
                                       const char *event_name,
                                       const char *level,
                                       const char *code,
                                       const char *msg)
{
    if (!paths || !pabl_plugin_id_valid(plugin_id)) return -1;
    pabl_plugin_state_snap_t snap;
    (void)pabl_plugin_read_state(paths, plugin_id, &snap);

    if (level && strcmp(level, "error") == 0) {
        snprintf(snap.status, sizeof(snap.status), "ERROR");
    } else if (level && strcmp(level, "warn") == 0) {
        snprintf(snap.status, sizeof(snap.status), "WARN");
    } else if (level && strcmp(level, "clear") == 0) {
        snprintf(snap.status, sizeof(snap.status), "OK");
    } else if (!snap.status[0] || strcmp(snap.status, "IDLE") == 0) {
        snprintf(snap.status, sizeof(snap.status), "OK");
    }

    if (event_name && event_name[0]) {
        pabl_plugin_sanitize_line(event_name, snap.last_event, sizeof(snap.last_event));
    }
    if (code) {
        pabl_plugin_sanitize_line(code, snap.code, sizeof(snap.code));
    }
    if (msg) {
        pabl_plugin_sanitize_line(msg, snap.message, sizeof(snap.message));
    }
    snap.updated_at = (int64_t)time(NULL);
    return pabl_plugin_write_state(paths, plugin_id, &snap);
}

typedef struct {
    int  has_abort;
    int  has_warn_continue;
    char abort_code[48];
    char abort_msg[256];
    char warn_code[48];
    char warn_msg[256];
    char info_msg[256];
    size_t msg_count;
} ctl_parse_state_t;

static int extract_kv_token(const char *line, const char *key_eq, char *out, size_t out_sz)
{
    const char *p = strstr(line, key_eq);
    if (!p) return -1;
    if (p != line && p[-1] != ' ' && p[-1] != '\t') return -1;
    p += strlen(key_eq);
    size_t i = 0;
    while (p[i] && p[i] != ' ' && p[i] != '\t' && i + 1 < out_sz) {
        out[i] = p[i];
        i++;
    }
    out[i] = '\0';
    return 0;
}

static int extract_kv_tail(const char *line, const char *key_eq, char *out, size_t out_sz)
{
    const char *p = strstr(line, key_eq);
    if (!p) return -1;
    if (p != line && p[-1] != ' ' && p[-1] != '\t') return -1;
    p += strlen(key_eq);
    pabl_plugin_sanitize_line(p, out, out_sz);
    return 0;
}

static int is_path_under_dir(const char *path, const char *base_dir)
{
    char real_base[PATH_MAX];
    char real_path[PATH_MAX];
    if (!realpath(base_dir, real_base) || !realpath(path, real_path)) {
        return 0;
    }
    size_t blen = strlen(real_base);
    if (strncmp(real_path, real_base, blen) != 0) return 0;
    return (real_path[blen] == '/');
}

static void handle_ctl_line(const pabl_plugin_paths_t *paths,
                            const pabl_plugin_desc_t *plugin,
                            const pabl_plugin_exec_ctx_t *ctx,
                            const char *raw_line,
                            ctl_parse_state_t *st,
                            pabl_plugin_run_result_t *res,
                            int64_t *step_deadline_ms,
                            int64_t hard_deadline_ms,
                            int step_timeout_ms)
{
    if (st->msg_count >= PABL_PLUGIN_CTL_MAX_MSGS) {
        return;
    }
    st->msg_count++;

    char line[PABL_PLUGIN_CTL_MAX_LINE];
    pabl_plugin_sanitize_line(raw_line, line, sizeof(line));
    if (!line[0]) return;

    if (strncmp(line, "REPORT ", 7) == 0) {
        char level[16] = "info";
        char action[16] = "continue";
        char code[48] = "PLUGIN_MSG";
        char msg[256] = {0};

        (void)extract_kv_token(line + 7, "level=", level, sizeof(level));
        (void)extract_kv_token(line + 7, "action=", action, sizeof(action));
        (void)extract_kv_token(line + 7, "code=", code, sizeof(code));
        (void)extract_kv_tail(line + 7, "msg=", msg, sizeof(msg));

        if (!pabl_plugin_code_valid(code)) {
            snprintf(code, sizeof(code), "PLUGIN_MSG");
        }

        if (strcmp(level, "error") == 0) {
            pm_log("ERROR", "plugin[%s] (%s) %s: %s",
                   plugin->id, pabl_event_name(ctx->event), code, msg[0] ? msg : "(no message)");
            if (strcmp(action, "continue") == 0) {
                st->has_warn_continue = 1;
                snprintf(st->warn_code, sizeof(st->warn_code), "%s", code);
                snprintf(st->warn_msg, sizeof(st->warn_msg), "%s", msg);
            } else {
                st->has_abort = 1;
                snprintf(st->abort_code, sizeof(st->abort_code), "%s", code);
                snprintf(st->abort_msg, sizeof(st->abort_msg), "%s", msg);
            }
        } else if (strcmp(level, "warn") == 0) {
            pm_log("WARN", "plugin[%s] (%s) %s: %s",
                   plugin->id, pabl_event_name(ctx->event), code, msg[0] ? msg : "(no message)");
            if (strcmp(action, "abort") == 0) {
                st->has_abort = 1;
                snprintf(st->abort_code, sizeof(st->abort_code), "%s", code);
                snprintf(st->abort_msg, sizeof(st->abort_msg), "%s", msg);
            } else {
                st->has_warn_continue = 1;
                snprintf(st->warn_code, sizeof(st->warn_code), "%s", code);
                snprintf(st->warn_msg, sizeof(st->warn_msg), "%s", msg);
            }
        } else {
            pm_log("INFO", "plugin[%s] (%s) %s: %s",
                   plugin->id, pabl_event_name(ctx->event), code, msg[0] ? msg : "(ok)");
            if (msg[0]) {
                snprintf(st->info_msg, sizeof(st->info_msg), "%s", msg);
            }
        }
    } else if (strncmp(line, "HEARTBEAT", 9) == 0) {
        char stage[128] = {0};
        if (line[9] == ' ') {
            (void)extract_kv_tail(line + 10, "stage=", stage, sizeof(stage));
        }
        if (stage[0]) {
            snprintf(res->last_stage, sizeof(res->last_stage), "%s", stage);
            pm_log("INFO", "plugin[%s] heartbeat: %s", plugin->id, stage);
        }
        int64_t next_dl = pm_monotonic_ms() + (int64_t)step_timeout_ms;
        if (next_dl > hard_deadline_ms) next_dl = hard_deadline_ms;
        if (next_dl > *step_deadline_ms) *step_deadline_ms = next_dl;
    } else if (strncmp(line, "SHADOW_ADD ", 11) == 0) {
        if (ctx->event != PABL_EVT_SHADOW_PREPARE) {
            pm_log("WARN", "plugin[%s] ignored SHADOW_ADD outside shadow_prepare", plugin->id);
            return;
        }
        char part[32] = {0};
        char ctx_s[96] = {0};
        char fpath[PATH_MAX] = {0};
        (void)extract_kv_token(line + 11, "part=", part, sizeof(part));
        (void)extract_kv_token(line + 11, "ctx=", ctx_s, sizeof(ctx_s));
        (void)extract_kv_tail(line + 11, "path=", fpath, sizeof(fpath));

        if (!pabl_plugin_part_name_valid(part)) {
            pm_log("WARN", "plugin[%s] rejected SHADOW_ADD invalid part '%s'", plugin->id, part);
            return;
        }
        if (strcmp(part, "boot") == 0 || strcmp(part, "abl") == 0 ||
            strcmp(part, "xbl") == 0 || strcmp(part, "xbl_config") == 0) {
            pm_log("WARN", "plugin[%s] rejected SHADOW_ADD on reserved core part '%s'",
                   plugin->id, part);
            return;
        }
        if (!fpath[0] || !is_path_under_dir(fpath, paths->data_dir)) {
            pm_log("WARN", "plugin[%s] rejected SHADOW_ADD path outside data_dir: %s",
                   plugin->id, fpath);
            return;
        }
        struct stat fst;
        if (stat(fpath, &fst) != 0 || !S_ISREG(fst.st_mode) || fst.st_size <= 0) {
            pm_log("WARN", "plugin[%s] rejected SHADOW_ADD non-regular/empty file: %s",
                   plugin->id, fpath);
            return;
        }
        if (res->shadow_count >= PABL_MAX_PLUGIN_SHADOWS) {
            pm_log("WARN", "plugin[%s] shadow registration limit reached", plugin->id);
            return;
        }
        pabl_plugin_shadow_req_t *sr = &res->shadows[res->shadow_count++];
        memset(sr, 0, sizeof(*sr));
        snprintf(sr->plugin_id, sizeof(sr->plugin_id), "%s", plugin->id);
        snprintf(sr->part_base, sizeof(sr->part_base), "%s", part);
        snprintf(sr->backing_path, sizeof(sr->backing_path), "%s", fpath);
        if (ctx_s[0] && strcmp(ctx_s, "auto") != 0) {
            snprintf(sr->selinux_ctx, sizeof(sr->selinux_ctx), "%s", ctx_s);
        }
    } else if (strncmp(line, "META ", 5) == 0) {
        char k[48] = {0};
        char v[192] = {0};
        if (extract_kv_token(line + 5, "key=", k, sizeof(k)) == 0 &&
            extract_kv_tail(line + 5, "val=", v, sizeof(v)) == 0) {
            upsert_meta(res->metas, &res->meta_count, k, v);
        }
    } else {
        pm_log("WARN", "plugin[%s] unknown ctl line: %.96s", plugin->id, line);
    }
}

static void rotate_log_if_needed(const char *log_path)
{
    struct stat st;
    if (stat(log_path, &st) == 0 && (uint64_t)st.st_size > PABL_PLUGIN_LOG_MAX_BYTES) {
        char old_path[PATH_MAX];
        snprintf(old_path, sizeof(old_path), "%s.old", log_path);
        (void)rename(log_path, old_path);
    }
}

static void read_tail_line_from_offset(const char *log_path, off_t start_off, char *out, size_t out_sz)
{
    out[0] = '\0';
    int fd = open(log_path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= start_off) {
        close(fd);
        return;
    }
    off_t read_off = start_off;
    if (st.st_size - read_off > 4096) {
        read_off = st.st_size - 4096;
    }
    char buf[4097];
    ssize_t n = pread(fd, buf, sizeof(buf) - 1, read_off);
    close(fd);
    if (n <= 0) return;
    buf[n] = '\0';

    char *p = buf;
    char *last = NULL;
    while (*p) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        char *t = pm_trim_ws(p);
        if (*t && strncmp(t, "=== [", 5) != 0) {
            last = t;
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (last) {
        pabl_plugin_sanitize_line(last, out, out_sz);
    }
}

int pabl_plugin_run_one(const pabl_plugin_paths_t *paths,
                        const pabl_plugin_desc_t *plugin,
                        const pabl_plugin_exec_ctx_t *ctx,
                        pabl_plugin_run_result_t *res)
{
    if (!paths || !plugin || !ctx || !res) return -1;
    memset(res, 0, sizeof(*res));
    res->outcome = PABL_OUTCOME_OK;

    if (!plugin->valid || !plugin->enabled) {
        res->outcome = PABL_OUTCOME_SKIPPED;
        return 0;
    }

    char log_dir[PATH_MAX];
    snprintf(log_dir, sizeof(log_dir), "%s/logs/plugins", paths->data_dir);
    (void)pm_mkdir_p(log_dir, 0700);

    char pdata_dir[PATH_MAX];
    snprintf(pdata_dir, sizeof(pdata_dir), "%s/plugin_data/%s", paths->data_dir, plugin->id);
    (void)pm_mkdir_p(pdata_dir, 0700);

    char log_path[PATH_MAX];
    snprintf(log_path, sizeof(log_path), "%s/%s.log", log_dir, plugin->id);
    rotate_log_if_needed(log_path);

    int lfd = open(log_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    off_t log_start_off = 0;
    if (lfd >= 0) {
        struct stat lst;
        if (fstat(lfd, &lst) == 0) log_start_off = lst.st_size;
        dprintf(lfd, "=== [%lld] event=%s tx=%s ===\n",
                (long long)time(NULL), pabl_event_name(ctx->event), ctx->tx_id);
    }

    int ctl_pipe[2] = { -1, -1 };
    if (pipe2(ctl_pipe, O_CLOEXEC) != 0) {
        if (lfd >= 0) close(lfd);
        res->outcome = PABL_OUTCOME_ABORT;
        snprintf(res->code, sizeof(res->code), "PIPE_FAILED");
        snprintf(res->message, sizeof(res->message), "pipe2 failed: %s", strerror(errno));
        return -1;
    }
    int rflags = fcntl(ctl_pipe[0], F_GETFL, 0);
    if (rflags >= 0) {
        (void)fcntl(ctl_pipe[0], F_SETFL, rflags | O_NONBLOCK);
    }

    pid_t pid = fork();
    if (pid < 0) {
        int e = errno;
        close(ctl_pipe[0]);
        close(ctl_pipe[1]);
        if (lfd >= 0) close(lfd);
        res->outcome = PABL_OUTCOME_ABORT;
        snprintf(res->code, sizeof(res->code), "FORK_FAILED");
        snprintf(res->message, sizeof(res->message), "fork failed: %s", strerror(e));
        return -1;
    }

    if (pid == 0) {
        (void)setpgid(0, 0);
        close(ctl_pipe[0]);

        int dn = open("/dev/null", O_RDONLY);
        if (dn >= 0) {
            dup2(dn, STDIN_FILENO);
            if (dn > 2) close(dn);
        }
        if (lfd >= 0) {
            dup2(lfd, STDOUT_FILENO);
            dup2(lfd, STDERR_FILENO);
            if (lfd > 2) close(lfd);
        }
        if (ctl_pipe[1] != 3) {
            if (dup2(ctl_pipe[1], 3) < 0) _exit(126);
            close(ctl_pipe[1]);
        } else {
            int ffl = fcntl(3, F_GETFD);
            if (ffl >= 0) (void)fcntl(3, F_SETFD, ffl & ~FD_CLOEXEC);
        }

        if (chdir(pdata_dir) != 0) {
            (void)chdir("/");
        }

#ifdef __ANDROID__
        setenv("PATH", "/data/adb/ksu/bin:/system/bin:/vendor/bin:/sbin", 1);
#endif
        setenv("PABL_API_VERSION", "1", 1);
        setenv("PABL_EVENT", pabl_event_name(ctx->event), 1);
        setenv("PABL_TX_ID", ctx->tx_id, 1);
        setenv("PABL_CTL_FD", "3", 1);
        setenv("PABL_BIN", paths->pabl_bin, 1);
        setenv("PABL_MOD_DIR", paths->mod_dir, 1);
        setenv("PABL_DATA_DIR", paths->data_dir, 1);
        setenv("PABL_RUN_DIR", paths->run_dir, 1);
        setenv("PABL_PLUGIN_ID", plugin->id, 1);
        setenv("PABL_PLUGIN_DIR", plugin->dir_path, 1);
        setenv("PABL_PLUGIN_DATA_DIR", pdata_dir, 1);
        setenv("PABL_ACTIVE_SLOT", (ctx->active_slot == 0) ? "a" : "b", 1);
        setenv("PABL_ACTIVE_SUFFIX", (ctx->active_slot == 0) ? "_a" : "_b", 1);
        setenv("PABL_TARGET_SLOT", (ctx->target_slot == 0) ? "a" : "b", 1);
        setenv("PABL_TARGET_SUFFIX", (ctx->target_slot == 0) ? "_a" : "_b", 1);
        setenv("PABL_BYNAME_DIR", ctx->byname_dir[0] ? ctx->byname_dir : PABL_BYNAME_DIR_A, 1);
        setenv("PABL_DEVICE_KEY", ctx->device_key[0] ? ctx->device_key : "unknown", 1);
        setenv("PABL_KSUD_RESTORE_INIT_BOOT", ctx->ksud_restore_init_boot ? "1" : "0", 1);
        setenv("PABL_KSUD_PATCH_OTA", ctx->ksud_patch_ota ? "1" : "0", 1);
        setenv("PABL_KSUD_KMI", ctx->ksud_kmi[0] ? ctx->ksud_kmi : "auto", 1);
        if (paths->host_test_mode) {
            setenv("PABL_HOST_TEST", "1", 1);
        }
        if (ctx->fail_stage[0]) setenv("PABL_FAIL_STAGE", ctx->fail_stage, 1);
        if (ctx->fail_plugin[0]) setenv("PABL_FAIL_PLUGIN", ctx->fail_plugin, 1);
        if (ctx->fail_code[0]) setenv("PABL_FAIL_CODE", ctx->fail_code, 1);
        if (ctx->fail_msg[0]) setenv("PABL_FAIL_MSG", ctx->fail_msg, 1);

        char *argv[] = { (char *)plugin->entry_abs, (char *)pabl_event_name(ctx->event), NULL };
        execv(plugin->entry_abs, argv);
        if (paths->host_test_mode && errno == ENOENT && access("/system/bin/sh", X_OK) != 0) {
            int sfd = open(plugin->entry_abs, O_RDONLY);
            if (sfd >= 0) {
                char hdr[32] = {0};
                ssize_t hn = read(sfd, hdr, sizeof(hdr) - 1);
                close(sfd);
                if (hn > 2 && strncmp(hdr, "#!/system/bin/sh", 16) == 0) {
                    char *sh_argv[] = {
                        (char *)"/bin/sh",
                        (char *)plugin->entry_abs,
                        (char *)pabl_event_name(ctx->event),
                        NULL
                    };
                    execv("/bin/sh", sh_argv);
                }
            }
        }
        _exit(127);
    }

    (void)setpgid(pid, pid);
    close(ctl_pipe[1]);
    if (lfd >= 0) close(lfd);

    int step_timeout_ms = plugin->timeout_sec * 1000;
    if (ctx->budget_ms > 0 && step_timeout_ms > ctx->budget_ms) {
        step_timeout_ms = ctx->budget_ms;
    }
    if (step_timeout_ms < 500) step_timeout_ms = 500;

    int hard_budget_ms = (ctx->budget_ms > 0) ? ctx->budget_ms : (step_timeout_ms * 2);
    if (hard_budget_ms < step_timeout_ms) hard_budget_ms = step_timeout_ms;

    int64_t now_ms = pm_monotonic_ms();
    int64_t step_deadline_ms = now_ms + (int64_t)step_timeout_ms;
    int64_t hard_deadline_ms = now_ms + (int64_t)hard_budget_ms;

    ctl_parse_state_t cst;
    memset(&cst, 0, sizeof(cst));

    char line_buf[PABL_PLUGIN_CTL_MAX_LINE];
    size_t line_len = 0;
    int pipe_open = 1;
    int child_exited = 0;
    int wait_status = 0;

    while (!child_exited || pipe_open) {
        if (!child_exited) {
            pid_t wr = waitpid(pid, &wait_status, WNOHANG);
            if (wr == pid) {
                child_exited = 1;
            } else if (wr < 0 && errno == ECHILD) {
                child_exited = 1;
            }
        }

        if (pipe_open) {
            struct pollfd pfd;
            pfd.fd = ctl_pipe[0];
            pfd.events = POLLIN | POLLHUP | POLLERR;
            pfd.revents = 0;

            int wait_ms = 0;
            if (!child_exited) {
                int64_t rem = step_deadline_ms - pm_monotonic_ms();
                if (rem <= 0) {
                    res->timed_out = 1;
                    break;
                }
                wait_ms = (rem > 100) ? 100 : (int)rem;
            }

            int prc = poll(&pfd, 1, wait_ms);
            if (prc > 0 && (pfd.revents & (POLLIN | POLLHUP | POLLERR))) {
                char rbuf[512];
                for (;;) {
                    ssize_t nr = read(ctl_pipe[0], rbuf, sizeof(rbuf));
                    if (nr > 0) {
                        for (ssize_t i = 0; i < nr; i++) {
                            if (rbuf[i] == '\n') {
                                line_buf[line_len] = '\0';
                                handle_ctl_line(paths, plugin, ctx, line_buf, &cst, res,
                                                &step_deadline_ms, hard_deadline_ms, step_timeout_ms);
                                line_len = 0;
                            } else if (line_len + 1 < sizeof(line_buf)) {
                                line_buf[line_len++] = rbuf[i];
                            }
                        }
                    } else if (nr == 0) {
                        pipe_open = 0;
                        break;
                    } else {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            if (child_exited) {
                                /* Child already exited; any lingering fd belongs to a stray grandchild */
                                pipe_open = 0;
                            }
                            break;
                        }
                        if (errno == EINTR) continue;
                        pipe_open = 0;
                        break;
                    }
                }
            } else if (child_exited) {
                pipe_open = 0;
            }
        } else if (!child_exited) {
            if (pm_monotonic_ms() >= step_deadline_ms) {
                res->timed_out = 1;
                break;
            }
            usleep(50000);
        }
    }

    if (line_len > 0) {
        line_buf[line_len] = '\0';
        handle_ctl_line(paths, plugin, ctx, line_buf, &cst, res,
                        &step_deadline_ms, hard_deadline_ms, step_timeout_ms);
    }
    close(ctl_pipe[0]);

    if (res->timed_out) {
        pm_log("ERROR", "plugin[%s] (%s) timed out after %ds; killing process group %d",
               plugin->id, pabl_event_name(ctx->event), plugin->timeout_sec, (int)pid);
        (void)kill(-pid, SIGTERM);
        int64_t kill_dl = pm_monotonic_ms() + 2000;
        while (!child_exited && pm_monotonic_ms() < kill_dl) {
            pid_t wr = waitpid(pid, &wait_status, WNOHANG);
            if (wr == pid || (wr < 0 && errno == ECHILD)) {
                child_exited = 1;
                break;
            }
            usleep(50000);
        }
        if (!child_exited) {
            (void)kill(-pid, SIGKILL);
            while (waitpid(pid, &wait_status, 0) < 0 && errno == EINTR) {}
        }
    } else {
        /* Clean up any lingering background children in the plugin's process group */
        (void)kill(-pid, SIGTERM);
    }

    if (res->timed_out) {
        res->exit_code = -1;
    } else if (WIFEXITED(wait_status)) {
        res->exit_code = WEXITSTATUS(wait_status);
    } else if (WIFSIGNALED(wait_status)) {
        res->exit_code = 128 + WTERMSIG(wait_status);
    } else {
        res->exit_code = -1;
    }

    /* Final verdict state machine */
    int hard_failed = 0;
    if (res->timed_out) {
        hard_failed = 1;
        snprintf(res->code, sizeof(res->code), "TIMEOUT");
        if (res->last_stage[0]) {
            snprintf(res->message, sizeof(res->message), "timed out at stage '%s'", res->last_stage);
        } else {
            snprintf(res->message, sizeof(res->message), "timed out after %ds", plugin->timeout_sec);
        }
    } else if (cst.has_abort) {
        hard_failed = 1;
        snprintf(res->code, sizeof(res->code), "%s", cst.abort_code[0] ? cst.abort_code : "ABORT");
        snprintf(res->message, sizeof(res->message), "%s",
                 cst.abort_msg[0] ? cst.abort_msg : "plugin requested abort");
    } else if (res->exit_code != 0) {
        if (cst.has_warn_continue && plugin->allow_degrade) {
            res->outcome = PABL_OUTCOME_WARN_CONTINUE;
            snprintf(res->code, sizeof(res->code), "%s", cst.warn_code[0] ? cst.warn_code : "WARN");
            snprintf(res->message, sizeof(res->message), "%s",
                     cst.warn_msg[0] ? cst.warn_msg : "degraded with warning");
        } else {
            hard_failed = 1;
            snprintf(res->code, sizeof(res->code), "EXIT_%d", res->exit_code);
            char tail[220] = {0};
            read_tail_line_from_offset(log_path, log_start_off, tail, sizeof(tail));
            if (cst.warn_msg[0]) {
                snprintf(res->message, sizeof(res->message), "%s", cst.warn_msg);
            } else if (tail[0]) {
                snprintf(res->message, sizeof(res->message), "%s", tail);
            } else {
                snprintf(res->message, sizeof(res->message), "exited with code %d", res->exit_code);
            }
        }
    } else if (cst.has_warn_continue) {
        if (plugin->allow_degrade) {
            res->outcome = PABL_OUTCOME_WARN_CONTINUE;
            snprintf(res->code, sizeof(res->code), "%s", cst.warn_code[0] ? cst.warn_code : "WARN");
            snprintf(res->message, sizeof(res->message), "%s",
                     cst.warn_msg[0] ? cst.warn_msg : "completed with warning");
        } else {
            hard_failed = 1;
            snprintf(res->code, sizeof(res->code), "%s",
                     cst.warn_code[0] ? cst.warn_code : "DEGRADE_DENIED");
            snprintf(res->message, sizeof(res->message), "%s",
                     cst.warn_msg[0] ? cst.warn_msg : "warning degrade disallowed by policy");
        }
    } else {
        res->outcome = PABL_OUTCOME_OK;
        snprintf(res->code, sizeof(res->code), "OK");
        snprintf(res->message, sizeof(res->message), "%s", cst.info_msg);
    }

    if (hard_failed) {
        if (pabl_event_is_gate(ctx->event) && plugin->failure_policy == PABL_FAIL_CLOSED) {
            res->outcome = PABL_OUTCOME_ABORT;
        } else if (plugin->failure_policy == PABL_FAIL_OPEN) {
            res->outcome = PABL_OUTCOME_WARN_CONTINUE;
        } else {
            /* Non-gate event error: record ERROR state without blocking daemon */
            res->outcome = PABL_OUTCOME_ABORT;
        }
    }

    /* Persist runtime state snapshot */
    pabl_plugin_state_snap_t snap;
    (void)pabl_plugin_read_state(paths, plugin->id, &snap);
    if (res->outcome == PABL_OUTCOME_ABORT) {
        snprintf(snap.status, sizeof(snap.status), "ERROR");
    } else if (res->outcome == PABL_OUTCOME_WARN_CONTINUE) {
        snprintf(snap.status, sizeof(snap.status), "WARN");
    } else {
        snprintf(snap.status, sizeof(snap.status), "OK");
    }
    snprintf(snap.last_event, sizeof(snap.last_event), "%s", pabl_event_name(ctx->event));
    snprintf(snap.code, sizeof(snap.code), "%s", res->code);
    snprintf(snap.message, sizeof(snap.message), "%s", res->message);
    snap.updated_at = (int64_t)time(NULL);
    for (size_t i = 0; i < res->meta_count; i++) {
        upsert_meta(snap.metas, &snap.meta_count, res->metas[i].key, res->metas[i].val);
    }
    (void)pabl_plugin_write_state(paths, plugin->id, &snap);
    return 0;
}
