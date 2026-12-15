/* See COPYING.txt for license details. */

/*
*
* m1_display.c
*
* Functions to display objects on the M1 LCD
*
* M1 Project
*
*/

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdio.h>
//#include "stm32h5xx_hal.h"
//#include "main.h"
#include "m1_lp5814.h"
#include "m1_io_defs.h"
#include "m1_compile_cfg.h"
#include "m1_display.h"
#include "m1_display_util.h"
#include "m1_scene.h"
#include "battery.h"   /* battery_power_status_get() for the main-menu indicator */

/*************************** D E F I N E S ************************************/

#define M1_LOGDB_TAG	"Display"

#define MENU_M1_LOGO_ARRAY_LEN 		1
#define MENU_M1_SCR_ANI_TIMEOUT		1000 // animation timeout in millisecond

#define MENU_SCROLLBAR_POS_X				124
#define MENU_SCROLLBAR_POS_Y				0
#define MENU_SCROLLBAR_WIDTH				3

#define MAIN_MENU_TEXT_ITEMS				4
#define MAIN_MENU_TEXT_FRAME_TOP_POS_Y		0
#define MAIN_MENU_TXT_LEFT_POS_X			68
#define MAIN_MENU_TXT_TOP_POS_Y				12
#define MAIN_MENU_TXT_SPACING_VERT			16
#define MAIN_MENU_TEXT_FRAME_H				16
#define MAIN_MENU_TEXT_FRAME_W				75
#define MAIN_MENU_TEXT_FRAME_LEFT_POS_X		48

#define MAIN_MENU_ICON_LEFT_POS_X			50
#define MAIN_MENU_ICON_WIDTH				14
#define MAIN_MENU_ICON_HEIGHT				14

#define MAIN_MENU_LOGO_TOP_POS_Y			24
#define MAIN_MENU_LOGO_LEFT_POS_X			0
#define MAIN_MENU_LOGO_WIDTH				26
#define MAIN_MENU_LOGO_HEIGHT				14

#define MAIN_MENU_LOGO_FONT					M1_MAIN_LOGO_FONT_1B

/* Main-menu battery indicator: positioned in the free area above the logo
 * (x=0..MAIN_MENU_TEXT_FRAME_LEFT_POS_X), shifted as far left as the widest
 * percentage text ("100%") allows so it stays clear of the menu item icon
 * column (MAIN_MENU_ICON_LEFT_POS_X) and the selection highlight frame
 * (MAIN_MENU_TEXT_FRAME_LEFT_POS_X), instead of crowding right up against them. */
#define MAIN_MENU_BATTERY_RIGHT_POS_X		(MAIN_MENU_ICON_LEFT_POS_X - 9)
#define MAIN_MENU_BATTERY_TOP_POS_Y			2

/* Battery indicator widget geometry — shared by the main menu and the home
 * screen (see m1_draw_battery_indicator()). */
#define BATTERY_ICON_BODY_W					18
#define BATTERY_ICON_BODY_H					9
#define BATTERY_ICON_NUB_W					2
#define BATTERY_ICON_NUB_H					5
#define BATTERY_ICON_FILL_MAX				14 /* inner fill width: body_w - 4 */

#define SUB_MENU_TEXT_ITEMS					4 // rows
#define SUB_MENU_TEXT_FRAME_TOP_POS_Y		0
#define SUB_MENU_TXT_LEFT_POS_X				4
#define SUB_MENU_TEXT_TOP_POS_Y				12
#define SUB_MENU_TEXT_SPACING_VERT			16
#define SUB_MENU_TEXT_FRAME_H				16
#define SUB_MENU_TEXT_FRAME_LEFT_POS_X		1
#define SUB_MENU_TEXT_FRAME_W				(M1_MENU_SCROLLBAR_X - SUB_MENU_TEXT_FRAME_LEFT_POS_X - 1)


//************************** C O N S T A N T **********************************/

const S_M1_menu_icon_data menu_fb_icon_prev = {fb_m1_icon_folder, 10, 8};
const S_M1_menu_icon_data menu_fb_icon_dir = {fb_m1_icon_folder, 10, 8};
const S_M1_menu_icon_data menu_fb_icon_text = {fb_m1_icon_file, 10, 8};
const S_M1_menu_icon_data menu_fb_icon_data = {fb_m1_icon_file, 10, 8};
const S_M1_menu_icon_data menu_fb_icon_other = {fb_m1_icon_file, 10, 8};

const uint8_t *menu_m1_logo_array[MENU_M1_LOGO_ARRAY_LEN] = {
	menu_m1_icon_M1_logo_1,
//	menu_m1_icon_M1_logo_2,
//	menu_m1_icon_M1_logo_3,
//	menu_m1_icon_M1_logo_4
};

static const uint8_t menu_window_sizes[] = {MAIN_MENU_TEXT_ITEMS, SUB_MENU_TEXT_ITEMS};
static const uint8_t menu_text_frame_top_pos_y[] = {MAIN_MENU_TEXT_FRAME_TOP_POS_Y, SUB_MENU_TEXT_FRAME_TOP_POS_Y};
static const uint8_t menu_text_left_pos_x[] = {MAIN_MENU_TXT_LEFT_POS_X, SUB_MENU_TXT_LEFT_POS_X};
static const uint8_t menu_text_top_pos_y[] = {MAIN_MENU_TXT_TOP_POS_Y, SUB_MENU_TEXT_TOP_POS_Y};
static const uint8_t menu_text_spacing_vert[] = {MAIN_MENU_TXT_SPACING_VERT, SUB_MENU_TEXT_SPACING_VERT};
static const uint8_t menu_text_frame_h[] = {MAIN_MENU_TEXT_FRAME_H, SUB_MENU_TEXT_FRAME_H};
static const uint8_t menu_text_frame_w[] = {MAIN_MENU_TEXT_FRAME_W, SUB_MENU_TEXT_FRAME_W};
static const uint8_t menu_text_frame_left_pos_x[] = {MAIN_MENU_TEXT_FRAME_LEFT_POS_X, SUB_MENU_TEXT_FRAME_LEFT_POS_X};
static const uint8_t *menu_text_font_n[] = {M1_DISP_MAIN_MENU_FONT_N, M1_DISP_SUB_MENU_FONT_N};
static const uint8_t *menu_text_font_b[] = {M1_DISP_MAIN_MENU_FONT_B, M1_DISP_SUB_MENU_FONT_B};

