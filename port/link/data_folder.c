/* port/link/data_folder.c: says at the start what is wrong with the folder of
   the game's data.

   The game reads its data from its disc drive, d:, which the runtime maps
   to the folder HALO2_PORT_DRIVE_D names (port/runtime/paths.c; without
   the setting, the folder d under the drives' root): the maps folder, the
   executable beside it, and the folder bink beside it with the films. On the
   console the disc is always there and whole, so the game has no words for
   a file that is not: it goes on without it, and a player who gave the wrong
   folder, or whose copy stopped half way, sees a black picture and no reason.

   This file looks at the folder once, before main, and writes one line on
   the standard error for each thing that is wrong, with what to do. A line
   about the folder itself names what a player starts first (halo2-port.exe,
   play.sh), and then the setting:

   - no folder was named; the one that was is not there, is a file, may not
     be opened, or is there without a quotation mark or a space at an end
     of the name;
   - it has no maps folder, or is the maps folder itself;
   - a file the menus or every level take is missing (the three below), or
     there is no level's map beside them;
   - a map file is of another build of the game, is none at all, is cut
     short (its header, include/map_tags_and_load_progress.h, names its own length,
     which the file must have), or has its length and an empty end, as a
     copy that broke off leaves it;
   - the fonts folder is missing, empty or a file, or lacks a font its own
     tables name, or a font in it is not whole;
   - the game's executable, which a level and a match need the physics
     library's start-up values from (port/library/startup.c), is not
     beside the maps folder, may not be opened, or is not the console
     game's own, whole;
   - the files come so slowly that the look at them was ended (a folder
     that is kept online and fetched as it is read).

   It changes nothing: the game starts all the same, also with no data at all,
   which the port's test runs do. A folder with nothing wrong gets no line.
   A player who started the game with no terminal to read a line in gets the
   first one in a message window too (port/runtime/player.c); on Windows
   every player whose start has not said it (HALO2_PORT_DATA_SAID, which
   port/runtime/launch_windows.c sets).
   One thing takes the time to read a map whole, and is looked for only once
   the game has given one up: which map file is damaged
   (port_link_map_given_up).
   With HALO2_PORT_DATA_CHECK set to anything the program ends after the
   look, with status 1 when a line was written and 0 when none was: a
   start file can so say what is wrong before it starts the game.

   Of a map file the look reads the header and the last few bytes and nothing
   else, of a font one word, and it names a file only on the player's own
   terminal. Letters' case does not matter in a name, as in the runtime's
   mapping.

   A constructor, so an image needs only to link this file. Its number puts
   it after the runtime's own start (101) and the physics library's values
   (200), and before the game's static constructors. */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "../runtime/host_paths.h"
#if __has_include("../runtime/host_player.h")
#include "../runtime/host_player.h"
#define SAID_TO_THE_PLAYER 1
#endif

/* port/library/startup.c's: 0, or why the values were not found (1 no file,
   2 it cannot be opened, 3 it is not one the loader can read); null in a
   program without it */
int port_startup_values_missing(void) __attribute__((weak));

/* disc_image.c's: whether a map's contents agree with the checksum in its
   header (disc_image.h); null in a program without it */
int port_link_map_sum(const char *path, unsigned seconds) __attribute__((weak));

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define DATA_SETTING "HALO2_PORT_DRIVE_D"
#define CHECK_SETTING "HALO2_PORT_DATA_CHECK"
#define XBE_SETTING "HALO2_PORT_XBE"
#define SPEAKER "port link: "
#define PREFIX "port link: game data: "

enum
{
	/* the map header: its bytes and the places of its words, the version
	   the game takes (cache_header_verify, src/map_tags_and_load_progress.cpp) */
	HEADER_BYTES = 0x800,
	BUILD_PLACE = 0x120,
	BUILD_BYTES = 0x20,
	TYPE_PLACE = 0x140,
	/* which of the three shared files (needed, below) the map goes with, a
	   byte each; the time it was made; the times those were made */
	NEEDS_PLACE = 0x174,
	MADE_PLACE = 0x178,
	NEEDED_PLACE = 0x180,
	TIME_BYTES = 8,
	NAME_PLACE = 0x198,
	NAME_BYTES = 0x20,
	FOOTER_PLACE = 0x7fc,
	MAP_VERSION = 8,
	/* the end of a map file that is looked at: in a whole one the tags are
	   there, and no more than a few bytes at its very end are 0 */
	END_BYTES = 0x1000,
	/* a font file's version: its place and its value (font_loading.cpp) */
	FONT_VERSION_PLACE = 0x200,
	/* a font table: the bytes the game reads of it and the most fonts it
	   takes from one (font_table_parse, src/font_loading.cpp) */
	TABLE_BYTES = 0x800,
	TABLE_FONTS = 11,
	FONT_NAME = 64,
	/* the most map files, and the most fonts, named one by one */
	NAMED_FILES = 8,
	/* the look at the map files takes about a millisecond; past this many
	   seconds it ends */
	LOOK_SECONDS = 20,
	/* the most seconds for a whole map file, which the program's end may have
	   to wait for: Windows's start-up gives everything there 15
	   (port/runtime/windows/start.c) */
	SUM_SECONDS = 8,
	/* the maps the game gave up that are kept in mind, each said once: its
	   own table has 8 (include/cache_file_table.h) */
	GIVEN_UP = 8,
	GIVEN_UP_PATH = 256
};
#define FONT_VERSION 0xf0000001ul

