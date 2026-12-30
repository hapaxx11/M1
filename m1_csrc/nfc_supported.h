/* See COPYING.txt for license details. */

#ifndef NFC_SUPPORTED_H_
#define NFC_SUPPORTED_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "nfc_mosgortrans.h"

#define NFC_SUPPORTED_MYKEY_HISTORY_MAX 8U
#define NFC_SUPPORTED_SMARTRIDER_TRIPS_MAX 10U

typedef enum {
    NFC_SUPPORTED_NONE = 0,
    NFC_SUPPORTED_TRT,
    NFC_SUPPORTED_SONICARE,
    NFC_SUPPORTED_MYKEY,
    NFC_SUPPORTED_CSC,
    NFC_SUPPORTED_HWORLD,
    NFC_SUPPORTED_METROMONEY,
    NFC_SUPPORTED_WASHCITY,
    NFC_SUPPORTED_MICROEL,
    NFC_SUPPORTED_MIZIP,
    NFC_SUPPORTED_HI,
    NFC_SUPPORTED_AIME,
    NFC_SUPPORTED_TWO_CITIES,
    NFC_SUPPORTED_BANAPASS,
    NFC_SUPPORTED_UMARSH,
    NFC_SUPPORTED_MYKI,
    NFC_SUPPORTED_ITSO,
    NFC_SUPPORTED_ALL_IN_ONE,
    NFC_SUPPORTED_HID,
    NFC_SUPPORTED_OPAL,
    NFC_SUPPORTED_SMARTRIDER,
    NFC_SUPPORTED_BIP,
    NFC_SUPPORTED_CHARLIECARD,
    NFC_SUPPORTED_KAZAN,
    NFC_SUPPORTED_GALLAGHER,
    NFC_SUPPORTED_ZOLOTAYA_KORONA,
    NFC_SUPPORTED_ZOLOTAYA_ONLINE,
    NFC_SUPPORTED_SKYLANDERS,
    NFC_SUPPORTED_DISNEY_INFINITY,
    NFC_SUPPORTED_SAFLOK,
    NFC_SUPPORTED_CLIPPER,
    NFC_SUPPORTED_PLANTAIN,
    NFC_SUPPORTED_VENTRA,
    NFC_SUPPORTED_TROIKA,
    NFC_SUPPORTED_SOCIAL_MOSCOW,
    NFC_SUPPORTED_SZPPK,
    NFC_SUPPORTED_SKPPK,
    NFC_SUPPORTED_SEVPPK,
    NFC_SUPPORTED_AIC,
} nfc_supported_type_t;

typedef enum {
    NFC_SONICARE_HEAD_UNKNOWN = 0,
    NFC_SONICARE_HEAD_WHITE,
} nfc_sonicare_head_t;

typedef struct {
    uint16_t year;
    uint16_t credit;
    uint8_t month;
    uint8_t day;
} nfc_supported_mykey_transaction_t;

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
} nfc_supported_datetime_t;

typedef struct {
    nfc_supported_datetime_t datetime;
    uint16_t amount;
} nfc_supported_bip_transaction_t;

typedef struct {
    nfc_supported_datetime_t datetime;
    uint16_t gate;
    uint16_t amount;
    bool fare;
} nfc_supported_charlie_transaction_t;

typedef struct {
    nfc_supported_datetime_t valid_from;
    nfc_supported_datetime_t valid_until;
    nfc_supported_datetime_t tap_time;
    uint64_t system_number;
    uint16_t departure;
    uint16_t destination;
    uint16_t trip_start;
    uint16_t trip_end;
    uint8_t marker;
    uint8_t rides;
    uint8_t status;
    uint8_t direction;
    uint8_t count;
} nfc_supported_plantain_ticket_t;

typedef struct {
    nfc_supported_datetime_t datetime;
    uint16_t location;
    uint8_t sequence;
    uint8_t line;
    uint8_t type;
    uint8_t minutes_active;
} nfc_supported_ventra_transaction_t;

typedef struct {
    const uint8_t *data;
    size_t data_length;
    uint32_t declared_size;
    uint8_t file_type;
} nfc_supported_desfire_file_t;