//************************** S T R U C T U R E S *******************************

typedef struct
{
 	uint8_t active_disp_row; // selected row of the display window
	uint8_t disp_top_row; // first row of the moving display window
	uint8_t sel_item; // selected item of the menu list
} S_M1_Disp_Window_t;

/***************************** V A R I A B L E S ******************************/

static uint8_t disp_window_active_row;
static uint8_t disp_window_top_row; // moving display window
static uint8_t menu_level_id; // main menu (0) or sub menu
static bool info_box_high_box;
static uint8_t info_box_first_row = 0;
static const S_M1_Menu_t *this_gui_menu;

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

void m1_gui_init(void);
void m1_gui_welcome_scr(void);
void m1_gui_scr_animation(void);
void m1_gui_menu_update(const S_M1_Menu_t *phmenu, uint8_t sel_item, uint8_t direction);
uint8_t m1_gui_submenu_update(const char *phmenu[], uint8_t num_items, uint8_t sel_item, uint8_t direction);

void m1_info_box_display_init(bool high_box);
void m1_info_box_display_clear(void);
void m1_info_box_display_draw(uint8_t box_row, const uint8_t *ptext);
uint8_t m1_message_box(u8g2_t *u8g2, const char *title1, const char *title2, const char *title3, const char *buttons);
void m1_draw_bottom_bar(u8g2_t *u8g2, const uint8_t *lbitmap, const char *ltext, const char *rtext, const uint8_t *rbitmap);
void m1_draw_icon(uint8_t color, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t w, u8g2_uint_t h, const uint8_t *bitmap);
void m1_draw_text(u8g2_t *u8g2,
                 int x, int y,
                 int max_width,
                 const char *text,
                 S_M1_text_align_t align);
void m1_draw_text_box(u8g2_t *u8g2,
                    int x, int y,
                    int max_width,          // 텍스트 박스 폭(px)
                    int line_height,        // 줄 간격(px)
                    const char *text,
                    S_M1_text_align_t align);

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/**
  * @brief This function sets up some settings for the menu display
  * @param None
  * @retval None
  */
/*============================================================================*/
void m1_gui_init(void)
{
	m1_lcd_cleardisplay();
	u8g2_SetBitmapMode(&m1_u8g2, 1);

	// used for scrolling text
	/*
	u8g2_SetFont(&m1_u8g2, u8g2_font_10x20_mr);
	width = u8g2_GetUTF8Width(&m1_u8g2, "text");
	u8g2_SetFontMode(&m1_u8g2, 0);		// enable transparent mode, which is faster
	*/
} // void m1_gui_init(void)



/*============================================================================*/
/**
  * @brief This function displays the M1 welcome screen
  * @param None
  * @retval None
  */
/*============================================================================*/
void m1_gui_welcome_scr(void)
{
	startup_info_screen_display("");
} // void m1_gui_welcome_scr(void)



/*============================================================================*/
/**
  * @brief This function updates the menu content on the display
  * @param
  * @retval None
  */
/*============================================================================*/
void m1_gui_menu_update(const S_M1_Menu_t *phmenu, uint8_t sel_item, uint8_t direction)
{
	static S_M1_Disp_Window_t menu_display[SUB_MENU_LEVEL_MAX];
	static uint8_t menu_level = 0;
	uint8_t n_items, run;
	const char *psubmenu[SUB_MENU_ITEMS_MAX];

	if ( direction==MENU_UPDATE_INIT )
		menu_level = 0;
	this_gui_menu = phmenu;
	n_items = phmenu->num_submenu_items;

	if ( phmenu->gui_menu_update ) // This menu item has its own gui update function?
	{
		phmenu->gui_menu_update(phmenu, sel_item);
		if ( direction==MENU_UPDATE_RESET ) // Sub-menu changes to deeper level?
		{
			menu_display[menu_level].disp_top_row = disp_window_top_row;
			menu_display[menu_level].active_disp_row = disp_window_active_row; // back up
			menu_level++;
		}
		return;
	} // if ( phmenu->gui_menu_update )

	if ( direction==MENU_UPDATE_RESET ) // Sub-menu is changed
	{
		menu_level++;
	} // if ( direction==MENU_UPDATE_RESET )
	else if ( direction==MENU_UPDATE_RESTORE )
	{
		menu_level--;
		// Restore previous display values
		disp_window_top_row = menu_display[menu_level].disp_top_row;
		disp_window_active_row = menu_display[menu_level].active_disp_row;
	} // else if ( direction==MENU_UPDATE_RESTORE )
	for (run=0; run<n_items; run++)
	{
		psubmenu[run] = phmenu->submenu[run]->title;
	}
	menu_level_id = (menu_level==0)?0:1;
	m1_gui_submenu_update(psubmenu, n_items, sel_item, direction);

	// Back up
	menu_display[menu_level].disp_top_row = disp_window_top_row;
	menu_display[menu_level].active_disp_row = disp_window_active_row;
} // void m1_gui_menu_update(const S_M1_Menu_t *phmenu, uint8_t sel_item, uint8_t direction)



/*============================================================================*/
/**
 * @brief Returns the effective visible-row count for the current menu level.
 *
 * For submenus (menu_level_id == 1) this honours the user's text-size
 * preference via m1_menu_max_visible().  For the main menu (level 0) the
 * static table value is kept unchanged.
 */
/*============================================================================*/
static uint8_t subgui_win_size(void)
{
	return (menu_level_id == 1) ? m1_menu_max_visible() : menu_window_sizes[0];
}

/*============================================================================*/
/**
  * @brief Draw the standard battery indicator (frame + proportional fill +
  *        charging bolt + percentage text), right-aligned to right_x.
  *        This is the same widget used on the home screen; reused here so
  *        the main menu shows an identical battery glyph. Reads the cached
  *        power status, so it is cheap to call each redraw.
  * @param right_x  X coordinate just past the icon's positive-terminal nub
  * @param y         Y coordinate of the top of the battery frame
  */
