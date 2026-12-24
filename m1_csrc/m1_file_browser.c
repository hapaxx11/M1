/* See COPYING.txt for license details. */

/*
*
 *m1_file_browser.c
*
 *Library for sd card file browsing
*
 * M1 Project
*
*/

/************************** *I N C L U D E S **********************************/

#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_sdcard.h"
#include "m1_display.h"
#include "m1_scene.h"

/************************** *D E F I N E S ************************************/

#define DISABLE_IRQ			__disable_irq(); __DSB(); __ISB();
#define ENABLE_IRQ			__enable_irq();

#define FILE_BROWSER_MAX_FILES			96
#define DIRECTORY_MAX_DEPTH_LEVEL		32

#define GUI_SCROLLBAR_WIDTH				4 // pixel

#define FILENAME_LEN_ON_CLI_MAX			80 // Max filename length to display on console

#define M1_LOGDB_TAG	"SD-BROWSER"

//************************* *C O N S T A N T **********************************/

const char m1_fb_data_types[]    = ".log.LOG.text.TEXT.txt.TXT";

//************************* *S T R U C T U R E S *******************************

/**
 * @brief  Sorted directory entry for directories-first file browser display.
 *
 * Mirrors the Flipper / Momentum pattern: directories are listed before
 * files, and each group is sorted alphabetically (case-insensitive).
 */
typedef struct {
	char	fname[FF_LFN_BUF + 1];	/**< File/directory name          */
	BYTE	fattrib;				/**< FatFS file attributes        */
} fb_sorted_entry_t;

/**************************** *V A R I A B L E S ******************************/

static S_M1_file_browser_hdl *pfb_hdl = NULL;
static u8g2_t *plcd_hdl;

static bool fb_gui_check;
FIL m1_log_file;

/** Sorted directory listing — populated on each directory open */
static fb_sorted_entry_t fb_sorted[FILE_BROWSER_MAX_FILES];
static uint16_t fb_sorted_count;

/******************** *F U N C T I O N   P R O T O T Y P E S ******************/

extern void m1_u8g2_firstpage(void);
extern uint8_t m1_u8g2_nextpage(void);
S_M1_file_info *m1_fb_display(S_M1_Buttons_Status *button_status);
S_M1_file_browser_hdl *m1_fb_init(u8g2_t *lcd_hdl);
void m1_fb_deinit(void);
uint8_t m1_fb_dyn_strcat(char *buffer, uint8_t num, const char *format, ...);
uint8_t m1_fb_open_new_file(FIL *file, const char *filename);
uint8_t m1_fb_open_file(FIL *file, const char *filename);
uint8_t m1_fb_close_file(FIL *file);
uint8_t m1_fb_open_log_file(const char *filename);
uint8_t m1_fb_close_log_file(void);
uint8_t m1_fb_delete_file(const char *filename);
uint16_t m1_fb_write_to_file(FIL *pfile, const char *buffer, uint16_t size);
uint16_t m1_fb_read_from_file(FIL *pfile, char *buffer, uint16_t size);
uint8_t m1_fb_check_low_freespace(void);

/************** *F U N C T I O N   I M P L E M E N T A T I O N ****************/



/******************************************************************************/
/*
*	Case-insensitive character comparison.
*/
/******************************************************************************/
static int fb_char_lower(int c)
{
	return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}

static size_t fb_text_width(const char *text, void *context)
{
	return (size_t)u8g2_GetStrWidth((u8g2_t *)context, text);
}

/******************************************************************************/
/*
*	Comparator for qsort: directories first, then alphabetical.
*
*	Within each group (directories / files) entries are sorted
*	alphabetically using case-insensitive comparison, matching the
*	Flipper Zero / Momentum firmware file browser behaviour.
*/
/******************************************************************************/
static int fb_entry_cmp(const void *a, const void *b)
{
	const fb_sorted_entry_t *ea = (const fb_sorted_entry_t *)a;
	const fb_sorted_entry_t *eb = (const fb_sorted_entry_t *)b;

	int a_dir = (ea->fattrib & AM_DIR) ? 1 : 0;
	int b_dir = (eb->fattrib & AM_DIR) ? 1 : 0;

	/* Directories come before files */
	if (a_dir != b_dir)
		return b_dir - a_dir;  /* dir (1) sorts before file (0) */

	/* Alphabetical within the same type (case-insensitive) */
	const char *pa = ea->fname;
	const char *pb = eb->fname;
	while (*pa && *pb)
	{
		int ca = fb_char_lower((unsigned char)*pa++);
		int cb = fb_char_lower((unsigned char)*pb++);
		if (ca != cb)
			return ca - cb;
	}
	return (unsigned char)*pa - (unsigned char)*pb;
}