typedef struct {
    uint32_t timestamp;
    uint16_t cost;
    uint16_t year;
    char route[5];
    uint8_t month;
    uint8_t day;
    bool tap_on;
} nfc_supported_smartrider_trip_t;

typedef struct {
    nfc_supported_type_t type;
    uint64_t card_number;
    uint32_t seconds_brushed;
    uint32_t serial;
    uint32_t troika_number;
    uint32_t troika_balance;
    uint32_t terminal_number;
    uint32_t operation_count;
    uint32_t card_uid;
    uint32_t balance;
    int32_t balance_cents;
    uint16_t previous_balance;
    uint16_t refill_balance;
    uint16_t refill_times;
    uint16_t card_lives;
    uint16_t sale_year;
    uint16_t production_year;
    uint8_t sale_month;
    uint8_t sale_day;
    uint8_t sale_hour;
    uint8_t sale_minute;
    uint8_t production_month;
    uint8_t production_day;
    uint8_t region_number;
    uint8_t credential_bits;
    uint8_t check_digit;
    uint8_t transport_mode;
    uint8_t transport_usage;
    uint8_t weekly_journeys;
    bool auto_topup;
    bool blocked;
    uint8_t refill_counter;
    uint8_t history_count;
    nfc_sonicare_head_t head_type;
    bool bricked;
    bool blank;
    bool lock_id;
    bool new_card;
    bool vip;
    bool value_valid;
    bool access_bcd_valid;
    bool access_preamble_valid;
    uint8_t value_mode;
    uint8_t room_floor;
    uint8_t room_number;
    nfc_supported_datetime_t check_in;
    nfc_supported_datetime_t expires;
    nfc_supported_datetime_t valid_to;
    nfc_supported_datetime_t last_refill;
    uint8_t access_code[10];
    uint8_t checksum[8];
    uint8_t magic[6];
    char card_text[19];
    nfc_supported_mykey_transaction_t history[NFC_SUPPORTED_MYKEY_HISTORY_MAX];
    uint16_t purchase_cost;
    uint16_t auto_load_threshold;
    uint16_t auto_load_value;
    uint8_t concession;
    uint8_t tariff;
    uint8_t smartrider_trip_count;
    nfc_supported_smartrider_trip_t smartrider_trips[NFC_SUPPORTED_SMARTRIDER_TRIPS_MAX];
    uint16_t bip_flags;
    nfc_supported_datetime_t bip_trip_window;
    uint8_t bip_top_up_count;
    uint8_t bip_charge_count;
    nfc_supported_bip_transaction_t bip_top_ups[3];
    nfc_supported_bip_transaction_t bip_charges[3];
    uint16_t charlie_type;
    uint16_t facility;
    uint16_t zk_sequence;
    uint16_t zk_tariff;
    uint16_t zk_refill_counter;
    uint16_t zk_refill_machine;
    uint32_t zk_refill_amount;
    uint32_t zk_validator;
    uint32_t zk_previous_balance;
    nfc_supported_datetime_t zk_last_trip;
    uint8_t zk_status;
    uint8_t zk_discount;
    uint8_t zk_track;
    uint8_t zk_validator_letter;
    char zk_card_text[24];
    uint16_t saflok_property;
    uint16_t saflok_key_record;
    uint16_t saflok_sequence;
    uint16_t saflok_pass_level;
    uint8_t saflok_key_id;
    uint8_t saflok_level;
    uint8_t saflok_days;
    uint8_t saflok_flags;
    bool saflok_checksum_valid;
    const uint8_t *clipper_history;
    uint8_t clipper_history_records[16];
    uint8_t clipper_history_count;
    uint16_t clipper_agency;
    uint16_t clipper_vehicle;
    uint16_t clipper_zone_on;
    uint16_t clipper_zone_off;
    uint16_t plantain_validator;
    uint16_t plantain_fare;
    uint32_t plantain_payment_amount;
    uint8_t plantain_metro;
    uint8_t plantain_ground;
    bool plantain_ppk_keys;
    nfc_supported_datetime_t plantain_last_trip;
    nfc_supported_datetime_t plantain_last_payment;
    nfc_supported_plantain_ticket_t plantain_tickets[2];
    uint16_t ventra_tvm;
    nfc_supported_datetime_t ventra_soft_expiry;
    nfc_supported_ventra_transaction_t ventra_transactions[2];
    uint8_t ventra_product;
    uint8_t ventra_state;
    uint8_t ventra_rides;
    uint8_t ventra_current;
    bool ventra_pass;
    nfc_mosgortrans_record_t mosgortrans[3];
    uint64_t social_number;
    uint64_t social_omc;
    uint32_t social_code;
    uint8_t social_region;
    uint8_t social_control;
    nfc_supported_charlie_transaction_t charlie_transactions[10];
    uint8_t aic_vendor;
    uint8_t aic_access_code[20];
    uint8_t aic_serial[6];
    bool aic_data_valid;
    bool aic_serial_valid;
    bool aic_crc_valid;
} nfc_supported_result_t;

