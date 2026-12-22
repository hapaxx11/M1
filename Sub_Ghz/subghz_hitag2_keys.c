/* See COPYING.txt for license details. */

/* Flipper/doctor-firmware HiTag2 UID key-file parsing and verification. */

#include "subghz_hitag2_keys.h"
#include "subghz_hitag2_hell.h"
#include <stdio.h>
#include <string.h>

static bool ascii_ieq(const char *a, const char *b)
{
    if (!a || !b)
        return false;
    while (*a && *b)
    {
        char ca = *a++, cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 'a' + 'A');
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 'a' + 'A');
        if (ca != cb)
            return false;
    }
    return *a == *b;
}

SubGhzHitag2KeyOrder subghz_hitag2_key_protocol_order(const char *protocol)
{
    if (ascii_ieq(protocol, "Renault V1") || ascii_ieq(protocol, "Hitag2"))
        return HITAG2_KEY_ORDER_STANDARD;
    if (ascii_ieq(protocol, "Fiat V1") || ascii_ieq(protocol, "Fiat V2"))
        return HITAG2_KEY_ORDER_FIAT_BCM;
    return HITAG2_KEY_ORDER_UNKNOWN;
}

static uint8_t hex_digit(char c)
{
    if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
    if (c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10);
    if (c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10);
    return 0xFF;
}

static bool next_field(const char **cursor, const char **field, size_t *len)
{
    const char *p = *cursor;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    if (!*p || *p == '#')
        return false;
    const char *start = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n')
        p++;
    *field = start;
    *len = (size_t)(p - start);
    *cursor = p;
    return true;
}

