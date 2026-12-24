/* See COPYING.txt for license details. */

#include "unity.h"
#include "picopass_poller.h"
#include "picopass_keys.h"
#include "rfal_rf.h"
#include <string.h>

static rfalMode mock_mode;
static ReturnCode mock_set_mode_result;
static unsigned set_mode_calls;
static unsigned transceive_calls;
static uint32_t last_gt;
static uint32_t last_fdt_listen;
static uint32_t last_fdt_poll;
static uint32_t last_flags;
static uint32_t last_fwt;
static bool mock_secured;
static uint32_t mock_locked_mask;
static unsigned readcheck_calls;
static unsigned check_calls;
static bool mock_bad_auth_response;
static bool mock_reject_public_keys;
static bool recovered_kdf_seen;

static const uint8_t recovered_test_key[8] = {
    0x10, 0x21, 0x32, 0x43, 0x54, 0x65, 0x76, 0x67
};

static const uint8_t test_csn[8] = {
    0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08
};

void setUp(void)
{
    mock_mode = RFAL_MODE_POLL_NFCV;
    mock_set_mode_result = RFAL_ERR_NONE;
    set_mode_calls = 0;
    transceive_calls = 0;
    last_gt = 0;
    last_fdt_listen = 0;
    last_fdt_poll = 0;
    last_flags = 0;
    last_fwt = 0;
    mock_secured = false;
    mock_locked_mask = 0;
    readcheck_calls = 0;
    check_calls = 0;
    mock_bad_auth_response = false;
    mock_reject_public_keys = false;
    recovered_kdf_seen = false;
    picopass_poller_set_recovered_elite_key(NULL);
}

void tearDown(void) {}

ReturnCode rfalSetMode(rfalMode mode, rfalBitRate txBR, rfalBitRate rxBR)
{
    TEST_ASSERT_EQUAL(RFAL_BR_26p48, txBR);
    TEST_ASSERT_EQUAL(RFAL_BR_26p48, rxBR);
    set_mode_calls++;
    if(mock_set_mode_result == RFAL_ERR_NONE) {
        mock_mode = mode;
    }
    return mock_set_mode_result;
}

void rfalSetErrorHandling(rfalEHandling handling)
{
    TEST_ASSERT_EQUAL(RFAL_ERRORHANDLING_NONE, handling);
}

void rfalSetGT(uint32_t gt)
{
    last_gt = gt;
}

void rfalSetFDTListen(uint32_t fdtListen)
{
    last_fdt_listen = fdtListen;
}

void rfalSetFDTPoll(uint32_t fdtPoll)
{
    last_fdt_poll = fdtPoll;
}

static void mock_read_block(uint8_t block, uint8_t data[8])
{
    memset(data, 0xA0U + block, 8);
    if(block == PICOPASS_CFG_BLOCK) {
        memset(data, 0, 8);
        data[0] = mock_secured ? PICOPASS_MAX_APP_LIMIT : 7;
        data[7] = mock_secured ? 0 : PICOPASS_FUSE_CRYPT0;
    } else if(block == PICOPASS_AIA_BLOCK) {
        memset(data, 0xFF, 8);
    }
}

static void mock_crc_response(uint8_t *rx, uint16_t *rx_len, const uint8_t data[8])
{
    uint8_t crc[2];
    memcpy(rx, data, 8);
    picopass_crc(data, 8, crc);
    rx[8] = crc[0];
    rx[9] = crc[1];
    *rx_len = 10;
}

