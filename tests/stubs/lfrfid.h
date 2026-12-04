/* Minimal lfrfid.h stub for host-side unit tests. */
#ifndef LFRFID_H_STUB
#define LFRFID_H_STUB

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "t5577.h"

#define ENCODED_DATA_MAX 7200

#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif

typedef enum {
    LFRFID_EDGE_UNKNOWN = 0,
    LFRFID_EDGE_RISE,
    LFRFID_EDGE_FALL,
} lfrfid_edge_t;

typedef struct {
    uint16_t t_us;
    uint16_t edge;
} lfrfid_evt_t;

/* Batch size for edge buffering */
#define LFR_BATCH_ITEMS   60
#define FRAME_CHUNK_SIZE  (LFR_BATCH_ITEMS)

/* Tag info placeholder (not used by manchester/parser tests) */
#define LFRFID_TAG_DATA_MAX_SIZE 28
typedef struct {
	uint8_t  uid[LFRFID_TAG_DATA_MAX_SIZE];
	uint8_t  protocol;
	uint16_t bitrate;
	uint8_t  modulation;
	uint8_t  encoding;
	uint8_t  card_format;
	uint8_t  status;
	char     filename[32];
	char     filepath[128];
} LFRFID_TAG_INFO;
typedef LFRFID_TAG_INFO *PLFRFID_TAG_INFO;

typedef enum {
    BIT_ORDER_MSB_FIRST,
    BIT_ORDER_LSB_FIRST,
} BitOrder;

typedef struct {
    uint32_t bsrr;
    uint16_t time_us;
} Encoded_Data_t;

typedef struct {
    Encoded_Data_t *data;
    uint16_t length;
    uint16_t index;
} EncodedTx_Data_t;

extern LFRFID_TAG_INFO lfrfid_tag_info;
extern LFRFIDProgram *lfrfid_program;
extern EncodedTx_Data_t lfrfid_encoded_data;

void lfrfid_emul_hw_init(void);
void bytes_to_u32_array(BitOrder order, const uint8_t in_data[], uint32_t out_data[], int size);

typedef enum {
    LFRFIDFeatureASK = 1 << 0,
    LFRFIDFeaturePSK = 1 << 1,
} LFRFIDFeature;

typedef uint8_t *(*lfrfidProtocolGetData)(void *protocol);
typedef void (*lfrfidProtocolDecoderBegin)(void *protocol);
typedef bool (*lfrfidProtocolDecoderExecute)(void *protocol, int size);
typedef bool (*lfrfidProtocolEncoderBegin)(void *protocol);
typedef void (*lfrfidProtocolEncoderSend)(void *protocol);
typedef bool (*lfrfidProtocolWriteBegin)(void *protocol, void *data);
typedef void (*lfrfidProtocolWriteSend)(void *protocol);
typedef void (*lfrfidProtocolRenderData)(void *protocol, char *result);

typedef struct {
    lfrfidProtocolDecoderBegin begin;
    lfrfidProtocolDecoderExecute execute;
} LFRFIDProtocolDecoder;

typedef struct {
    lfrfidProtocolEncoderBegin begin;
    lfrfidProtocolEncoderSend send;
} LFRFIDProtocolEncoder;

typedef struct {
    lfrfidProtocolWriteBegin begin;
    lfrfidProtocolWriteSend send;
} LFRFIDProtocolWrite;

typedef struct {
    const size_t data_size;
    const char *name;
    const char *manufacturer;
    const uint32_t features;
    lfrfidProtocolGetData get_data;
    LFRFIDProtocolDecoder decoder;
    LFRFIDProtocolEncoder encoder;
    LFRFIDProtocolWrite write;
    lfrfidProtocolRenderData render_uid;
    lfrfidProtocolRenderData render_data;
} LFRFIDProtocolBase;

#include "lfrfid_protocol_stub.h"

#endif /* LFRFID_H_STUB */
