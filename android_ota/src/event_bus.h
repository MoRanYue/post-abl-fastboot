#ifndef PABL_EVENT_BUS_H
#define PABL_EVENT_BUS_H

#include "plugin_mgr.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int                      aborted;
    int                      warn_count;
    int                      ran_count;
    int                      ok_count;
    char                     fail_plugin[49];
    char                     fail_code[48];
    char                     fail_msg[256];
    pabl_plugin_shadow_req_t shadows[PABL_MAX_PLUGIN_SHADOWS];
    size_t                   shadow_count;
} pabl_event_result_t;

void pabl_event_bus_set_logger(pabl_plugin_log_fn_t fn);
void pabl_event_make_tx_id(char *out, size_t out_sz);

int pabl_event_dispatch_sync(const pabl_plugin_paths_t *paths,
                             const pabl_plugin_exec_ctx_t *ctx,
                             const char *only_plugin_opt,
                             pabl_event_result_t *out_res);

int pabl_event_dispatch_async(const pabl_plugin_paths_t *paths,
                              const pabl_plugin_exec_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* PABL_EVENT_BUS_H */