/* the build of the game these sources are: the game loads a map of no
   other (g_game_state_build_version and version_is_compatible, src/version_compatibility.cpp) */
static const char game_build[] = "02.09.27.09809";

/* the largest file of each type of map (cache_file_get_maximum_size,
   src/cache_file_size_limits.cpp), by the header's type */
static const unsigned long largest[] = {0x11800000, 0x5000000, 0x5000000, 0xb400000, 0x20800000};
#define TYPES (sizeof(largest) / sizeof(largest[0]))

/* the files the menus and every level take, and the reason said for each; in
   the order of a header's bytes for them (cache_file_slot_from_type,
   src/cache_file_slots.cpp) */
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

#ifdef SAID_TO_THE_PLAYER
/* weak names: a program without player.c writes the lines itself */
extern __typeof__(port_host_player_say) port_host_player_say __attribute__((weak));
extern __typeof__(port_host_player_note) port_host_player_note __attribute__((weak));
/* the same as the program ends (port/runtime/runtime.h): the message window
   is waited for on Windows, where it would go with the program */
void port_player_say_end(const char *prefix, const char *text) __attribute__((weak));
static int others, late, ending;

/* A line with its end. The first is the one for a window: a player closes
   one window, not nine, and mends the first thing first. */
static void put_line(char *said)
{
	size_t last = strlen(said) - 1;
	int plain = !port_host_player_say || !port_host_player_note;
#ifdef _WIN32
	/* the start file shows the lines of the look, and has shown them */
	const char *look = getenv(CHECK_SETTING), *shown = getenv("HALO2_PORT_DATA_SAID");
	plain |= !late && ((look && *look) || (shown && *shown));
#endif
	if (plain)
	{
		fputs(said, stderr);
		return;
	}
	if (said[last] == '\n')
		said[last] = 0; /* these calls end the line themselves */
	if (!others && ending && port_player_say_end)
		port_player_say_end(SPEAKER, said + sizeof(SPEAKER) - 1);
	else
		(others ? port_host_player_note : port_host_player_say)(SPEAKER, said + sizeof(SPEAKER) - 1);
	others = 1;
}
#else
#define put_line(said) fputs(said, stderr)
#endif

/* One line, written whole however long a folder's name makes it: fprintf
   cuts a line for the standard error at 1 KB on Windows. */
#define SAY(...) \
	do \
	{ \
		int said_length = snprintf(NULL, 0, PREFIX __VA_ARGS__); \
		char *said = said_length > 0 ? malloc((size_t)said_length + 1) : NULL; \
		if (said) \
		{ \
			snprintf(said, (size_t)said_length + 1, PREFIX __VA_ARGS__); \
			put_line(said); \
			free(said); \
		} \
	} while (0)

/* the same where so many files have a line already that no more get one */
#define SAY_IF(say, ...) \
	do \
	{ \
		if (say) \
			SAY(__VA_ARGS__); \
	} while (0)

static unsigned long word_at(const unsigned char *p)
{
	return p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}

/* a folder's name and a file's in it, as one name to be freed; NULL when
   there is no memory */
static char *joined(const char *folder, const char *name)
{
	size_t size = strlen(folder) + strlen(name) + 2;
	char *path = malloc(size);
	if (path)
		snprintf(path, size, "%s/%s", folder, name);
	return path;
}

/* whether there is something of this name that is no folder */
static int is_other(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 && !S_ISDIR(status.st_mode);
}

/* 0 when a folder opens, else why not (errno's number) */
static int why_closed(const char *path)
{
	DIR *directory;
	errno = 0;
	directory = opendir(path);
	if (!directory)
		return errno ? errno : ENOENT;
	closedir(directory);
	return 0;
}

/* whether a folder that does not open for this reason is not there. One that
   the account has no right to is there: the reason is EACCES, on Windows too.
   Windows gives "invalid argument" (EINVAL) for a name it does not allow and
   where it has no other word: such a folder is there if it has a status. */
static int is_missing(const char *path, int error)
{
	struct stat status;
	return error == ENOENT || error == ENOTDIR || (error == EINVAL && stat(path, &status) != 0);
}

/* the line for a folder that is there and does not open */
static void say_closed(const char *path, int error)
{
	if (error == EACCES || error == EINVAL)
		SAY("%s may not be opened: your account has no right to read it. Give it that right, or make a copy "
			"of your own.\n", path);
	else
		SAY("%s cannot be opened: %s. Plug its disk in again if it was taken out; else copy it again.\n", path, strerror(error));
}

