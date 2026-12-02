/* The arcade disc as the one file a player has: a Chihiro GD-ROM in a MAME
 * CHD (gdx-0001.chd), unpacked to the same game folder the Batocera SquashFS
 * image gives. Portable C; the host supplies the file access as for the
 * SquashFS reader (squashfs_import.h). */
#ifndef CHIHIRO_CHD_IMPORT_H
#define CHIHIRO_CHD_IMPORT_H

#include "squashfs_import.h"

/* 1 when every directory and regular file of the disc's game image was
 * written. On 0, err holds why. */
int chd_extract(const SquashfsHost *host, char *err, size_t err_size);

/* Either kind of file, told apart by its first bytes: a CHD (chd_extract)
 * or a SquashFS image (squashfs_extract). */
int game_image_extract(const SquashfsHost *host, char *err, size_t err_size);

#endif
