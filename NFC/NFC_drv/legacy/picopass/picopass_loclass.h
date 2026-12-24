/* See COPYING.txt for license details. */

#ifndef PICOPASS_LOCLASS_H_
#define PICOPASS_LOCLASS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PICOPASS_LOCLASS_MAX_RECORDS 18U
#define PICOPASS_LOCLASS_RECORD_SIZE 24U
#define PICOPASS_LOCLASS_KEYTABLE_SIZE 128U
#define PICOPASS_LOCLASS_CSN_COUNT 9U
#define PICOPASS_LOCLASS_PER_CSN 2U

typedef struct {
    uint8_t csn[8];
    uint8_t cc_nr[12];
    uint8_t mac[4];
} PicopassLoclassRecord;

typedef enum {
    PICOPASS_LOCLASS_CAPTURE_STORED = 0,
    PICOPASS_LOCLASS_CAPTURE_STANDARD_KEY,
    PICOPASS_LOCLASS_CAPTURE_FULL,
    PICOPASS_LOCLASS_CAPTURE_INVALID,
} PicopassLoclassCaptureResult;

typedef struct {
    PicopassLoclassRecord records[PICOPASS_LOCLASS_MAX_RECORDS];
    uint8_t count;
} PicopassLoclassCapture;

const uint8_t *picopass_loclass_csn(uint8_t index);
void picopass_loclass_capture_init(PicopassLoclassCapture *capture);
bool picopass_loclass_capture_complete(const PicopassLoclassCapture *capture);
PicopassLoclassCaptureResult picopass_loclass_capture_add(
    PicopassLoclassCapture *capture, const uint8_t csn[8], const uint8_t epurse[8],
    const uint8_t nr[4], const uint8_t mac[4], const uint8_t standard_div_key[8]);
bool picopass_loclass_capture_series(const PicopassLoclassCapture *capture, uint8_t phase,
                                     PicopassLoclassRecord out[PICOPASS_LOCLASS_CSN_COUNT]);

typedef enum {
    PICOPASS_LOCLASS_RUNNING = 0,
    PICOPASS_LOCLASS_COMPLETE,
    PICOPASS_LOCLASS_ERROR,
} PicopassLoclassResult;

typedef struct {
    const PicopassLoclassRecord *records;
    size_t record_count;
    size_t record_index;
    uint16_t keytable[PICOPASS_LOCLASS_KEYTABLE_SIZE];
    uint8_t key_indices[8];
    uint8_t selected[8];
    uint8_t brute_positions[8];
    uint8_t recover_indices[3];
    uint8_t recover_count;
    uint32_t candidate;
    uint32_t candidate_end;
    bool active;
    PicopassLoclassResult result;
} PicopassLoclassSolver;

bool picopass_loclass_solver_init(PicopassLoclassSolver *solver,
                                  const PicopassLoclassRecord *records,
                                  size_t record_count);
PicopassLoclassResult picopass_loclass_solver_step(PicopassLoclassSolver *solver,
                                                   uint32_t candidate_budget);
bool picopass_loclass_solver_finish(PicopassLoclassSolver *solver, uint8_t key[8]);
uint8_t picopass_loclass_recovered_first16(const PicopassLoclassSolver *solver);

#endif /* PICOPASS_LOCLASS_H_ */
