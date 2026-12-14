/* See COPYING.txt for license details. */

#ifndef M1_RPC_FILE_LIST_H_
#define M1_RPC_FILE_LIST_H_

#include <stdbool.h>

static inline bool m1_rpc_file_list_should_skip_hidden_system(
    bool include_hidden_system, bool hidden_or_system)
{
    return hidden_or_system && !include_hidden_system;
}

#endif /* M1_RPC_FILE_LIST_H_ */