/*============================================================================*/
void m1_draw_battery_indicator(uint8_t right_x, uint8_t y)
{
	S_M1_Power_Status_t ps;
	char pct_str[8];
	uint8_t level, fill_w;
	u8g2_uint_t txt_w;
	const uint8_t batt_x = right_x - BATTERY_ICON_BODY_W - BATTERY_ICON_NUB_W;

	battery_power_status_get(&ps);
	level = ps.battery_level;
	if ( level > 100 ) level = 100;

	/* Battery body outline */
	u8g2_DrawFrame(&m1_u8g2, batt_x, y, BATTERY_ICON_BODY_W, BATTERY_ICON_BODY_H);

	/* Positive terminal nub */
	u8g2_DrawBox(&m1_u8g2, batt_x + BATTERY_ICON_BODY_W, y + 2, BATTERY_ICON_NUB_W, BATTERY_ICON_NUB_H);

	/* Fill bar proportional to battery level */
	fill_w = (uint8_t)(((uint16_t)level * BATTERY_ICON_FILL_MAX) / 100U);
	if ( fill_w > 0 )
		u8g2_DrawBox(&m1_u8g2, batt_x + 2, y + 2, fill_w, BATTERY_ICON_BODY_H - 4);

	/* Charging bolt overlay, drawn only while actively charging (not once complete) */
	if ( (ps.stat == CHRG_STAT_PRE_CHARGE) || (ps.stat == CHRG_STAT_FAST_CHARGE) )
	{
		/* Small 7-pixel lightning bolt centered in the battery body, drawn by
		 * toggling pixels (XOR) so it stays visible over both filled and
		 * empty areas. */
		uint8_t bx = batt_x + BATTERY_ICON_BODY_W / 2;
		uint8_t by = y + 1;

		u8g2_SetDrawColor(&m1_u8g2, 2); /* XOR mode */
		u8g2_DrawPixel(&m1_u8g2, bx,     by);
		u8g2_DrawPixel(&m1_u8g2, bx - 1, by + 1);
		u8g2_DrawPixel(&m1_u8g2, bx,     by + 2);
		u8g2_DrawPixel(&m1_u8g2, bx,     by + 3);
		u8g2_DrawPixel(&m1_u8g2, bx + 1, by + 4);
		u8g2_DrawPixel(&m1_u8g2, bx,     by + 5);
		u8g2_DrawPixel(&m1_u8g2, bx - 1, by + 6);
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	}

	/* Percentage text to the left of the battery icon */
	snprintf(pct_str, sizeof(pct_str), "%u%%", level);
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
	txt_w = m1_battery_pct_text_width(&m1_u8g2, pct_str);
	u8g2_DrawStr(&m1_u8g2, batt_x - txt_w - 2, y + BATTERY_ICON_BODY_H - 1, pct_str);
}

/*============================================================================*/
/**
  * @brief This function updates the sub-menu content on the display
  * @param
  * @retval None
  */
