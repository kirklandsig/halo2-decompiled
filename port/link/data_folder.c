/* port/link/data_folder.c: says at the start what is wrong with the folder of
   the game's data.

   The game reads its data from its disc drive, d:, which the runtime maps
   to the folder HALO2_PORT_DRIVE_D names (port/runtime/paths.c; without
   the setting, the folder d under the drives' root): the maps folder, the
   executable beside it, and the folder bink beside it with the films. The
   setting can name the image of the disc too: every look here goes through
   port/runtime/disc_files.h, which reads both alike. On the
   console the disc is always there and whole, so the game has no words for
   a file that is not: it goes on without it, and a player who gave the wrong
   folder, or whose copy stopped half way, sees a black picture and no reason.

   Start at look_at_data_folder, which data_folder_start calls before main.
   build_name_say, near the end, is a subject of its own: it writes the
   build's name to the log.

   This file looks at the folder once, before main, and writes one line on
   the standard error for each thing that is wrong, with what to do. A line
   about the folder itself names what a player starts first (halo2-port.exe,
   play.sh), and then the setting:

   - no folder was named; the one that was is not there, is a file, may not
     be opened, or is there without a quotation mark or a space at an end
     of the name;
   - it has no maps folder, or is the maps folder itself;
   - mainmenu.map, shared.map or single_player_shared.map is missing
     (port_data_needed, data_maps.c), or there is no level's map beside them;
   - a map file is of another build of the game, is none at all, is cut
     short (its header, include/maps/map_tags_and_load_progress.h, names its own length,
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
   the game has given one up: which map file is damaged (data_given_up.c).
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
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#endif

#include "../runtime/disc_files.h"
#include "../runtime/host_paths.h"
#include "data_looks.h"
#include "map_file.h"

/* port/library/startup.c's: 0, or why the values were not found (1 no file,
   2 it cannot be opened, 3 it is not one the loader can read); null in a
   program without it */
int port_startup_values_missing(void) __attribute__((weak));

#define DATA_SETTING "HALO2_PORT_DRIVE_D"
#define XBE_SETTING "HALO2_PORT_XBE"

/* The look at the map files takes about a millisecond. Past this many seconds
   it ends. */
#define LOOK_SECONDS 20

/* whether a folder that does not open for this reason is not there. One that
   the account has no right to is there: the reason is EACCES, on Windows too.
   Windows gives "invalid argument" (EINVAL) for a name it does not allow and
   where it has no other word: such a folder is there if it has a status. */
static int is_missing(const char *path, int error)
{
	struct port_disc_status status;
	return error == ENOENT || error == ENOTDIR || (error == EINVAL && port_disc_look(path, &status) != 0);
}

/* the seconds of the system's steady clock */
static unsigned long seconds_now(void)
{
	struct timespec now;
	return clock_gettime(CLOCK_MONOTONIC, &now) == 0 ? (unsigned long)now.tv_sec : 0;
}

/* what a maps folder holds, and what was found in it */
struct maps_seen
{
	int files, levels;            /* the map files; those of levels among them */
	unsigned char have[PORT_DATA_NEEDED]; /* which of the files in port_data_needed are there */
	char fonts[PORT_DATA_FONT_NAME]; /* the fonts folder's name as it is written there, or "" */
	int looked, faulty, others;   /* the files looked at; faulty ones; ones of another build, and the first of those: */
	char other_name[256], other_build[PORT_MAP_BUILD];
	unsigned long began, took;    /* the look's seconds */
	int slow;                     /* it ended before the last file */
};

/* the place of a map file in port_data_needed (data_maps.c), or PORT_DATA_NEEDED when it is not there */
static size_t needed_place(const char *name)
{
	size_t i;
	for (i = 0; i < PORT_DATA_NEEDED && strcasecmp(name, port_data_needed[i].name) != 0; i++)
		;
	return i;
}

/* Counts the map files in seen and notes the fonts folder's name, by the names
   alone. Returns 0, or -1 when the folder does not open. */
