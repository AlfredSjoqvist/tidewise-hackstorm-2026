#ifndef _LV_FS_SDCARD_H
#define _LV_FS_SDCARD_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize LVGL file system driver for SD card
 * Register it with letter 'S' so files can be accessed as "S:/path/to/file"
 */
void lv_fs_sdcard_init(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
