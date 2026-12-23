/* See COPYING.txt for license details. */

#include "m1app.h"

void game_queens_run(void);
M1_APP_MANIFEST("Queens", 2048);
int32_t app_main(void *context)
{
    (void)context;
    game_queens_run();
    return 0;
}