static int list_maps(const char *maps, struct maps_seen *seen)
{
	struct port_disc_folder *directory = port_disc_folder_open(maps);
	const char *entry;
	if (!directory)
		return -1;
	while ((entry = port_disc_folder_next(directory)) != NULL)
	{
		size_t place = needed_place(entry);
		if (strcasecmp(entry, "fonts") == 0)
			snprintf(seen->fonts, sizeof(seen->fonts), "%.63s", entry);
		if (!port_data_is_map_name(entry))
			continue;
		seen->files++;
		if (place < PORT_DATA_NEEDED)
			seen->have[place] = 1;
		else
			seen->levels++;
	}
	port_disc_folder_close(directory);
	return 0;
}

/* Looks at the map files in port_data_needed (needed is 1) or at all others (0),
   and counts in seen what is wrong with them. A faulty one gets its line here.
   Past LOOK_SECONDS it ends early and sets seen->slow. Returns 0, or -1 when
   the folder does not open. */
static int look_through(const char *maps, int needed, struct maps_seen *seen)
{
	struct port_disc_folder *directory = port_disc_folder_open(maps);
	const char *entry;
	if (!directory)
		return -1;
	while (!seen->slow && (entry = port_disc_folder_next(directory)) != NULL)
	{
		enum port_data_map state;
		char build[PORT_MAP_BUILD];
		if (!port_data_is_map_name(entry) || needed != (needed_place(entry) < PORT_DATA_NEEDED))
			continue;
		state = port_data_look_at_map(maps, entry, entry, seen->faulty < PORT_DATA_NAMED_FILES, build);
		seen->looked++;
		seen->faulty += state == PORT_DATA_MAP_FAULTY;
		if (state == PORT_DATA_MAP_OTHER_BUILD && seen->others++ == 0)
		{
			snprintf(seen->other_name, sizeof(seen->other_name), "%.255s", entry);
			strcpy(seen->other_build, build);
		}
		seen->took = seconds_now() - seen->began;
		seen->slow = seen->took > LOOK_SECONDS && seen->looked < seen->files;
	}
	port_disc_folder_close(directory);
	return 0;
}