static int ends_with(const char *name, const char *end)
{
	size_t length = strlen(name), wanted = strlen(end);
	return length > wanted && strcasecmp(name + length - wanted, end) == 0;
}

/* a map file by its name; a hidden file ("._shared.map", which one system
   leaves beside each file it copies) is none the game opens */
static int is_map_name(const char *name)
{
	return name[0] != '.' && ends_with(name, ".map");
}

/* whether a folder holds a name, letters' case aside, and the name as the
   folder has it (match: FONT_NAME bytes, or NULL); with no name, whether it
   holds a map file */
static int holds(const char *folder, const char *name, char *match)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int found = 0;
	if (!directory)
		return 0;
	while (!found && (entry = readdir(directory)) != NULL)
	{
		found = name ? strcasecmp(entry->d_name, name) == 0 : is_map_name(entry->d_name);
		if (found && match)
			snprintf(match, FONT_NAME, "%.63s", entry->d_name);
	}
	closedir(directory);
	return found;
}

/* reads up to size bytes at a place in a file; how many, -1 on an error */
static long read_at(int fd, unsigned long place, unsigned char *bytes, size_t size)
{
	size_t used = 0;
	while (used < size)
	{
		long got = (long)pread(fd, bytes + used, size - used, (off_t)(place + used));
		if (got < 0 && errno == EINTR)
			continue;
		if (got < 0)
			return -1;
		if (got == 0)
			break;
		used += (size_t)got;
	}
	return (long)used;
}

/* whether the header names a build as every build of the game does, digits
   and points first, and one that is not this one */
static int is_other_build(const unsigned char *header)
{
	const char *build = (const char *)header + BUILD_PLACE;
	size_t i;
	if (build[0] < '0' || build[0] > '9')
		return 0;
	for (i = 0; i < BUILD_BYTES && build[i]; i++)
		if (build[i] < ' ' || build[i] > '~')
			return 0;
	return i < BUILD_BYTES && strcmp(build, game_build) != 0;
}

/* what the game asks of a header beyond its two marks (cache_header_verify),
   and this build's name */
static int header_reads(const unsigned char *header)
{
	unsigned long type = header[TYPE_PLACE] | (unsigned long)header[TYPE_PLACE + 1] << 8;
	unsigned long length = word_at(header + 8);
	return word_at(header + 4) == MAP_VERSION && type < TYPES && length >= HEADER_BYTES && length <= largest[type] &&
		memchr(header + NAME_PLACE, 0, NAME_BYTES) != NULL &&
		memcmp(header + BUILD_PLACE, game_build, sizeof(game_build)) == 0;
}

/* the same for disc_image.c, which looks at the maps inside a disc's image
   (disc_image.h says what the answers mean) */
int port_link_map_header(const unsigned char *header, unsigned long *length, char *build);
int port_link_map_header(const unsigned char *header, unsigned long *length, char *build)
{
	if (memcmp(header, "daeh", 4) != 0 || memcmp(header + FOOTER_PLACE, "toof", 4) != 0)
		return -1;
	if (is_other_build(header))
	{
		snprintf(build, BUILD_BYTES, "%.31s", (const char *)header + BUILD_PLACE);
		return 1;
	}
	*length = word_at(header + 8);
	return header_reads(header) ? 0 : -1;
}

enum map_state
{
	MAP_WHOLE,
	MAP_FAULTY,
	MAP_OTHER_BUILD
};

/* the header of a map file: whether it is one of this game */
static enum map_state look_at_header(const unsigned char *header, const char *name, int say, char *build)
{
	if (memcmp(header, "daeh", 4) != 0 || memcmp(header + FOOTER_PLACE, "toof", 4) != 0)
	{
		SAY_IF(say, "%s is no map file of this game (its header does not read). Copy it again.\n", name);
		return MAP_FAULTY;
	}
	if (is_other_build(header))
	{
		snprintf(build, BUILD_BYTES, "%.31s", (const char *)header + BUILD_PLACE);
		return MAP_OTHER_BUILD;
	}
	if (header_reads(header))
		return MAP_WHOLE;
	SAY_IF(say, "%s is no map file of this game, or a damaged one (its header does not read). Copy it again.\n", name);
	return MAP_FAULTY;
}

/* the end of a map file, by the length its header names: a copy that broke
   off is short, or empty there */
static enum map_state look_at_end(int fd, unsigned long long bytes, unsigned long length, const char *name, int say)
{
	unsigned char end[END_BYTES];
	unsigned long wanted = length - HEADER_BYTES < END_BYTES ? length - HEADER_BYTES : END_BYTES, i;
	long got;
	if (bytes < length)
	{
		SAY_IF(say, "%s is cut short: %lu of its %lu bytes are there. Copy it again.\n", name, (unsigned long)bytes, length);
		return MAP_FAULTY;
	}
	got = read_at(fd, length - wanted, end, wanted);
	for (i = 0; got > 0 && i < (unsigned long)got && end[i] == 0; i++)
		;
	if (got == (long)wanted && (i < wanted || wanted == 0))
		return MAP_WHOLE;
	if (got < 0)
		SAY_IF(say, "%s cannot be read to its end: %s. Copy it again.\n", name, strerror(errno));
	else
		SAY_IF(say, "%s is not whole: it has its length, but its end is empty, as when a copy breaks off. Copy it again.\n",
			name);
	return MAP_FAULTY;
}