/*============================================================================*/
uint8_t m1_gui_submenu_update(const char *phmenu[], uint8_t num_items, uint8_t sel_item, uint8_t direction)
{
	static S_M1_Disp_Window_t x_menu_display[SUB_MENU_LEVEL_MAX];
	static uint8_t x_menu_level = 0, x_menu_update_init = 0;
	uint8_t menu_text_y, menu_frame_y;
	uint8_t disp_window_bottom_row;
	uint8_t n_items, active_item, run;

	n_items = num_items;

	if ( (direction == X_MENU_UPDATE_MOVE_DOWN) || (direction == X_MENU_UPDATE_MOVE_UP) )
	{
		menu_level_id = 1; // Force submenu layout (X_MENU is always a submenu)
	}

	switch ( direction )
	{
		case X_MENU_UPDATE_MOVE_DOWN:
			sel_item = x_menu_display[x_menu_level].sel_item;
			sel_item++;
			if ( sel_item >= n_items )
				sel_item = 0;
			// No break here!

		case MENU_UPDATE_MOVE_DOWN: // moving down
			if ( n_items > subgui_win_size() )
			{
				if ( disp_window_active_row < (subgui_win_size() - 1) )
				{
					disp_window_active_row++;
				}
				else if ( disp_window_active_row==(subgui_win_size() - 1) )
				{
					if ( sel_item==(n_items-1) ) // reach end of the menu items list?
					{
						disp_window_active_row++;
					} // if ( sel_item==(n_items-1) )
					else
					{
						// move display window down
						disp_window_top_row++;
					}
				} // else if ( disp_window_active_row==(subgui_win_size() - 1) )
				else // disp_window_active_row==subgui_win_size()
				{
					disp_window_active_row = 1; // reset to the first row
					disp_window_top_row = 1;
				} // else
			} // if ( n_items > subgui_win_size() )
			else // n_items <= subgui_win_size()
			{
				if ( disp_window_active_row < n_items )
				{
					disp_window_active_row++;
				} // if ( disp_window_active_row < n_items )
				else // disp_window_active_row==n_items
				{
					disp_window_active_row = 1; // reset to the first row
				} // else
			} // else
			break;

		case X_MENU_UPDATE_MOVE_UP:
			menu_level_id = 1; // Force submenu layout (X_MENU is always a submenu)
			sel_item = x_menu_display[x_menu_level].sel_item;
			if ( sel_item )
				sel_item--;
			else
				sel_item = n_items - 1;
			// No break here!

		case MENU_UPDATE_MOVE_UP: // moving up
			if ( n_items >= subgui_win_size() )
			{
				if ( disp_window_active_row > 2 )
				{
					disp_window_active_row--;
				} // if ( disp_window_active_row > 2 )
				else if ( disp_window_active_row==2 )
				{
					if ( sel_item==0 ) // reach first item of the list?
					{
						disp_window_active_row = 1; // rest to the first row
					} // if ( sel_item==0 )
					else
					{
						// move display window up
						disp_window_top_row--;
					} // else
				} // else if ( disp_window_active_row==2 )
				else // being at the first row
				{
					disp_window_active_row = subgui_win_size(); // move to the last row
					disp_window_top_row = n_items - (subgui_win_size() - 1);
				} // else
			} // if ( n_items >= subgui_win_size() )
			else // n_items < subgui_win_size()
			{
				if ( disp_window_active_row > 1 )
				{
					disp_window_active_row--;
				} // if ( disp_window_active_row > 1 )
				else // being at the first row
				{
					disp_window_active_row = n_items; // move to the last item
				} // else
			} // else
			break;

		case MENU_UPDATE_INIT:
		case MENU_UPDATE_RESET:
			disp_window_active_row = 1; // reset to first row
    		disp_window_top_row = 1;
			break;

		case MENU_UPDATE_REFRESH:
			/* Clear any stale X_MENU state left by legacy sub-functions
			 * running inside scene-based blocking delegates. */
			if ( x_menu_update_init )
			{
				x_menu_update_init = 0; // Reset
				x_menu_level = 0;
			} // if ( x_menu_update_init )
			/* Verify that the display position matches sel_item.
			 * disp_window_active_row and disp_window_top_row are 1-based,
			 * while sel_item is 0-based.  The highlighted item should be
			 * at run = sel_item + 1 = disp_window_top_row + disp_window_active_row - 1.
			 * If this invariant is broken (e.g. by X_MENU operations that
			 * modified the display state during a blocking delegate),
			 * recalculate so the highlight matches the actual selection. */
			{
				uint8_t expected_run = disp_window_top_row + disp_window_active_row - 1;
				if ( expected_run != (sel_item + 1) )
				{
					uint8_t win = subgui_win_size();
					if ( (sel_item + 1) <= win )
					{
						disp_window_active_row = sel_item + 1;
						disp_window_top_row = 1;
					}
					else
					{
						/* Place selected item near the bottom of the visible
						 * window (consistent with MOVE_DOWN scroll behavior). */
						disp_window_active_row = (win > 1) ? (win - 1) : win;
						disp_window_top_row = (sel_item + 1) - disp_window_active_row + 1;
					}
				}
			}
			break;

		case X_MENU_UPDATE_INIT:
			menu_level_id = 1; // Force submenu layout (X_MENU is always a submenu)
			x_menu_update_init = 1; // Mark as initialized
    		x_menu_level = 0; // Reset
			x_menu_display[0].active_disp_row = disp_window_active_row; // back up
			x_menu_display[0].disp_top_row = disp_window_top_row;
			x_menu_display[0].sel_item = 0;
			return 0;

		case X_MENU_UPDATE_RESET:
			menu_level_id = 1; // Force submenu layout (X_MENU is always a submenu)
			x_menu_level++;
			if ( x_menu_level >= SUB_MENU_LEVEL_MAX )
				x_menu_level = SUB_MENU_LEVEL_MAX - 1;
    		disp_window_top_row = 1;
			disp_window_active_row = 1; // reset to first row
    		sel_item = 0; // Overwrite input param
			break;

		case X_MENU_UPDATE_RESTORE:
			menu_level_id = 1; // Force submenu layout (X_MENU is always a submenu)
			if ( x_menu_level )
				x_menu_level--;
			disp_window_active_row = x_menu_display[x_menu_level].active_disp_row; // previous values
			disp_window_top_row = x_menu_display[x_menu_level].disp_top_row;
			sel_item = x_menu_display[x_menu_level].sel_item;
			if ( sel_item >= n_items ) // Restore to an unexpected submenu?
			{
				sel_item = 0;
				disp_window_top_row = 1;
				disp_window_active_row = 1; // Reset to first row
			}
			if ( x_menu_level==0 )
				return 0; // Do nothing if the x_menu stays at its init level
			break;

		case X_MENU_UPDATE_REFRESH:
			menu_level_id = 1; // Force submenu layout (X_MENU is always a submenu)
			sel_item = x_menu_display[x_menu_level].sel_item; // Restore from saved setting
			break;

		case MENU_UPDATE_NONE:
			if ( x_menu_update_init )
			{
				return x_menu_display[x_menu_level].sel_item;
			} // if ( x_menu_update_init )
			break;

		default:
			break;
	} // switch ( direction )

	/* Rendering layout values.
	 * For submenus (menu_level_id == 1) use font-aware helpers so the menu
	 * respects the user's text-size preference.  For the main menu (level 0)
	 * the original static table values are kept unchanged. */
	const uint8_t eff_item_h   = (menu_level_id == 1)
	                             ? m1_menu_item_h()
	                             : menu_text_frame_h[0];
	const uint8_t eff_frame_y0 = (menu_level_id == 1)
	                             ? (uint8_t)M1_MENU_AREA_TOP
	                             : menu_text_frame_top_pos_y[0];
	const uint8_t eff_text_y0  = (menu_level_id == 1)
	                             ? (uint8_t)(M1_MENU_AREA_TOP + eff_item_h - 1)
	                             : menu_text_top_pos_y[0];
	const uint8_t *eff_font_n  = (menu_level_id == 1)
	                             ? m1_menu_font()
	                             : menu_text_font_n[0];
	const uint8_t *eff_font_b  = (menu_level_id == 1)
	                             ? m1_menu_font()
	                             : menu_text_font_b[0];

	/* Graphic work starts here */
    m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

	/* Separator line at top of the menu area (submenus only) */
	if ( menu_level_id == 1 )
		u8g2_DrawHLine(&m1_u8g2, 0, M1_MENU_AREA_TOP - 2, M1_LCD_DISPLAY_WIDTH);

	if ( n_items >= subgui_win_size() )
		disp_window_bottom_row = disp_window_top_row + (subgui_win_size() - 1); // full window display
	else
		disp_window_bottom_row = disp_window_top_row + (n_items - 1); // partial window display
	active_item = disp_window_top_row;
	active_item += disp_window_active_row - 1;
	menu_frame_y = eff_frame_y0;
	menu_text_y = eff_text_y0;

	u8g2_SetFont(&m1_u8g2, eff_font_n);
	for (run=disp_window_top_row; run<=disp_window_bottom_row; run++)
	{
		if ( run==active_item )
		{
			// Draw filled rounded highlight for selected item (both level 0 and level 1)
			u8g2_DrawRBox(&m1_u8g2, menu_text_frame_left_pos_x[menu_level_id], menu_frame_y, menu_text_frame_w[menu_level_id], eff_item_h, 2);
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG); // inverted text
			u8g2_SetFont(&m1_u8g2, eff_font_b);
    		u8g2_DrawStr(&m1_u8g2, menu_text_left_pos_x[menu_level_id], menu_text_y, phmenu[run - 1]);
    		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT); // return the color to Black
    		u8g2_SetFont(&m1_u8g2, eff_font_n);
		} // if ( run==active_item )
		else
		{
			u8g2_DrawStr(&m1_u8g2, menu_text_left_pos_x[menu_level_id], menu_text_y, phmenu[run - 1]);
		} // else
		if ( menu_level_id==0 )
		{
			// Draw icons for main menu items — inverted colour when selected
			if ( run==active_item )
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
			const uint8_t *icon = this_gui_menu->submenu[run - 1]->icon_ptr;
			if (icon != NULL)
				u8g2_DrawXBMP(&m1_u8g2, MAIN_MENU_ICON_LEFT_POS_X, menu_frame_y + 1, MAIN_MENU_ICON_WIDTH, MAIN_MENU_ICON_HEIGHT, icon);
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		}
		menu_frame_y += eff_item_h;
		menu_text_y += eff_item_h;
	} // for (run=disp_window_top_row; run<=disp_window_bottom_row; run++)

	if ( menu_level_id==0 )
	{
		// Draw logo for main menu
		u8g2_DrawXBMP(&m1_u8g2, MAIN_MENU_LOGO_LEFT_POS_X, MAIN_MENU_LOGO_TOP_POS_Y, MAIN_MENU_LOGO_WIDTH, MAIN_MENU_LOGO_HEIGHT, m1_logo_26x14);
		u8g2_SetFont(&m1_u8g2, MAIN_MENU_LOGO_FONT);
		u8g2_DrawStr(&m1_u8g2, MAIN_MENU_LOGO_LEFT_POS_X + MAIN_MENU_LOGO_WIDTH + 1, MAIN_MENU_LOGO_TOP_POS_Y + MAIN_MENU_LOGO_HEIGHT, "M1");

		// Battery indicator in the free top-left area above the logo
		m1_draw_battery_indicator(MAIN_MENU_BATTERY_RIGHT_POS_X, MAIN_MENU_BATTERY_TOP_POS_Y);
	} // if ( menu_level_id==0 )

	// Draw the scroll bar
	if ( menu_level_id == 1 )
	{
		/* Submenu: scrollbar confined to the menu item area (M1_MENU_AREA_TOP..63),
		 * matching the scene-style scrollbar used by all other modules. */
		const uint8_t sb_area_h = (uint8_t)M1_MENU_AREA_H;
		uint8_t sb_handle_h = (num_items > 0) ? (sb_area_h / num_items) : sb_area_h;
		if ( sb_handle_h < 6 )
			sb_handle_h = 6;
		/* Clamp handle so it cannot exceed the track bottom */
		const uint8_t sb_handle_y = (uint8_t)M1_MENU_AREA_TOP +
		    ((num_items > 1) ? (uint8_t)((uint16_t)(sb_area_h - sb_handle_h) * sel_item / (num_items - 1)) : 0);
		/* Track — single centerline pixel */
		u8g2_DrawVLine(&m1_u8g2, M1_MENU_SCROLLBAR_X + (uint8_t)M1_MENU_SCROLLBAR_W / 2,
		               (uint8_t)M1_MENU_AREA_TOP, sb_area_h);
		/* Handle — filled rounded rectangle */
		u8g2_DrawRBox(&m1_u8g2, M1_MENU_SCROLLBAR_X, sb_handle_y,
		              (uint8_t)M1_MENU_SCROLLBAR_W, sb_handle_h, 1);
	}
	else
	{
		/* Main menu: modern full-screen scrollbar — VLine track + RBox handle */
		const uint8_t sb_area_h = M1_LCD_DISPLAY_HEIGHT;
		uint8_t sb_handle_h = (num_items > 0) ? (sb_area_h / num_items) : sb_area_h;
		if ( sb_handle_h < 6 )
			sb_handle_h = 6;
		/* Clamp handle so it cannot exceed the track bottom */
		const uint8_t sb_handle_y = (num_items > 1)
		    ? (uint8_t)((uint16_t)(sb_area_h - sb_handle_h) * sel_item / (num_items - 1)) : 0;
		/* Track — single centerline pixel spanning full display height */
		u8g2_DrawVLine(&m1_u8g2, MENU_SCROLLBAR_POS_X + MENU_SCROLLBAR_WIDTH / 2,
		               0, sb_area_h);
		/* Handle — filled rounded rectangle */
		u8g2_DrawRBox(&m1_u8g2, MENU_SCROLLBAR_POS_X, sb_handle_y,
		              MENU_SCROLLBAR_WIDTH, sb_handle_h, 1);
	}

	m1_u8g2_nextpage(); // Update display RAM

	// Back up
	if ( x_menu_update_init )
	{
		x_menu_display[x_menu_level].active_disp_row = disp_window_active_row;
		x_menu_display[x_menu_level].disp_top_row = disp_window_top_row;
		x_menu_display[x_menu_level].sel_item = sel_item;
	} // if ( x_menu_update_init )

	return 0;
} // uint8_t m1_gui_submenu_update(const char *phmenu[], uint8_t num_items, uint8_t sel_item, uint8_t direction)



