#ifndef PABL_PLUGIN_MGR_H
#define PABL_PLUGIN_MGR_H

#include "common.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PABL_EVT_SHADOW_PREPARE = 0,
    PABL_EVT_BOOT_COMPLETED,
    PABL_EVT_CONFIG_RELOAD,
    PABL_EVT_UE_HOOK_READY,
    PABL_EVT_OTA_PRE_START,
    PABL_EVT_OTA_PRE_MIGRATE,
    PABL_EVT_OTA_POST_MIGRATE,
    PABL_EVT_OTA_SLOT_SWITCHED,
    PABL_EVT_OTA_MIGRATE_FAILED,
    PABL_EVT_OTA_RESET,
    PABL_EVT_SHUTDOWN,
    PABL_EVT_COUNT
} pabl_event_id_t;

#define PABL_EVT_BIT(ev) (1U << (unsigned int)(ev))

typedef enum {
    PABL_PLUGIN_SRC_MODULE = 0,
    PABL_PLUGIN_SRC_USER,
    PABL_PLUGIN_SRC_USER_OVERRIDE
} pabl_plugin_source_t;

typedef enum {
    PABL_FAIL_CLOSED = 0,
    PABL_FAIL_OPEN
} pabl_failure_policy_t;

typedef enum {
    PABL_OUTCOME_OK = 0,
    PABL_OUTCOME_WARN_CONTINUE,
    PABL_OUTCOME_ABORT,
    PABL_OUTCOME_SKIPPED
} pabl_plugin_outcome_t;

typedef struct {
    char mod_dir[PATH_MAX];
    char data_dir[PATH_MAX];
    char run_dir[PATH_MAX];
    char pabl_bin[PATH_MAX];
    int  host_test_mode;
} pabl_plugin_paths_t;

typedef struct {
    char                  id[49];
    char                  name[65];
    char                  version[33];
    char                  description[161];
    pabl_plugin_source_t  source;
    int                   enabled;
    int                   has_override;
    int                   priority;
    uint32_t              event_mask;
    char                  entry_rel[128];
    char                  dir_path[PATH_MAX];
    char                  entry_abs[PATH_MAX];
    int                   timeout_sec;
    pabl_failure_policy_t failure_policy;
    int                   allow_degrade;
    char                  managed_parts[PABL_MAX_PLUGIN_MANAGED_PARTS][32];
    size_t                managed_part_count;
    int                   has_schema;
    int                   has_web_ui;
    int                   valid;
    char                  invalid_reason[160];
} pabl_plugin_desc_t;

typedef struct {
    char key[49];
    char val[512];
} pabl_plugin_setting_kv_t;

typedef struct {
    char plugin_id[49];
    char part_base[32];
    char backing_path[PATH_MAX];
    char selinux_ctx[96];
} pabl_plugin_shadow_req_t;

typedef struct {
    char key[48];
    char val[192];
} pabl_plugin_kv_t;

typedef struct {
    pabl_event_id_t event;
    char            tx_id[64];
    int             active_slot;
    int             target_slot;
    char            byname_dir[PATH_MAX];
    char            device_key[64];
    int             ksud_restore_init_boot;
    int             ksud_patch_ota;
    char            ksud_kmi[64];
    char            fail_stage[64];
    char            fail_plugin[64];
    char            fail_code[48];
    char            fail_msg[256];
    int             budget_ms;
} pabl_plugin_exec_ctx_t;

typedef struct {
    pabl_plugin_outcome_t    outcome;
    int                      exit_code;
    int                      timed_out;
    char                     code[48];
    char                     message[256];
    char                     last_stage[128];
    pabl_plugin_shadow_req_t shadows[PABL_MAX_PLUGIN_SHADOWS];
    size_t                   shadow_count;
    pabl_plugin_kv_t         metas[PABL_MAX_PLUGIN_META];
    size_t                   meta_count;
} pabl_plugin_run_result_t;

