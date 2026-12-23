/* See COPYING.txt for license details. */

#include "m1app.h"

void game_snake_run(void);
M1_APP_MANIFEST("Snake", 2048);
int32_t app_main(void *context)
{
    (void)context;
    game_snake_run();
    return 0;
}