/*============================================================================*/
/**
  * @brief This function updates welcome screen content periodically
  * @param  None
  * @retval None
  */
/*============================================================================*/
void m1_gui_scr_animation(void)
{
	static uint8_t image_index = 0;
	static uint32_t time_t0 = 0;
	static uint32_t time_tn = 0;

	if ( m1_device_stat.op_mode != M1_OPERATION_MODE_DISPLAY_ON ) // do animation at welcome screen only
		return;

	time_tn = HAL_GetTick();
	if ( (time_tn - time_t0) >= MENU_M1_SCR_ANI_TIMEOUT )
	{
		time_t0 = time_tn; // save current time
		image_index++;
		if ( image_index >= MENU_M1_LOGO_ARRAY_LEN )
			image_index = 0;

		// Draw time measured approximately 14ms for a full screen
		// CPU running at 75MHz
		// I2C speed = 400KHz
		m1_u8g2_firstpage();
		do
	    {
			u8g2_DrawXBMP(&m1_u8g2, 0, 0, M1_LCD_DISPLAY_WIDTH, M1_LCD_DISPLAY_HEIGHT, menu_m1_logo_array[image_index]);
	    } while (m1_u8g2_nextpage());
	} // if ( (time_tn - time_t0) >= MENU_M1_SCR_ANI_TIMEOUT )
} // void m1_gui_scr_animation(void)



