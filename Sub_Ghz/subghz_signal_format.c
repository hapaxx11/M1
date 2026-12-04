/* See COPYING.txt for license details. */

/*
 * subghz_signal_format.c
 *
 * Polymorphic Info-screen renderers — see subghz_signal_format.h for the
 * full contract.  Pure-logic; host-testable.
 *
 * M1 Project — Hapax fork
 */

#include "subghz_signal_format.h"
#include "subghz_signal_fields.h"
#include "subghz_nice_flor_s.h"
#include "subghz_nice_flor_s_table_builtin.h"
#include "subghz_alutech_at_4n_table_builtin.h"

#include <stdio.h>
#include <string.h>

/*============================================================================*/
/* Small append helper — writes a NUL-terminated chunk into a fixed buffer    */
/* with explicit length tracking so we never overrun and always NUL-terminate */
/*============================================================================*/

static void buf_append(char *buf, size_t buflen, size_t *used,
                       const char *src)
{
    if (!buf || buflen == 0 || !src || !used) return;
    if (*used >= buflen - 1) return;   /* buffer already full (NUL slot reserved) */

    size_t avail = buflen - 1 - *used;
    size_t len   = strlen(src);
    if (len > avail) len = avail;

    memcpy(buf + *used, src, len);
    *used += len;
    buf[*used] = '\0';
}

/*============================================================================*/
/* KeeLoq-family renderer                                                     */
/*============================================================================*/

void subghz_signal_format_keeloq_info(const SubGhzSignalView *view,
                                       char                   *buf,
                                       size_t                  buflen)
{
    /* Always NUL-terminate when we can — protects against callers that
     * forget to zero the buffer. */
    if (buf && buflen > 0)
        buf[0] = '\0';

    if (!view || !buf || buflen < 2)
        return;

    size_t used = 0;
    char   tmp[40];

    /* Header line: "Proto: <name>" — use a safe fallback when NULL. */
    const char *proto = view->protocol ? view->protocol : "?";
    snprintf(tmp, sizeof(tmp), "Proto: %s\n", proto);
    buf_append(buf, buflen, &used, tmp);

    /* Field decomposition — only succeeds for recognised KeeLoq-family names.
     * On failure the extractor zero-initialises fields, so we fall back to
     * a raw key dump rather than producing a misleading "Serial: 0x0". */
    subghz_keeloq_fields_t fields = {0};
    bool ok = subghz_signal_fields_keeloq_extract(view->protocol,
                                                   view->key,
                                                   &fields);
    if (!ok)
    {
        snprintf(tmp, sizeof(tmp), "Key: 0x%08lX%08lX\n",
                 (unsigned long)((view->key >> 32) & 0xFFFFFFFFUL),
                 (unsigned long)( view->key        & 0xFFFFFFFFUL));
        buf_append(buf, buflen, &used, tmp);
        return;
    }

    snprintf(tmp, sizeof(tmp), "Serial: 0x%07lX\n",
             (unsigned long)(fields.serial & 0x0FFFFFFFUL));
    buf_append(buf, buflen, &used, tmp);

    snprintf(tmp, sizeof(tmp), "Button: 0x%X\n",
             (unsigned)(fields.button & 0x0F));
    buf_append(buf, buflen, &used, tmp);

    snprintf(tmp, sizeof(tmp), "EncHop: 0x%08lX",
             (unsigned long)fields.enc_hop);
    buf_append(buf, buflen, &used, tmp);
}

static size_t format_begin(const SubGhzSignalView *view, char *buf, size_t buflen)
{
    if (buf && buflen > 0)
        buf[0] = '\0';
    if (!view || !buf || buflen < 2)
        return 0;
    size_t used = 0;
    char tmp[48];
    snprintf(tmp, sizeof(tmp), "Proto: %s\n", view->protocol ? view->protocol : "?");
    buf_append(buf, buflen, &used, tmp);
    return used;
}

static void format_raw_key(const SubGhzSignalView *view, char *buf, size_t buflen,
                           size_t *used)
{
    char tmp[48];
    snprintf(tmp, sizeof(tmp), "Key: 0x%08lX%08lX",
             (unsigned long)((view->key >> 32) & 0xFFFFFFFFUL),
             (unsigned long)(view->key & 0xFFFFFFFFUL));
    buf_append(buf, buflen, used, tmp);
}

