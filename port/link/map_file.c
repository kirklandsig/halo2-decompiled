/* port/link/map_file.c: what a map file says of itself: its header, and the
   checksum of its contents.

   We check the build and minimum length as well as cache_header_verify's
   fields (src/maps/map_tags_and_load_progress.cpp). The game checks the
   contents against the header's checksum (_cache_copy_state_piece_copied in
   src/maps/cache_copy_state_machine.cpp, checksum_buffer_mmx). */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#endif

#include "../runtime/disc_files.h"
#include "map_file.h"

enum
{
	/* the version the game takes, and the header's places */
	MAP_VERSION = 8,
	VERSION_PLACE = 4,
	LENGTH_PLACE = 8,
	BUILD_PLACE = 0x120,
	TYPE_PLACE = 0x140,
	NAME_PLACE = 0x198,
	NAME_BYTES = 0x20,
	FOOTER_PLACE = 0x7fc
};

/* g_game_state_build_version and version_is_compatible (src/saves/version_compatibility.cpp) */
const char port_map_game_build[] = "02.09.27.09809";

/* the largest file of each type of map (cache_file_get_maximum_size,
   src/maps/cache_file_size_limits.cpp), by the header's type */
static const unsigned long largest[] = {0x11800000, 0x5000000, 0x5000000, 0xb400000, 0x20800000};
#define TYPES (sizeof(largest) / sizeof(largest[0]))

unsigned long port_map_word(const unsigned char *p)
{
	return p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}

/* whether the header names another build than this one. A build's name begins
   with a digit, has only printable characters and ends within its field */
static int is_other_build(const unsigned char *header)
{
	const char *build = (const char *)header + BUILD_PLACE;
	size_t i;
	if (build[0] < '0' || build[0] > '9')
		return 0;
	for (i = 0; i < PORT_MAP_BUILD && build[i]; i++)
		if (build[i] < ' ' || build[i] > '~')
			return 0;
	return i < PORT_MAP_BUILD && strcmp(build, port_map_game_build) != 0;
}

/* whether a header that has both marks passes the rest of the game's check
   (cache_header_verify), gives a length no shorter than the header and names
   this build */
static int header_is_valid(const unsigned char *header, unsigned long length)
{
	unsigned long type = header[TYPE_PLACE] | (unsigned long)header[TYPE_PLACE + 1] << 8;
	return port_map_word(header + VERSION_PLACE) == MAP_VERSION && type < TYPES && length >= PORT_MAP_HEADER &&
		length <= largest[type] && memchr(header + NAME_PLACE, 0, NAME_BYTES) != NULL &&
		memcmp(header + BUILD_PLACE, port_map_game_build, sizeof(port_map_game_build)) == 0;
}

enum port_map_kind port_map_file_kind(const unsigned char *header, unsigned long *length, char *build)
{
	/* the marks are the game's 'head' and 'foot', stored lowest byte first */
	if (memcmp(header, "daeh", 4) != 0 || memcmp(header + FOOTER_PLACE, "toof", 4) != 0)
		return PORT_MAP_NONE;
	if (is_other_build(header))
	{
		snprintf(build, PORT_MAP_BUILD, "%s", (const char *)header + BUILD_PLACE);
		return PORT_MAP_OF_OTHER_BUILD;
	}
	*length = port_map_word(header + LENGTH_PLACE);
	return header_is_valid(header, *length) ? PORT_MAP_LOADS : PORT_MAP_DAMAGED;
}

/* XOR the complete 8-byte words together. If their count is odd,
   include the extra word whose two halves appear below.
   XOR both 4-byte halves of the result into the running checksum.
   A full block holds an even number of words, so only the last block
   can have an odd count. */
unsigned long port_map_checksum(unsigned long sum, const unsigned char *bytes, size_t size)
{
	unsigned int words[2] = {0, 0}, block[2];
	size_t i, count = size / 8;
	if (count & 1)
	{
		words[0] = 0x08040201;
		words[1] = 0x80402010;
	}
	for (i = 0; i < count; i++)
	{
		memcpy(block, bytes + i * 8, 8);
		words[0] ^= block[0];
		words[1] ^= block[1];
	}
	return sum ^ words[0] ^ words[1];
}

static unsigned long seconds_now(void)
{
	struct timespec now;
	return clock_gettime(CLOCK_MONOTONIC, &now) == 0 ? (unsigned long)now.tv_sec : 0;
}

/* whether an open map's contents have the checksum its header names, as port_map_file_agrees answers; block has
   PORT_MAP_BLOCK bytes. *unread is the place of the last read */
static int contents_agree(const struct port_disc_file *file, unsigned char *block, unsigned seconds, long long *unread)
{
	long long done = PORT_MAP_HEADER;
	unsigned long sum = 0, wanted, began = seconds_now();
	errno = 0;
	if (port_disc_read(file, 0, block, PORT_MAP_HEADER) != PORT_MAP_HEADER)
		return -1;
	wanted = port_map_word(block + PORT_MAP_CHECKSUM);
	while (done < file->size)
	{
		const size_t part = file->size - done < PORT_MAP_BLOCK ? (size_t)(file->size - done) : PORT_MAP_BLOCK;
		if (seconds && seconds_now() - began > seconds)
			return PORT_MAP_TOO_SLOW;
		errno = 0;
		*unread = done;
		if (port_disc_read(file, done, block, part) != (long)part)
			return -1;
		sum = port_map_checksum(sum, block, part);
		done += part;
	}
	return sum == wanted;
}

int port_map_file_agrees(const char *path, unsigned seconds, long long *unread)
{
	long long place;
	unsigned char *block = malloc(PORT_MAP_BLOCK);
	struct port_disc_file file;
	int answer = -1, error;
	if (!unread)
		unread = &place;
	*unread = 0;
	if (block && port_disc_open(path, &file) == 0)
	{
		answer = contents_agree(&file, block, seconds, unread);
		error = errno;
		port_disc_close(&file);
		errno = error;
	}
	error = errno;
	free(block);
	errno = error;
	return answer;
}
