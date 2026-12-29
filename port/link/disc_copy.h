/* port/link/disc_copy.h: whether an image of the player's own disc is whole,
   and the copy of its files into a folder (disc_copy.c). Host code on both
   sides: no platform type appears. */
#ifndef PORT_LINK_DISC_COPY_H
#define PORT_LINK_DISC_COPY_H

#include <stddef.h>

#include "../runtime/disc_image.h"

/* Checks that the image has the executable, the font table, the menu map,
   both shared maps and at least one more map. Checks that the listed files
   fit in the image and that each map passes the header, length and end
   checks. Nothing is written. Returns 0 on success or -1 with a reason
   in why. */
int port_disc_image_check(const struct port_disc_image *image, char *why, size_t size);

/* Copies the files into a folder and creates the folder if needed.
   Checks each map against the checksum in its header while copying.
   A file gets its final name only when it is complete. The copy keeps
   complete files already there, so an interrupted copy can resume.
   While another program copies into the folder, it returns -1 with that in
   why. A folder that takes no lock, and any folder on Windows, has no such
   guard: there the caller must not let two copies run at once.
   If supplied, said receives the completed and total byte counts.
   It returns 0 to continue or any other value to stop.
   port_disc_image_copy returns 0 on success, -1 with a reason in why on
   failure, or 1 if said stops the copy. */
typedef int (*port_disc_said)(void *user, long long done, long long all);
int port_disc_image_copy(const struct port_disc_image *image, const char *folder, port_disc_said said, void *user, char *why,
	size_t size);

/* Asks the disk to store an open file's bytes, before the file gets its
   name: a power failure must not leave a name without the bytes. Returns 1
   if fsync succeeds or reports EINVAL or EBADF, else 0 with errno set. Some
   network folders lack this operation and store the bytes in their own time. */
int port_disc_flushed(int file);

/* Makes a folder and the ones above it; the name is changed on the way and
   put back. 0, or -1 when it is not there afterwards. */
int port_disc_folders(char *path);

#endif