typedef struct {
    char             status[16];
    char             last_event[32];
    char             code[48];
    char             message[256];
    int64_t          updated_at;
    pabl_plugin_kv_t metas[PABL_MAX_PLUGIN_META];
    size_t           meta_count;
} pabl_plugin_state_snap_t;

typedef void (*pabl_plugin_log_fn_t)(const char *level, const char *fmt, ...);

void pabl_plugin_set_logger(pabl_plugin_log_fn_t fn);

const char *pabl_event_name(pabl_event_id_t ev);
int pabl_event_from_name(const char *name, pabl_event_id_t *out_ev);
int pabl_event_is_gate(pabl_event_id_t ev);
const char *pabl_plugin_source_name(pabl_plugin_source_t src);
const char *pabl_failure_policy_name(pabl_failure_policy_t pol);

void pabl_plugin_paths_init(pabl_plugin_paths_t *paths, const char *pabl_bin_opt);
int pabl_plugin_id_valid(const char *id);
int pabl_plugin_part_name_valid(const char *part);
int pabl_plugin_code_valid(const char *code);
void pabl_plugin_sanitize_line(const char *in, char *out, size_t out_sz);

size_t pabl_plugin_discover(const pabl_plugin_paths_t *paths,
                            pabl_plugin_desc_t *out,
                            size_t max_out);

int pabl_plugin_set_override_enabled(const pabl_plugin_paths_t *paths,
                                     const char *plugin_id,
                                     int enabled,
                                     char *err,
                                     size_t err_sz);

int pabl_plugin_is_part_managed(const pabl_plugin_desc_t *plugins,
                                size_t count,
                                const char *part_base,
                                char *owner_out,
                                size_t owner_sz);

int pabl_plugin_run_one(const pabl_plugin_paths_t *paths,
                        const pabl_plugin_desc_t *plugin,
                        const pabl_plugin_exec_ctx_t *ctx,
                        pabl_plugin_run_result_t *res);

int pabl_plugin_write_state(const pabl_plugin_paths_t *paths,
                            const char *plugin_id,
                            const pabl_plugin_state_snap_t *snap);

int pabl_plugin_read_state(const pabl_plugin_paths_t *paths,
                           const char *plugin_id,
                           pabl_plugin_state_snap_t *snap);

int pabl_plugin_record_external_report(const pabl_plugin_paths_t *paths,
                                       const char *plugin_id,
                                       const char *event_name,
                                       const char *level,
                                       const char *code,
                                       const char *msg);

int pabl_plugin_setting_key_valid(const char *key);
int pabl_plugin_read_asset(const pabl_plugin_desc_t *plugin,
                           const char *rel_path,
                           size_t max_bytes,
                           char **out_buf,
                           size_t *out_len,
                           char *err,
                           size_t err_sz);

int pabl_plugin_read_settings(const pabl_plugin_paths_t *paths,
                              const char *plugin_id,
                              pabl_plugin_setting_kv_t *out,
                              size_t max_out,
                              size_t *out_count);

int pabl_plugin_write_settings(const pabl_plugin_paths_t *paths,
                               const char *plugin_id,
                               const char **set_keys,
                               const char **set_vals,
                               size_t set_cnt,
                               const char **unset_keys,
                               size_t unset_cnt,
                               char *err,
                               size_t err_sz);

char *pabl_b64_encode_alloc(const uint8_t *in, size_t len);
int pabl_b64_decode_str(const char *in, char *out, size_t out_sz);

int pabl_send_shell_notification(const char *title,
                                 const char *body,
                                 const char *tag_opt,
                                 uint32_t uid,
                                 int force,
                                 const char *cmd_bin_opt,
                                 char *err,
                                 size_t err_sz);

int pabl_send_shell_notification_async(const char *title,
                                       const char *body,
                                       const char *tag_opt,
                                       uint32_t uid,
                                       int force,
                                       const char *cmd_bin_opt);

#ifdef __cplusplus
}
#endif

#endif /* PABL_PLUGIN_MGR_H */
