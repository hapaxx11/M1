/* See COPYING.txt for license details. */

#include "m1app.h"

void app_hex_viewer_run(void);
M1_APP_MANIFEST("Hex Viewer", 2048);
int32_t app_main(void *context)
{
    (void)context;
    app_hex_viewer_run();
    return 0;
}
