/* port/runtime/disc_files.h: the files of the player's own copy of the game,
   the game's drive d:, for whoever reads them (disc_files.c).

   The copy is a folder with the disc's files, or the image of the disc
   itself: one file that has all others in it. HALO2_PORT_DRIVE_D names it. A
   file in an image is a place there: a descriptor, where the file begins and
   its size. These calls take a path as port_host_path gives it
   (host_paths.h), a folder's as well as an image's ("/games/disc.iso/maps"),
   and give the same answers for both, so a reader need not know which it has.
   A path of any other folder works too.

   An image shows what a copy of it would hold: maps, bink and default.xbe.
   Letters' case does not matter in a name there. Every file has the image's
   own date. Nothing in it can be changed: port_disc_in_image says whether a
   path lies in one, for calls that would change something.

   C calls with no platform type, so any host code of the port can include
   this. Any thread may call them, and several can read one open file at once:
   a read names its place, and no position is shared. */
#ifndef PORT_RUNTIME_DISC_FILES_H
#define PORT_RUNTIME_DISC_FILES_H

#include <stddef.h>

/* an open file */
struct port_disc_file
{
	int descriptor;  /* this file's alone */
	int in_image;
	long long start; /* where it begins in what the descriptor reads: 0 but for a file in an image */
	long long size;
};

/* what a path names */
struct port_disc_status
{
	int is_folder, is_file;     /* neither: a device, a pipe */
	long long size;             /* a file's */
	long long seconds;          /* when it was changed, since 1970 */
	long nanoseconds;
};

/* whether the path is the image that drive d: has, or lies in it */
int port_disc_in_image(const char *path);
#ifdef PORT_APP
/* closes the image as an app stops the game; nothing on drive d: is read after it */
void port_app_disc_close(void);
#endif

/* Opens a file for reading: 0, or -1 with errno set: ENOENT for one that is
   not there, EISDIR for a folder. On Windows a host folder can give EACCES. */
int port_disc_open(const char *path, struct port_disc_file *file);
/* Reads up to size bytes at a place of the file: how many are there, or -1
   with errno set. */
long port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size);
void port_disc_close(struct port_disc_file *file);

/* What a path names: 0, or -1 with errno set as by stat. */
int port_disc_look(const char *path, struct port_disc_status *status);

/* The names in a folder one after another, "." and ".." among them: the
   open folder, or NULL with errno set as by opendir. A name stays until the
   next one is asked for. NULL means the end or a read error. */
struct port_disc_folder;
struct port_disc_folder *port_disc_folder_open(const char *path);
const char *port_disc_folder_next(struct port_disc_folder *folder);
void port_disc_folder_close(struct port_disc_folder *folder);

#endif
