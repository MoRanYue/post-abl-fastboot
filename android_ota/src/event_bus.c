#define _GNU_SOURCE
#include "event_bus.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static pabl_plugin_log_fn_t g_eb_log_fn = NULL;
static uint64_t g_tx_seq = 0;

void pabl_event_bus_set_logger(pabl_plugin_log_fn_t fn)
{
    g_eb_log_fn = fn;
    pabl_plugin_set_logger(fn);
}

static void eb_log(const char *level, const char *fmt, ...)
{
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_eb_log_fn) {
        g_eb_log_fn(level, "%s", buf);
    } else {
        fprintf(stderr, "[event_bus][%s] %s\n", level, buf);
    }
}

static int64_t eb_monotonic_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

void pabl_event_make_tx_id(char *out, size_t out_sz)
{
    if (!out || out_sz == 0) return;
    uint64_t seq = __atomic_add_fetch(&g_tx_seq, 1ULL, __ATOMIC_RELAXED);
    snprintf(out, out_sz, "%lld-%llu", (long long)time(NULL), (unsigned long long)seq);
}

int pabl_event_dispatch_sync(const pabl_plugin_paths_t *paths,
                             const pabl_plugin_exec_ctx_t *ctx_in,
                             const char *only_plugin_opt,
                             pabl_event_result_t *out_res)
{
    pabl_event_result_t local_res;
    pabl_event_result_t *res = out_res ? out_res : &local_res;
    memset(res, 0, sizeof(*res));

    if (!paths || !ctx_in) return -1;

    pabl_plugin_desc_t plugins[PABL_MAX_PLUGINS];
    size_t count = pabl_plugin_discover(paths, plugins, PABL_MAX_PLUGINS);
    if (count == 0) {
        return 0;
    }

    pabl_plugin_exec_ctx_t ctx = *ctx_in;
    if (!ctx.tx_id[0]) {
        pabl_event_make_tx_id(ctx.tx_id, sizeof(ctx.tx_id));
    }

    int64_t start_ms = eb_monotonic_ms();
    int total_budget_ms = ctx.budget_ms;
    int is_gate = pabl_event_is_gate(ctx.event);

    for (size_t i = 0; i < count; i++) {
        const pabl_plugin_desc_t *p = &plugins[i];
        if (only_plugin_opt && only_plugin_opt[0] && strcmp(p->id, only_plugin_opt) != 0) {
            continue;
        }
        if (!p->valid) {
            if (p->enabled) {
                pabl_plugin_state_snap_t snap;
                memset(&snap, 0, sizeof(snap));
                snprintf(snap.status, sizeof(snap.status), "INVALID");
                snprintf(snap.last_event, sizeof(snap.last_event), "%s", pabl_event_name(ctx.event));
                snprintf(snap.code, sizeof(snap.code), "INVALID_PLUGIN");
                snprintf(snap.message, sizeof(snap.message), "%s", p->invalid_reason);
                snap.updated_at = (int64_t)time(NULL);
                (void)pabl_plugin_write_state(paths, p->id, &snap);
                eb_log("WARN", "skipping invalid plugin '%s': %s", p->id, p->invalid_reason);
            }
            continue;
        }
        if (!p->enabled) {
            continue;
        }
        if ((p->event_mask & PABL_EVT_BIT(ctx.event)) == 0) {
            continue;
        }

        pabl_plugin_exec_ctx_t run_ctx = ctx;
        if (total_budget_ms > 0) {
            int64_t elapsed = eb_monotonic_ms() - start_ms;
            int rem = total_budget_ms - (int)elapsed;
            if (rem <= 500) {
                eb_log("ERROR", "event %s exhausted total budget (%d ms) before plugin '%s'",
                       pabl_event_name(ctx.event), total_budget_ms, p->id);
                if (is_gate && p->failure_policy == PABL_FAIL_CLOSED) {
                    res->aborted = 1;
                    snprintf(res->fail_plugin, sizeof(res->fail_plugin), "%s", p->id);
                    snprintf(res->fail_code, sizeof(res->fail_code), "BUDGET_EXHAUSTED");
                    snprintf(res->fail_msg, sizeof(res->fail_msg),
                             "event %s budget exhausted before plugin '%s'",
                             pabl_event_name(ctx.event), p->id);
                    return -1;
                }
                break;
            }
            run_ctx.budget_ms = rem;
        }

        pabl_plugin_run_result_t r;
        (void)pabl_plugin_run_one(paths, p, &run_ctx, &r);
        res->ran_count++;

        for (size_t s = 0; s < r.shadow_count && res->shadow_count < PABL_MAX_PLUGIN_SHADOWS; s++) {
            int dup = 0;
            for (size_t k = 0; k < res->shadow_count; k++) {
                if (strcmp(res->shadows[k].part_base, r.shadows[s].part_base) == 0) {
                    eb_log("WARN", "plugin[%s] shadow '%s' conflicts with plugin[%s]; keeping first",
                           p->id, r.shadows[s].part_base, res->shadows[k].plugin_id);
                    dup = 1;
                    break;
                }
            }
            if (!dup) {
                res->shadows[res->shadow_count++] = r.shadows[s];
            }
        }

        if (r.outcome == PABL_OUTCOME_OK) {
            res->ok_count++;
        } else if (r.outcome == PABL_OUTCOME_WARN_CONTINUE) {
            res->warn_count++;
            eb_log("WARN", "plugin[%s] (%s) continued with warning (%s): %s",
                   p->id, pabl_event_name(ctx.event), r.code, r.message);
        } else if (r.outcome == PABL_OUTCOME_ABORT) {
            if (!res->fail_plugin[0]) {
                snprintf(res->fail_plugin, sizeof(res->fail_plugin), "%s", p->id);
                snprintf(res->fail_code, sizeof(res->fail_code), "%s", r.code);
                snprintf(res->fail_msg, sizeof(res->fail_msg), "%s", r.message);
            }
            eb_log("ERROR", "plugin[%s] (%s) failed (%s): %s",
                   p->id, pabl_event_name(ctx.event), r.code, r.message);
            if (is_gate) {
                res->aborted = 1;
                return -1;
            }
        }
    }

    return 0;
}

typedef struct {
    pabl_plugin_paths_t    paths;
    pabl_plugin_exec_ctx_t ctx;
} async_dispatch_arg_t;

static void *async_dispatch_thread(void *arg)
{
    async_dispatch_arg_t *a = (async_dispatch_arg_t *)arg;
    if (!a) return NULL;
    pabl_event_result_t res;
    (void)pabl_event_dispatch_sync(&a->paths, &a->ctx, NULL, &res);
    free(a);
    return NULL;
}

int pabl_event_dispatch_async(const pabl_plugin_paths_t *paths,
                              const pabl_plugin_exec_ctx_t *ctx)
{
    if (!paths || !ctx) return -1;
    async_dispatch_arg_t *a = (async_dispatch_arg_t *)malloc(sizeof(*a));
    if (!a) return -1;
    a->paths = *paths;
    a->ctx = *ctx;
    if (!a->ctx.tx_id[0]) {
        pabl_event_make_tx_id(a->ctx.tx_id, sizeof(a->ctx.tx_id));
    }

    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    int rc = pthread_create(&th, &attr, async_dispatch_thread, a);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        free(a);
        return -1;
    }
    return 0;
}
