/* See COPYING.txt for license details. */

#include "m1app.h"

void game_dice_run(void);
M1_APP_MANIFEST("Dice", 2048);
int32_t app_main(void *context)
{
    (void)context;
    game_dice_run();
    return 0;
}