/* One map file, which the lines call SHOWN: a faulty one gets a line (say 0:
   none); of one of another build the build is kept (BUILD_BYTES), and the
   caller has the line. */
static enum map_state look_at_map(const char *folder, const char *name, const char *shown, int say, char *build)
{
	unsigned char header[HEADER_BYTES];
	struct stat status;
	enum map_state state = MAP_FAULTY;
	char *path = joined(folder, name);
	long used = -1;
	int fd = -1, there;
	if (!path)
		return MAP_WHOLE;
	there = stat(path, &status) == 0;
	if (there && !S_ISREG(status.st_mode))
		SAY_IF(say, "%s is no file. Copy it again.\n", shown);
	else if (!there || (fd = open(path, O_RDONLY | O_CLOEXEC)) < 0 || (used = read_at(fd, 0, header, sizeof(header))) < 0)
		SAY_IF(say, "%s cannot be read: %s. Copy it again, or give your account the right to read it.\n", shown, strerror(errno));
	else if (used < HEADER_BYTES)
		SAY_IF(say, "%s is cut short: it has only %ld bytes. Copy it again.\n", shown, used);
	else if ((state = look_at_header(header, shown, say, build)) == MAP_WHOLE)
		state = look_at_end(fd, (unsigned long long)status.st_size, word_at(header + 8), shown, say);
	if (fd >= 0)
		close(fd);
	free(path);
	return state;
}

/* One font a table names: 0 when it is whole, else 1 and a line (say 0: no
   line). */
static int look_at_font(const char *fonts, const char *name, const char *table, int say)
{
	unsigned char version[4];
	char match[FONT_NAME];
	long got = -1;
	int fd, error = 0;
	char *path = holds(fonts, name, match) ? joined(fonts, match) : NULL;
	if (!path)
	{
		if (say)
			SAY("the font %s, which %s names, is missing from %s: the game's text needs it. Copy the whole fonts "
				"folder again.\n", name, table, fonts);
		return 1;
	}
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0 || (got = read_at(fd, FONT_VERSION_PLACE, version, sizeof(version))) < 0)
		error = errno;
	if (fd >= 0)
		close(fd);
	free(path);
	if (!error && got == (long)sizeof(version) && word_at(version) == FONT_VERSION)
		return 0;
	if (say && error)
		SAY("the font %s in %s cannot be read: %s. Copy it again, or give your account the right to read it.\n",
			name, fonts, strerror(error));
	else if (say)
		SAY("the font %s in %s is not whole: the game's text needs it. Copy it again.\n", name, fonts);
	return 1;
}

/* the fonts looked at so far: the tables name most of them more than once */
struct fonts_seen
{
	char names[TABLE_FONTS * 4][FONT_NAME];
	int count, wrong;
};

static int is_table_name(const char *name)
{
	return (strncmp(name, "font_table", 10) == 0 || strcasecmp(name, "font_table.txt") == 0) && ends_with(name, ".txt");
}

/* the next name in a font table's text, and the place behind it; 0 at the
   text's end */
static int next_font(char **place, char *font)
{
	size_t length = 0;
	while (**place && strchr(" \t\r\n", **place))
		(*place)++;
	while ((*place)[length] && !strchr(" \t\r\n", (*place)[length]))
		length++;
	snprintf(font, FONT_NAME, "%.*s", (int)length, *place);
	*place += length;
	return length != 0;
}

/* the fonts that a table names, each looked at once; how many it names */
static int look_at_table(const char *fonts, const char *table, struct fonts_seen *seen)
{
	char text[TABLE_BYTES], font[FONT_NAME], *place = text, *path = joined(fonts, table);
	int fd = path ? open(path, O_RDONLY | O_CLOEXEC) : -1, count, i;
	long used = fd >= 0 ? read_at(fd, 0, (unsigned char *)text, sizeof(text) - 1) : 0;
	if (fd >= 0)
		close(fd);
	free(path);
	text[used > 0 ? used : 0] = 0;
	for (count = 0; count < TABLE_FONTS && next_font(&place, font); count++)
	{
		for (i = 0; i < seen->count && strcasecmp(seen->names[i], font) != 0; i++)
			;
		if (i < seen->count)
			continue;
		if (seen->count < (int)(sizeof(seen->names) / sizeof(seen->names[0])))
			strcpy(seen->names[seen->count++], font);
		seen->wrong += look_at_font(fonts, font, table, seen->wrong < NAMED_FILES);
	}
	return count;
}

