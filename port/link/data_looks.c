/* port/link/data_looks.c: what the looks at the player's copy of the game share
   (data_looks.h): the lines for the player, and small questions about folders
   and files. The looks are data_folder.c's at the start and data_given_up.c's at
   a map that the game gave up. */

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
#include "../runtime/host_player.h"
#include "data_looks.h"

/* weak names: a program without player.c writes the lines itself */
extern __typeof__(port_host_player_say) port_host_player_say __attribute__((weak));
extern __typeof__(port_host_player_note) port_host_player_note __attribute__((weak));
/* the same as the program ends (port/runtime/runtime.h): the message window
   is waited for on Windows, where it would go with the program */
void port_player_say_end(const char *prefix, const char *text) __attribute__((weak));
/* late: the lines are about a map that the game gave up, not from the look at
   the start. ending: the program ends. */
static int first_line_written, late, ending;

/* Whether the program's start file shows the lines of the look at the start, or
   has shown them. Only the Windows program has such a file. */
#ifdef _WIN32
static int start_file_shows_lines(void)
{
	const char *look = getenv(PORT_DATA_CHECK_SETTING), *shown = getenv("HALO2_PORT_DATA_SAID");
	return !late && ((look && *look) || (shown && *shown));
}
#else
static int start_file_shows_lines(void) { return 0; }
#endif

/* Only the first line has a window: a player closes one window, not nine, and mends the first thing first. */
void port_data_put_line(char *said)
{
	size_t last = strlen(said) - 1;
	const char *text = said + sizeof(PORT_DATA_SPEAKER) - 1;
	if (!port_host_player_say || !port_host_player_note || start_file_shows_lines())
	{
		fputs(said, stderr);
		return;
	}
	if (said[last] == '\n')
		said[last] = 0; /* these calls end the line themselves */
	if (!first_line_written && ending && port_player_say_end)
		port_player_say_end(PORT_DATA_SPEAKER, text);
	else
		(first_line_written ? port_host_player_note : port_host_player_say)(PORT_DATA_SPEAKER, text);
	first_line_written = 1;
}

void port_data_begin_late_report(int ends)
{
	if (!ends || !ending)
		first_line_written = 0;
	late = 1;
	ending = ends;
}

char *port_data_joined(const char *folder, const char *name)
{
	size_t size = strlen(folder) + strlen(name) + 2;
	char *path = malloc(size);
	if (path)
		snprintf(path, size, "%s/%s", folder, name);
	return path;
}

int port_data_is_no_folder(const char *path)
{
	struct port_disc_status status;
	return port_disc_look(path, &status) == 0 && !status.is_folder;
}

int port_data_why_closed(const char *path)
{
	struct port_disc_folder *directory;
	errno = 0;
	directory = port_disc_folder_open(path);
	if (!directory)
		return errno ? errno : ENOENT;
	port_disc_folder_close(directory);
	return 0;
}

void port_data_say_closed(const char *path, int error)
{
	if (error == EACCES || error == EINVAL)
		SAY("%s may not be opened: your account has no right to read it. Give it that right, or make a copy "
			"of your own.\n", path);
	else
		SAY("%s cannot be opened: %s. Plug its disk in again if it was taken out; else copy it again.\n", path, strerror(error));
}

int port_data_ends_with(const char *name, const char *end)
{
	size_t length = strlen(name), wanted = strlen(end);
	return length > wanted && strcasecmp(name + length - wanted, end) == 0;
}

/* a map file by its name; a hidden file ("._shared.map", which one system
   leaves beside each file it copies) is none the game opens */
int port_data_is_map_name(const char *name)
{
	return name[0] != '.' && port_data_ends_with(name, ".map");
}

int port_data_holds(const char *folder, const char *name, char *match)
{
	struct port_disc_folder *directory = port_disc_folder_open(folder);
	const char *entry;
	int found = 0;
	if (!directory)
		return 0;
	while (!found && (entry = port_disc_folder_next(directory)) != NULL)
	{
		found = name ? strcasecmp(entry, name) == 0 : port_data_is_map_name(entry);
		if (found && match)
			snprintf(match, PORT_DATA_FONT_NAME, "%s", entry);
	}
	port_disc_folder_close(directory);
	return found;
}

long port_data_read(const char *path, long long place, void *bytes, size_t size)
{
	struct port_disc_file file;
	long got;
	int error;
	if (port_disc_open(path, &file) != 0)
		return -1;
	got = port_disc_read(&file, place, bytes, size);
	error = errno;
	port_disc_close(&file);
	errno = error;
	return got;
}

const char *port_data_copy_again(const char *path)
{
	return port_disc_in_image(path) ?
		"Copy the image of your disc again, or make it again from your disc." : "Copy it again.";
}