/******************************************************************************/
/*
*	This function...
*
*/
/******************************************************************************/
S_M1_file_browser_hdl *m1_fb_init(u8g2_t *lcd_hdl)
{
	/* Guard: release any stale handle from a prior call that was not cleanly
	 * deinit'd.  deinit() is a no-op when pfb_hdl is NULL. */
	m1_fb_deinit();

	pfb_hdl = (S_M1_file_browser_hdl*)calloc(1, sizeof(S_M1_file_browser_hdl));
	if (!pfb_hdl)
		return NULL;

	pfb_hdl->listing_index_buffer = (uint16_t *)calloc(1, sizeof(uint16_t));
	pfb_hdl->row_index_buffer = (uint16_t *)calloc(1, sizeof(uint16_t));
	if (!pfb_hdl->listing_index_buffer || !pfb_hdl->row_index_buffer)
	{
		free(pfb_hdl->listing_index_buffer);
		free(pfb_hdl->row_index_buffer);
		free(pfb_hdl);
		pfb_hdl = NULL;
		return NULL;
	}
	*pfb_hdl->listing_index_buffer = 0;
	*pfb_hdl->row_index_buffer = 0;
	pfb_hdl->info.dir_name = malloc(strlen(SDCARD_DEFAULT_DRIVE_PATH) + 1);
	assert(pfb_hdl->info.dir_name != NULL);
	strcpy(pfb_hdl->info.dir_name, SDCARD_DEFAULT_DRIVE_PATH);
	pfb_hdl->info.file_name = NULL;
	pfb_hdl->font_w = M1_GUI_FONT_WIDTH;
	pfb_hdl->font_h = m1_menu_item_h();   /* respects user text-size setting */
	pfb_hdl->font_h_spacing = 0;          /* m1_menu_item_h() includes spacing */
	pfb_hdl->info.file_is_selected = FALSE;
	pfb_hdl->scroll_selection = UINT16_MAX;
	pfb_hdl->scroll_last_tick = HAL_GetTick();

	assert(lcd_hdl!=NULL);
	plcd_hdl = lcd_hdl;

	pfb_hdl->x = 0;
	pfb_hdl->y = M1_MENU_AREA_TOP;
	pfb_hdl->gui_width = plcd_hdl->width;
	pfb_hdl->gui_height = plcd_hdl->height - M1_MENU_AREA_TOP;

	fb_gui_check = FALSE;

	m1_u8g2_firstpage(); // Reset display RAM

	return pfb_hdl;
} // S_M1_file_browser_hdl *m1_fb_init(u8g2_t *lcd_hdl)


/******************************************************************************/
/*
*	Set the file browser starting directory.
*	Must be called after m1_fb_init().
*	dir must include the drive prefix, e.g. "0:/SUBGHZ"
*/
/******************************************************************************/
void m1_fb_set_dir(const char *dir)
{
	FILINFO fno;
	if ( pfb_hdl==NULL || dir==NULL )
		return;
	/* Create directory if it doesn't exist */
	if ( f_stat(dir, &fno) != FR_OK )
		f_mkdir(dir);
	free(pfb_hdl->info.dir_name);
	pfb_hdl->info.dir_name = malloc(strlen(dir) + 1);
	assert(pfb_hdl->info.dir_name != NULL);
	strcpy(pfb_hdl->info.dir_name, dir);
	pfb_hdl->scroll_selection = UINT16_MAX;
	pfb_hdl->scroll_counter = 0;
	pfb_hdl->scroll_last_tick = HAL_GetTick();
} // void m1_fb_set_dir(const char *dir)


/******************************************************************************/
/*
*	This function...
*
*/
/******************************************************************************/
static uint8_t m1_fb_find_ext(char *file_name, const char *file_ext)
{
	int k, f;

	f = 0;
	k = strlen(file_name);
	while (k)
	{
		if (file_name[k - 1]=='.')
		{
			f = 1;
	   		break;
	   	}
	   	k--;
	}
	if (!f || k==1)
		return 0;
	if (strstr(file_ext, &file_name[k - 1]))
		return 1;

	return 0;
} // static uint8_t m1_fb_find_ext(char *file_name, const char *file_ext)




/******************************************************************************/
/*
*	This function...
*
*/
/******************************************************************************/
static S_M1_file_browser_ext m1_fb_get_file_type(char *filename)
{
	if (m1_fb_find_ext(filename, m1_fb_data_types))
		return F_EXT_DATA;

	return F_EXT_OTHER;
} // static S_M1_file_browser_ext m1_fb_get_file_type(char *filename)



/******************************************************************************/
/*
*	This function...
*
*/
/******************************************************************************/
static void m1_fb_setframe(uint16_t x, uint16_t y, uint16_t x_width, uint16_t y_height)
{
	pfb_hdl->x = x;
	pfb_hdl->y = y;
	pfb_hdl->gui_width = x_width;
	pfb_hdl->gui_height = y_height;

	fb_gui_check = FALSE; // Reset each time the gui is updated
} // static void m1_fb_setframe(uint16_t x, uint16_t y, uint16_t x_width, uint16_t y_height)



/******************************************************************************/
/**
  * @brief  Create new file
  * @param  filename: name of the new file
  * 		file: pointer to the FIL object
  * @retval 1 for f_write error, else 0
  */
