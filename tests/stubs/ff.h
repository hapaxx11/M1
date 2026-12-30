/* Minimal FatFS stub for host-side unit tests.
 * Provides the types referenced by m1_sdcard.h and flipper_file.h.
 *
 * This stub wraps stdio so that tests can read/write actual files on the host
 * filesystem (e.g. temp files in /tmp).  Tests that do not call ff_open()
 * or f_open() are unaffected. */

#ifndef FF_H_STUB
#define FF_H_STUB

#include <stdint.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

/* Basic FatFS primitive types */
typedef unsigned int    UINT;
typedef unsigned char   BYTE;
typedef uint32_t        DWORD;
typedef uint64_t        QWORD;
typedef DWORD           LBA_t;
typedef DWORD           FSIZE_t;

/* Minimal FRESULT */
typedef enum {
	FR_OK = 0,
	FR_DISK_ERR = 1,
	FR_NO_FILE = 4,
	FR_NO_PATH = 5,
	FR_EXIST = 8
} FRESULT;

/* ff.h config constant needed by ff_gen_drv.h */
#ifndef FF_VOLUMES
#define FF_VOLUMES  1
#endif

/* Minimal FATFS filesystem object (opaque for tests) */
typedef struct {
	int dummy;
	DWORD csize;  /* cluster size in sectors */
#if !defined(FF_MAX_SS) || (FF_MAX_SS != FF_MIN_SS)
	UINT ssize;   /* sector size */
#endif
} FATFS;

/* FIL: wraps a stdio FILE* for host-side test I/O */
typedef struct {
	FILE *f;
} FIL;

/* FILINFO and DIR for directory listing */
typedef struct {
	BYTE fattrib;
	char fname[256];
} FILINFO;

typedef struct {
	void *context;
} DIR;

/* File attribute flags */
#define AM_DIR   0x10

#include "fatfs_dir_posix.h"

static inline FRESULT f_opendir(DIR *dp, const char *path)
{
	if (!dp || !path) return FR_DISK_ERR;
	dp->context = ff_stub_dir_open(path);
	return dp->context ? FR_OK : FR_NO_PATH;
}

static inline FRESULT f_readdir(DIR *dp, FILINFO *fno)
{
	if (!dp || !dp->context || !fno) return FR_DISK_ERR;
	bool is_directory = false;
	if (!ff_stub_dir_next(dp->context, fno->fname, sizeof(fno->fname),
	                      &is_directory))
	{
		fno->fname[0] = '\0';
		return FR_OK;
	}
	fno->fattrib = is_directory ? AM_DIR : 0;
	return FR_OK;
}

static inline FRESULT f_closedir(DIR *dp)
{
	if (dp && dp->context)
	{
		ff_stub_dir_close(dp->context);
		dp->context = NULL;
	}
	return FR_OK;
}

/* Sector size constants used by m1_file_util.c */
#ifndef FF_MAX_SS
#define FF_MAX_SS  512
#endif
#ifndef FF_MIN_SS
#define FF_MIN_SS  512
#endif

/* Mode flags referenced in flipper_file.c */
#define FA_READ          0x01
#define FA_WRITE         0x02
#define FA_CREATE_ALWAYS 0x08
#define FA_OPEN_EXISTING 0x00
#define FA_OPEN_APPEND   0x10

static inline FRESULT f_open(FIL *fp, const char *path, unsigned char mode)
{
	if (!fp || !path) return FR_DISK_ERR;
	/* Use binary mode so f_read / f_write work correctly for binary files.
	 * On Linux, "rb"/"wb" and "r"/"w" are identical, so existing text-mode
	 * tests are unaffected. */
	const char *m = (mode & FA_OPEN_APPEND) ? "ab" :
	                (((mode & FA_WRITE) || (mode & FA_CREATE_ALWAYS)) ? "wb" : "rb");
	fp->f = fopen(path, m);
	return fp->f ? FR_OK : (errno == ENOENT ? FR_NO_FILE : FR_DISK_ERR);
}

FRESULT ff_stub_close_result __attribute__((weak)) = FR_OK;

