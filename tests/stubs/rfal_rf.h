/* Minimal stub for rfal_rf.h used by host-side unit tests.
 * Only provides the types and constants needed by mfc_crypto1.c's
 * mfc_auth() and mfc_read_block_crypto() — those functions are not
 * exercised in host tests, so function bodies are dummies. */
#ifndef RFAL_RF_H
#define RFAL_RF_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef int ReturnCode;
#define RFAL_ERR_NONE            0
#define RFAL_ERR_TIMEOUT         1
#define RFAL_ERR_IO              2
#define RFAL_ERR_PARAM           3
#define RFAL_ERR_CRC             4
#define RFAL_ERR_FRAMING         5
#define RFAL_ERR_PROTO           6
#define RFAL_ERR_INCOMPLETE_BYTE 7
#define RFAL_ERR_BUSY            8

typedef enum {
    RFAL_MODE_POLL_NFCV = 7,
    RFAL_MODE_POLL_PICOPASS = 8,
} rfalMode;

typedef enum {
    RFAL_BR_26p48 = 0xEC,
} rfalBitRate;

typedef enum {
    RFAL_ERRORHANDLING_NONE = 0,
} rfalEHandling;

#define RFAL_GT_PICOPASS                  rfalConvMsTo1fc(1U)
#define RFAL_FDT_LISTEN_PICOPASS_POLLER   3400U
#define RFAL_FDT_POLL_PICOPASS_POLLER     1790U

/* TXRX flags */
typedef enum {
    RFAL_TXRX_FLAGS_CRC_TX_AUTO   = (0U<<0),
    RFAL_TXRX_FLAGS_CRC_TX_MANUAL = (1U<<0),
    RFAL_TXRX_FLAGS_CRC_RX_KEEP   = (1U<<1),
    RFAL_TXRX_FLAGS_CRC_RX_REMV   = (0U<<1),
    RFAL_TXRX_FLAGS_CRC_RX_MANUAL = (1U<<7),
    RFAL_TXRX_FLAGS_NFCIP1_ON     = (1U<<2),
    RFAL_TXRX_FLAGS_NFCIP1_OFF    = (0U<<2),
    RFAL_TXRX_FLAGS_AGC_ON        = (0U<<3),
    RFAL_TXRX_FLAGS_AGC_OFF       = (1U<<3),
    RFAL_TXRX_FLAGS_PAR_RX_REMV   = (0U<<4),
    RFAL_TXRX_FLAGS_PAR_TX_AUTO   = (0U<<5),
    RFAL_TXRX_FLAGS_PAR_TX_NONE   = (1U<<5),
    RFAL_TXRX_FLAGS_NFCV_FLAG_AUTO  = (0U<<6),
    RFAL_TXRX_FLAGS_NFCV_FLAG_MANUAL = (1U<<6),
} rfalTxRxFlags;

#define RFAL_TXRX_FLAGS_DEFAULT  ((uint32_t)RFAL_TXRX_FLAGS_CRC_TX_AUTO | \
    (uint32_t)RFAL_TXRX_FLAGS_CRC_RX_REMV | \
    (uint32_t)RFAL_TXRX_FLAGS_NFCIP1_OFF | \
    (uint32_t)RFAL_TXRX_FLAGS_AGC_ON | \
    (uint32_t)RFAL_TXRX_FLAGS_PAR_RX_REMV | \
    (uint32_t)RFAL_TXRX_FLAGS_PAR_TX_AUTO | \
    (uint32_t)RFAL_TXRX_FLAGS_NFCV_FLAG_AUTO)

static inline uint32_t rfalConvMsTo1fc(uint32_t ms) { return ms * 13560U; }

#ifdef RFAL_RF_TEST_EXTERNAL
ReturnCode rfalTransceiveBlockingTxRx(
    uint8_t *txBuf, uint16_t txBufLen,
    uint8_t *rxBuf, uint16_t rxBufLen,
    uint16_t *actLen, uint32_t flags, uint32_t fwt);
ReturnCode rfalSetMode(rfalMode mode, rfalBitRate txBR, rfalBitRate rxBR);
void rfalSetErrorHandling(rfalEHandling handling);
void rfalSetGT(uint32_t gt);
void rfalSetFDTListen(uint32_t fdtListen);
void rfalSetFDTPoll(uint32_t fdtPoll);
#else
static inline ReturnCode rfalTransceiveBlockingTxRx(
    uint8_t *txBuf, uint16_t txBufLen,
    uint8_t *rxBuf, uint16_t rxBufLen,
    uint16_t *actLen, uint32_t flags, uint32_t fwt)
{
    (void)txBuf; (void)txBufLen; (void)rxBuf; (void)rxBufLen;
    (void)actLen; (void)flags; (void)fwt;
    return RFAL_ERR_TIMEOUT;
}
static inline ReturnCode rfalSetMode(rfalMode mode, rfalBitRate txBR, rfalBitRate rxBR)
{
    (void)mode; (void)txBR; (void)rxBR;
    return RFAL_ERR_NONE;
}
static inline void rfalSetErrorHandling(rfalEHandling handling) { (void)handling; }
static inline void rfalSetGT(uint32_t gt) { (void)gt; }
static inline void rfalSetFDTListen(uint32_t fdtListen) { (void)fdtListen; }
static inline void rfalSetFDTPoll(uint32_t fdtPoll) { (void)fdtPoll; }
#endif

typedef struct {
    uint8_t *txBuf;
    uint16_t txBufLen;
    uint8_t *rxBuf;
    uint16_t rxBufLen;
    uint16_t *rxRcvdLen;
    uint32_t flags;
    uint32_t fwt;
} rfalTransceiveContext;

#ifdef RFAL_RF_TEST_EXTERNAL
ReturnCode rfalStartTransceive(const rfalTransceiveContext *ctx);
bool rfalIsTransceiveInTx(void);
ReturnCode rfalGetTransceiveStatus(void);
ReturnCode rfalTransceiveBlockingRx(void);
#else
static inline ReturnCode rfalStartTransceive(const rfalTransceiveContext *ctx)
{
    (void)ctx;
    return RFAL_ERR_TIMEOUT;
}
static inline bool rfalIsTransceiveInTx(void) { return false; }
static inline ReturnCode rfalGetTransceiveStatus(void) { return RFAL_ERR_TIMEOUT; }
static inline ReturnCode rfalTransceiveBlockingRx(void) { return RFAL_ERR_TIMEOUT; }
#endif

#endif /* RFAL_RF_H */
