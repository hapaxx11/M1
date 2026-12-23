/* See COPYING.txt for license details. */

#include "m1app.h"

void game_2048_run(void);
M1_APP_MANIFEST("2048", 2048);
int32_t app_main(void *context)
{
    (void)context;
    game_2048_run();
    return 0;
}
