/* See COPYING.txt for license details. */

#include "subghz_keeloq_mfkeys.h"
#include <string.h>

static const char *model_name(uint8_t model)
{
    return model == 0u ? "ZX-730-750-1055" : "Pandora_M101";
}

static uint64_t synthetic_key(uint8_t model)
{
    return model == 0u ? 0x0123456789ABCDEFULL : 0x1032547698BADCFEULL;
}

uint32_t keeloq_mfkeys_count(void)
{
    return 2;
}

bool keeloq_mfkeys_load(void) { return true; }

bool keeloq_mfkeys_find(const char *name, KeeLoqMfrEntry *entry)
{
    for (uint8_t model = 0; model < 2u; model++) {
        if (strcmp(name, model_name(model)) == 0) {
            memset(entry, 0, sizeof(*entry));
            entry->key = synthetic_key(model);
            return true;
        }
    }
    return false;
}

bool keeloq_mfkeys_get_at(uint32_t index, KeeLoqMfrEntry *entry)
{
    if (index >= 2u || !entry)
        return false;
    memset(entry, 0, sizeof(*entry));
    strcpy(entry->name, model_name(index));
    entry->key = synthetic_key(index);
    entry->learn_type = KEELOQ_LEARN_SIMPLE;
    return true;
}