/*============================================================================*/
/**
  * @brief
  * @param  None
  * @retval None
  */
/*============================================================================*/
void m1_info_box_display_init(bool high_box)
{
	uint8_t y0 = 42, h0 = 22;
	const uint8_t *pframe = m1_frame_128x22;

	info_box_first_row = INFO_BOX_Y_POS_ROW_2; // low box
	info_box_high_box = high_box;
	if ( high_box )
	{
		info_box_first_row = INFO_BOX_Y_POS_ROW_1; // high box
		y0 = 32;
		h0 = 32;
		pframe = m1_frame_128x32;
	}

	// Draw info box at the bottom
	u8g2_DrawXBMP(&m1_u8g2, 0, y0, 128, h0, pframe);
} // void m1_info_box_display_init(bool high_box)



/*============================================================================*/
/**
  * @brief
  * @param  None
  * @retval None
  */
/*============================================================================*/
void m1_info_box_display_clear(void)
{
	uint8_t y0 = 42, h0 = 22;

	if ( info_box_high_box )
	{
		y0 = 32;
		h0 = 32;
	}

	// Draw box to clear old content
	u8g2_DrawBox(&m1_u8g2, 1, y0 + 1, 126, h0 - 2);
} // void m1_info_box_display_clear(void)



/*============================================================================*/
/**
  * @brief
  * @param
  * @retval None
  */
/*============================================================================*/
void m1_info_box_display_draw(uint8_t box_row, const uint8_t *ptext)
{
	uint8_t yn;

	if ( box_row >= INFO_BOX_ROW_EOL )
		return;

	yn = (box_row - INFO_BOX_ROW_1)*10;
	yn += info_box_first_row;

	u8g2_DrawStr(&m1_u8g2, 4, yn, ptext);
} // void m1_info_box_display_draw(uint8_t box_row, const uint8_t *ptext)



/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
uint8_t m1_message_box(u8g2_t *u8g2, const char *title1, const char *title2, const char *title3, const char *buttons)
{

    if (u8x8_GetStringLineCnt(buttons) > 1) {
        (void)m1_message_box_choice(u8g2, title1, title2, title3, buttons);
        return 0;
    }

    const char *label_start = u8x8_GetStringLineStart(0, buttons);
    char label[16];
    uint8_t label_len = 0;
    while (label_start[label_len] != '\0' && label_start[label_len] != '\n' && label_len < 15)
        label_len++;
    memcpy(label, label_start, label_len);
    label[label_len] = '\0';

    m1_u8g2_firstpage();
    do {
        u8g2_SetDrawColor(&m1_u8g2, 1);
        u8g2_SetFont(&m1_u8g2, u8g2_font_6x10_tr);
        uint8_t line_height = u8g2_GetAscent(&m1_u8g2) - u8g2_GetDescent(&m1_u8g2);
        uint8_t y = 15;
        char trunc[22];

        if (title1) {
            strncpy(trunc, title1, 21); trunc[21] = '\0';
            u8g2_DrawStr(&m1_u8g2, 2, y, trunc); y += line_height;
        }
        if (title2) {
            strncpy(trunc, title2, 21); trunc[21] = '\0';
            u8g2_DrawStr(&m1_u8g2, 2, y, trunc); y += line_height;
        }
        if (title3) {
            strncpy(trunc, title3, 21); trunc[21] = '\0';
            u8g2_DrawStr(&m1_u8g2, 2, y, trunc);
        }

        u8g2_uint_t btn_w = u8g2_GetStrWidth(&m1_u8g2, label) + 6u;
        u8g2_uint_t btn_x = (M1_LCD_DISPLAY_WIDTH - btn_w) / 2u;
        u8g2_uint_t box_x = (btn_x >= 2u) ? (btn_x - 2u) : 0u;
        u8g2_DrawRBox(&m1_u8g2, box_x, 50, btn_w, 12, 2);
        u8g2_SetDrawColor(&m1_u8g2, 0);
        u8g2_DrawStr(&m1_u8g2, btn_x, 60, label);
        u8g2_SetDrawColor(&m1_u8g2, 1);
    } while (m1_u8g2_nextpage());

  for(;;)
  {
      S_M1_Main_Q_t q_item;
      S_M1_Buttons_Status this_button_status;
      BaseType_t ret;

		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret==pdTRUE)
		{
			if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
			{
				// Notification is only sent to this task when there's any button activity,
				// so it doesn't need to wait when reading the event from the queue
				ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
				if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK
			  || this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK
			  || this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK
			  || this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
				{
					; // Do extra tasks here if needed

					xQueueReset(main_q_hdl); // Reset main q before return
					break; // Exit and return to the calling task (subfunc_handler_task)
				} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
				else
				{
					; // Do other things for this task, if needed
				}
			} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
			else
			{
				; // Do other things for this task
			}
		} // if (ret==pdTRUE)

  }

  /* never reached */
  return 0;
}