const char *nfc_supported_smartrider_concession(uint8_t token);
const char *nfc_supported_aic_vendor(uint8_t vendor);
const char *nfc_supported_kazan_tariff(uint8_t tariff);
const char *nfc_supported_zolotaya_online_tariff(uint16_t tariff);
const char *nfc_supported_opal_mode(uint8_t mode, uint8_t usage);
const char *nfc_supported_opal_usage(uint8_t usage);
void nfc_supported_skylanders_key(const uint8_t uid[4], uint8_t sector, uint8_t key[6]);
void nfc_supported_disney_key(const uint8_t uid[7], uint8_t key[6]);
void nfc_supported_saflok_key(const uint8_t uid[4], uint8_t key[6]);
const char *nfc_supported_saflok_level(uint8_t level);
const char *nfc_supported_saflok_days(uint8_t days);

bool nfc_supported_parse(const uint8_t *data, size_t length,
                         const uint8_t *valid_bits, size_t valid_bits_bytes,
                         nfc_supported_result_t *out);
bool nfc_supported_parse_felica(const uint8_t pmm[8], const uint8_t *data, size_t length,
                                const uint8_t *valid_bits, size_t valid_bits_bytes,
                                nfc_supported_result_t *out);
bool nfc_supported_parse_ventra(const uint8_t *data, size_t length,
                                const uint8_t *valid_bits, size_t valid_bits_bytes,
                                const nfc_supported_datetime_t *now,
                                nfc_supported_result_t *out);

bool nfc_supported_parse_st25tb(uint8_t type, const uint8_t *data, size_t length,
                                const uint8_t *valid_bits, size_t valid_bits_bytes,
                                const uint8_t *system_otp, nfc_supported_result_t *out);

bool nfc_supported_parse_classic(const uint8_t *data, size_t length,
                                 const uint8_t *valid_bits, size_t valid_bits_bytes,
                                 const uint8_t *uid, size_t uid_len,
                                 nfc_supported_result_t *out);

bool nfc_supported_parse_ultralight_c(bool ultralight_c, const uint8_t *data, size_t length,
                                      const uint8_t *valid_bits, size_t valid_bits_bytes,
                                      nfc_supported_result_t *out);

bool nfc_supported_parse_myki(const nfc_supported_desfire_file_t *file,
                              nfc_supported_result_t *out);
bool nfc_supported_parse_itso(const nfc_supported_desfire_file_t *file,
                              nfc_supported_result_t *out);
bool nfc_supported_parse_opal(const nfc_supported_desfire_file_t *file,
                              nfc_supported_result_t *out);
bool nfc_supported_parse_clipper(const nfc_supported_desfire_file_t *identity,
                                 const nfc_supported_desfire_file_t *cash,
                                 const nfc_supported_desfire_file_t *index,
                                 const nfc_supported_desfire_file_t *history,
                                 bool mobile, nfc_supported_result_t *out);
bool nfc_supported_clipper_event(const uint8_t *history, uint8_t record_number,
                                 nfc_supported_result_t *out);

#endif /* NFC_SUPPORTED_H_ */
