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

/* Copies the files into a folder, which is made. A map's contents are held
   to the checksum in its own header on the way. A file gets its name when it
   is whole, and one that is there already and whole is kept, so a copy that
   was stopped goes on where it was. said is called with what is done so far,
   and stops the copy by an answer other than 0. 0; -1 and why; 1 when said
   stopped it. */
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
/* Whether the contents of a map file agree with the checksum in its header,
   as the game asks when it has copied one: 1, or 0; -1 when it cannot be
   read (errno, 0 where it ends early); 2 when more than so many seconds
   went by (0: no limit). */
int port_link_map_sum(const char *path, unsigned seconds);
#define PORT_LINK_MAP_HEADER 0x800
#define PORT_LINK_MAP_BUILD 32

#endif
