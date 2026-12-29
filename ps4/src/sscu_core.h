#ifndef SSCU_CORE_H
#define SSCU_CORE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SSCU_VERSION "0.24.1"
#define SSCU_TITLE_ID "SSCU00001"
#define SSCU_DEFAULT_BASE_URL "https://foxtrotdev.github.io/secret-stash-catalogs-updater"

#define SSCU_UPDATER_DIR "/data/SecretStashCatalogsUpdater"
#define SSCU_CONFIG_PATH SSCU_UPDATER_DIR "/config.txt"
#define SSCU_SETTINGS_PATH SSCU_UPDATER_DIR "/settings.txt"
#define SSCU_SOURCES_PATH SSCU_UPDATER_DIR "/sources.txt"
#define SSCU_LOG_PATH SSCU_UPDATER_DIR "/sscu.log"
#define SSCU_LAST_SYNC_PATH SSCU_UPDATER_DIR "/last_sync.txt"
#define SSCU_BACKUP_DIR SSCU_UPDATER_DIR "/backup"
#define SSCU_PKG_PATH "/data/pkg/SecretStashCatalogsUpdater-update.pkg"
#define SSCU_BOOTSTRAP_LOCAL_PATH SSCU_UPDATER_DIR "/bootstrap.json"
#define SSCU_BOOTSTRAP_CACHE_PATH SSCU_UPDATER_DIR "/bootstrap.resolved.json"
#define SSCU_CATALOG_TIMES_PATH SSCU_UPDATER_DIR "/catalog_times.txt"

#define SSCU_MAX_MANIFEST_CATS 16
#define SSCU_MAX_CHECKS 40
#define SSCU_MAX_CUSTOM 32
#define SSCU_SOURCE_MAX_LEN 241
#define SSCU_SOURCE_LABEL_MAX_LEN 41

enum {
    SSCU_CHK_SKIP = 0,
    SSCU_CHK_OK = 1,
    SSCU_CHK_WARN = 2,
    SSCU_CHK_FAIL = 3,
};

enum {
    SSCU_APP_NONE = 0,
    SSCU_APP_UNAVAILABLE,
    SSCU_APP_DOWNLOAD_FAILED,
    SSCU_APP_SIZE_MISMATCH,
    SSCU_APP_HASH_MISMATCH,
    SSCU_APP_NO_SPACE,
    SSCU_APP_BAD_MAGIC,
    SSCU_APP_SAVED_TO_PKG,
    SSCU_APP_INSTALLED_PENDING,
};

typedef struct SscuCheck {
    char name[64];
    char detail[256];
    int status;
} SscuCheck;

typedef struct SscuCustomResult {
    char source[256];
    char name[64];
    char status[16]; /* remote | local | fail */
    char detail[160];
} SscuCustomResult;

typedef struct SscuCatalogResult {
    char name[80];
    char status[24]; /* unchanged | updated | failed */
} SscuCatalogResult;

typedef struct SscuSourceList {
    int count;
    char items[SSCU_MAX_CUSTOM][SSCU_SOURCE_MAX_LEN];
    char labels[SSCU_MAX_CUSTOM][SSCU_SOURCE_LABEL_MAX_LEN];
} SscuSourceList;

typedef struct SscuSyncResult {
    int ok;
    int fail;
    int dialog_init;
    int net_init;
    int catalog_count;
    SscuCatalogResult catalogs[SSCU_MAX_MANIFEST_CATS];
    int remote_count;
    char source[16];
    char base_url[256];
    char mirror_url[256];
    char manifest_url[512];
    char config_source[16];
    char bootstrap_source[16];
    char remote_version[32];
    char ui_mode[16];
    char app_source[16];
    char source_host[16];
    int manifest_ok;
    int updated_count;
    int unchanged_count;
    int failed_count;
    int backups_count;
    int checks_ok;
    int checks_warn;
    int checks_fail;
    int check_count;
    SscuCheck checks[SSCU_MAX_CHECKS];
    int app_state;
    char app_update[32];
    char pkg_path[512];
    int custom_count;
    SscuCustomResult custom[SSCU_MAX_CUSTOM];
} SscuSyncResult;

typedef void (*SscuProgressCb)(const char *message, int percent);

void sscu_ensure_dirs(void);
int sscu_cleanup_legacy_catalogs(void);
void sscu_set_ui_context(const char *mode, int dialog_init);
void sscu_set_progress_cb(SscuProgressCb cb);
void sscu_log(const char *level, const char *fmt, ...);
int sscu_load_config(char *base, size_t bsz, char *mirror, size_t msz);
int sscu_net_init_base(void);
int sscu_load_base_url(char *out, size_t outsz);
int sscu_resolve_config(char *base, size_t bsz, char *mirror, size_t msz,
                        char *manifest_url, size_t musz, char *config_source,
                        size_t csz, char *bootstrap_source, size_t bsz2,
                        int allow_network);
void sscu_bootstrap_source_info(const char *config_source,
                                const char *bootstrap_source, char *type,
                                size_t tsz, char *target, size_t wsz);
int sscu_save_base_url_override(const char *base_url);
int sscu_clear_config_override(void);
void sscu_run_checks(SscuSyncResult *r);
void sscu_run_sync(SscuSyncResult *r);
const char *sscu_app_state_name(int state);
const char *sscu_check_label(int status);
int sscu_file_stat(const char *path, unsigned long long *size, long long *mtime);
void sscu_record_catalog_time(const char *name);
int sscu_file_json_ok(const char *path);
int sscu_read_text_file(const char *path, char *buf, size_t bufsz);
int sscu_free_bytes(const char *path, unsigned long long *out);

int sscu_validate_source(const char *source);
void sscu_sanitize_source_label(const char *in, char *out, size_t outsz);
int sscu_load_sources(SscuSourceList *list);
int sscu_save_sources(const SscuSourceList *list);
void sscu_derive_custom_name(const char *source, int index, char *out, size_t outsz);

void sscu_load_language(char *out, size_t outsz);
int sscu_save_language(const char *lang);

#ifdef __cplusplus
}
#endif

#endif
