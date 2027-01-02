/* port/link/data_looks.h: what the looks at the player's copy of the game share
   (data_looks.c): how a line reaches the player, and small questions about a
   folder or a file on drive d:, which is a folder or the image of a disc. And
   the two looks that have files of their own, at one map (data_maps.c) and at
   the fonts (data_fonts.c). Host code on all sides: no platform type appears. */
#ifndef PORT_LINK_DATA_LOOKS_H
#define PORT_LINK_DATA_LOOKS_H

#include <stddef.h>
#ifndef _WIN32 /* there ../runtime/host_windows.h comes first and has them */
#include <stdio.h>
#include <stdlib.h>
#endif

#define PORT_DATA_CHECK_SETTING "HALO2_PORT_DATA_CHECK"

/* The runtime takes the speaker separately from the rest of the line. */
#define PORT_DATA_SPEAKER "port link: "
#define PREFIX PORT_DATA_SPEAKER "game data: "

enum
{
	PORT_DATA_FONT_NAME = 64,  /* the bytes for the name of a font or of the fonts folder */
	PORT_DATA_NAMED_FILES = 8, /* limit per kind on individual fault lines for maps and fonts */
	PORT_DATA_NEEDED = 3       /* the map files that other maps can require */
};

/* ---- lines for the player ---- */

/* Writes a line. SAID begins with PREFIX, ends with a newline and is memory
   that this call may change: it can cut the newline off. The first line of a
   look has a message window too, where the program has one. */
void port_data_put_line(char *said);
/* Starts a report about a map the game gives up. Where message windows
   are available, the first line of each report gets one during play.
   At shutdown (ends is 1), only the first line across all reports gets
   a window. On Windows the program waits for the player to close
   it or for a timeout. On Linux the window can stay open after
   the game ends. */
void port_data_begin_late_report(int ends);

/* Writes one line for the player: PREFIX and then the text. It takes the
   arguments of printf. The format must be a string literal and end with a
   newline. The line is written whole however long a folder's name makes it:
   fprintf cuts a line for the standard error at 1 KB on Windows. When there
   is no memory for the line, nothing is written. */
#define SAY(...) \
	do \
	{ \
		int said_length = snprintf(NULL, 0, PREFIX __VA_ARGS__); \
		char *said = said_length > 0 ? malloc((size_t)said_length + 1) : NULL; \
		if (said) \
		{ \
			snprintf(said, (size_t)said_length + 1, PREFIX __VA_ARGS__); \
			port_data_put_line(said); \
			free(said); \
		} \
	} while (0)

/* Writes the line if SAY_IT is true, and nothing if not: a look that has named
   enough files, or whose caller has a line of its own, passes 0. */
#define SAY_IF(say_it, ...) \
	do \
	{ \
		if (say_it) \
			SAY(__VA_ARGS__); \
	} while (0)

/* ---- folders and files ---- */

/* Joins a folder's name and a file's in it. The caller frees it. NULL when
   there is no memory. */
char *port_data_joined(const char *folder, const char *name);
/* Whether there is something of this name that is no folder. */
int port_data_is_no_folder(const char *path);
/* Opens a folder and closes it: 0, or why it does not open (errno's number). */
int port_data_why_closed(const char *path);
/* Says why the folder could not be opened. */
void port_data_say_closed(const char *path, int error);
/* Whether a name has this end, letters' case aside, and more before it. */
int port_data_ends_with(const char *name, const char *end);
/* Whether the folder check counts this name as a map. */
int port_data_is_map_name(const char *name);
/* Whether a folder holds a name, letters' case aside. match, if given, gets the
   spelling in the folder, cut to PORT_DATA_FONT_NAME - 1 bytes if needed.
   With no name, it checks whether an entry has a map file's name. */
int port_data_holds(const char *folder, const char *name, char *match);
/* Reads up to size bytes from a file's place on. Returns how many, or -1 when it
   does not open or read. */
long port_data_read(const char *path, long long place, void *bytes, size_t size);
/* What a player does about a file that is not whole: one in the disc's image
   cannot be copied alone. */
const char *port_data_copy_again(const char *path);

/* ---- maps and fonts ---- */

/* the map files that other maps can require, and the reason said for each */
extern const struct port_data_needed_map
{
	const char *name;
	const char *why;
} port_data_needed[PORT_DATA_NEEDED];

enum port_data_map
{
	PORT_DATA_MAP_WHOLE,
	PORT_DATA_MAP_FAULTY,
	PORT_DATA_MAP_OTHER_BUILD
};
/* Looks at the header and the end of one map file and returns its state.
   PORT_DATA_MAP_WHOLE: both are as they should be. The contents between them
   are not checked.
   PORT_DATA_MAP_FAULTY: the file cannot be read, is not whole or has a wrong
   header. It gets a line unless say is 0. shown is its name in that line.
   errno is then the error of the read that failed, or 0 for another fault.
   PORT_DATA_MAP_OTHER_BUILD: the build's name goes to build (PORT_MAP_BUILD
   bytes), and the caller writes the line.
   If it cannot allocate the path, it returns PORT_DATA_MAP_WHOLE without
   checking the file. */
enum port_data_map port_data_look_at_map(const char *folder, const char *name, const char *shown, int say, char *build);
/* Whether a map goes with other shared files than the ones in the maps folder.
   Returns 1 when it does, with the shared file's name in other_name. */
int port_data_shared_map_mismatch(const char *folder, const char *name, const char *maps, const char **other_name);
/* Looks at the fonts folder, as the maps folder names it. Returns the
   problem count, or 0 if the path cannot be allocated. */
int port_data_look_at_fonts(const char *maps, const char *name);

#endif