ReturnCode rfalTransceiveBlockingTxRx(
    uint8_t *tx, uint16_t tx_len, uint8_t *rx, uint16_t rx_size,
    uint16_t *rx_len, uint32_t flags, uint32_t fwt)
{
    uint8_t block_data[8];
    (void)rx_size;
    transceive_calls++;
    last_flags = flags;
    last_fwt = fwt;

    if(mock_mode != RFAL_MODE_POLL_PICOPASS) {
        return RFAL_ERR_CRC;
    }

    switch(tx[0]) {
    case PICOPASS_CMD_ACTALL:
        return RFAL_ERR_FRAMING;
    case PICOPASS_CMD_IDENTIFY:
        if(tx_len == 1) {
            mock_crc_response(rx, rx_len, test_csn);
            return RFAL_ERR_NONE;
        }
        if((mock_locked_mask & ((uint32_t)1U << tx[1])) != 0) {
            return RFAL_ERR_TIMEOUT;
        }
        mock_read_block(tx[1], block_data);
        mock_crc_response(rx, rx_len, block_data);
        return RFAL_ERR_NONE;
    case PICOPASS_CMD_SELECT:
        mock_crc_response(rx, rx_len, test_csn);
        return RFAL_ERR_NONE;
    case PICOPASS_CMD_READCHECK_KD:
        readcheck_calls++;
        memset(rx, 0x5C, 8);
        *rx_len = 8;
        return RFAL_ERR_CRC;
    case PICOPASS_CMD_CHECK:
        check_calls++;
        memset(rx, mock_bad_auth_response ||
                   (mock_reject_public_keys && check_calls <= 2U * PICOPASS_NUM_KEYS)
                       ? 0x5A : 0xA5, 4);
        *rx_len = 4;
        return RFAL_ERR_CRC;
    default:
        return RFAL_ERR_PROTO;
    }
}

bool settings_show_key_blocks(void)
{
    return false;
}

void picopass_iclass_calc_div_key(const uint8_t csn[8], const uint8_t key[8], uint8_t div_key[8])
{
    (void)csn; (void)key;
    memset(div_key, 0x6D, 8);
}

void picopass_iclass_calc_div_key_elite(const uint8_t csn[8], const uint8_t key[8], uint8_t div_key[8])
{
    (void)csn;
    if(memcmp(key, recovered_test_key, 8) == 0) recovered_kdf_seen = true;
    memset(div_key, 0xE1, 8);
}

void picopass_iclass_calc_mac(const uint8_t ccnr[12], const uint8_t div_key[8], uint8_t mac[4])
{
    (void)ccnr; (void)div_key;
    memset(mac, 0x4A, 4);
}

void picopass_iclass_calc_tag_mac(const uint8_t ccnr[12], const uint8_t div_key[8], uint8_t mac[4])
{
    (void)ccnr; (void)div_key;
    memset(mac, 0xA5, 4);
}

void picopass_iclass_calc_update_mac(uint8_t block, const uint8_t data[8], const uint8_t key[8], uint8_t mac[4])
{
    (void)block; (void)data; (void)key;
    memset(mac, 0x87, 4);
}

static void test_read_configures_picopass_mode_and_timing(void)
{
    rfalNfcDevice dev = {0};
    PicopassData data;

    TEST_ASSERT_EQUAL(PICOPASS_READ_OK, picopass_poller_read(&dev, &data));
    TEST_ASSERT_EQUAL_UINT(1, set_mode_calls);
    TEST_ASSERT_EQUAL(RFAL_MODE_POLL_PICOPASS, mock_mode);
    TEST_ASSERT_EQUAL_UINT32(RFAL_GT_PICOPASS, last_gt);
    TEST_ASSERT_EQUAL_UINT32(RFAL_FDT_LISTEN_PICOPASS_POLLER, last_fdt_listen);
    TEST_ASSERT_EQUAL_UINT32(RFAL_FDT_POLL_PICOPASS_POLLER, last_fdt_poll);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(test_csn, data.csn, sizeof(test_csn));
    TEST_ASSERT_EQUAL_UINT8(7, data.block_count);
    TEST_ASSERT_TRUE(picopass_block_valid(&data, PICOPASS_CSN_BLOCK));
    TEST_ASSERT_TRUE(picopass_block_valid(&data, 6));
    TEST_ASSERT_FALSE(picopass_block_valid(&data, PICOPASS_KD_BLOCK));
    TEST_ASSERT_FALSE(picopass_block_valid(&data, PICOPASS_KC_BLOCK));
    TEST_ASSERT_TRUE(transceive_calls > 0);
    TEST_ASSERT_BITS(RFAL_TXRX_FLAGS_CRC_RX_MANUAL | RFAL_TXRX_FLAGS_NFCV_FLAG_MANUAL,
                     RFAL_TXRX_FLAGS_CRC_RX_MANUAL | RFAL_TXRX_FLAGS_NFCV_FLAG_MANUAL,
                     last_flags);
    TEST_ASSERT_EQUAL_UINT32(100000U, last_fwt);
}

