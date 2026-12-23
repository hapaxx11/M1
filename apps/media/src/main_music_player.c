/* See COPYING.txt for license details. */

#include "m1app.h"

void music_player_run(void);
M1_APP_MANIFEST("Music Player", 2048);
int32_t app_main(void *context)
{
    (void)context;
    music_player_run();
    return 0;
}
