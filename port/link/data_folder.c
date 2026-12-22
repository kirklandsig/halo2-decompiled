/* port/link/data_folder.c: says at the start what is wrong with the folder of
   the game's data.

   The game reads its data from its disc drive, d:, which the runtime maps
   to the folder HALO2_PORT_DRIVE_D names (port/runtime/paths.c; without
   the setting, the folder d under the drives' root). On the console the
   disc is always there and whole, so the game has no words for a file that
   is not: it goes on without it, and a player who gave the wrong folder,
   or whose copy stopped half way, sees a black picture and no reason.

   This file looks at the folder once, before main, and writes one line on
   the standard error for each thing that is wrong:

   - no folder was named, or the one that was is not there;
   - it has no maps folder, or is the maps folder itself;
   - a file the menus or every level take is missing: the three below, and
     the fonts;
   - a map file is cut short or is none: its header (include/
     unknown_122870.h) names its own length, which the file must have.

   It changes nothing: the game starts as before, also with no data at all,
   which the port's test runs do. A folder with nothing wrong gets no line.
   It reads a map file's header and nothing else of it, and names a file
   only on the player's own terminal. Letters' case does not matter in a
   name, as in the runtime's mapping.

   A constructor, so an image needs only to link this file. Its number puts
   it after the runtime's own start (101) and the physics library's values
   (200), and before the game's static constructors. */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "../runtime/host_paths.h"

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define DATA_SETTING "HALO2_PORT_DRIVE_D"
#define PREFIX "port link: game data: "

enum
{
	/* the map header: its bytes, the place of its last word, the version
	   the game takes (cache_header_valid, src/unknown_122870.cpp) */
	HEADER_BYTES = 0x800,
	FOOTER_PLACE = 0x7fc,
	MAP_VERSION = 8,
	/* the most map files named one by one */
	NAMED_FILES = 8
};

/* the files the menus and every level take, and the reason said for each */
static const struct
{
	const char *name;
	const char *why;
} needed[] = {
	{"mainmenu.map", "the picture stays black without it"},
	{"shared.map", "the multiplayer maps need it"},
	{"single_player_shared.map", "the campaign's levels need it"}
};
#define NEEDED (sizeof(needed) / sizeof(needed[0]))

static int is_folder(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

static unsigned long word_at(const unsigned char *p)
{
	return p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}

/* whether a folder holds a name, letters' case aside */
static int holds(const char *folder, const char *name)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int found = 0;
	if (!directory)
		return 0;
	while (!found && (entry = readdir(directory)) != NULL)
		found = strcasecmp(entry->d_name, name) == 0;
	closedir(directory);
	return found;
}

/* One map file: 1 when it is whole, else 0 and a line (say 0: no line). */
static int map_is_whole(const char *folder, const char *name, int say)
{
	unsigned char header[HEADER_BYTES];
	struct stat status;
	size_t used = 0;
	int fd, error = 0;
	size_t size = strlen(folder) + strlen(name) + 2;
	char *path = malloc(size);
	if (!path)
		return 1;
	snprintf(path, size, "%s/%s", folder, name);
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0 || fstat(fd, &status) != 0)
		error = errno;
	while (!error && used < sizeof(header))
	{
		long got = (long)read(fd, header + used, sizeof(header) - used);
		if (got < 0 && errno == EINTR)
			continue;
		if (got < 0)
			error = errno;
		if (got <= 0)
			break;
		used += (size_t)got;
	}
	if (fd >= 0)
		close(fd);
	free(path);
	if (error)
	{
		if (say)
			fprintf(stderr, PREFIX "%s cannot be read: %s\n", name, strerror(error));
		return 0;
	}
	if (used < sizeof(header))
	{
		if (say)
			fprintf(stderr, PREFIX "%s is cut short: it has only %lu bytes. Copy it again.\n", name,
				(unsigned long)used);
		return 0;
	}
	if (memcmp(header, "daeh", 4) != 0 || memcmp(header + FOOTER_PLACE, "toof", 4) != 0 ||
		word_at(header + 4) != MAP_VERSION)
	{
		if (say)
			fprintf(stderr, PREFIX "%s is no map file of this game (its header does not read).\n", name);
		return 0;
	}
	if ((unsigned long long)status.st_size < word_at(header + 8))
	{
		if (say)
			fprintf(stderr, PREFIX "%s is cut short: %lu of its %lu bytes are there. Copy it again.\n", name,
				(unsigned long)status.st_size, word_at(header + 8));
		return 0;
	}
	return 1;
}

/* the maps folder's files, each line above; returns how many things are
   wrong */
static int look_at_maps(const char *maps)
{
	DIR *directory = opendir(maps);
	struct dirent *entry;
	int wrong = 0, faulty = 0, fonts = 0;
	size_t i;
	unsigned char have[NEEDED] = {0};
	if (!directory)
	{
		fprintf(stderr, PREFIX "%s cannot be opened: %s\n", maps, strerror(errno));
		return 1;
	}
	while ((entry = readdir(directory)) != NULL)
	{
		size_t length = strlen(entry->d_name);
		/* a hidden file ("._shared.map", which one system leaves beside
		   each file it copies) is none the game opens */
		if (entry->d_name[0] == '.')
			continue;
		if (strcasecmp(entry->d_name, "fonts") == 0)
			fonts = 1;
		if (length < 5 || strcasecmp(entry->d_name + length - 4, ".map") != 0)
			continue;
		for (i = 0; i < NEEDED; i++)
			if (strcasecmp(entry->d_name, needed[i].name) == 0)
				have[i] = 1;
		if (!map_is_whole(maps, entry->d_name, faulty < NAMED_FILES))
			faulty++;
	}
	closedir(directory);
	if (faulty > NAMED_FILES)
		fprintf(stderr, PREFIX "and %d more map files like these.\n", faulty - NAMED_FILES);
	for (i = 0; i < NEEDED; i++)
		if (!have[i])
		{
			fprintf(stderr, PREFIX "%s is missing from %s: %s.\n", needed[i].name, maps, needed[i].why);
			wrong++;
		}
	if (!fonts)
	{
		fprintf(stderr, PREFIX "the fonts folder is missing from %s: the game has no text without it.\n", maps);
		wrong++;
	}
	return wrong + faulty;
}

static void __attribute__((constructor(210))) look_at_data_folder(void)
{
	const char *folder = getenv(DATA_SETTING);
	char maps[4096];
	int saved = errno;
	if (folder && !*folder)
		folder = NULL;
	/* before the mapping, which makes a drive's folder that is missing */
	if (folder && !is_folder(folder))
		fprintf(stderr, PREFIX DATA_SETTING " names %s, which is no folder. Set it to the folder that holds the "
			"maps folder of your own copy of the game.\n", folder);
	else if (port_host_path("d:\\maps", maps, sizeof(maps)) == 0)
	{
		if (is_folder(maps))
			look_at_maps(maps);
		else if (!folder)
			fprintf(stderr, PREFIX "none. Set " DATA_SETTING " to the folder that holds the maps folder of your own "
				"copy of the game.\n");
		else if (holds(folder, needed[0].name))
			fprintf(stderr, PREFIX "%s is the maps folder itself. Set " DATA_SETTING " to the folder it is in.\n",
				folder);
		else
			fprintf(stderr, PREFIX "there is no maps folder in %s. Set " DATA_SETTING " to the folder that holds "
				"it.\n", folder);
	}
	errno = saved;
}
