/* See COPYING.txt for license details. */

#include "unity.h"
#include "mfc_crypto1.h"
#include "rfal_rf.h"
#include <string.h>

static rfalTransceiveContext s_ctx;
static uint8_t s_packed[2][21];
static uint16_t s_bits[2];
static uint8_t s_ack;
static uint8_t s_tx_count;
static ReturnCode s_rx_error;

void setUp(void)
{
    memset(&s_ctx, 0, sizeof(s_ctx));
    memset(s_packed, 0, sizeof(s_packed));
    memset(s_bits, 0, sizeof(s_bits));
    s_ack = 0x0A;
    s_tx_count = 0;
    s_rx_error = RFAL_ERR_NONE;
}
void tearDown(void) {}

uint32_t HAL_GetTick(void) { return 0; }

ReturnCode rfalTransceiveBlockingTxRx(uint8_t *txBuf, uint16_t txBufLen,
    uint8_t *rxBuf, uint16_t rxBufLen, uint16_t *actLen, uint32_t flags, uint32_t fwt)
{
    (void)txBuf; (void)txBufLen; (void)rxBuf; (void)rxBufLen;
    (void)actLen; (void)flags; (void)fwt;
    return RFAL_ERR_TIMEOUT;
}
ReturnCode rfalSetMode(rfalMode mode, rfalBitRate txBR, rfalBitRate rxBR)
{
    (void)mode; (void)txBR; (void)rxBR;
    return RFAL_ERR_NONE;
}
void rfalSetErrorHandling(rfalEHandling handling) { (void)handling; }
void rfalSetGT(uint32_t gt) { (void)gt; }
void rfalSetFDTListen(uint32_t fdtListen) { (void)fdtListen; }
void rfalSetFDTPoll(uint32_t fdtPoll) { (void)fdtPoll; }

ReturnCode rfalStartTransceive(const rfalTransceiveContext *ctx)
{
    if (s_tx_count < 2) {
        s_packed[s_tx_count][0] = 0;
        if (ctx->txBufLen <= sizeof(s_packed[s_tx_count]) * 8U)
            memcpy(s_packed[s_tx_count], ctx->txBuf, (ctx->txBufLen + 7U) / 8U);
        s_bits[s_tx_count] = ctx->txBufLen;
    }
    s_tx_count++;
    s_ctx = *ctx;
    return RFAL_ERR_NONE;
}
bool rfalIsTransceiveInTx(void) { return false; }
ReturnCode rfalGetTransceiveStatus(void) { return RFAL_ERR_NONE; }
ReturnCode rfalTransceiveBlockingRx(void)
{
    if (s_ctx.rxBuf && s_ctx.rxRcvdLen) {
        s_ctx.rxBuf[0] = s_ack;
        *s_ctx.rxRcvdLen = 4;
    }
    return s_rx_error;
}

static void append_crc(uint8_t *frame, uint8_t length)
{
    uint16_t crc = 0x6363U;
    for (uint8_t i = 0; i < length; i++) {
        uint8_t bt = frame[i] ^ (uint8_t)crc;
        bt ^= (uint8_t)(bt << 4);
        crc = (crc >> 8) ^ ((uint16_t)bt << 8) ^ ((uint16_t)bt << 3) ^ ((uint16_t)bt >> 4);
    }
    frame[length] = (uint8_t)crc;
    frame[length + 1U] = (uint8_t)(crc >> 8);
}

void test_mfc_write_encrypts_command_and_data_and_checks_both_acks(void)
{
    crypto1_state_t state;
    crypto1_init(&state, 0xA0A1A2A3A4A5ull);
    crypto1_state_t expected_state = state;
    uint8_t data[MFC_BLOCK_SIZE];
    for (uint8_t i = 0; i < sizeof(data); i++) data[i] = i;

    TEST_ASSERT_TRUE(mfc_write_block_crypto(&state, 4, data));
    TEST_ASSERT_EQUAL_UINT8(2, s_tx_count);
    TEST_ASSERT_EQUAL_UINT16(36, s_bits[0]);
    TEST_ASSERT_EQUAL_UINT16(162, s_bits[1]);

    uint8_t command[4] = {0xA0, 4, 0, 0};
    uint8_t expected[21];
    uint16_t expected_bits;
    append_crc(command, 2);
    TEST_ASSERT_TRUE(mfc_crypto1_pack_frame(&expected_state, command, 4,
        expected, sizeof(expected), &expected_bits));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, s_packed[0], 5);

    uint8_t payload[18];
    memcpy(payload, data, 16);
    append_crc(payload, 16);
    TEST_ASSERT_TRUE(mfc_crypto1_pack_frame(&expected_state, payload, 18,
        expected, sizeof(expected), &expected_bits));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, s_packed[1], 21);
}

void test_mfc_write_rejects_nak_and_rf_failures(void)
{
    uint8_t data[MFC_BLOCK_SIZE] = {0};
    crypto1_state_t state;
    crypto1_init(&state, 0xA0A1A2A3A4A5ull);
    s_ack = 0;
    TEST_ASSERT_FALSE(mfc_write_block_crypto(&state, 4, data));
    TEST_ASSERT_EQUAL_UINT8(1, s_tx_count);

    setUp();
    crypto1_init(&state, 0xA0A1A2A3A4A5ull);
    s_rx_error = RFAL_ERR_TIMEOUT;
    TEST_ASSERT_FALSE(mfc_write_block_crypto(&state, 4, data));
    TEST_ASSERT_EQUAL_UINT8(1, s_tx_count);

    setUp();
    TEST_ASSERT_FALSE(mfc_write_block_crypto(NULL, 4, data));
    TEST_ASSERT_FALSE(mfc_write_block_crypto(&state, 4, NULL));
    TEST_ASSERT_EQUAL_UINT8(0, s_tx_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_mfc_write_encrypts_command_and_data_and_checks_both_acks);
    RUN_TEST(test_mfc_write_rejects_nak_and_rf_failures);
    return UNITY_END();
}
