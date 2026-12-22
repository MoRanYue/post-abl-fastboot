#ifndef PABL_PLUGIN_ZIP_H
#define PABL_PLUGIN_ZIP_H

#include "plugin_mgr.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char plugin_id[49];
    char name[65];
    char version[33];
    char install_dir[PATH_MAX];
    int  had_customize;
    int  was_upgrade;
    int  files_extracted;
} pabl_plugin_install_result_t;

int pabl_plugin_install_zip(const pabl_plugin_paths_t *paths,
                            const char *zip_path,
                            int active_slot,
                            const char *byname_dir,
                            const char *device_key,
                            pabl_plugin_install_result_t *out_res,
                            char *err,
                            size_t err_sz);

int pabl_plugin_remove_user(const pabl_plugin_paths_t *paths,
                            const char *plugin_id,
                            int purge_data,
                            char *err,
                            size_t err_sz);

#ifdef __cplusplus
}
#endif

#endif /* PABL_PLUGIN_ZIP_H */
