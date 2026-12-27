/* port/link/map_file.h: what a map file says of itself, for the looks at the
   player's copy (data_folder.c), at an image of a disc and for its copy
   (disc_copy.c). Host code on both sides: no platform type appears, and the
   Android app's bridge has it too. */
#ifndef PORT_LINK_MAP_FILE_H
#define PORT_LINK_MAP_FILE_H

#include <stddef.h>

enum
{
	PORT_MAP_HEADER = 0x800,      /* a map file's header, in bytes */
	PORT_MAP_BUILD = 0x20,        /* the name of the build it is of */
	PORT_MAP_CHECKSUM = 0x2d0,    /* where the header has the contents' checksum (include/cache_copy_globals.h) */
	/* the end of a map file that is looked at: in a whole one the tags are
	   there, and no more than a few bytes at its very end are 0 */
	PORT_MAP_END = 0x1000,
	PORT_MAP_BLOCK = 0x100000     /* the bytes read at once for a checksum: a multiple of 16, as its blocks are even */
};

/* the build of the game these sources are: the game loads a map of no other */
extern const char port_map_game_build[];

/* What a header says: the map is one that this program loads, and its file
   has *length bytes; it is of another build of the game, whose name goes to
   build (PORT_MAP_BUILD bytes); it has the marks of a header and does not
   read; it is no map of this game. */
enum port_map_kind
{
	PORT_MAP_LOADS,
	PORT_MAP_OF_OTHER_BUILD,
	PORT_MAP_DAMAGED,
	PORT_MAP_NONE
};
enum port_map_kind port_map_file_kind(const unsigned char *header, unsigned long *length, char *build);

unsigned long port_map_word(const unsigned char *bytes);
/* Adds a block of a map's contents, what stands behind its header, to the
   checksum of those before it. The first has 0 before it. */
unsigned long port_map_checksum(unsigned long sum, const unsigned char *bytes, size_t size);

/* Checks a map against the checksum in its header, as the game does after
   copying a map: 1 for a match, 0 for a mismatch, 2 when it took longer than
   the seconds it may (0: no limit). -1 on a failure: errno has a read
   error's number, or 0 where the contents end early. */
int port_map_file_agrees(const char *path, unsigned seconds);

#endif