/******************************************************************************/
uint8_t m1_fb_open_new_file(FIL *file, const char *filename)
{
	if ( file==NULL )
		return 0;

	if (f_open(file, filename, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
	{
		return 1;
	}

	return 0;
} // uint8_t m1_fb_open_new_file(FIL *file, const char *filename)



/******************************************************************************/
/**
  * @brief  read from a file
  * @param  file: pointer to the FIL object
  * 		buffer: pointer to the data buffer
  * 		size: number of bytes to read
  * @retval number of read bytes
  */
/******************************************************************************/
uint16_t m1_fb_read_from_file(FIL *pfile, char *buffer, uint16_t size)
{
	UINT bytesread;

	if ( pfile==NULL )
		return 0;

    if (f_read(pfile, buffer, size, &bytesread) != FR_OK)
    {
    	return 0;
    }

	return bytesread;
} // uint16_t m1_fb_read_from_file(FIL *pfile, char *buffer, uint16_t size)




/******************************************************************************/
/**
  * @brief  write to a file
  * @param  file: pointer to the FIL object
  * 		buffer: pointer to the data buffer
  * 		size: number of bytes to write
  * @retval number of written bytes
  */
/******************************************************************************/
uint16_t m1_fb_write_to_file(FIL *pfile, const char *buffer, uint16_t size)
{
	UINT byteswritten;

	if ( pfile==NULL )
		return 0;

	if (f_write(pfile, buffer, size, &byteswritten) != FR_OK)
	{
		return 0;
	}

	return byteswritten;
} // uint8_t m1_fb_write_to_file(FIL *pfile, const char *buffer, uint16_t size)




/******************************************************************************/
/**
  * @brief  Open an existing file
  * @param  filename: name of the new file
  * 		file: pointer to the FIL object*
  * @retval 1 for f_write error, else 0
  */
/******************************************************************************/
uint8_t m1_fb_open_file(FIL *file, const char *filename)
{
	if ( file==NULL )
		return 0;

	if (f_open(file, filename, FA_OPEN_EXISTING | FA_READ) != FR_OK)
	{
		return 1;
	}

	return 0;
} // uint8_t m1_fb_open_file(FIL *file, const char *filename)



/******************************************************************************/
/**
  * @brief  Open a directory
  * @param  directory: name of the new directory
  * 		dir: pointer to the DIR object
  * @retval 1 for error, else 0
  */
/******************************************************************************/
uint8_t m1_fb_open_dir(DIR *dir, const char *directory)
{
	if ( dir==NULL )
		return 0;

	if (f_opendir(dir, directory) != FR_OK)
	{
		return 1;
	}

	return 0;
} // uint8_t m1_fb_open_dir(DIR *dir, const char *directory)


/******************************************************************************/
/**
  * @brief  Make a sub-directory
  * @param  directory: name of the new directory
  *
  * @retval 1 for error, else 0
  */
/******************************************************************************/
uint8_t m1_fb_make_dir(const char *directory)
{
	if ( directory==NULL )
		return 1;

	if (f_mkdir(directory) != FR_OK)
	{
		return 1;
	}

	return 0;
} // uint8_t m1_fb_make_dir(const char *directory)



/******************************************************************************/
/**
  * @brief  Check the existance of a file or director
  * @param  filedir: name of the directory or file for checking
  * @retval 1 for existence, else 0
  */
/******************************************************************************/
uint8_t m1_fb_check_existence(const char *filedir)
{
	FRESULT fr;

	if ( filedir==NULL )
		return 0;

	fr = f_stat(filedir, NULL);
	if ( fr==FR_OK )
		return 1;

	return 0;
} // uint8_t m1_fb_check_existence(const char *filedir)



/******************************************************************************/
/**
  * @brief  Close a file
  * @param  file: pointer of the FIL object
  * @retval 1 for f_close error, else 0
  */
/******************************************************************************/
uint8_t m1_fb_close_file(FIL *file)
{
	if ( file==NULL )
		return 0;

	return f_close(file);
} // uint8_t m1_fb_close_file(FIL *file)




/******************************************************************************/
/**
  * @brief  Open log file
  * @param  filename: name of the log file
  * @retval 1 for f_write error, else 0
  */
/******************************************************************************/
uint8_t m1_fb_open_log_file(const char *filename)
{
	uint32_t byteswritten;

	if ( m1_fb_open_new_file(&m1_log_file, filename) )
	{
		return 1;
	}
	if (f_write(&m1_log_file, "MonstaTek M1 log file.\r\n", 24, (void *)&byteswritten) != FR_OK)
	{
		return 1;
	}

	return 0;
} // uint8_t m1_fb_open_log_file(const char *filename)



/******************************************************************************/
/**
  * @brief  Close log file
  * @param  none
  * @retval 1 for f_close error, else 0
  */
/******************************************************************************/
uint8_t m1_fb_close_log_file(void)
{
	return m1_fb_close_file(&m1_log_file);
} // uint8_t m1_fb_close_log_file(void)



/******************************************************************************/
/**
  * @brief  Delete a file or folder
  * @param  filename: name of the file or folder
  * @retval 1 for error, else 0
  */
/******************************************************************************/
uint8_t m1_fb_delete_file(const char *filename)
{
	FRESULT  ret;
	if ( filename==NULL )
		return 1;

	ret = f_unlink(filename);

	return ret;
} // uint8_t m1_fb_delete_file(const char *filename)



/******************************************************************************/
/**
  * @brief  Check for low free space on an SD card
  * @param  None
  * @retval 1 for low free space, else 0
  */
/******************************************************************************/
uint8_t m1_fb_check_low_freespace(void)
{
	S_M1_SDCard_Access_Status stat;
	uint32_t free_cap, total_cap;

	if ( m1_sd_detected() )
	{
		stat = m1_sdcard_get_status();
		if ( stat==SD_access_NotReady )
		{
			M1_LOG_I(M1_LOGDB_TAG, "SD_access_NotReady.\r\n");
			m1_sdcard_init_ex();
		} // if ( stat==SD_access_NotReady )
		else
		{
			M1_LOG_I(M1_LOGDB_TAG, "SD_access_NotOK.\r\n");
			m1_sdcard_unmount();
			m1_sdcard_mount();
		} // else

		stat = m1_sdcard_get_status(); // Get latest status
		m1_sdcard_get_info();
	    if ( (stat != SD_access_OK) || (m1_sdcard_get_error_code() != FR_OK) )
	    {
	    	m1_sdcard_unmount();
	    	m1_sdcard_set_status(SD_access_NotReady);
	    	return 1;
	    } // if ( (stat != SD_access_OK) || (m1_sdcard_get_error_code() != FR_OK) )

	    total_cap = m1_sdcard_get_total_capacity();
	    free_cap = m1_sdcard_get_free_capacity();
	    if ( free_cap < (total_cap/100)*10 ) // 10%
	    {
	    	return 1;
	    }
	    else
	    {
	    	return 0;
	    }
	} // if ( m1_sd_detected() )

	return 1;
} // uint8_t m1_fb_check_low_freespace(void)




/******************************************************************************/
/*
*	This function displays files and folders on the LCD
*
*/
/******************************************************************************/
S_M1_file_info *m1_fb_display(S_M1_Buttons_Status *button_status)
{
	char name[FF_MAX_LFN + 1];
	FRESULT res;
	static DIR directory;
	FILINFO file_info, this_file;
	const S_M1_menu_icon_data *fb_icon;
	S_M1_file_browser_ext f_ext;
	static uint16_t num_of_files;
	static uint16_t gui_max_column, gui_max_row;
	static uint16_t gui_width;
	uint16_t count, len;
	uint16_t l, k;
	uint8_t disp_max_column, ext_len;
	static bool scroll_ok;
	bool flag;
	uint32_t now = HAL_GetTick();

	if (!fb_gui_check)
	{
		gui_max_column = pfb_hdl->gui_width / pfb_hdl->font_w;
		gui_max_row = pfb_hdl->gui_height / pfb_hdl->font_h;

		if (pfb_hdl->x < 0 || pfb_hdl->y < 0 ||
			pfb_hdl->x + pfb_hdl->gui_width > plcd_hdl->width ||
			pfb_hdl->y + pfb_hdl->gui_height > plcd_hdl->height||
			gui_max_column < 3 ||
			gui_max_row < 1  )
		{
			pfb_hdl->info.status = FB_ERR_GUI;
			return &pfb_hdl->info;
		}

		gui_width = gui_max_column*pfb_hdl->font_w;
		/* font_h_spacing is 0 (m1_menu_item_h already includes spacing) */
		fb_gui_check = TRUE;
	} // if (!fb_gui_check)

	while (1) // Not an endless loop
	{
		if (button_status==NULL)
		{
			pfb_hdl->scroll_selection = UINT16_MAX;
			res = f_opendir(&directory, pfb_hdl->info.dir_name);

			if (res != FR_OK)
			{
				pfb_hdl->info.status = FB_ERR_SDCARD;
				return &pfb_hdl->info;
			}
			if (!pfb_hdl->info.file_is_selected)
			{
				pfb_hdl->listing_index = pfb_hdl->listing_index_buffer[pfb_hdl->dir_level];
				pfb_hdl->row_index = pfb_hdl->row_index_buffer[pfb_hdl->dir_level];
			}

		    /* Read all entries into the sorted array, then sort
		     * (directories first, then alphabetical within each group). */
		    fb_sorted_count = 0;
		    while (fb_sorted_count < FILE_BROWSER_MAX_FILES)
		    {
		    	res = f_readdir(&directory, &file_info);
		    	if (res || !file_info.fname[0])
		    		break;
		    	if (!(file_info.fattrib & (AM_HID | AM_SYS))) // Not a system or hidden file?
		    	{
		    		strncpy(fb_sorted[fb_sorted_count].fname, file_info.fname, FF_LFN_BUF);
		    		fb_sorted[fb_sorted_count].fname[FF_LFN_BUF] = '\0';
		    		fb_sorted[fb_sorted_count].fattrib = file_info.fattrib;
		    		fb_sorted_count++;
		    	}
		    } // while (fb_sorted_count < FILE_BROWSER_MAX_FILES)

		    qsort(fb_sorted, fb_sorted_count, sizeof(fb_sorted_entry_t), fb_entry_cmp);

		    num_of_files = fb_sorted_count + 1; /* +1 for ".." entry at index 0 */

			scroll_ok = FALSE;
			if ((num_of_files > gui_max_row) && (gui_max_column > 3))
				scroll_ok = TRUE;
		} // if (button_status==NULL)

		// Reading keys from user
		else
		{
	       	if ( button_status->event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK )
	       	{
	       		if ( pfb_hdl->listing_index < (num_of_files - 1) )
	       		{
	       			pfb_hdl->row_index++;
	       			if ((pfb_hdl->row_index >= gui_max_row) || (pfb_hdl->row_index >= num_of_files) )
	       				pfb_hdl->row_index--;
	       			pfb_hdl->listing_index++;
	       		} // if ( pfb_hdl->listing_index < (num_of_files - 1) )
	       		else /* Wrap around: last item → first item */
	       		{
	       			pfb_hdl->listing_index = 0;
	       			pfb_hdl->row_index = 0;
	       		}
	       	} // if ( button_status->event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK )

	       	else if ( button_status->event[BUTTON_UP_KP_ID]==BUTTON_EVENT_CLICK )
	       	{
	       		if ( pfb_hdl->listing_index > 0 )
	       		{
	       			pfb_hdl->listing_index--;
	       			if (pfb_hdl->row_index > 0)
	       				pfb_hdl->row_index--;

	       		} // if ( pfb_hdl->listing_index > 0 )
	       		else /* Wrap around: first item → last item */
	       		{
	       			pfb_hdl->listing_index = num_of_files - 1;
	       			pfb_hdl->row_index = (num_of_files <= gui_max_row) ?
	       					num_of_files - 1 : gui_max_row - 1;
	       		}
	       	} // else if ( button_status->event[BUTTON_UP_KP_ID]==BUTTON_EVENT_CLICK )

	       	else if ( button_status->event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
	       	{
	       		if (!pfb_hdl->listing_index) // Being at the .. directory
	       		{
	       			pfb_hdl->info.file_is_selected = FALSE;
	       			if (pfb_hdl->dir_level) // Being at sub-directory
	       			{
	       				l = strlen(pfb_hdl->info.dir_name) - 1;
	       				k = 0;
	       				while (l >= 0 && !k)
	       				{
	       					if (pfb_hdl->info.dir_name[l]=='/')
	       						k++;
	       					pfb_hdl->info.dir_name[l] = 0;
	       					l--;
	       				} // while (l >= 0 && !k)
	       				{
	       					char *tmp_d = (char *)realloc(pfb_hdl->info.dir_name, l + 2);
	       					uint16_t *tmp_l = (uint16_t *)realloc(pfb_hdl->listing_index_buffer, pfb_hdl->dir_level * sizeof(uint16_t));
	       					uint16_t *tmp_r = (uint16_t *)realloc(pfb_hdl->row_index_buffer, pfb_hdl->dir_level * sizeof(uint16_t));
	       					if (tmp_d) pfb_hdl->info.dir_name = tmp_d;
	       					if (tmp_l) pfb_hdl->listing_index_buffer = tmp_l;
	       					if (tmp_r) pfb_hdl->row_index_buffer = tmp_r;
	       					if (!tmp_d || !tmp_l || !tmp_r)
	       					{
	       						/* Shrink-realloc failed — old pointers are still
	       						 * valid (just slightly oversized).  Decrement
	       						 * dir_level, close the handle, and re-list the
	       						 * parent directory instead of exiting the browser. */
	       						pfb_hdl->dir_level--;
	       						f_closedir(&directory);
	       						button_status = NULL;
	       						continue; /* re-list parent dir */
	       					}
	       				}
	       				pfb_hdl->dir_level--;
	       			}
	       			else // Being at root directory
	       			{
	       				//pfb_hdl->listing_index_buffer[0] = 0;
	       				//pfb_hdl->row_index_buffer[0] = 0;
	       				break; // Do nothing, just stay at where it is
	       			}
	       			pfb_hdl->info.file_is_selected = FALSE;

	       			f_closedir(&directory);
	       			button_status = NULL; // Reset so that the conditional loop will be executed one more time
	       			continue;
	       		} // if (!pfb_hdl->listing_index)

                /* Refresh the display-cache copy from the authoritative selection. */
                if (pfb_hdl->listing_index > 0)
                {
                    uint16_t selected_index = pfb_hdl->listing_index - 1;
                    if (selected_index >= fb_sorted_count)
                        break;
                    memset(&this_file, 0, sizeof(this_file));
                    strcpy(this_file.fname, fb_sorted[selected_index].fname);
                    this_file.fattrib = fb_sorted[selected_index].fattrib;
                }
                if (this_file.fattrib & AM_DIR)
	       		{
	       			if ( pfb_hdl->dir_level >= DIRECTORY_MAX_DEPTH_LEVEL )
	       				break; // Do nothing if it goes too deep
	       			{
	       				char *tmp_d = (TCHAR *)realloc(pfb_hdl->info.dir_name, strlen(pfb_hdl->info.dir_name) + 1 + 1 + strlen(this_file.fname));
	       				if (!tmp_d)
	       				{
	       					f_closedir(&directory);
	       					break; /* OOM */
	       				}
	       				pfb_hdl->info.dir_name = tmp_d;
	       			}
	       			strcat(pfb_hdl->info.dir_name, "/");
	       			strcat(pfb_hdl->info.dir_name, this_file.fname);
	       			pfb_hdl->listing_index_buffer[pfb_hdl->dir_level] = pfb_hdl->listing_index;
	       			pfb_hdl->row_index_buffer[pfb_hdl->dir_level] = pfb_hdl->row_index;
	       			pfb_hdl->dir_level++;
	       			{
	       				uint16_t *tmp_l = (uint16_t *)realloc(pfb_hdl->listing_index_buffer, (pfb_hdl->dir_level + 1) * sizeof(uint16_t));
	       				uint16_t *tmp_r = (uint16_t *)realloc(pfb_hdl->row_index_buffer, (pfb_hdl->dir_level + 1) * sizeof(uint16_t));
	       				if (!tmp_l || !tmp_r)
	       				{
	       					if (tmp_l) pfb_hdl->listing_index_buffer = tmp_l;
	       					if (tmp_r) pfb_hdl->row_index_buffer = tmp_r;
	       					pfb_hdl->dir_level--;
	       					/* Revert dir_name: strip the appended "/subdir" */
	       					{
	       						char *slash = strrchr(pfb_hdl->info.dir_name, '/');
	       						if (slash) *slash = '\0';
	       					}
	       					f_closedir(&directory);
	       					break; /* OOM */
	       				}
	       				pfb_hdl->listing_index_buffer = tmp_l;
	       				pfb_hdl->row_index_buffer = tmp_r;
	       			}
	       			pfb_hdl->listing_index_buffer[pfb_hdl->dir_level] = 0;
	       			pfb_hdl->row_index_buffer[pfb_hdl->dir_level] = 0;
	       			pfb_hdl->info.file_is_selected = FALSE;

	       			f_closedir(&directory);
	       			button_status = NULL; // Reset so that the conditional loop will be executed one more time
	       			continue;
	       		} // if (this_file.fattrib & AM_DIR)

	       		else
	       		{
	       		    if (pfb_hdl->info.file_name)
	       		    	free(pfb_hdl->info.file_name);
	       		    pfb_hdl->info.file_name = (char *)calloc(strlen(this_file.fname) + 1, 1);
	       		    assert_param(pfb_hdl->info.file_name!=NULL);
	       		    if ( pfb_hdl->info.file_name )
	       		    {
	       		    	strcpy(pfb_hdl->info.file_name, this_file.fname);
	       		    	pfb_hdl->info.status = FB_OK;
	       		    	pfb_hdl->info.file_is_selected = TRUE;
	       		    } // if ( pfb_hdl->info.file_name )

	       		    f_closedir(&directory);
	       			break;
	       		}
	       	} // else if ( button_status->event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
		} // else
		// if (button_status==NULL)

	if (pfb_hdl->scroll_selection != pfb_hdl->listing_index)
	{
		pfb_hdl->scroll_selection = pfb_hdl->listing_index;
		pfb_hdl->scroll_counter = 0;
		pfb_hdl->scroll_last_tick = now;
	}
	else
	{
		uint32_t elapsed = now - pfb_hdl->scroll_last_tick;
		pfb_hdl->scroll_counter = text_scroll_advance(pfb_hdl->scroll_counter, elapsed);
		pfb_hdl->scroll_last_tick += (elapsed / TEXT_SCROLL_INTERVAL_MS) * TEXT_SCROLL_INTERVAL_MS;
	}

	/* Display uses the pre-sorted fb_sorted[] array instead of
	 * re-reading the directory, so no rewind is needed.  Index 0 is
	 * the ".." entry; indices 1..fb_sorted_count map to fb_sorted[]. */

	// Clear GUI
	m1_u8g2_firstpage();

	/* Title bar: show the leaf directory name with a separator line */
	{
		const char *dir_name = pfb_hdl->info.dir_name;
		const char *dir_end  = dir_name + strlen(dir_name);
		char        dir_title[FF_LFN_BUF + 1];
		const char *dir_leaf;
		const char *scan;
		size_t      title_len;

		/* Trim any trailing '/' so "0:/" gives leaf "0:" rather than "". */
		while ((dir_end > dir_name + 1) && (*(dir_end - 1) == '/'))
			dir_end--;

		/* Find the last '/' within the trimmed range. */
		dir_leaf = dir_name;
		for (scan = dir_name; scan < dir_end; scan++)
		{
			if (*scan == '/')
				dir_leaf = scan + 1;
		}

		/* If no non-empty leaf remains, fall back to "/" */
		if (dir_leaf >= dir_end)
		{
			dir_title[0] = '/';
			dir_title[1] = '\0';
		}
		else
		{
			title_len = (size_t)(dir_end - dir_leaf);
			if (title_len >= sizeof(dir_title))
				title_len = sizeof(dir_title) - 1;
			memcpy(dir_title, dir_leaf, title_len);
			dir_title[title_len] = '\0';
		}

		u8g2_SetDrawColor(plcd_hdl, M1_DISP_DRAW_COLOR_TXT);
		u8g2_SetFont(plcd_hdl, M1_DISP_FUNC_MENU_FONT_N);
		m1_draw_text(plcd_hdl, 2, 9, M1_MENU_TEXT_W + pfb_hdl->gui_width - M1_LCD_DISPLAY_WIDTH, dir_title, TEXT_ALIGN_CENTER);
		u8g2_DrawHLine(plcd_hdl, 0, 10, pfb_hdl->gui_width);
	}

	/* Item list — use user-configured font for consistent styling */
	u8g2_SetFont(plcd_hdl, m1_menu_font());
	count = 0;
	uint8_t vis_row_idx = 0;
	while (count < num_of_files)
	{
		name[0] = 0;
		if (count)
		{
			/* Read from sorted array (count-1 maps to fb_sorted index) */
			uint16_t si = count - 1;
			if (si >= fb_sorted_count)
				break;
			memset(&file_info, 0, sizeof(file_info));
			strcpy(file_info.fname, fb_sorted[si].fname);
			file_info.fattrib = fb_sorted[si].fattrib;
		}

		if ((count >= pfb_hdl->listing_index - pfb_hdl->row_index) &&
			(count < pfb_hdl->listing_index - pfb_hdl->row_index + gui_max_row))
		{
			if (!count)
			{
				strcpy(name, "..");
				fb_icon = &menu_fb_icon_prev;
			}
			else
			{
				len = strlen(file_info.fname);
				disp_max_column = gui_max_column - 1 - scroll_ok;
				if (len <= disp_max_column)
				{
					strcpy(name, file_info.fname);
				}
				else
				{
					if (file_info.fattrib & AM_DIR)
					{
						strncpy(name, file_info.fname, disp_max_column - 2);
						name[disp_max_column - 2] = 0;
						strcat(name, "..");
					}
					else
					{
						flag = FALSE;
						while (len)
						{
							if (file_info.fname[len-1]=='.')
							{
								flag = TRUE;
								break;
							}
							len--;
						}
						if (!flag) // filename without extension
						{
							strncpy(name, file_info.fname, disp_max_column - 2);
							name[disp_max_column - 2] = 0;
							strcat(name, "..");
						}
						else
						{
							ext_len = strlen(&file_info.fname[len - 1]);
							if ( ext_len > 4 ) // the dot (.) + extension
								ext_len = 4;
							if ( len > disp_max_column )
							{
								strncpy(name, file_info.fname, disp_max_column - 2 - ext_len);
								name[disp_max_column - 2 - ext_len] = 0;
								strcat(name, "..");
								strncat(name, &file_info.fname[len - 1], ext_len);
							}
							else
							{
								strncpy(name, file_info.fname, disp_max_column);
								name[disp_max_column] = 0;
							}
						} // else
					} // else
				} // else

				if (file_info.fattrib & AM_DIR)
				{
					fb_icon = &menu_fb_icon_dir;
				}
				else
				{
					f_ext = m1_fb_get_file_type(file_info.fname);
					if (f_ext==F_EXT_DATA)
						fb_icon = &menu_fb_icon_data;
					else
						fb_icon = &menu_fb_icon_other;
				}

				if (count==pfb_hdl->listing_index)
				{
					memcpy(&this_file, &file_info, sizeof(FILINFO));
				}

				if (count == pfb_hdl->listing_index)
				{
					uint8_t text_width = M1_MENU_TEXT_W + pfb_hdl->gui_width -
					                     M1_LCD_DISPLAY_WIDTH - fb_icon->icon_w - 4;
					if (u8g2_GetStrWidth(plcd_hdl, file_info.fname) > text_width)
					{
						size_t hidden = text_scroll_hidden(file_info.fname, text_width,
						                                   fb_text_width, plcd_hdl);

						size_t offset = text_scroll_offset(pfb_hdl->scroll_counter,
						                                   hidden, text_scroll_marquee());
						size_t name_len = strlen(file_info.fname);
						if (offset > name_len)
							offset = name_len;
						strcpy(name, &file_info.fname[offset]);
						while (name[0] != '\0' && u8g2_GetStrWidth(plcd_hdl, name) > text_width)
							name[strlen(name) - 1] = '\0';
					}
				}
			} // else (!count)

			/* Compute layout for this visible row.
			 * font_h_spacing is 0, so stride == font_h == m1_menu_item_h().
			 * Matches m1_scene_draw_menu: row_top = y + i*item_h,
			 * text baseline = row_top + item_h - 1. */
			uint8_t row_top  = pfb_hdl->y + (uint8_t)(vis_row_idx * pfb_hdl->font_h);
			uint8_t row_h    = pfb_hdl->font_h;
			uint8_t icon_y   = row_top + (pfb_hdl->font_h > fb_icon->icon_h
			                              ? pfb_hdl->font_h - fb_icon->icon_h : 0);
			uint8_t text_y   = row_top + pfb_hdl->font_h - 1;
			bool is_selected = (count == pfb_hdl->listing_index);

			if (is_selected)
			{
				u8g2_SetDrawColor(plcd_hdl, M1_DISP_DRAW_COLOR_TXT);
				u8g2_DrawRBox(plcd_hdl, pfb_hdl->x + 1, row_top, M1_MENU_TEXT_W + pfb_hdl->gui_width - M1_LCD_DISPLAY_WIDTH, row_h, 2);
				u8g2_SetDrawColor(plcd_hdl, M1_DISP_DRAW_COLOR_BG);
			}

			/* Icon and text */
			u8g2_DrawXBMP(plcd_hdl, pfb_hdl->x + 1, icon_y, fb_icon->icon_w, fb_icon->icon_h, fb_icon->pdata);
			u8g2_DrawStr(plcd_hdl, pfb_hdl->x + 1 + fb_icon->icon_w + 2, text_y, name);

			if (is_selected)
				u8g2_SetDrawColor(plcd_hdl, M1_DISP_DRAW_COLOR_TXT);

			vis_row_idx++;
		} // if visible row
		count++;
	} // while (count < num_of_files)

	/* Modern scrollbar — VLine track + RBox handle */
	if (scroll_ok)
	{
		uint8_t  sb_area_h = (uint8_t)((uint16_t)gui_max_row * pfb_hdl->font_h);
		uint8_t  sb_h      = (num_of_files > 0) ? (sb_area_h / num_of_files) : sb_area_h;
		if (sb_h < 6) sb_h = 6;
		uint16_t sb_pos    = pfb_hdl->listing_index - pfb_hdl->row_index;
		uint16_t sb_max    = (num_of_files > gui_max_row) ? (num_of_files - gui_max_row) : 1;
		uint8_t  sb_y      = pfb_hdl->y + (uint8_t)((uint16_t)sb_pos * (sb_area_h - sb_h) / sb_max);
		uint8_t  sb_x      = pfb_hdl->x + pfb_hdl->gui_width - M1_MENU_SCROLLBAR_W - 1;
		u8g2_SetDrawColor(plcd_hdl, M1_DISP_DRAW_COLOR_TXT);
		/* Track */
		u8g2_DrawVLine(plcd_hdl, sb_x + M1_MENU_SCROLLBAR_W / 2, pfb_hdl->y, sb_area_h);
		/* Handle */
		u8g2_DrawRBox(plcd_hdl, sb_x, sb_y, M1_MENU_SCROLLBAR_W, sb_h, 1);
	} // if (scroll_ok)

	m1_u8g2_nextpage(); // Now let update display RAM with contents written above

	break; // End this loop
	} // while (1) // Not an endless loop

	return &pfb_hdl->info;

} // S_M1_file_info *m1_fb_display(S_M1_Buttons_Status *button_status)

void m1_fb_animate(void)
{
	S_M1_Buttons_Status no_input = { 0 };
	if (pfb_hdl != NULL)
		(void)m1_fb_display(&no_input);
}



/******************************************************************************/
/*
*	This function displays files and folders to the console for CLI
*
*/
/******************************************************************************/
FRESULT m1_fb_listing(const char *dir_name)
{
	char name[FF_MAX_LFN + 1];
	FRESULT res;
	DIR directory;
	FILINFO file_info, this_file;
	uint16_t num_of_files;
	uint16_t count, len;
	bool flag;

	while (1) // Not an endless loop
	{
		res = f_opendir(&directory, dir_name);
		if (res != FR_OK)
		{
			break;
		}
	    num_of_files = 1;
	    while (num_of_files < FILE_BROWSER_MAX_FILES)
	    {
	    	res = f_readdir(&directory, &file_info);
	    	if (res || !file_info.fname[0])
	    		break;
	    	if (!(file_info.fattrib & (AM_HID | AM_SYS))) // Not a system or hidden file?
	    		num_of_files++;
	    } // while (num_of_files < FILE_BROWSER_MAX_FILES)

    	res = f_readdir(&directory, 0);
    	if ( res != FR_OK)
    	{
    		break;
    	} // if ( res != FR_OK)

    	count = 0;
       	while (count < num_of_files)
       	{
       		name[0] = 0;
   			if (count)
   			{
   				res = f_readdir(&directory, &file_info);
   				if (res || !file_info.fname[0])
   					break;

   				if ((file_info.fattrib & (AM_HID | AM_SYS))) // Hidden and System file?
   					continue;
   			} // if (count)

			if (!count)
			{
				strcpy(name, "..");
			}
			else
			{
				if (strlen(file_info.fname) <= FILENAME_LEN_ON_CLI_MAX)
				{
					strcpy(name, file_info.fname);
				}
				else
				{
					if (file_info.fattrib & AM_DIR)
					{
						strncpy(name, file_info.fname, FILENAME_LEN_ON_CLI_MAX);
						name[FILENAME_LEN_ON_CLI_MAX] = 0;
						strcat(name, "..");
					}
					else
					{
						len = strlen(file_info.fname);
						flag = FALSE;
						while (len)
						{
							if (file_info.fname[len-1]=='.')
							{
								flag = TRUE;
								break;
							}
							len--;
						}
						if (!flag || len==1)
						{
							strncpy(name, file_info.fname, FILENAME_LEN_ON_CLI_MAX);
							name[FILENAME_LEN_ON_CLI_MAX] = 0;
							strcat(name, "..");
						}
						else
						{
							strncpy(name, file_info.fname, FILENAME_LEN_ON_CLI_MAX - strlen(file_info.fname + len));
							strncat(name, "..", FILENAME_LEN_ON_CLI_MAX - (strlen(name) + strlen(file_info.fname + len)));
							strncat(name, file_info.fname + len, FILENAME_LEN_ON_CLI_MAX - strlen(name));
						}
					} // else
				} // else
   			} // else
					// if (!count)
			M1_LOG_N(M1_LOGDB_TAG, "%s\r\n", name);
   			count++;
       	} // while (count < num_of_files)
       	break; // End this loop
	} // while (1) // Not an endless loop

	return res;
} // FRESULT m1_fb_listing(const char *dir_name)



/******************************************************************************/
/*
*	This function...
*
*/
/******************************************************************************/
void m1_fb_deinit(void)
{
	if (pfb_hdl)
	{
		if (pfb_hdl->listing_index_buffer)
			free(pfb_hdl->listing_index_buffer);

		if (pfb_hdl->row_index_buffer)
			free(pfb_hdl->row_index_buffer);

		if (pfb_hdl->info.dir_name)
			free(pfb_hdl->info.dir_name);

		if (pfb_hdl->info.file_name)
			free(pfb_hdl->info.file_name);

		free(pfb_hdl);
		pfb_hdl = NULL;
	} // if (pfb_hdl)
} // void m1_fb_deinit(void)



/******************************************************************************/
/*
*	This function dynamically concatenates number of strings given by num
*	Each string is separated by the separator symbol given in separators
*	Return: length of the new string
*/
/******************************************************************************/
uint8_t m1_fb_dyn_strcat(char *buffer, uint8_t num, const char *format, ...)
{
	va_list pargs;
	uint8_t len, k;
	char *tmp_buffer;

	assert(num >= 1);

	va_start(pargs, format);
	len = 0;
	k = num;
	while (k)
	{
		tmp_buffer = va_arg(pargs, char *);
		len += strlen(tmp_buffer);
		k--;
	} // while (k)

	if ( num > 1 )
		len += num - 1 ; // Add separator symbol to the end of each string

	if ( !len )
		return 0;

	va_start(pargs, format);
	k = num;
	strcpy(buffer, "");
	while (k)
	{
		tmp_buffer = va_arg(pargs, char *);
		if (strlen(tmp_buffer))
		{
			strcat(buffer, tmp_buffer);
			if (k != 1) // Not the last string?
				strcat(buffer, "/"); // Add separator symbol to the end of each string
		}
		k--;
	} // while (k)
	va_end(pargs);

	return strlen(buffer);
} // uint8_t m1_fb_dyn_strcat(char *buffer, uint8_t num, const char *format, ...)

