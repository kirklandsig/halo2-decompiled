/* port/link/data_fonts.c: the look at the fonts folder of the player's copy
   (port_data_look_at_fonts, data_looks.h). It reads the tables that name the
   fonts, checking one word per font in each table's first 11 names. */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <errno.h>
#include <string.h>
#include <strings.h>
#endif

#include "../runtime/disc_files.h"
#include "data_looks.h"
#include "map_file.h"

enum
{
	/* a font file's version: its place (font_loading.cpp) */
	FONT_VERSION_PLACE = 0x200,
	/* a font table: the bytes the game reads of it and the most fonts it
	   takes from one (font_table_parse, src/menus_and_screens/text/font_loading.cpp) */
	TABLE_BYTES = 0x800,
	TABLE_FONTS = 11,
	/* the names kept to know a font that a later table names again: those of
	   four full tables. A font past them is looked at each time it is named. */
	FONTS_KEPT = 4 * TABLE_FONTS
};
#define FONT_VERSION 0xf0000001ul

/* Looks at one font that a table names. Returns 0 when its version word is the
   game's: no more of the file is read. Else returns 1 and writes a line (say 0:
   no line). */
static int look_at_font(const char *fonts, const char *name, const char *table, int say)
{
	unsigned char version[4];
	char match[PORT_DATA_FONT_NAME];
	long got;
	int error;
	char *path = port_data_holds(fonts, name, match) ? port_data_joined(fonts, match) : NULL;
	if (!path)
	{
		if (say)
			SAY("the font %s, which %s names, is missing from %s: the game's text needs it. Copy the whole fonts "
				"folder again.\n", name, table, fonts);
		return 1;
	}
	got = port_data_read(path, FONT_VERSION_PLACE, version, sizeof(version));
	error = got < 0 ? errno : 0;
	free(path);
	if (got == (long)sizeof(version) && port_map_word(version) == FONT_VERSION)
		return 0;
	if (say && error)
		SAY("the font %s in %s cannot be read: %s. Copy it again, or give your account the right to read it.\n",
			name, fonts, strerror(error));
	else if (say)
		SAY("the font %s in %s is not whole: the game's text needs it. %s\n", name, fonts, port_data_copy_again(fonts));
	return 1;
}

/* the fonts looked at so far: the tables name most of them more than once */
struct fonts_seen
{
	char names[FONTS_KEPT][PORT_DATA_FONT_NAME];
	int count, wrong;
};

/* Whether a file of the fonts folder is one of the tables, which name the fonts:
   font_table.txt in any letter case, or another .txt file whose name begins with
   font_table in small letters. */
static int is_table_name(const char *name)
{
	static const char prefix[] = "font_table";
	return (strncmp(name, prefix, sizeof(prefix) - 1) == 0 || strcasecmp(name, "font_table.txt") == 0) &&
		port_data_ends_with(name, ".txt");
}

/* Copy the next font name and return 1, or 0 at the end of the table.
   Advance past the whole name even if it was too long for font. */
static int next_font(char **place, char *font)
{
	static const char separators[] = " \t\r\n";
	size_t length;
	*place += strspn(*place, separators);
	length = strcspn(*place, separators);
	snprintf(font, PORT_DATA_FONT_NAME, "%.*s", (int)length, *place);
	*place += length;
	return length != 0;
}

enum table_state { TABLE_MISSING, TABLE_UNREADABLE, TABLE_EMPTY, TABLE_HAS_FONTS };

/* Checks the first 11 font names and returns the state of the table.
   Repeated names count, but each font in seen is checked only once. */
static enum table_state look_at_table(const char *fonts, const char *table, struct fonts_seen *seen)
{
	char text[TABLE_BYTES], font[PORT_DATA_FONT_NAME], *place = text, *path = port_data_joined(fonts, table);
	long used = path ? port_data_read(path, 0, text, sizeof(text) - 1) : -1;
	int count, i;
	free(path);
	if (used < 0)
		return TABLE_UNREADABLE;
	text[used] = 0;
	for (count = 0; count < TABLE_FONTS && next_font(&place, font); count++)
	{
		for (i = 0; i < seen->count && strcasecmp(seen->names[i], font) != 0; i++)
			;
		if (i < seen->count)
			continue;
		if (seen->count < FONTS_KEPT)
			strcpy(seen->names[seen->count++], font);
		seen->wrong += look_at_font(fonts, font, table, seen->wrong < PORT_DATA_NAMED_FILES);
	}
	return count ? TABLE_HAS_FONTS : TABLE_EMPTY;
}

/* Returns the number of problems found in the font tables and the fonts
   they name. Only font_table.txt must be present and yield a name. */
static int look_into_fonts(const char *fonts, struct port_disc_folder *directory)
{
	struct fonts_seen seen = {.count = 0};
	enum table_state main_table = TABLE_MISSING;
	int files = 0;
	const char *entry;
	while ((entry = port_disc_folder_next(directory)) != NULL)
	{
		enum table_state state;
		if (entry[0] == '.')
			continue;
		files++;
		if (!is_table_name(entry))
			continue;
		state = look_at_table(fonts, entry, &seen);
		if (strcasecmp(entry, "font_table.txt") == 0)
			main_table = state;
	}
	if (seen.wrong > PORT_DATA_NAMED_FILES)
		SAY("and %d more fonts like these.\n", seen.wrong - PORT_DATA_NAMED_FILES);
	if (main_table == TABLE_HAS_FONTS)
		return seen.wrong;
	if (!files)
		SAY("%s is empty: the game has no text without its fonts. Copy the whole fonts folder there.\n", fonts);
	else if (main_table == TABLE_UNREADABLE)
		SAY("font_table.txt cannot be read in %s. Check that it is a file your account can read, "
			"or copy the whole fonts folder again.\n", fonts);
	else
		SAY("font_table.txt %s %s: the game has no text without it. Copy the whole fonts folder there.\n",
			main_table == TABLE_EMPTY ? "names no font in" : "is missing from", fonts);
	return seen.wrong + 1;
}

int port_data_look_at_fonts(const char *maps, const char *name)
{
	char *fonts = port_data_joined(maps, name);
	struct port_disc_folder *directory;
	int error, wrong = 1;
	if (!fonts)
		return 0;
	errno = 0;
	directory = port_disc_folder_open(fonts);
	error = errno ? errno : ENOENT;
	if (directory)
	{
		wrong = look_into_fonts(fonts, directory);
		port_disc_folder_close(directory);
	}
	else if (port_data_is_no_folder(fonts))
		SAY("%s is a file, not the folder of the game's fonts: the game has no text without them. Copy the "
			"whole fonts folder there.\n", fonts);
	else
		port_data_say_closed(fonts, error);
	free(fonts);
	return wrong;
}