static bool hex_field(const char *field, size_t len, uint8_t *out,
                      uint8_t bytes, bool *present)
{
    if (len == 1 && field[0] == '-')
    {
        *present = false;
        return true;
    }
    if (len != bytes * 2u)
        return false;
    for (uint8_t i = 0; i < bytes; i++)
    {
        const uint8_t hi = hex_digit(field[i * 2u]);
        const uint8_t lo = hex_digit(field[i * 2u + 1u]);
        if (hi > 15 || lo > 15)
            return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    *present = true;
    return true;
}

bool subghz_hitag2_key_parse_line(const char *line, uint32_t *uid,
                                  SubGhzHitag2KeyRecord *record)
{
    if (!line || !uid || !record)
        return false;
    memset(record, 0, sizeof(*record));
    const char *fields[4];
    size_t lens[4];
    const char *cursor = line;
    for (uint8_t i = 0; i < 4; i++)
        if (!next_field(&cursor, &fields[i], &lens[i]))
            return false;
    const char *extra;
    size_t extra_len;
    if (next_field(&cursor, &extra, &extra_len))
        return false;

    uint8_t uid_bytes[4], seed_bytes[4];
    bool uid_present, seed_present;
    if (!hex_field(fields[0], lens[0], uid_bytes, 4, &uid_present) ||
        !uid_present ||
        !hex_field(fields[1], lens[1], record->key, 6, &record->has_key) ||
        !hex_field(fields[3], lens[3], seed_bytes, 4, &seed_present))
        return false;
    *uid = ((uint32_t)uid_bytes[0] << 24) | ((uint32_t)uid_bytes[1] << 16) |
           ((uint32_t)uid_bytes[2] << 8) | uid_bytes[3];
    if (*uid == 0 || *uid == UINT32_MAX)
        return false;

    if (!(lens[2] == 1 && fields[2][0] == '-'))
    {
        uint32_t epoch = 0;
        if (lens[2] == 0)
            return false;
        for (size_t i = 0; i < lens[2]; i++)
        {
            if (fields[2][i] < '0' || fields[2][i] > '9')
                return false;
            epoch = epoch * 10u + (uint32_t)(fields[2][i] - '0');
        }
        record->epoch = record->has_key ? (epoch & HITAG2_KEY_EPOCH_MASK) : 0;
    }
    record->has_seed = seed_present;
    if (seed_present)
        record->seed = ((uint32_t)seed_bytes[0] << 24) |
                       ((uint32_t)seed_bytes[1] << 16) |
                       ((uint32_t)seed_bytes[2] << 8) | seed_bytes[3];
    return true;
}

void subghz_hitag2_key_format_line(char *out, size_t size, uint32_t uid,
                                   const SubGhzHitag2KeyRecord *record)
{
    if (!out || size == 0 || !record)
        return;
    char key[13], epoch[7], seed[9];
    if (record->has_key)
    {
        snprintf(key, sizeof(key), "%02X%02X%02X%02X%02X%02X",
                 record->key[0], record->key[1], record->key[2],
                 record->key[3], record->key[4], record->key[5]);
        snprintf(epoch, sizeof(epoch), "%lu",
                 (unsigned long)(record->epoch & HITAG2_KEY_EPOCH_MASK));
    }
    else
    {
        strcpy(key, "-");
        strcpy(epoch, "-");
    }
    if (record->has_seed)
        snprintf(seed, sizeof(seed), "%08lX", (unsigned long)record->seed);
    else
        strcpy(seed, "-");
    snprintf(out, size, "%08lX %s %s %s", (unsigned long)uid, key, epoch, seed);
}

void subghz_hitag2_key_rotate(const uint8_t in[6], uint8_t out[6])
{
    const uint8_t rotated[6] = {in[2], in[3], in[4], in[5], in[0], in[1]};
    memcpy(out, rotated, 6);
}

uint64_t subghz_hitag2_key_from_bytes(const uint8_t key[6])
{
    uint64_t value = 0;
    for (uint8_t i = 0; i < 6; i++)
        value = (value << 8) | key[i];
    return value;
}

void subghz_hitag2_key_to_bytes(uint64_t key, uint8_t out[6])
{
    for (uint8_t i = 0; i < 6; i++)
        out[i] = (uint8_t)(key >> (40u - i * 8u));
}

bool subghz_hitag2_key_verify(const SubGhzHitag2KeyRecord *record,
                              SubGhzHitag2KeyOrder order, uint32_t uid,
                              uint32_t counter, uint8_t button, uint32_t hop,
                              uint8_t epoch_attempts, uint8_t key_out[6],
                              uint32_t *epoch_out)
{
    if (!record || !record->has_key || order == HITAG2_KEY_ORDER_UNKNOWN ||
        epoch_attempts == 0)
        return false;
    for (uint8_t alternate = 0; alternate < 2; alternate++)
    {
        uint8_t candidate[6];
        if (alternate && order == HITAG2_KEY_ORDER_FIAT_BCM)
            subghz_hitag2_key_rotate(record->key, candidate);
        else if (alternate)
        {
            const uint8_t converted[6] = {record->key[4], record->key[5],
                                          record->key[0], record->key[1],
                                          record->key[2], record->key[3]};
            memcpy(candidate, converted, 6);
        }
        else
            memcpy(candidate, record->key, 6);
        uint8_t standard[6];
        if (order == HITAG2_KEY_ORDER_FIAT_BCM)
        {
            const uint8_t restored[6] = {candidate[4], candidate[5], candidate[0],
                                         candidate[1], candidate[2], candidate[3]};
            memcpy(standard, restored, 6);
        }
        else
            memcpy(standard, candidate, 6);
        const uint64_t key = subghz_hitag2_key_from_bytes(standard);
        for (uint8_t attempt = 0; attempt < epoch_attempts; attempt++)
        {
            const uint32_t epoch = (record->epoch + attempt) & HITAG2_KEY_EPOCH_MASK;
            const uint32_t counter_iv = (epoch << 10) | (counter & 0x03FFu);
            if (subghz_hitag2_hell_authenticator(key, uid, counter_iv,
                                                 button) == hop)
            {
                if (key_out)
                    memcpy(key_out, candidate, 6);
                if (epoch_out)
                    *epoch_out = epoch;
                return true;
            }
        }
    }
    return false;
}
