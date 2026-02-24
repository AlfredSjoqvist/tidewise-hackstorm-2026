/**
 * @file lv_fs_sdcard.c
 * @brief LVGL file system driver for SD card using tkl_fs
 */

#include "lvgl.h"
#include "tkl_fs.h"
#include <string.h>
#include <stdio.h>

/**********************
 *  STATIC PROTOTYPES
 **********************/
static bool fs_ready_cb(lv_fs_drv_t * drv);
static void * fs_open_cb(lv_fs_drv_t * drv, const char * path, lv_fs_mode_t mode);
static lv_fs_res_t fs_close_cb(lv_fs_drv_t * drv, void * file_p);
static lv_fs_res_t fs_read_cb(lv_fs_drv_t * drv, void * file_p, void * buf, uint32_t btr, uint32_t * br);
static lv_fs_res_t fs_write_cb(lv_fs_drv_t * drv, void * file_p, const void * buf, uint32_t btw, uint32_t * bw);
static lv_fs_res_t fs_seek_cb(lv_fs_drv_t * drv, void * file_p, uint32_t pos, lv_fs_whence_t whence);
static lv_fs_res_t fs_tell_cb(lv_fs_drv_t * drv, void * file_p, uint32_t * pos_p);

/**********************
 *  STATIC VARIABLES
 **********************/
#define SDCARD_MOUNT_PATH "/sdcard"

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

/**
 * Initialize LVGL file system driver for SD card
 * Register it with letter 'S' so files can be accessed as "S:/path/to/file"
 */
void lv_fs_sdcard_init(void)
{
    static lv_fs_drv_t fs_drv;
    lv_fs_drv_init(&fs_drv);

    fs_drv.letter = 'S';
    fs_drv.cache_size = 0;  // No cache for now (can be increased if needed)
    
    fs_drv.ready_cb = fs_ready_cb;
    fs_drv.open_cb = fs_open_cb;
    fs_drv.close_cb = fs_close_cb;
    fs_drv.read_cb = fs_read_cb;
    fs_drv.write_cb = fs_write_cb;
    fs_drv.seek_cb = fs_seek_cb;
    fs_drv.tell_cb = fs_tell_cb;
    
    fs_drv.dir_close_cb = NULL;
    fs_drv.dir_open_cb = NULL;
    fs_drv.dir_read_cb = NULL;
    
    lv_fs_drv_register(&fs_drv);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/**
 * Check if SD card is ready
 */
static bool fs_ready_cb(lv_fs_drv_t * drv)
{
    (void)drv;
    // SD card is assumed ready if mounted
    // This is a simple check - could be enhanced to actually verify SD card presence
    return true;
}

/**
 * Open a file
 * @param drv   pointer to a driver where this function belongs
 * @param path  path to the file (after drive letter is stripped by LVGL, e.g. "/image/gif_1.bin")
 * @param mode  read: LV_FS_MODE_RD, write: LV_FS_MODE_WR, both: LV_FS_MODE_RD | LV_FS_MODE_WR
 * @return      file handle (TUYA_FILE) or NULL on error
 */
static void * fs_open_cb(lv_fs_drv_t * drv, const char * path, lv_fs_mode_t mode)
{
    (void)drv;
    
    // Convert LVGL mode to tkl_fs mode
    const char *flags = NULL;
    if (mode == LV_FS_MODE_WR) {
        flags = "w";
    } else if (mode == LV_FS_MODE_RD) {
        flags = "r";
    } else if (mode == (LV_FS_MODE_WR | LV_FS_MODE_RD)) {
        flags = "r+";
    } else {
        return NULL;
    }
    
    // Build full path: prepend SD card mount path
    // LVGL strips "S:" and passes "/image/gif_1.bin", we need "/sdcard/image/gif_1.bin"
    // Handle both cases: path starting with "/" or without
    char full_path[256];
    if (path[0] == '/') {
        // Path already has leading "/", just prepend mount path
        snprintf(full_path, sizeof(full_path), "%s%s", SDCARD_MOUNT_PATH, path);
    } else {
        // Path doesn't have leading "/", add it
        snprintf(full_path, sizeof(full_path), "%s/%s", SDCARD_MOUNT_PATH, path);
    }
    
    // Open file using tkl_fs
    TUYA_FILE file = tkl_fopen(full_path, flags);
    
    return (void *)file;
}

/**
 * Close an opened file
 */
static lv_fs_res_t fs_close_cb(lv_fs_drv_t * drv, void * file_p)
{
    (void)drv;
    
    TUYA_FILE file = (TUYA_FILE)file_p;
    if (file != NULL) {
        tkl_fclose(file);
    }
    
    return LV_FS_RES_OK;
}

/**
 * Read data from an opened file
 */
static lv_fs_res_t fs_read_cb(lv_fs_drv_t * drv, void * file_p, void * buf, uint32_t btr, uint32_t * br)
{
    (void)drv;
    
    TUYA_FILE file = (TUYA_FILE)file_p;
    if (file == NULL || buf == NULL || br == NULL) {
        return LV_FS_RES_INV_PARAM;
    }
    
    *br = tkl_fread((uint8_t *)buf, btr, file);
    
    return (*br > 0 || btr == 0) ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}

/**
 * Write into a file
 */
static lv_fs_res_t fs_write_cb(lv_fs_drv_t * drv, void * file_p, const void * buf, uint32_t btw, uint32_t * bw)
{
    (void)drv;
    
    TUYA_FILE file = (TUYA_FILE)file_p;
    if (file == NULL || buf == NULL) {
        return LV_FS_RES_INV_PARAM;
    }
    
    if (bw != NULL) {
        *bw = tkl_fwrite((uint8_t *)buf, btw, file);
    } else {
        tkl_fwrite((uint8_t *)buf, btw, file);
    }
    
    return LV_FS_RES_OK;
}

/**
 * Set the read/write pointer position
 */
static lv_fs_res_t fs_seek_cb(lv_fs_drv_t * drv, void * file_p, uint32_t pos, lv_fs_whence_t whence)
{
    (void)drv;
    
    TUYA_FILE file = (TUYA_FILE)file_p;
    if (file == NULL) {
        return LV_FS_RES_INV_PARAM;
    }
    
    // Convert LVGL whence to tkl_fs whence (both use same values: 0=SET, 1=CUR, 2=END)
    int ret = tkl_fseek(file, (int64_t)pos, (int)whence);
    
    return (ret == 0) ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}

/**
 * Get the current read/write pointer position
 */
static lv_fs_res_t fs_tell_cb(lv_fs_drv_t * drv, void * file_p, uint32_t * pos_p)
{
    (void)drv;
    
    TUYA_FILE file = (TUYA_FILE)file_p;
    if (file == NULL || pos_p == NULL) {
        return LV_FS_RES_INV_PARAM;
    }
    
    int64_t pos = tkl_ftell(file);
    if (pos < 0) {
        return LV_FS_RES_UNKNOWN;
    }
    
    *pos_p = (uint32_t)pos;
    
    return LV_FS_RES_OK;
}