/* a fonts folder that opens; how many things are wrong */
static int look_into_fonts(const char *fonts)
{
	struct fonts_seen seen = {.count = 0};
	int files = 0, main_table = 0;
	DIR *directory = opendir(fonts);
	struct dirent *entry;
	while (directory && (entry = readdir(directory)) != NULL)
	{
		int named;
		if (entry->d_name[0] == '.')
			continue;
		files++;
		if (!is_table_name(entry->d_name))
			continue;
		named = look_at_table(fonts, entry->d_name, &seen);
		if (strcasecmp(entry->d_name, "font_table.txt") == 0)
			main_table = named > 0 ? 1 : -1;
	}
	if (directory)
		closedir(directory);
	if (seen.wrong > NAMED_FILES)
		SAY("and %d more fonts like these.\n", seen.wrong - NAMED_FILES);
	if (main_table > 0)
		return seen.wrong;
	if (!files)
		SAY("%s is empty: the game has no text without its fonts. Copy the whole fonts folder there.\n", fonts);
	else
		SAY("font_table.txt %s %s: the game has no text without it. Copy the whole fonts folder there.\n",
			main_table ? "names no font in" : "is missing from", fonts);
	return seen.wrong + 1;
}

/* the fonts folder, as the maps folder names it; returns how many things
   are wrong */
static int look_at_fonts(const char *maps, const char *name)
{
	char *fonts = joined(maps, name);
	int error = fonts ? why_closed(fonts) : 0, wrong = 1;
	if (!fonts)
		return 0;
	if (!error)
		wrong = look_into_fonts(fonts);
	else if (is_other(fonts))
		SAY("%s is a file, not the folder of the game's fonts: the game has no text without them. Copy the "
			"whole fonts folder there.\n", fonts);
	else
		say_closed(fonts, error);
	free(fonts);
	return wrong;
}

static unsigned long seconds_now(void)
{
	struct timespec now;
	return clock_gettime(CLOCK_MONOTONIC, &now) == 0 ? (unsigned long)now.tv_sec : 0;
}

/* what a maps folder holds, and what was found in it */
struct maps_seen
{
	int files, levels;            /* the map files; those of levels among them */
	unsigned char have[NEEDED];   /* which of the files that the menus need */
	char fonts[FONT_NAME];        /* the fonts folder's name as it is written there, or "" */
	int looked, faulty, others;   /* the files looked at; faulty ones; ones of another build, and the first of those: */
	char other_name[256], other_build[BUILD_BYTES];
	unsigned long began, took;    /* the look's seconds */
	int slow;                     /* it ended before the last file */
};

/* the place of a map file among those that the menus need, or NEEDED */
static size_t needed_place(const char *name)
{
	size_t i;
	for (i = 0; i < NEEDED && strcasecmp(name, needed[i].name) != 0; i++)
		;
	return i;
}

/* what is there, by the names alone; -1 when the folder does not open */
static int list_maps(const char *maps, struct maps_seen *seen)
{
	DIR *directory = opendir(maps);
	struct dirent *entry;
	if (!directory)
		return -1;
	while ((entry = readdir(directory)) != NULL)
	{
		size_t place = needed_place(entry->d_name);
		if (strcasecmp(entry->d_name, "fonts") == 0)
			snprintf(seen->fonts, sizeof(seen->fonts), "%.63s", entry->d_name);
		if (!is_map_name(entry->d_name))
			continue;
		seen->files++;
		if (place < NEEDED)
			seen->have[place] = 1;
		else
			seen->levels++;
	}
	closedir(directory);
	return 0;
}

/* looks at the files that the menus need, or at the others, until it takes too
   long; -1 when the folder does not open */
static int look_through(const char *maps, int menus, struct maps_seen *seen)
{
	DIR *directory = opendir(maps);
	struct dirent *entry;
	if (!directory)
		return -1;
	while (!seen->slow && (entry = readdir(directory)) != NULL)
	{
		enum map_state state;
		char build[BUILD_BYTES];
		if (!is_map_name(entry->d_name) || menus != (needed_place(entry->d_name) < NEEDED))
			continue;
		state = look_at_map(maps, entry->d_name, entry->d_name, seen->faulty < NAMED_FILES, build);
		seen->looked++;
		seen->faulty += state == MAP_FAULTY;
		if (state == MAP_OTHER_BUILD && seen->others++ == 0)
		{
			snprintf(seen->other_name, sizeof(seen->other_name), "%.255s", entry->d_name);
			strcpy(seen->other_build, build);
		}
		seen->took = seconds_now() - seen->began;
		seen->slow = seen->took > LOOK_SECONDS && seen->looked < seen->files;
	}
	closedir(directory);
	return 0;
}

