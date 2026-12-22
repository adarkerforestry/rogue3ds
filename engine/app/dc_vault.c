#include "dc_vault.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "dc_game.h"
#include "dc_later.h"
#include "dc_plat.h"

static struct {
    char *data; /* with its trailer */
    size_t size;
    VaultState state;
    int fixes;
} kept;
static unsigned put, written; /* how many were given to the card, and how many it has dealt with */
static bool failed;

static const char *card_path(void)
{
    static char path[120];
    if (path[0] == '\0') {
        snprintf(path, sizeof path, "%s/%s", plat_home(), dc_game.save_file);
    }
    return path;
}

void vault_load(void)
{
    free(kept.data);
    memset(&kept, 0, sizeof kept);
    if (dc_game.save == NULL) {
        return;
    }
    kept.data = later_read(card_path(), &kept.size);
    if (kept.data != NULL) {
        kept.state = dc_save_verify_memory(kept.data, kept.size, dc_game.save_format, &kept.fixes)
                         ? VAULT_WHOLE
                         : VAULT_DAMAGED;
    }
}

VaultState vault_state(void) { return kept.state; }
int vault_fixes(void) { return kept.fixes; }

const void *vault_data(size_t *size)
{
    *size = kept.state == VAULT_WHOLE ? kept.size - DC_SAVE_TRAILER : 0;
    return kept.state == VAULT_WHOLE ? kept.data : NULL;
}

static void on_card(bool good)
{
    plat_lock(LOCK_LATER);
    written++;
    failed = !good; /* an older one's failure doesn't matter once a newer one is there */
    plat_unlock(LOCK_LATER);
}

static bool send(void)
{
    char *copy = malloc(kept.size);
    if (copy == NULL) {
        return false;
    }
    memcpy(copy, kept.data, kept.size);
    plat_lock(LOCK_LATER);
    put++;
    plat_unlock(LOCK_LATER);
    if (later_replace(card_path(), copy, kept.size, on_card)) {
        return true;
    }
    on_card(false);
    return false;
}

bool vault_put(void *data, size_t size, int fixes)
{
    if (!dc_save_seal_memory(data, size, dc_game.save_format, fixes)) {
        free(data);
        return false;
    }
    free(kept.data);
    kept.data = data;
    kept.size = size + DC_SAVE_TRAILER;
    kept.state = VAULT_WHOLE;
    kept.fixes = fixes;
    return send();
}

void vault_drop(void)
{
    free(kept.data);
    memset(&kept, 0, sizeof kept);
    if (dc_game.save == NULL) {
        return;
    }
    plat_lock(LOCK_LATER);
    put++;
    plat_unlock(LOCK_LATER);
    later_remove(card_path(), on_card);
}

const char *vault_set_aside(void)
{
    static char name[40];
    char path[120];
    struct stat st;
    later_wait();
    for (unsigned i = 1; i < 10000; i++) {
        snprintf(name, sizeof name, i == 1 ? "damaged.save" : "damaged-%u.save", i);
        snprintf(path, sizeof path, "%s/%s", plat_home(), name);
        if (stat(path, &st) == 0) {
            continue;
        }
        if (errno == ENOENT && rename(card_path(), path) == 0) {
            vault_load();
            return name;
        }
        break;
    }
    return "";
}

bool vault_writing(void)
{
    plat_lock(LOCK_LATER);
    const bool writing = put != written;
    plat_unlock(LOCK_LATER);
    return writing;
}

bool vault_take_failure(void)
{
    plat_lock(LOCK_LATER);
    const bool was = failed && put == written;
    if (was) {
        failed = false;
    }
    plat_unlock(LOCK_LATER);
    return was && kept.state == VAULT_WHOLE;
}

bool vault_retry(void) { return kept.state == VAULT_WHOLE && send(); }
