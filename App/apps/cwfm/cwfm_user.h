#ifndef APPS_CWFM_USER_H
#define APPS_CWFM_USER_H

/* User block at asset offset 0 of CW FM: the custom messages of keys 7, 8 and
 * 9. Same layout as CW Mem (cwmem_user.h, F4WAT) with its own marker, so
 * neither editor can write the other app's block. */
#define MEMU_MAGIC        0x314D4643u /* "CFM1" */
#define MEMU_MSG          4u
#define MEMU_MSG_STRIDE   32u         /* 31 characters and their NUL */
#define MEMU_MSG_COUNT    3u
#define MEMU_LEN          100u

#define CW_FM_APP_NAME      "CW FM"
#define CW_FM_EDIT_APP_NAME "CW FM Edit"

_Static_assert(MEMU_MSG + MEMU_MSG_COUNT * MEMU_MSG_STRIDE == MEMU_LEN,
               "CW FM user block layout must match its declared length");

#endif