/* the lines on the files looked at, beside each faulty one's own */
static void say_looked(const struct maps_seen *seen)
{
	if (seen->faulty > PORT_DATA_NAMED_FILES)
		SAY("and %d more map files like these.\n", seen->faulty - PORT_DATA_NAMED_FILES);
	if (seen->others == 1)
		SAY("%s is of another build of the game (%s): this program loads only the maps of build %s, the Xbox "
			"disc's. Use the one of your own copy of that disc.\n", seen->other_name, seen->other_build, port_map_game_build);
	else if (seen->others)
		SAY("%d of the %d map files (%s and others) are of another build of the game (%s): this program loads only "
			"the maps of build %s, the Xbox disc's. Use the maps folder of your own copy of that disc.\n", seen->others,
			seen->files, seen->other_name, seen->other_build, port_map_game_build);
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
	for (i = 0; seen->files && i < PORT_DATA_NEEDED; i++)
		if (!seen->have[i])
		{
			SAY("%s is missing from %s: %s. Copy it there.\n", port_data_needed[i].name, maps, port_data_needed[i].why);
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

/* Looks at the map files and the fonts in the maps folder and writes the lines
   on what is wrong. The fonts are left out when the map files came too slowly.
   Returns how many things are wrong. A folder that does not open counts as one. */
static int look_at_maps(const char *maps)
{
	struct maps_seen seen = {.began = seconds_now()};
	int wrong;
	if (list_maps(maps, &seen) != 0 || look_through(maps, 1, &seen) != 0 || look_through(maps, 0, &seen) != 0)
	{
		port_data_say_closed(maps, errno);
		return 1;
	}
	say_looked(&seen);
	wrong = say_missing(maps, &seen) + seen.faulty + (seen.others != 0) + seen.slow;
	if (seen.fonts[0] && !seen.slow)
		wrong += port_data_look_at_fonts(maps, seen.fonts);
	return wrong;
}

/* Writes the name without the quotation marks and spaces at its ends to bare,
   which has size bytes. A setting made with them has them in it. Returns 1, or
   0 when there are none, when there is nothing else, or when the rest does not
   fit. */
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
	size_t last = strlen(folder), first;
	while (last && (folder[last - 1] == '/' || folder[last - 1] == '\\'))
		last--;
	for (first = last; first && folder[first - 1] != '/' && folder[first - 1] != '\\'; first--)
		;
	return port_data_holds(folder, NULL, NULL) || (last - first == 4 && strncasecmp(folder + first, "maps", 4) == 0);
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

/* Writes a line if the loader of the start-up values could not take them from
   the game's executable. Returns 1 when it wrote one, else 0. The menus need
   none of the values. */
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

/* Looks at the folder the setting names, at the maps folder on drive d and at
   the executable, and writes the lines. Returns 1 when something is wrong,
   else 0. It also returns 0, without a line, when the runtime gives no path for
   the maps folder. */
static int look_at_data_folder(void)
{
	const char *folder = getenv(DATA_SETTING);
	char maps[4096], bare[4096];
	int closed;
	if (folder && !*folder)
		folder = NULL;
	if (folder)
	{
		/* the folder itself comes first: a fault of it has a line of its own, and the maps folder is not looked at
		   then */
		closed = port_data_why_closed(folder);
		if ((closed || !port_data_holds(folder, "maps", NULL)) && bare_name(folder, bare, sizeof(bare)) && !port_data_why_closed(bare))
		{
			SAY(DATA_SETTING " has a quotation mark or a space at an end of the folder's name: [%s]. Take it off; "
				"%s is there.\n", folder, bare);
			return 1;
		}
		if (closed && port_data_is_no_folder(folder))
			SAY("%s is a file, not a folder. " START_WITH THE_FOLDER OR_SET "\n", folder);
		else if (closed && is_missing(folder, closed))
			SAY("there is no folder %s. " START_WITH THE_FOLDER OR_SET "\n", folder);
		else if (closed)
			port_data_say_closed(folder, closed);
		if (closed)
			return 1;
	}
	if (port_host_path("d:\\maps", maps, sizeof(maps)) != 0)
		return 0;
	closed = port_data_why_closed(maps);
	if (!closed)
	{
		int wrong = look_at_maps(maps);
		return look_at_executable() || wrong;
	}
	if (port_data_is_no_folder(maps))
		SAY("%s is a file, not the folder of the game's maps. Copy the whole maps folder there.\n", maps);
	else if (!is_missing(maps, closed))
		port_data_say_closed(maps, closed);
	else if (!folder)
		SAY("none. " START_WITH THE_FOLDER OR_SET "\n");
	else if (is_maps_folder(folder))
		SAY("%s is the maps folder itself. " START_WITH "the folder it is in" OR_SET "\n", folder);
	else
		SAY("there is no maps folder in %s. " START_WITH THE_FOLDER OR_SET "\n", folder);
	return 1;
}

#ifdef PORT_BUILD_NAME
/* Writes the build's name (demo.py --build-name) to the log, before the look at
   the data. The start file looks for the name, so that an older program beside a
   newer start file is told. That happens when a virus scanner takes the new
   program away and the old one stays. */
static void __attribute__((constructor(201))) build_name_say(void)
{
	fputs("port build: " PORT_BUILD_NAME "\n", stderr);
}
#endif

#ifdef _WIN32
static void end_data_check(int wrong)
{
	/* the start file's program takes the copy from here (port/runtime/launch_windows.c) */
	const char *folder = getenv(DATA_SETTING);
	if (folder)
		printf("%s\n", folder);
	exit(wrong != 0);
}
#else
static void end_data_check(int wrong) { _exit(wrong != 0); }
#endif

/* The look at the start, before the game's own code. */
static void __attribute__((constructor(210))) data_folder_start(void)
{
	const char *check = getenv(PORT_DATA_CHECK_SETTING);
	int saved = errno;
	int wrong = look_at_data_folder();
	if (check && *check)
		end_data_check(wrong);
	errno = saved;
}