/* the lines on the files looked at, beside each faulty one's own */
static void say_looked(const struct maps_seen *seen)
{
	if (seen->faulty > NAMED_FILES)
		SAY("and %d more map files like these.\n", seen->faulty - NAMED_FILES);
	if (seen->others == 1)
		SAY("%s is of another build of the game (%s): this program loads only the maps of build %s, the Xbox "
			"disc's. Use the one of your own copy of that disc.\n", seen->other_name, seen->other_build, game_build);
	else if (seen->others)
		SAY("%d of the %d map files (%s and others) are of another build of the game (%s): this program loads only "
			"the maps of build %s, the Xbox disc's. Use the maps folder of your own copy of that disc.\n", seen->others,
			seen->files, seen->other_name, seen->other_build, game_build);
	if (seen->slow)
		SAY("only %d of the %d map files were looked at: they come slowly (%lu s so far). The game reads them all "
			"the time, so have the whole folder kept on this PC (a synced folder may fetch a file only as it is "
			"read).\n", seen->looked, seen->files, seen->took);
}

/* the lines on what is not there; how many */
static int say_missing(const char *maps, const struct maps_seen *seen)
{
	size_t i;
	int missing = 0;
	if (!seen->files)
	{
		SAY("there is no map file in %s. Copy the whole maps folder of your own copy of the game there.\n", maps);
		missing++;
	}
	for (i = 0; seen->files && i < NEEDED; i++)
		if (!seen->have[i])
		{
			SAY("%s is missing from %s: %s. Copy it there.\n", needed[i].name, maps, needed[i].why);
			missing++;
		}
	if (seen->files && !seen->levels)
	{
		SAY("there is no level's map in %s: the menus work without one, and no game can start. Copy the whole maps "
			"folder there.\n", maps);
		missing++;
	}
	if (!seen->fonts[0])
	{
		SAY("the fonts folder is missing from %s: the game has no text without it. Copy it there.\n", maps);
		missing++;
	}
	return missing;
}

/* the maps folder's files, each line above; returns how many things are
   wrong */
static int look_at_maps(const char *maps)
{
	struct maps_seen seen = {.began = seconds_now()};
	int wrong;
	if (list_maps(maps, &seen) != 0 || look_through(maps, 1, &seen) != 0 || look_through(maps, 0, &seen) != 0)
	{
		say_closed(maps, errno);
		return 1;
	}
	say_looked(&seen);
	wrong = say_missing(maps, &seen) + seen.faulty + (seen.others != 0) + seen.slow;
	if (seen.fonts[0] && !seen.slow)
		wrong += look_at_fonts(maps, seen.fonts);
	return wrong;
}

/* The name without the quotation marks and spaces at its ends (a setting
   made with them has them in it), in bare; 0 when there are none, or
   nothing else. */
static int bare_name(const char *name, char *bare, size_t size)
{
	static const char marks[] = " \t\r\n\"'";
	size_t first = 0, last = strlen(name);
	while (name[first] && strchr(marks, name[first]))
		first++;
	while (last > first && strchr(marks, name[last - 1]))
		last--;
	if (last == first || last - first == strlen(name) || last - first >= size)
		return 0;
	snprintf(bare, size, "%.*s", (int)(last - first), name + first);
	return 1;
}

/* whether a folder with no maps folder in it is the maps folder itself: it
   holds map files, or has the name */
static int is_maps_folder(const char *folder)
{
	char name[8];
	size_t last = strlen(folder), first;
	while (last && (folder[last - 1] == '/' || folder[last - 1] == '\\'))
		last--;
	for (first = last; first && folder[first - 1] != '/' && folder[first - 1] != '\\'; first--)
		;
	snprintf(name, sizeof(name), "%.*s", (int)(last - first < 5 ? last - first : 5), folder + first);
	return holds(folder, NULL, NULL) || strcasecmp(name, "maps") == 0;
}

/* What to do about a folder that is not the right one: the player's start,
   which takes a folder in place of the one it knows and remembers it, and
   the setting. Films that are missing get no line of their own: without them
   the game plays, and leaves them out. */
#ifdef _WIN32
#define START_FILE "halo2-port.exe"
#define GIVE_THE_FOLDER "drop that folder on halo2-port.exe"
#else
#define START_FILE "play.sh"
#define GIVE_THE_FOLDER "sh play.sh FOLDER, in a terminal"
#endif
#define THE_FOLDER "the folder of your own copy of the game, which has maps in it, and beside maps default.xbe and bink, " \
	"the films' folder"
#define START_WITH "Start the game with " START_FILE " and "
#define OR_SET " (" GIVE_THE_FOLDER "), or set " DATA_SETTING " to that folder."
#define STOPS "The menus work without it, and the game stops as a level or a match begins."

/* The game's executable, by what the loader of its start-up values found;
   1 when there is something to say. The menus need none of them. */
static int look_at_executable(void)
{
	const char *named = getenv(XBE_SETTING);
	int why = port_startup_values_missing ? port_startup_values_missing() : 0;
	if (why == 1 && named)
		SAY("there is no file [%s], which " XBE_SETTING " names as the game's executable. " STOPS " Set it to the "
			"default.xbe of your own copy of the game.\n", named);
	else if (why == 1)
		SAY("the game's executable, default.xbe, is not beside the maps folder. " STOPS " Copy it there from your own "
			"copy of the game.\n");
	else if (why == 2)
		SAY("the game's executable, %s, cannot be opened. " STOPS " Give your account the right to read it, or copy it "
			"again.\n", named ? named : "default.xbe");
	else if (why)
		SAY("the game's executable, %s, is not one this program can read: it must be the console game's own, whole and "
			"unchanged. " STOPS " Copy it again.\n", named ? named : "default.xbe");
	return why != 0;
}

