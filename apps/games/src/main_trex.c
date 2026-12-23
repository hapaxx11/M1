/* See COPYING.txt for license details. */

#include "m1app.h"

void game_trex_run(void);
M1_APP_MANIFEST("T-Rex", 2048);
int32_t app_main(void *context)
{
    (void)context;
    game_trex_run();
    return 0;
}
