/* RomsetBOR - the file behind an open descriptor (for save states). */
#ifndef OB_STATE_FDPATH_H
#define OB_STATE_FDPATH_H

#include <stddef.h>

/* Full path into out, 0 if it cannot be told. */
int fb_state_fd_path(int fd, char *out, size_t cap);

#endif