/* returns how many things are wrong */
static int look_at_data_folder(void)
{
	const char *folder = getenv(DATA_SETTING);
	char maps[4096], bare[4096];
	int closed;
	if (folder && !*folder)
		folder = NULL;
	if (folder)
	{
		/* before the mapping, which makes a drive's folder that is missing */
		closed = why_closed(folder);
		if ((closed || !holds(folder, "maps", NULL)) && bare_name(folder, bare, sizeof(bare)) && !why_closed(bare))
		{
			SAY(DATA_SETTING " has a quotation mark or a space at an end of the folder's name: [%s]. Take it off; "
				"%s is there.\n", folder, bare);
			return 1;
		}
		if (closed && is_other(folder))
			SAY("%s is a file, not a folder. " START_WITH THE_FOLDER OR_SET "\n", folder);
		else if (closed && is_missing(folder, closed))
			SAY("there is no folder %s. " START_WITH THE_FOLDER OR_SET "\n", folder);
		else if (closed)
			say_closed(folder, closed);
		if (closed)
			return 1;
	}
	if (port_host_path("d:\\maps", maps, sizeof(maps)) != 0)
		return 0;
	closed = why_closed(maps);
	if (!closed)
	{
		int wrong = look_at_maps(maps);
		return look_at_executable() || wrong;
	}
	if (is_other(maps))
		SAY("%s is a file, not the folder of the game's maps. Copy the whole maps folder there.\n", maps);
	else if (!is_missing(maps, closed))
		say_closed(maps, closed);
	else if (!folder)
		SAY("none. " START_WITH THE_FOLDER OR_SET "\n");
	else if (is_maps_folder(folder))
		SAY("%s is the maps folder itself. " START_WITH "the folder it is in" OR_SET "\n", folder);
	else
		SAY("there is no maps folder in %s. " START_WITH THE_FOLDER OR_SET "\n", folder);
	return 1;
}

#define DISC_WORDS "The game's own words for it are a dirty or damaged disc. "

/* A map that is whole and goes with other shared files than the ones in the
   maps folder: its header names the time each of them was made, and theirs name
   their own (s_copy_header_view, include/cache_copy_globals.h;
   cache_copy_advance compares the two). 1 when they differ, and the caller has
   the line; the shared file's name is then in OTHER_NAME. */
static int look_at_company(const char *folder, const char *name, const char *maps, const char **other_name)
{
	unsigned char header[HEADER_BYTES], other[HEADER_BYTES];
	unsigned i;
	for (i = 0; i <= NEEDED; i++)
	{
		unsigned char *bytes = i ? other : header;
		const char *file = i ? needed[i - 1].name : name;
		char *path = !i || header[NEEDS_PLACE + i - 1] ? joined(i ? maps : folder, file) : NULL;
		int fd = path ? open(path, O_RDONLY | O_CLOEXEC) : -1;
		long got = fd >= 0 ? read_at(fd, 0, bytes, HEADER_BYTES) : -1;
		if (fd >= 0)
			close(fd);
		free(path);
		if (got != HEADER_BYTES && !i)
			return 0;
		if (got == HEADER_BYTES && i && memcmp(header + NEEDED_PLACE + (i - 1) * TIME_BYTES, other + MADE_PLACE, TIME_BYTES) != 0)
		{
			*other_name = file;
			return 1;
		}
	}
	return 0;
}

/* The map of a map pack (port/runtime/map_packs.c) goes by these words in every
   line, and no file is named: a report for a helper leaves out the names of
   files, and the Android app's lets lines through that begin so (Report.java). */
#define PACK_PLACE "t:\\content\\"
#define PACK_MAP "the map of a map pack"

static int is_of_pack(const char *path)
{
	return strncmp(path, PACK_PLACE, sizeof(PACK_PLACE) - 1) == 0;
}