void subghz_signal_format_nice_flor_s_info(const SubGhzSignalView *view,
                                            char *buf, size_t buflen)
{
    size_t used = format_begin(view, buf, buflen);
    if (!view || !buf || buflen < 2)
        return;
    char tmp[48];
    subghz_nice_flor_s_fields_t fields;
    if (!subghz_signal_fields_is_nice_flor_s(view->protocol))
    {
        format_raw_key(view, buf, buflen, &used);
        return;
    }
    (void)subghz_signal_fields_nice_flor_s_extract(view->key, &fields);
    snprintf(tmp, sizeof(tmp), "Button: 0x%X  Repeat: 0x%X\n",
             fields.button & 0x0F, fields.repeat & 0x0F);
    buf_append(buf, buflen, &used, tmp);
    if (nice_flor_s_table_builtin_available())
    {
        uint64_t plain = nice_flor_s_decrypt(fields.enc_payload,
                                              nice_flor_s_table_builtin);
        snprintf(tmp, sizeof(tmp), "Serial: 0x%07lX\n",
                 (unsigned long)((plain >> 16) & 0x0FFFFFFFUL));
        buf_append(buf, buflen, &used, tmp);
        snprintf(tmp, sizeof(tmp), "Counter: %u", (unsigned)(plain & 0xFFFFU));
        buf_append(buf, buflen, &used, tmp);
    }
    else
    {
        buf_append(buf, buflen, &used, "Serial: table?\nCounter: table?");
    }
}

void subghz_signal_format_came_atomo_info(const SubGhzSignalView *view,
                                           char *buf, size_t buflen)
{
    size_t used = format_begin(view, buf, buflen);
    if (!view || !buf || buflen < 2)
        return;
    char tmp[48];
    subghz_came_atomo_fields_t fields;
    if (!subghz_signal_fields_is_came_atomo(view->protocol))
    {
        format_raw_key(view, buf, buflen, &used);
        return;
    }
    (void)subghz_signal_fields_came_atomo_extract(view->key, &fields);
    snprintf(tmp, sizeof(tmp), "Serial: 0x%08lX\n", (unsigned long)fields.serial);
    buf_append(buf, buflen, &used, tmp);
    snprintf(tmp, sizeof(tmp), "Button: 0x%X  BtnCnt: 0x%02X\n",
             fields.button & 0x0F, fields.cnt_2 & 0x7F);
    buf_append(buf, buflen, &used, tmp);
    snprintf(tmp, sizeof(tmp), "Counter: %u", fields.counter);
    buf_append(buf, buflen, &used, tmp);
}

void subghz_signal_format_alutech_at_4n_info(const SubGhzSignalView *view,
                                              char *buf, size_t buflen)
{
    size_t used = format_begin(view, buf, buflen);
    if (!view || !buf || buflen < 2)
        return;
    char tmp[48];
    if (!subghz_signal_fields_is_alutech_at_4n(view->protocol))
    {
        format_raw_key(view, buf, buflen, &used);
        return;
    }
    if (!alutech_at_4n_table_builtin_available())
    {
        buf_append(buf, buflen, &used, "Serial: table?\nCounter: table?");
        return;
    }
    subghz_alutech_at_4n_fields_t fields;
    if (!subghz_signal_fields_alutech_at_4n_extract(
            view->key, alutech_at_4n_table_builtin, &fields))
        return;
    snprintf(tmp, sizeof(tmp), "Serial: 0x%08lX\n", (unsigned long)fields.serial);
    buf_append(buf, buflen, &used, tmp);
    snprintf(tmp, sizeof(tmp), "Button: 0x%02X\n", fields.button);
    buf_append(buf, buflen, &used, tmp);
    snprintf(tmp, sizeof(tmp), "Counter: %u", fields.counter);
    buf_append(buf, buflen, &used, tmp);
}

void subghz_signal_format_phoenix_v2_info(const SubGhzSignalView *view,
                                           char *buf, size_t buflen)
{
    size_t used = format_begin(view, buf, buflen);
    if (!view || !buf || buflen < 2)
        return;
    char tmp[48];
    subghz_phoenix_v2_fields_t fields;
    if (!subghz_signal_fields_is_phoenix_v2(view->protocol))
    {
        format_raw_key(view, buf, buflen, &used);
        return;
    }
    (void)subghz_signal_fields_phoenix_v2_extract(view->key, &fields);
    snprintf(tmp, sizeof(tmp), "Serial: 0x%08lX\n", (unsigned long)fields.serial);
    buf_append(buf, buflen, &used, tmp);
    snprintf(tmp, sizeof(tmp), "Button: 0x%X\n", fields.button & 0x0F);
    buf_append(buf, buflen, &used, tmp);
    snprintf(tmp, sizeof(tmp), "Counter: %u", fields.counter);
    buf_append(buf, buflen, &used, tmp);
}