uint8_t m1_message_box_choice(u8g2_t *u8g2, const char *title1, const char *title2, const char *title3, const char *buttons)
{
    /* The u8g2 parameter is kept for scripting API compatibility but all
     * rendering uses the global m1_u8g2 instance to stay consistent with
     * the m1_u8g2_firstpage() / m1_u8g2_nextpage() wrappers. */
    (void)u8g2;

    uint8_t cursor = 0;
    uint8_t button_cnt = u8x8_GetStringLineCnt(buttons);
    if (button_cnt == 0) return 0;

    /* Pre-extract button labels into NUL-terminated copies so
     * u8g2_GetStrWidth measures each label individually. */
    char btn_labels[4][16];
    if (button_cnt > 4) button_cnt = 4;
    for (uint8_t i = 0; i < button_cnt; i++) {
        const char *start = u8x8_GetStringLineStart(i, buttons);
        uint8_t len = 0;
        while (start[len] != '\0' && start[len] != '\n' && len < 15)
            len++;
        memcpy(btn_labels[i], start, len);
        btn_labels[i][len] = '\0';
    }

    for (;;) {
        m1_u8g2_firstpage();
        do {
            u8g2_SetFont(&m1_u8g2, u8g2_font_6x10_tr);
            uint8_t line_height = u8g2_GetAscent(&m1_u8g2) - u8g2_GetDescent(&m1_u8g2);
            uint8_t y = 15;

            /* Truncate title lines to display width (21 chars at 6px) */
            char trunc[22];
            if (title1) {
                strncpy(trunc, title1, 21); trunc[21] = '\0';
                u8g2_DrawStr(&m1_u8g2, 2, y, trunc); y += line_height;
            }
            if (title2) {
                strncpy(trunc, title2, 21); trunc[21] = '\0';
                u8g2_DrawStr(&m1_u8g2, 2, y, trunc); y += line_height;
            }
            if (title3) {
                strncpy(trunc, title3, 21); trunc[21] = '\0';
                u8g2_DrawStr(&m1_u8g2, 2, y, trunc); y += line_height;
            }

            if (button_cnt <= 2) {
                /* Two (or one) short buttons: side-by-side pill layout at the
                 * bottom of the screen. */
                for (uint8_t i = 0; i < button_cnt; i++) {
                    u8g2_uint_t btn_w = u8g2_GetStrWidth(&m1_u8g2, btn_labels[i]) + 6u;
                    int16_t btn_x_i = (int16_t)((128u / (button_cnt + 1u)) * (i + 1u)) - (int16_t)(btn_w / 2u);
                    int16_t max_x = (btn_w < 128u) ? (int16_t)(128u - btn_w) : 0;

                    if (btn_x_i < 0)
                        btn_x_i = 0;
                    else if (btn_x_i > max_x)
                        btn_x_i = max_x;

                    u8g2_uint_t btn_x = (u8g2_uint_t)btn_x_i;
                    u8g2_uint_t box_x = (btn_x >= 2u) ? (btn_x - 2u) : 0u;

                    if (i == cursor) {
                        u8g2_DrawRBox(&m1_u8g2, box_x, 50, btn_w, 12, 2);
                        u8g2_SetDrawColor(&m1_u8g2, 0);
                    }
                    u8g2_DrawStr(&m1_u8g2, btn_x, 60, btn_labels[i]);
                    u8g2_SetDrawColor(&m1_u8g2, 1);
                }
            } else {
/* Three or more labels don't fit side-by-side on a 128px-wide screen without
 * overlapping — stack them as a vertical, single-column list instead. */
                uint8_t row_h = 10u;
                uint8_t list_y = (y + 3u <= 64u - (button_cnt * row_h)) ?
                                  y + 3u : (uint8_t)(64u - (button_cnt * row_h) - 1u);

                for (uint8_t i = 0; i < button_cnt; i++) {
                    u8g2_uint_t btn_w = u8g2_GetStrWidth(&m1_u8g2, btn_labels[i]) + 6u;
                    u8g2_uint_t box_x = 2u;
                    u8g2_uint_t btn_x = box_x + 3u;
                    uint8_t box_y = (uint8_t)(list_y + i * row_h);

                    if (i == cursor) {
                        u8g2_DrawRBox(&m1_u8g2, box_x, box_y, btn_w, row_h - 1u, 2);
                        u8g2_SetDrawColor(&m1_u8g2, 0);
                    }
                    u8g2_DrawStr(&m1_u8g2, btn_x, box_y + row_h - 3u, btn_labels[i]);
                    u8g2_SetDrawColor(&m1_u8g2, 1);
                }
            }
        } while (m1_u8g2_nextpage());

        S_M1_Main_Q_t q_item;
        S_M1_Buttons_Status btn_status;
        if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) == pdTRUE) {
            if (q_item.q_evt_type == Q_EVENT_KEYPAD) {
                xQueueReceive(button_events_q_hdl, &btn_status, 0);
                if (btn_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK ||
                    btn_status.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK) {
                    if (cursor > 0) cursor--; else cursor = button_cnt - 1;
                }
                else if (btn_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK ||
                         btn_status.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK) {
                    if (cursor < button_cnt - 1) cursor++; else cursor = 0;
                }
                else if (btn_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK) {
                    xQueueReset(main_q_hdl);
                    return cursor + 1;
                }
                else if (btn_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
                    xQueueReset(main_q_hdl);
                    return 0;
                }
            }
        }
    }
}



