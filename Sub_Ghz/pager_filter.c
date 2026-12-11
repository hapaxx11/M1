/* See COPYING.txt for license details. */

#include "pager_filter.h"

#include <stddef.h>

PagerKindFilter pager_message_kind(const pager_message_t *message)
{
    if (message == NULL)
        return PAGER_KIND_FILTER_ALL;
    if (message->protocol == PAGER_PROTOCOL_POCSAG)
    {
        if (message->function == 0U)
            return PAGER_KIND_FILTER_NUMERIC;
        if (message->function == 1U)
            return PAGER_KIND_FILTER_TONE;
        return PAGER_KIND_FILTER_ALPHA;
    }

    switch (message->function)
    {
        case 3U:
        case 4U:
        case 7U:
            return PAGER_KIND_FILTER_NUMERIC;
        case 1U:
        case 2U:
            return PAGER_KIND_FILTER_TONE;
        case 6U:
            return PAGER_KIND_FILTER_BINARY;
        default:
            return PAGER_KIND_FILTER_ALPHA;
    }
}

const char *pager_kind_filter_name(PagerKindFilter kind)
{
    static const char *const names[PAGER_KIND_FILTER_COUNT] = {
        "All", "Alpha", "Numeric", "Tone", "Binary",
    };
    return kind < PAGER_KIND_FILTER_COUNT ? names[kind] : names[0];
}

bool pager_filter_accepts(const pager_message_t *message,
                          bool address_enabled, uint32_t address,
                          PagerKindFilter kind)
{
    if (message == NULL || kind >= PAGER_KIND_FILTER_COUNT)
        return false;
    if (address_enabled && message->ric != address)
        return false;
    return kind == PAGER_KIND_FILTER_ALL || pager_message_kind(message) == kind;
}
