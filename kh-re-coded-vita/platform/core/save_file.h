/* Save-file backup and restore in ux0:data/khrecoded/. The game's save chip is served by
 * platform/nitro/backup.c; this module only copies the files on the memory card. */
#ifndef KH_SAVE_FILE_H
#define KH_SAVE_FILE_H

enum {
    KH_SAVE_FILE_OK = 0,
    KH_SAVE_FILE_NO_SAVE = -1,
    KH_SAVE_FILE_NO_BACKUP = -2,
    KH_SAVE_FILE_IO_ERROR = -3,
};

int kh_save_file_exists(void);
int kh_save_backup_exists(void);
/* Copy coded.sav to coded.sav.bak through a temporary file. */
int kh_save_backup_create(void);
/* Copy coded.sav.bak back to coded.sav through a temporary file. */
int kh_save_backup_restore(void);

#endif
