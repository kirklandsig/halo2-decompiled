/* port/runtime/disc_image.h: the image of a player's own disc, one file with the disc's list of files in it, read as
   a file (disc_image.c). Host code on both sides: no platform type appears, and the Android app's bridge has it too. */
#ifndef PORT_RUNTIME_DISC_IMAGE_H
#define PORT_RUNTIME_DISC_IMAGE_H

#include <stddef.h>

/* Space in bytes for a file's name, including its folders and the terminating zero. */
#define PORT_DISC_NAME 128
/* room for a sentence that says what is wrong, with a file's name in it */
#define PORT_DISC_WHY 1400
/* What stands before a number in the place of an image's name: a file that is open already, by its descriptor. An app
   gets its player's document so. */
#define PORT_DISC_DESCRIPTOR "descriptor:"

struct port_disc_image_file
{
	char name[PORT_DISC_NAME]; /* "maps/fonts/x", as the image writes it */
	unsigned long sector;      /* counted from the game's part of the image */
	unsigned long size;
};

/* the files of an image that the game takes: its maps folder, its executable, and its films where the image has them */
struct port_disc_image
{
	int descriptor;
	long long base;   /* where the game's part begins */
	long long length; /* the image's own length */
	struct port_disc_image_file *files; /* in the order of their names, as a disc lists them */
	size_t count, room;
	int folders;
	long long bytes; /* of all files */
	/* The first sum covers the sector that names the first folder. The second covers that sector
	   and every folder table the reader visits. Changes to file contents alone leave both sums unchanged. */
	unsigned long long first_sum, list_sum;
};

/* port_disc_image_open identifies the file and lists the game files in an image.
   PORT_DISC_IS means image holds the list. The caller must close the image
   only in this case.
   PORT_DISC_NOT means the file looks like something else, such as the
   game's executable or a map. The caller can try its folder. why says
   what the file looks like.
   PORT_DISC_BAD means the file cannot be read or used as a disc image.
   This includes empty files, packed files and damaged images. why says
   what is wrong and sometimes what to do. */
enum port_disc_kind
{
	PORT_DISC_IS,
	PORT_DISC_NOT,
	PORT_DISC_BAD
};
enum port_disc_kind port_disc_image_open(struct port_disc_image *image, const char *path, char *why, size_t size);
/* The same for a file that is open already. The call takes the descriptor over: after PORT_DISC_IS
   port_disc_image_close closes it, after any other answer the call has closed it itself.
   name is what the sentences in why call the file. */
enum port_disc_kind port_disc_image_read(struct port_disc_image *image, int descriptor, const char *name, char *why, size_t size);
void port_disc_image_close(struct port_disc_image *image);

/* Opens the image's file once more, for one reader alone: a descriptor, or -1 with errno set. ENOENT also says that
   another file has the name now. For a file that an app handed over the descriptor is a copy of the image's own. The two
   share one position, so read it only with port_disc_read_at. */
int port_disc_image_again(const struct port_disc_image *image, const char *path);

/* the file of this name, its letters' case aside; NULL when there is none */
const struct port_disc_image_file *port_disc_image_find(const struct port_disc_image *image, const char *name);
/* where a file begins, in bytes from the image's own start */
long long port_disc_image_place(const struct port_disc_image *image, const struct port_disc_image_file *file);

/* Reads up to size bytes at a place of an open file: how many are there, or -1 on an error.
   Several threads can read at explicit offsets. On Windows, do not rely on the file's current position. */
long port_disc_read_at(int descriptor, long long place, void *bytes, size_t size);

/* what to do about an image that is not whole */
#define PORT_DISC_MAKE_AGAIN "Copy it again, or make it again from your disc."

#endif
