/* See COPYING.txt for license details. */

#include "m1app.h"

void game_coin_flip_run(void);
M1_APP_MANIFEST("Coin Flip", 2048);
int32_t app_main(void *context)
{
    (void)context;
    game_coin_flip_run();
    return 0;
}