/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void m1_draw_bottom_bar(u8g2_t *u8g2, const uint8_t *lbitmap, const char *ltext, const char *rtext, const uint8_t *rbitmap)
{
    /* Momentum-style: two individual rounded buttons with a 2px gap.
     * Left button  (x=0..62,  63px): lbitmap on left, ltext to its right.
     * Right button (x=65..127, 63px): rtext on left, rbitmap on right edge.
     * Uses the caller-supplied u8g2 context (normally &m1_u8g2). */

    bool has_left  = lbitmap || ltext;
    bool has_right = rtext || rbitmap;

    u8g2_SetFont(u8g2, M1_DISP_SUB_MENU_FONT_N);

    if (has_left)
    {
        u8g2_SetDrawColor(u8g2, M1_DISP_DRAW_COLOR_TXT);
        u8g2_DrawRBox(u8g2, 0, 52, 63, 12, 2);
        u8g2_SetDrawColor(u8g2, M1_DISP_DRAW_COLOR_BG);

        /* Use u8g2_uint_t to avoid uint8_t truncation for wide strings */
        u8g2_uint_t text_w    = ltext   ? u8g2_GetStrWidth(u8g2, ltext) : 0u;
        u8g2_uint_t icon_w    = lbitmap ? 8u : 0u;
        u8g2_uint_t gap       = (lbitmap && ltext) ? 2u : 0u;
        u8g2_uint_t content_w = icon_w + gap + text_w;
        u8g2_uint_t cx        = content_w < 63u ? (63u - content_w) / 2u : 1u;

        if (lbitmap) u8g2_DrawXBMP(u8g2, cx,                54, 8, 8, lbitmap);
        if (ltext)   u8g2_DrawStr( u8g2, cx + icon_w + gap, 61,       ltext);
    }

    if (has_right)
    {
        u8g2_SetDrawColor(u8g2, M1_DISP_DRAW_COLOR_TXT);
        u8g2_DrawRBox(u8g2, 65, 52, 63, 12, 2);
        u8g2_SetDrawColor(u8g2, M1_DISP_DRAW_COLOR_BG);

        /* Use u8g2_uint_t to avoid uint8_t truncation for wide strings */
        u8g2_uint_t text_w    = rtext   ? u8g2_GetStrWidth(u8g2, rtext) : 0u;
        u8g2_uint_t icon_w    = rbitmap ? 8u : 0u;
        u8g2_uint_t gap       = (rtext && rbitmap) ? 2u : 0u;
        u8g2_uint_t content_w = text_w + gap + icon_w;
        u8g2_uint_t cx        = 65u + (content_w < 63u ? (63u - content_w) / 2u : 1u);

        if (rtext)   u8g2_DrawStr( u8g2, cx,                61,       rtext);
        if (rbitmap) u8g2_DrawXBMP(u8g2, cx + text_w + gap, 54, 8, 8, rbitmap);
    }

    u8g2_SetDrawColor(u8g2, M1_DISP_DRAW_COLOR_TXT);
}

/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void m1_draw_icon(uint8_t color, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t w, u8g2_uint_t h, const uint8_t *bitmap)
{
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, color);
    u8g2_DrawXBMP(&m1_u8g2, x, y, w, h, bitmap);
    m1_u8g2_nextpage();
}

/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void m1_draw_text(u8g2_t *u8g2,
                 int x, int y,
                 int max_width,
                 const char *text,
                 S_M1_text_align_t align)
{
    if (text == NULL) return;

    uint16_t text_width = u8g2_GetStrWidth(u8g2, text);
    int draw_x = x;

    switch (align)
    {
        case TEXT_ALIGN_CENTER:
            draw_x = x + (max_width - text_width) / 2;
            break;

        case TEXT_ALIGN_RIGHT:
            draw_x = x + (max_width - text_width);
            break;

        default: // TEXT_ALIGN_LEFT
            draw_x = x;
            break;
    }

    u8g2_DrawStr(u8g2, draw_x, y, text);
}

/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void m1_draw_text_box(u8g2_t *u8g2,
                    int x, int y,
                    int max_width,          // 텍스트 박스 폭(px)
                    int line_height,        // 줄 간격(px)
                    const char *text,
                    S_M1_text_align_t align)
{
    const char *p = text;
    char line[128];
    int line_len = 0;

    while (*p)
    {
        /* -----------------------------
         * 1) '\n' 이 나오면 강제 줄바꿈
         * ----------------------------- */
        if (*p == '\n')
        {
            // 지금까지 쌓인 line 출력 (있다면)
            if (line_len > 0)
            {
                line[line_len] = '\0';

                int draw_x = x;
                uint16_t line_width = u8g2_GetStrWidth(u8g2, line);

                switch (align)
                {
                    case TEXT_ALIGN_CENTER:
                        draw_x = x + (max_width - line_width) / 2;
                        break;

                    case TEXT_ALIGN_RIGHT:
                        draw_x = x + (max_width - line_width);
                        break;

                    default: // LEFT
                        draw_x = x;
                        break;
                }

                u8g2_DrawStr(u8g2, draw_x, y, line);
                y += line_height;
            }

            // 새 줄 준비
            line_len = 0;
            p++;            // '\n' 문자 소비
            continue;
        }

        /* -----------------------------
         * 2) 일반 문자 처리
         * ----------------------------- */
        line[line_len] = *p;
        line[line_len + 1] = '\0';

        uint16_t w = u8g2_GetStrWidth(u8g2, line);

        // 폭 초과 → 이전 글자까지 출력
        if (w > max_width)
        {
            line[line_len] = '\0';  // 마지막 한 글자 빼고 확정된 라인 출력

            int draw_x = x;
            uint16_t line_width = u8g2_GetStrWidth(u8g2, line);

            // 정렬 처리
            switch (align)
            {
                case TEXT_ALIGN_CENTER:
                    draw_x = x + (max_width - line_width) / 2;
                    break;

                case TEXT_ALIGN_RIGHT:
                    draw_x = x + (max_width - line_width);
                    break;

                default: // LEFT
                    draw_x = x;
                    break;
            }

            u8g2_DrawStr(u8g2, draw_x, y, line);
            y += line_height;

            // 다음 라인 준비 (현재 글자 다시 시작)
            line_len = 0;
            continue;   // *p 는 다시 처리
        }

        line_len++;
        p++;
    }

    // 마지막 라인 출력
    if (line_len > 0)
    {
        line[line_len] = '\0';
        int draw_x = x;

        uint16_t line_width = u8g2_GetStrWidth(u8g2, line);

        switch (align)
        {
            case TEXT_ALIGN_CENTER:
                draw_x = x + (max_width - line_width) / 2;
                break;

            case TEXT_ALIGN_RIGHT:
                draw_x = x + (max_width - line_width);
                break;

            default:
                draw_x = x;
                break;
        }

        u8g2_DrawStr(u8g2, draw_x, y, line);
    }
} // void m1_draw_text_box(...)



/*============================================================================*/
/**
  * @brief
  * @param  None
  * @retval None
  */
/*============================================================================*/
void m1_gui_let_update_fw(void)
{
    /* Graphic work starts here */
    m1_u8g2_firstpage(); // This call required for page drawing in mode 1
    do
    {
    	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_DrawXBMP(&m1_u8g2, 40, 2, 48, 48, fw_update_48x48); // draw firmware update icon
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 10, 62, "Pls update firmware");
    } while (m1_u8g2_nextpage());
} // void m1_gui_let_update_fw(void)
