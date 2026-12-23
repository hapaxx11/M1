/* See COPYING.txt for license details. */

#include "m1app.h"

void game_rps_run(void);
M1_APP_MANIFEST("Rock Paper Scissors", 2048);
int32_t app_main(void *context)
{
    (void)context;
    game_rps_run();
    return 0;
}
