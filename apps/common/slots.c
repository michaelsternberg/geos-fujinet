/*
 * FujiNet for GEOS: the host and drive slots, as FujiNet's CONFIG has them (fujinet-firmware
 * include/fujiCommandID.h, lib/device/fujiDevice/fujiDevice.cpp; on the Atari lib/device/sio/sioFuji.cpp)
 */

#include <string.h>
#include "fujinet.h"

#define FUJI_MOUNT_HOST             0xF9
#define FUJI_MOUNT_IMAGE            0xF8
#define FUJI_READ_HOST_SLOTS        0xF4
#define FUJI_WRITE_HOST_SLOTS       0xF3
#define FUJI_READ_DEVICE_SLOTS      0xF2
#define FUJI_UNMOUNT_IMAGE          0xE9
#define FUJI_SET_DEVICE_FULLPATH    0xE2
#define FUJI_GET_DEVICE_FULLPATH    0xDA
#define FUJI_OPEN_DIRECTORY         0xF7
#define FUJI_READ_DIR_ENTRY         0xF6
#define FUJI_CLOSE_DIRECTORY        0xF5
#define FUJI_SET_DIRECTORY_POSITION 0xE4

unsigned char fn_get_hosts(char hosts[FN_HOSTS][FN_HOST_LEN])
{
    unsigned char i, st;

    memset(hosts, 0, FN_HOSTS * FN_HOST_LEN);
    st = fn_cmd(FN_DEV_FUJI, FUJI_READ_HOST_SLOTS, FN_READ, hosts, FN_HOSTS * FN_HOST_LEN, 0, 0, 5);
    for (i = 0; i < FN_HOSTS; ++i)
        hosts[i][FN_HOST_LEN - 1] = 0;
    return st;
}

unsigned char fn_put_hosts(char hosts[FN_HOSTS][FN_HOST_LEN])
{
    return fn_cmd(FN_DEV_FUJI, FUJI_WRITE_HOST_SLOTS, FN_WRITE, hosts, FN_HOSTS * FN_HOST_LEN, 0, 0, 5);
}

unsigned char fn_get_drives(fn_drive drives[FN_DRIVES])
{
    unsigned char i, st;

    memset(drives, 0, FN_DRIVES * sizeof(fn_drive));
    st = fn_cmd(FN_DEV_FUJI, FUJI_READ_DEVICE_SLOTS, FN_READ, drives, FN_DRIVES * sizeof(fn_drive), 0, 0, 5);
    for (i = 0; i < FN_DRIVES; ++i) {
        drives[i].file[sizeof(drives[i].file) - 1] = 0;
        if (!drives[i].file[0])
            drives[i].host = FN_NO_HOST;
    }
    return st;
}

unsigned char fn_drive_path(unsigned char slot, char *path)
{
    unsigned char st;

    memset(path, 0, FN_PATH_LEN);
    st = fn_cmd(FN_DEV_FUJI, FUJI_GET_DEVICE_FULLPATH, FN_READ, path, FN_PATH_LEN, slot, 0, 5);
    path[FN_PATH_LEN - 1] = 0;
    return st;
}

unsigned char fn_set_drive(unsigned char slot, unsigned char host, unsigned char mode, char *path)
{
    unsigned n = strlen(path);

    memset(path + n, 0, FN_PATH_LEN - n);
    /* the Atari's: aux2 the host in its high nibble, the mode in its low one */
    return fn_cmd(FN_DEV_FUJI, FUJI_SET_DEVICE_FULLPATH, FN_WRITE, path, FN_PATH_LEN, slot,
                  (host << 4) | (mode & 0x0f), 5);
}

unsigned char fn_mount_host(unsigned char host)
{
    return fn_cmd(FN_DEV_FUJI, FUJI_MOUNT_HOST, FN_NONE, 0, 0, host, 0, 15);
}

unsigned char fn_mount_drive(unsigned char slot, unsigned char mode)
{
    return fn_cmd(FN_DEV_FUJI, FUJI_MOUNT_IMAGE, FN_NONE, 0, 0, slot, mode, 15);
}

unsigned char fn_eject(unsigned char slot)
{
    return fn_cmd(FN_DEV_FUJI, FUJI_UNMOUNT_IMAGE, FN_NONE, 0, 0, slot, 0, 5);
}

unsigned char fn_open_dir(unsigned char host, char *buf)
{
    return fn_cmd(FN_DEV_FUJI, FUJI_OPEN_DIRECTORY, FN_WRITE, buf, FN_PATH_LEN, host, 0, 15);
}

unsigned char fn_read_dir(char *buf, unsigned char maxlen, unsigned char flags)
{
    return fn_cmd(FN_DEV_FUJI, FUJI_READ_DIR_ENTRY, FN_READ, buf, maxlen, maxlen, flags, 15);
}

unsigned char fn_dir_seek(unsigned pos)
{
    return fn_cmd(FN_DEV_FUJI, FUJI_SET_DIRECTORY_POSITION, FN_NONE, 0, 0, pos & 0xff, pos >> 8, 5);
}

unsigned char fn_close_dir(void)
{
    return fn_cmd(FN_DEV_FUJI, FUJI_CLOSE_DIRECTORY, FN_NONE, 0, 0, 0, 0, 5);
}
