/* port/link/map_file.h: checks a map file's header for this build and
   checks a map's contents against the checksum in its header. A map file has
   a level, the menu or what the levels share. data_maps.c and data_given_up.c
   use this for the player's copy of the game, disc_copy.c for a disc image and
   the copy of its files. Host code on both sides: no platform type appears,
   and the Android app's bridge has it too. */
#ifndef PORT_LINK_MAP_FILE_H
#define PORT_LINK_MAP_FILE_H

#include <stddef.h>

enum
{
	PORT_MAP_HEADER = 0x800,      /* a map file's header, in bytes */
	PORT_MAP_BUILD = 0x20,        /* the bytes of the build's name in the header, with its ending 0 */
	PORT_MAP_CHECKSUM = 0x2d0,    /* where the header has the contents' checksum (include/maps/cache_copy_globals.h) */
	/* Maximum bytes checked at the end of a map. An all-zero block where
	   the tags should be suggests that copying stopped early. */
	PORT_MAP_END = 0x1000,
	PORT_MAP_BLOCK = 0x100000     /* the bytes read at once for a checksum: a multiple of 16, as port_map_checksum needs */
};

/* the build of the game these sources are: the game loads a map of no other */
extern const char port_map_game_build[];

/* Tells what a map file is by its header of PORT_MAP_HEADER bytes.
   PORT_MAP_LOADS: the header passes this function's checks. *length is the
   file size in bytes that the header gives. The file may still be short.
   The loader also checks that the tag blocks fit in memory.
   PORT_MAP_OF_OTHER_BUILD: build gets the other build's printable name
   (PORT_MAP_BUILD bytes, first character a digit). *length is not set.
   PORT_MAP_DAMAGED: it has the marks of a header, but another field is wrong.
   *length is what the header says, right or wrong.
   PORT_MAP_NONE: at least one header mark is missing. *length is not set. */
enum port_map_kind
{
	PORT_MAP_LOADS,
	PORT_MAP_OF_OTHER_BUILD,
	PORT_MAP_DAMAGED,
	PORT_MAP_NONE
};
enum port_map_kind port_map_file_kind(const unsigned char *header, unsigned long *length, char *build);

/* Reads 4 bytes as a number, the lowest byte first. */
unsigned long port_map_word(const unsigned char *bytes);
/* Adds a block of a map's contents to the checksum of the blocks before it
   and returns the new checksum. sum is 0 for the first block. The checksum
   starts after the header. Every block but the last must have a multiple of
   16 bytes. */
unsigned long port_map_checksum(unsigned long sum, const unsigned char *bytes, size_t size);

enum { PORT_MAP_TOO_SLOW = 2 };

/* Checks a map against the checksum in its header, as the game does on
   the last piece. Returns 1 for a match, 0 for a mismatch and -1 on failure.
   On failure errno holds the allocation, open or read error, or 0 if the
   file ends early, and *unread, where given, the place of the read that
   failed.
   Before each contents block, returns PORT_MAP_TOO_SLOW if the clock's seconds
   field has advanced by more than the limit since the check began. A limit
   of 0 allows any time. The last read can run past the limit. */
int port_map_file_agrees(const char *path, unsigned seconds, long long *unread);

#endif
