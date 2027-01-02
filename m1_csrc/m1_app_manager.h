/* See COPYING.txt for license details. */

/*
*
*  m1_app_manager.h
*
*  App manager for loading and running external .m1app files from SD card
*
* M1 Project
*
*/

#ifndef M1_APP_MANAGER_H_
#define M1_APP_MANAGER_H_

#include <stdint.h>
#include <stdbool.h>

/* Initialize the app manager (call once at startup) */
void m1_app_manager_init(void);

void m1app_set_cleanup_callback(void (*callback)(void));

/* Quick check: returns true if at least one .m1app file exists in /apps/.
 * Cheap (stops at the first match) — safe to call from menu_main_init(). */
bool m1_apps_any_available(void);

/* Browse and run apps from SD card — called as menu sub_func */
void game_apps_browser_run(void);

#endif /* M1_APP_MANAGER_H_ */
