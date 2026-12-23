/* See COPYING.txt for license details. */

#include "m1app.h"

void game_pong_run(void);
M1_APP_MANIFEST("Pong", 2048);
int32_t app_main(void *context)
{
    (void)context;
    game_pong_run();
    return 0;
}