/* what is wrong with a map file the game gave up, in a line */
static void look_at_given_up(const char *path)
{
	char folder[4096], maps[4096], build[BUILD_BYTES];
	char *whole, *name = NULL, *at;
	const char *shown, *other;
	struct stat status;
	const int pack = is_of_pack(path);
	int sum = 1;
	if (port_host_path(path, folder, sizeof(folder)) != 0)
		return;
	for (at = folder; *at; at++)
		if (*at == '/' || *at == '\\')
			name = at;
	if (!name)
		return;
	*name++ = 0;
	shown = pack ? PACK_MAP : name;
	whole = joined(folder, name);
	if (!whole)
		return;
	if (stat(whole, &status) != 0 && errno == ENOENT && pack)
		SAY(PACK_MAP " is missing, and the game wanted to play it. " DISC_WORDS "Everybody in a system link match needs "
			"the same pack, in the folder content beside the maps folder.\n");
	else if (stat(whole, &status) != 0 && errno == ENOENT)
		SAY("there is no %s in %s, and the game wanted to play it. " DISC_WORDS "Copy the file there.\n", name, folder);
	else
		/* one that is cut short, or none at all, gets its line from the look */
		switch (look_at_map(folder, name, shown, 1, build))
		{
		case MAP_OTHER_BUILD:
			if (pack)
				SAY(PACK_MAP " is of another build of the game, and this program loads only the maps of build %s.\n", game_build);
			else
				SAY("%s is of build %s of the game, and this program loads %s alone. " DISC_WORDS "Copy the file of that "
				"build there.\n", name, build, game_build);
			break;
		case MAP_WHOLE:
			if (port_link_map_sum)
				sum = port_link_map_sum(whole, SUM_SECONDS);
			if (sum == 0)
				SAY("%s is damaged: its contents do not agree with the checksum in it, so the game could not play it. "
					DISC_WORDS "Copy the file again.\n", shown);
			else if (sum == 2)
				SAY("the game could not use %s, and the file is read too slowly to say why. " DISC_WORDS "Copy the file "
					"again, to a disk of this PC.\n", shown);
			else if (sum < 0)
				SAY("%s cannot be read to its end: %s. " DISC_WORDS "Copy the file again.\n", shown,
					errno ? strerror(errno) : "it ends early");
			else if (port_host_path("d:\\maps", maps, sizeof(maps)) != 0 || !look_at_company(folder, name, maps, &other))
				;
			else if (pack)
				SAY(PACK_MAP " was made for other shared map files than the ones in your maps folder. " DISC_WORDS "This "
					"program plays only packs that go with your disc.\n");
			else
				SAY("%s and %s are of two different discs and do not go together. " DISC_WORDS "Copy the whole maps folder "
					"from one disc.\n", name, other);
			break;
		default:
			break;
		}
	free(whole);
}

/* The game gave a map up. It plays a map from a copy it makes on its own drive,
   and holds the copy to the checksum in the map's header; after three tries
   that failed it says something of the disc and goes back to its menu. It
   does not say which file it was. start.cpp calls this with the name the
   file has on the game's drive, as it finds it so and as the program ends (ends:
   1); each file is looked at once. There is no line for a map nothing is wrong
   with: then its copy could not be written, and the runtime has said so
   (port/runtime/drives.c). */
void port_link_map_given_up(const char *path, int ends);
void port_link_map_given_up(const char *path, int ends)
{
	static pthread_mutex_t one_at_a_time = PTHREAD_MUTEX_INITIALIZER;
	static char known[GIVEN_UP][GIVEN_UP_PATH];
	static int count;
	int i;
	if (((path[0] | 0x20) != 'd' || path[1] != ':') && !is_of_pack(path))
		return;
	/* (the program's end waits here for a look that goes on) */
	pthread_mutex_lock(&one_at_a_time);
	for (i = 0; i < count && strncmp(known[i], path, GIVEN_UP_PATH - 1) != 0; i++)
		;
	if (i == count && count < GIVEN_UP)
	{
		snprintf(known[count++], GIVEN_UP_PATH, "%s", path);
#ifdef SAID_TO_THE_PLAYER
		/* while the game goes on each file has a message window; at the end
		   the first has one, which is waited for */
		if (!ends || !ending)
			others = 0;
		late = 1;
		ending = ends;
#endif
		look_at_given_up(path);
	}
	pthread_mutex_unlock(&one_at_a_time);
	(void)ends;
}

static void *watch_maps(void *look)
{
	const struct timespec second = {1, 0};
	for (;;)
	{
		nanosleep(&second, NULL);
		((void (*)(void))look)();
	}
	return NULL;
}

/* calls LOOK, start.cpp's look at the game's table, once a second for as long
   as the program runs */
void port_link_maps_watch(void (*look)(void));
void port_link_maps_watch(void (*look)(void))
{
	pthread_attr_t attributes;
	pthread_t thread;
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, 262144);
	pthread_create(&thread, &attributes, watch_maps, (void *)look); /* without it the end says it */
	pthread_attr_destroy(&attributes);
}

#ifdef PORT_BUILD_NAME
/* The build's name (demo.py --build-name), first in the log: the start file
   looks for it, so that an older program beside a newer start file is told
   (a virus scanner took the new one away, and the old one stayed). */
static void __attribute__((constructor(201))) build_name_say(void)
{
	fputs("port build: " PORT_BUILD_NAME "\n", stderr);
}
#endif

static void __attribute__((constructor(210))) data_folder_start(void)
{
	const char *check = getenv(CHECK_SETTING);
	int saved = errno;
	int wrong = look_at_data_folder();
	if (check && *check)
#ifdef _WIN32
	{
		/* the start file's program takes the copy from here (port/runtime/launch_windows.c) */
		const char *folder = getenv(DATA_SETTING);
		if (folder)
			printf("%s\n", folder);
		exit(wrong != 0);
	}
#else
		_exit(wrong != 0);
#endif
	errno = saved;
}
