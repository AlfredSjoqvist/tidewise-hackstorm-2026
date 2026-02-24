#include "sd.h"

#include "tal_api.h"

bool sd_init()
{
    OPERATE_RET rt = OPRT_OK;
    rt = tkl_fs_mount(SDCARD_MOUNT_PATH, DEV_SDCARD);
    if (rt != OPRT_OK) {
        PR_ERR("Mount SD card failed: %d (OPRT_DIR_OPEN_FAILED=-37, OPRT_FILE_NOT_FIND=-25)", rt);
        PR_ERR("SD card may not be inserted, formatted incorrectly, or hardware not initialized");
        return false;
    }
    PR_NOTICE("SD card mounted successfully at %s", SDCARD_MOUNT_PATH);
    return true;
}

void sd_test()
{

}