static inline FRESULT f_close(FIL *fp)
{
	if (fp && fp->f)
	{
		const int result = fclose(fp->f);
		fp->f = NULL;
		if (result != 0)
			return FR_DISK_ERR;
	}
	return ff_stub_close_result;
}

static inline FRESULT f_sync(FIL *fp)
{
	return (fp && fp->f && fflush(fp->f) == 0) ? FR_OK : FR_DISK_ERR;
}

static inline uint32_t f_size(FIL *fp)
{
	if (!fp || !fp->f) return 0;
	if (fseek(fp->f, 0, SEEK_END) != 0) return 0;
	long size = ftell(fp->f);
	rewind(fp->f);
	return size > 0 ? (uint32_t)size : 0;
}

static inline FRESULT f_lseek(FIL *fp, FSIZE_t offset)
{
	if (!fp || !fp->f) return FR_DISK_ERR;
	return fseek(fp->f, (long)offset, SEEK_SET) == 0 ? FR_OK : FR_DISK_ERR;
}

static inline FRESULT f_read(FIL *fp, void *buf, UINT btr, UINT *br)
{
	if (!fp || !fp->f || !buf || !br) return FR_DISK_ERR;
	*br = (UINT)fread(buf, 1, btr, fp->f);
	return FR_OK;
}

static inline FRESULT f_write(FIL *fp, const void *buf, UINT btw, UINT *bw)
{
	if (!fp || !fp->f || !buf || !bw) return FR_DISK_ERR;
	*bw = (UINT)fwrite(buf, 1, btw, fp->f);
	return (*bw == btw) ? FR_OK : FR_DISK_ERR;
}

static inline FRESULT f_unlink(const char *path)
{
	if (!path) return FR_DISK_ERR;
	return (remove(path) == 0) ? FR_OK : FR_DISK_ERR;
}

static inline char *f_gets(char *buf, int len, FIL *fp)
{
	if (!fp || !fp->f) return NULL;
	return fgets(buf, len, fp->f);
}

int ff_stub_error_result __attribute__((weak)) = 0;

static inline int f_error(FIL *fp)
{
	if (ff_stub_error_result != 0)
		return ff_stub_error_result;
	return (fp && fp->f) ? ferror(fp->f) : 1;
}

static inline int f_puts(const char *str, FIL *fp)
{
	if (!fp || !fp->f) return -1;
	return fputs(str, fp->f) >= 0 ? (int)strlen(str) : -1;
}

static inline int f_printf(FIL *fp, const char *fmt, ...)
{
	if (!fp || !fp->f) return -1;
	va_list ap;
	va_start(ap, fmt);
	int r = vfprintf(fp->f, fmt, ap);
	va_end(ap);
	return r;
}

/* Tests may override the f_stat() result (default: file not found). */
FRESULT ff_stub_stat_result __attribute__((weak)) = FR_NO_FILE;  /* weak: shared across TUs */

static inline FRESULT f_stat(const char *path, FILINFO *fno)
{
	(void)path; (void)fno;
	return ff_stub_stat_result;
}

static inline FRESULT f_mkdir(const char *path)
{
	(void)path;
	return FR_OK;
}

static inline FRESULT f_getfree(const char *path, DWORD *nclust, FATFS **fatfs)
{
	(void)path; (void)nclust; (void)fatfs;
	return FR_DISK_ERR;  /* no filesystem in test mode */
}

FRESULT ff_stub_rename_result __attribute__((weak)) = FR_OK;
int ff_stub_rename_fail_call __attribute__((weak)) = 0;
int ff_stub_rename_call_count __attribute__((weak)) = 0;

static inline FRESULT f_rename(const char *old_name, const char *new_name)
{
	if (!old_name || !new_name) return FR_DISK_ERR;
	ff_stub_rename_call_count++;
	if (ff_stub_rename_result != FR_OK) return ff_stub_rename_result;
	if (ff_stub_rename_fail_call == ff_stub_rename_call_count) return FR_DISK_ERR;
	return (rename(old_name, new_name) == 0) ? FR_OK :
	       (errno == ENOENT ? FR_NO_FILE : FR_DISK_ERR);
}

#endif /* FF_H_STUB */
