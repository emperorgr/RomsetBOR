/*
 * RomsetBOR self-update: GitHub release check, SHA-256 verification, zip
 * staging and the hidden romsetbor-updater.exe hand-off. Windows only in
 * practice; the public API stays linkable on other platforms.
 */

#ifndef ROMSETBOR_SELF_UPDATE_H
#define ROMSETBOR_SELF_UPDATE_H

#include <stddef.h>
#include <stdint.h>

#define SU_MAX_ASSETS 16

typedef struct
{
    char name[256];
    char url[2048];
    unsigned long long size;
} SuAsset;

typedef struct
{
    char tag[128];
    char name[256];
    char notes[8192];
    char published[64];
    char html_url[512];
    SuAsset assets[SU_MAX_ASSETS];
    int asset_count;
} SuRelease;

typedef struct
{
    int ok;
    int update_available;
    char installed[64];
    char latest[128];
    SuRelease release;
    int asset_index;
    char asset_name[256];
    char error[512];
} SuCheck;

const char *su_installed_version(void);

int su_is_studio_launch(void);
void su_set_studio_launch(int forced);

/* Resolved API base (environment override or https://api.github.com). */
void su_api_base(char *out, size_t size);

/* Read /releases/latest and pick the Windows engine zip. Never downloads the zip. */
int su_check_update(const char *installed, SuCheck *out);

/*
 * Verify SHA256SUMS.txt (or the .sha256 asset), download the zip, verify it,
 * extract it next to the executable and start romsetbor-updater.exe hidden.
 * When update_pubkey.h holds a key, the release must also carry "<asset>.sig"
 * and its ECDSA P-256 signature must verify, or the install is refused.
 * The helper waits for this process to exit before touching engine files.
 * Returns 0 when the helper was started. Nothing in the target folder is
 * modified on any failure.
 */
int su_install_update(const SuCheck *check, const char *exe_dir, int relaunch,
                      int argc, char **argv, char *err, size_t errsize);

/* Schedule restore of the newest backups\updates\<timestamp> folder via the helper. */
int su_rollback_update(const char *exe_dir, int relaunch, int argc, char **argv,
                       char *err, size_t errsize);

/* Newest backup folder name under backups\updates, or "" when none. */
void su_latest_backup_name(const char *exe_dir, char *out, size_t size);

/* Save the new check-at-startup option while leaving all other config lines untouched. */
int su_save_config_option(const char *config_path, const char *key, int on);

#endif
