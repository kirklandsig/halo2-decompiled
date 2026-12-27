/* port/link/disc_image.h: the image of a player's own disc, read as a file
   (disc_image.c). Host code on both sides: no platform type appears. */
#ifndef PORT_LINK_DISC_IMAGE_H
#define PORT_LINK_DISC_IMAGE_H

#include <stddef.h>

/* the longest name of a file in the image, with its folders */
#define PORT_DISC_NAME 128
/* room for a sentence that says what is wrong, with a file's name in it */
#define PORT_DISC_WHY 1400

struct port_disc_file
{
	char name[PORT_DISC_NAME]; /* "maps/fonts/x", as the image writes it */
	unsigned long sector;      /* counted from the game's part of the image */
	unsigned long size;
};

/* the files of an image the game takes: its maps folder, its executable, and its films where the image has them */
struct port_disc
{
	int fd;
	long long base;   /* where the game's part begins */
	long long length; /* the image's own length */
	struct port_disc_file *files;
	size_t count, room;
	int folders;
	long long bytes; /* of all files */
};

/* port_disc_open identifies the file and lists the game files in an image.
   PORT_DISC_IS means disc holds the list. The caller must close the disc
   only in this case.
   PORT_DISC_NOT means the file looks like something else, such as the
   game's executable or a map. The caller can try its folder. why says
   what the file looks like.
   PORT_DISC_BAD means the file cannot be read or used as a disc image.
   This includes empty files, packed files and damaged images. why says
   what is wrong and what to do. */
enum port_disc_kind
{
	PORT_DISC_IS,
	PORT_DISC_NOT,
	PORT_DISC_BAD
};
enum port_disc_kind port_disc_open(struct port_disc *disc, const char *path, char *why, size_t size);
void port_disc_close(struct port_disc *disc);

/* Checks that the image has the executable, the font table, the menu map,
   both shared maps and at least one more map. Checks that the listed files
   fit in the image and that each map passes the header, length and end
   checks. Nothing is written. Returns 0 on success or -1 with a reason
   in why. */
int port_disc_check(const struct port_disc *disc, char *why, size_t size);

/* Copies the files into a folder and creates the folder if needed.
   Checks each map against the checksum in its header while copying.
   A file gets its final name only when it is complete. The copy keeps
   complete files already there, so an interrupted copy can resume.
   If supplied, said receives the completed and total byte counts.
   It returns 0 to continue or any other value to stop.
   port_disc_copy returns 0 on success, -1 with a reason in why on
   failure, or 1 if said stops the copy. */
typedef int (*port_disc_said)(void *user, long long done, long long all);
int port_disc_copy(const struct port_disc *disc, const char *folder, port_disc_said said, void *user, char *why,
	size_t size);

/* Makes a folder and the ones above it; the name is changed on the way and
   put back. 0, or -1 when it is not there afterwards. */
int port_disc_folders(char *path);

/* What a map file's header says (data_folder.c): 0, a map this program
   loads, and its length; 1, one of another build of the game, whose number
   goes to build (32 bytes); -1, no map of this game. */
int port_link_map_header(const unsigned char *header, unsigned long *length, char *build);
/* Checks a map against the checksum in its header, as the game does
   after copying a map. Returns 1 for a match or 0 for a mismatch.
   Returns -1 on failure. Check errno for a read error. An early end
   while reading the contents after the header leaves errno at 0.
   Returns 2 if the time limit expires. A limit of 0 means no limit. */
int port_link_map_sum(const char *path, unsigned seconds);
#define PORT_LINK_MAP_HEADER 0x800
#define PORT_LINK_MAP_BUILD 32

#endif