static void test_secured_2k_legacy_kd_read_preserves_locked_blocks(void)
{
    rfalNfcDevice dev = {0};
    PicopassData data;
    mock_secured = true;
    mock_locked_mask = ((uint32_t)1U << 20) | ((uint32_t)1U << 29) |
                       ((uint32_t)1U << 31);

    TEST_ASSERT_EQUAL(PICOPASS_READ_OK, picopass_poller_read(&dev, &data));
    TEST_ASSERT_EQUAL_UINT8(PICOPASS_MAX_APP_LIMIT, data.block_count);
    TEST_ASSERT_TRUE(data.secured);
    TEST_ASSERT_TRUE(data.legacy);
    TEST_ASSERT_TRUE(data.auth_success);
    TEST_ASSERT_TRUE(picopass_diversified_key_present(data.div_key));
    TEST_ASSERT_EQUAL_UINT(1, readcheck_calls);
    TEST_ASSERT_EQUAL_UINT(1, check_calls);
    TEST_ASSERT_TRUE(picopass_block_valid(&data, PICOPASS_KD_BLOCK));
    TEST_ASSERT_FALSE(picopass_block_valid(&data, PICOPASS_KC_BLOCK));
    TEST_ASSERT_TRUE(picopass_block_valid(&data, 6));
    TEST_ASSERT_FALSE(picopass_block_valid(&data, 20));
    TEST_ASSERT_FALSE(picopass_block_valid(&data, 29));
    TEST_ASSERT_FALSE(picopass_block_valid(&data, 31));

    unsigned valid_count = 0;
    for(uint8_t block = 0; block < PICOPASS_MAX_APP_LIMIT; block++) {
        if(picopass_block_valid(&data, block)) {
            valid_count++;
        }
    }
    TEST_ASSERT_EQUAL_UINT(28, valid_count);
}

static void test_wrong_tag_mac_is_not_authentication_success(void)
{
    rfalNfcDevice dev = {0};
    PicopassData data;
    mock_secured = true;
    mock_bad_auth_response = true;

    TEST_ASSERT_EQUAL(PICOPASS_READ_ERR_AUTH, picopass_poller_read(&dev, &data));
    TEST_ASSERT_EQUAL_UINT(PICOPASS_NUM_KEYS,
                           sizeof(picopass_key_list) / sizeof(picopass_key_list[0]));
    TEST_ASSERT_FALSE(data.auth_success);
    TEST_ASSERT_EQUAL_UINT(2U * PICOPASS_NUM_KEYS, readcheck_calls);
    TEST_ASSERT_EQUAL_UINT(2U * PICOPASS_NUM_KEYS, check_calls);
    TEST_ASSERT_TRUE(picopass_block_valid(&data, PICOPASS_CSN_BLOCK));
    TEST_ASSERT_TRUE(picopass_block_valid(&data, PICOPASS_CFG_BLOCK));
    TEST_ASSERT_FALSE(picopass_block_valid(&data, PICOPASS_KD_BLOCK));
}

static void test_recovered_elite_key_is_used_after_public_dictionaries(void)
{
    rfalNfcDevice dev = {0};
    PicopassData data;
    mock_secured = true;
    mock_reject_public_keys = true;
    picopass_poller_set_recovered_elite_key(recovered_test_key);

    TEST_ASSERT_EQUAL(PICOPASS_READ_OK, picopass_poller_read(&dev, &data));
    TEST_ASSERT_TRUE(recovered_kdf_seen);
    TEST_ASSERT_TRUE(data.auth_success);
    TEST_ASSERT_EQUAL_UINT(2U * PICOPASS_NUM_KEYS + 1U, check_calls);
}

static void test_mode_failure_stops_before_transceive(void)
{
    rfalNfcDevice dev = {0};
    PicopassData data;
    mock_set_mode_result = RFAL_ERR_IO;

    TEST_ASSERT_EQUAL(PICOPASS_READ_ERR_NO_CARD, picopass_poller_read(&dev, &data));
    TEST_ASSERT_EQUAL_UINT(1, set_mode_calls);
    TEST_ASSERT_EQUAL_UINT(0, transceive_calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_read_configures_picopass_mode_and_timing);
    RUN_TEST(test_secured_2k_legacy_kd_read_preserves_locked_blocks);
    RUN_TEST(test_wrong_tag_mac_is_not_authentication_success);
    RUN_TEST(test_recovered_elite_key_is_used_after_public_dictionaries);
    RUN_TEST(test_mode_failure_stops_before_transceive);
    return UNITY_END();
}
