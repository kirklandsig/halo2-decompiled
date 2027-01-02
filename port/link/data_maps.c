/* port/link/data_maps.c checks one map and the shared files it needs (data_looks.h).
   The check reads the header and up to 4 KB of map contents just before
   the end given in the header. map_file.c interprets the header. */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <errno.h>
#include <string.h>
#endif

#include "../runtime/disc_files.h"
#include "data_looks.h"
#include "map_file.h"

enum
{
	/* places in a map's header (map_file.c has the rest of it): which of the
	   three shared files (port_data_needed) the map goes with, a byte each; the
	   time it was made; the times those were made */
	NEEDS_PLACE = 0x174,
	MADE_PLACE = 0x178,
	NEEDED_PLACE = 0x180,
	TIME_BYTES = 8
};

/* the files that other maps can require, and the reason said for each, in
   the order of a header's bytes for them (cache_file_slot_from_type,
   src/maps/cache_file_slots.cpp) */
const struct port_data_needed_map port_data_needed[PORT_DATA_NEEDED] = {
	{"mainmenu.map", "the picture stays black without it"},
	{"shared.map", "the multiplayer maps need it"},
	{"single_player_shared.map", "the campaign's levels need it"}
};

/* Checks a map header and returns the map's state. PORT_DATA_MAP_WHOLE
   means the header passes and *length holds the expected file size in
   bytes. The caller still checks the end of the file. PORT_DATA_MAP_OTHER_BUILD
   puts the build name in build. On PORT_DATA_MAP_FAULTY, say controls
   whether the player sees the problem and the advice in mend. */
static enum port_data_map look_at_header(const unsigned char *header, const char *name, const char *mend, int say,
	unsigned long *length, char *build)
{
	switch (port_map_file_kind(header, length, build))
	{
	case PORT_MAP_LOADS:
		return PORT_DATA_MAP_WHOLE;
	case PORT_MAP_OF_OTHER_BUILD:
		return PORT_DATA_MAP_OTHER_BUILD;
	case PORT_MAP_DAMAGED:
		SAY_IF(say, "%s has an invalid map header. %s\n", name, mend);
		return PORT_DATA_MAP_FAULTY;
	case PORT_MAP_NONE:
		break;
	}
	SAY_IF(say, "%s has no recognizable Halo 2 map header. %s\n", name, mend);
	return PORT_DATA_MAP_FAULTY;
}

/* Checks for a short copy or an empty end. The file must have at least
   the length given in the header.
   Read the last PORT_MAP_END bytes up to that point, or all the contents
   after the header if shorter. Return PORT_DATA_MAP_WHOLE if the full range
   was read and contains a nonzero byte. A header alone also passes.
   Otherwise return PORT_DATA_MAP_FAULTY, with a failed read's error in
   *error. If say is set, show the problem and the advice in mend. */
static enum port_data_map look_at_end(const struct port_disc_file *file, unsigned long length, const char *name, const char *mend,
	int say, int *error)
{
	unsigned char end[PORT_MAP_END];
	unsigned long wanted = length - PORT_MAP_HEADER < PORT_MAP_END ? length - PORT_MAP_HEADER : PORT_MAP_END, i;
	long got;
	/* This check stops at the declared end. The game and disc_copy.c copy the whole file. */
	if (file->size < (long long)length)
	{
		SAY_IF(say, "%s is cut short. %s (Found %lu bytes, expected %lu.)\n", name, mend, (unsigned long)file->size, length);
		return PORT_DATA_MAP_FAULTY;
	}
	got = port_disc_read(file, length - wanted, end, wanted);
	for (i = 0; got > 0 && i < (unsigned long)got && end[i] == 0; i++)
		;
	if (got == (long)wanted && (i < wanted || wanted == 0))
		return PORT_DATA_MAP_WHOLE;
	if (got < 0)
	{
		*error = errno;
		SAY_IF(say, "%s cannot be read to the end. %s (%s)\n", name, mend, strerror(*error));
	}
	else if (got < (long)wanted)
		SAY_IF(say, "%s ended during the read. %s (Read %ld of the last %lu bytes.)\n", name, mend, got, wanted);
	else
		SAY_IF(say, "%s ends in empty data. The copy may have stopped early. %s (Last %lu bytes are zero.)\n",
			name, mend, wanted);
	return PORT_DATA_MAP_FAULTY;
}

enum port_data_map port_data_look_at_map(const char *folder, const char *name, const char *shown, int say, char *build)
{
	unsigned char header[PORT_MAP_HEADER];
	struct port_disc_status status;
	struct port_disc_file file = {.descriptor = -1};
	enum port_data_map state = PORT_DATA_MAP_FAULTY;
	char *path = port_data_joined(folder, name);
	unsigned long length;
	long used = -1;
	int there, error = 0;
	if (!path)
		return PORT_DATA_MAP_WHOLE;
	there = port_disc_look(path, &status) == 0;
	if (there && !status.is_file)
		SAY_IF(say, "%s is not a regular file. %s\n", shown, port_data_copy_again(path));
	else if (!there || port_disc_open(path, &file) != 0 || (used = port_disc_read(&file, 0, header, sizeof(header))) < 0)
	{
		error = errno;
		SAY_IF(say, "%s cannot be read.%s %s (%s)\n", shown, error == EACCES || error == EPERM ? " Check read permissions." : "",
			port_data_copy_again(path), strerror(error));
	}
	else
	{
		const char *mend = port_data_copy_again(path);
		if (used < PORT_MAP_HEADER)
			SAY_IF(say, "%s has an incomplete map header. %s (Read %ld of %d bytes.)\n", shown, mend, used, PORT_MAP_HEADER);
		else if ((state = look_at_header(header, shown, mend, say, &length, build)) == PORT_DATA_MAP_WHOLE)
			state = look_at_end(&file, length, shown, mend, say, &error);
	}
	port_disc_close(&file);
	free(path);
	errno = error;
	return state;
}

/* Read the map's header and return 1 only if all its bytes were read. */
static int read_map_header(const char *folder, const char *name, unsigned char *header)
{
	char *path = port_data_joined(folder, name);
	long got = path ? port_data_read(path, 0, header, PORT_MAP_HEADER) : -1;
	free(path);
	return got == PORT_MAP_HEADER;
}

/* Checks whether a whole map requires different shared files from those
   in the maps folder. Returns 1 on the first mismatch and puts the shared
   file's name in *other_name. The caller reports the mismatch.
   Returns 0 if no mismatch is found. An unreadable map header ends the
   check. An unreadable shared file header skips that file.
   The map's header records when each required shared file was made.
   Each shared file's header records its own time. See s_copy_header_view
   in include/maps/cache_copy_globals.h and the comparison in cache_copy_advance. */
int port_data_shared_map_mismatch(const char *folder, const char *name, const char *maps, const char **other_name)
{
	unsigned char header[PORT_MAP_HEADER], other[PORT_MAP_HEADER];
	unsigned i;
	if (!read_map_header(folder, name, header))
		return 0;
	for (i = 0; i < PORT_DATA_NEEDED; i++)
	{
		const char *file = port_data_needed[i].name;
		if (!header[NEEDS_PLACE + i] || !read_map_header(maps, file, other))
			continue;
		if (memcmp(header + NEEDED_PLACE + i * TIME_BYTES, other + MADE_PLACE, TIME_BYTES) != 0)
		{
			*other_name = file;
			return 1;
		}
	}
	return 0;
}
