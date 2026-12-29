/* port/runtime/map_packs.c: the map packs that a player already owns, for the
   game's own search for downloaded content (port/docs/map_packs.md).

   The game takes a package for one map: a folder with patch.lvl, which has the
   map's number, its words and its picture, and with the map's own file. A
   player's pack may bring several maps and a patch_v3.lvl for them, which the
   game does not know. This file finds packs in folders named
   "content" and in folders below them, as in a copy of a whole drive.
   It gives the game one package for each map number the search selects.
   When the game opens a package's patch.lvl, port_map_pack_path finds
   the file on the host. port_map_pack_start gives the offset of the
   record in that file, or port_map_pack_made the record that the port has
   made for the map.

   Start at port_packs_search. It searches both content folders and hands each
   pack to port_pack_look (map_pack_records.c), which finds or makes its records.

   The log starts with a summary. For each pack with a fault, a line such
   as "fault: pack 3: ..." gives the highest-priority fault and tells the
   player what to do. This includes folders with missing files, maps that
   cannot be played and maps with no room in the menu. The summary counts
   the lines that do not fit.
   A player sees these lines after the game (launch_windows.c, linux/play.sh)
   and before it when the PC check asks the program to look at the packs
   (HALO2_PORT_DATA_CHECK). */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "disc_files.h"
#include "host_settings.h"
#include "map_packs.h"
#include "map_pack_layout.h"

/* what stands before a package's name in the paths the game has of it */
#define PORT_PACKS_PLACE "t:\\content\\"

enum
{
	/* so many folders below the folder content a pack is still found (the app has the same number: packDepth,
	   android/app/java/GameFiles.java) */
	PACK_DEPTH = 4,
	/* and so many further ones are looked through for one that lies too deep, to tell the player */
	PACK_DEPTH_TOLD = 4
};

/* the last look, NULL before the first. The game opens files on a thread of its own */
static struct port_packs *port_packs;
static pthread_mutex_t port_packs_lock = PTHREAD_MUTEX_INITIALIZER;

void port_blame(enum port_pack_fault *fault, enum port_pack_fault found)
{
	if (found < *fault)
		*fault = found;
}

/* ---- files and folders ---- */

static int port_name_compare(const void *a, const void *b)
{
	const int order = strcasecmp(*(char *const *)a, *(char *const *)b);
	return order ? order : strcmp(*(char *const *)a, *(char *const *)b);
}

void port_names_free(struct port_names *names)
{
	while (names->count)
		free(names->names[--names->count]);
	free(names->names);
	names->names = NULL;
}

struct port_names port_names_in(const char *folder)
{
	struct port_names names = {NULL, 0};
	DIR *directory = opendir(folder);
	struct dirent *entry;
	while (directory && (entry = readdir(directory)) != NULL)
	{
		char **more;
		const size_t size = strlen(entry->d_name) + 1;
		if (entry->d_name[0] == '.')
			continue;
		more = (char **)realloc(names.names, (size_t)(names.count + 1) * sizeof(*more));
		if (!more)
			break;
		names.names = more;
		if ((names.names[names.count] = (char *)malloc(size)) == NULL)
			break;
		memcpy(names.names[names.count++], entry->d_name, size);
	}
	if (directory)
		closedir(directory);
	if (names.count)
		qsort(names.names, (size_t)names.count, sizeof(*names.names), port_name_compare);
	return names;
}

int port_join(char *path, const char *folder, const char *name)
{
	const int length = snprintf(path, PORT_PATH_SIZE, "%s/%s", folder, name);
	return length > 0 && length < PORT_PATH_SIZE;
}

int port_is_folder(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

int port_file_among(const struct port_names *names, const char *folder, const char *name, char *path)
{
	int i;
	for (i = 0; i < names->count && strcasecmp(names->names[i], name) != 0; i++)
		;
	return i < names->count && port_join(path, folder, names->names[i]) && !port_is_folder(path);
}

unsigned long long port_file_length(const char *path)
{
	struct port_disc_status status;
	return port_disc_look(path, &status) == 0 ? (unsigned long long)status.size : 0;
}

static int port_ends_in(const char *name, const char *ending)
{
	const char *dot = strrchr(name, '.');
	return dot && strcasecmp(dot, ending) == 0;
}

/* whether a name in a folder is a file's; a folder may end in .map or .zip too */
static int port_is_file(const char *folder, const char *name)
{
	char path[PORT_PATH_SIZE];
	return port_join(path, folder, name) && !port_is_folder(path);
}

/* whether a name in a folder is a map file's */
static int port_is_map(const char *folder, const char *name)
{
	return port_ends_in(name, ".map") && port_is_file(folder, name);
}

struct port_names port_maps_among(const struct port_names *names, const char *folder)
{
	struct port_names maps = {(char **)calloc((size_t)names->count + 1, sizeof(char *)), 0};
	int i;
	for (i = 0; maps.names && i < names->count; i++)
		if (port_is_map(folder, names->names[i]) && (maps.names[maps.count] = strdup(names->names[i])) != NULL)
			maps.count++;
	return maps;
}

static int port_has_maps(const struct port_names *names, const char *folder)
{
	int i;
	for (i = 0; i < names->count && !port_is_map(folder, names->names[i]); i++)
		;
	return i < names->count;
}

/* whether a name in a folder is that of a file with others packed into it */
static int port_is_archive(const char *folder, const char *name)
{
	return (port_ends_in(name, ".zip") || port_ends_in(name, ".rar") || port_ends_in(name, ".7z")) && port_is_file(folder, name);
}

/* ---- the log's lines ---- */

void port_line_grown(struct port_line *line, int length)
{
	const size_t room = sizeof(line->text) - line->length;
	line->length += length < 0 ? 0 : (size_t)length < room ? (size_t)length : room - 1;
}

#define PORT_SAYS "port runtime: map packs: "

void port_line_end(struct port_lines *lines, const struct port_line *line)
{
	const size_t room = sizeof(lines->text) - lines->length;
	if (!lines->left_out && sizeof(PORT_SAYS) + line->length + 1 < room)
		lines->length += (size_t)snprintf(lines->text + lines->length, room, PORT_SAYS "%s\n", line->text);
	else
		lines->left_out++;
}

const char *port_plural(int count)
{
	return count == 1 ? "" : "s";
}

/* the line in front of the others: what there is in all */
static void port_line_first(const struct port_packs *found, struct port_line *line)
{
	const int left_out = found->faults.left_out + found->facts.left_out;
	line->length = 0;
	if (!found->packs)
	{
		LINE_ADD(line, "none found.");
		if (!found->faults.length)
			LINE_ADD(line, " Each needs a folder of its own in the folder content, with all its files in it: " PORT_PATCH_NAME ", "
				PORT_PATCHES_NAME " where it has one, and its maps.");
		return;
	}
	LINE_ADD(line, "%d found with %d map%s, %d of them good.", found->packs, found->maps, port_plural(found->maps), found->good);
	if (found->hidden)
		LINE_ADD(line, " The menu hides %d until the player has finished the campaign's last level.", found->hidden);
	if (found->no_place)
		LINE_ADD(line, " The menu has %d places for them, and none for %d.", PACK_PLACES, found->no_place);
	if (found->refused)
		LINE_ADD(line, " Something is wrong with %d of the packs, and the menu says so.", found->refused);
	if (left_out)
		LINE_ADD(line, " %d line%s on them are left out here.", left_out, port_plural(left_out));
}

/* Logs the map pack counts and as many fault and pack details as fit. Repeats the report only when it changes,
   since the game searches each time it returns to its menu. */
static void port_packs_say(const struct port_packs *found)
{
	static char *said;
	const size_t size = sizeof(struct port_line) + found->faults.length + found->facts.length;
	struct port_line first;
	char *text = (char *)malloc(size);
	if (!text)
		return;
	port_line_first(found, &first);
	/* (whole, in one call: fprintf cuts a text at 1 KB on Windows) */
	snprintf(text, size, PORT_SAYS "%s\n%s%s", first.text, found->faults.text, found->facts.text);
	if (said && strcmp(said, text) == 0)
	{
		free(text);
		return;
	}
	free(said);
	said = text;
#ifdef PORT_APP
	port_app_keep(PORT_KEPT_PACKS, text); /* the app's log is short, and a match would push these lines out */
#else
	fputs(text, stderr);
#endif
}

/* ---- the packages ---- */

struct port_package *port_package_add(struct port_packs *found, const char *name, const char *folder)
{
	struct port_package *package;
	if (found->count == found->room)
	{
		const int room = found->room * 2 + 16;
		struct port_package *more = (struct port_package *)realloc(found->packages, (size_t)room * sizeof(*more));
		if (!more)
			return NULL;
		found->packages = more;
		found->room = room;
	}
	package = &found->packages[found->count++];
	memset(package, 0, sizeof(*package));
	snprintf(package->name, sizeof(package->name), "%s", name);
	snprintf(package->folder, sizeof(package->folder), "%s", folder);
	package->pack = found->packs;
	return package;
}

struct port_package *port_package_named(const struct port_packs *found, const char *name, size_t length)
{
	int i;
	for (i = 0; i < found->count; i++)
		if (strlen(found->packages[i].name) == length && memcmp(found->packages[i].name, name, length) == 0)
			return &found->packages[i];
	return NULL;
}

/* ---- the search ---- */

/* whether the folder with these NAMES is a pack */
static int port_is_pack(const struct port_names *names, const char *folder)
{
	char path[PORT_PATH_SIZE];
	return port_file_among(names, folder, PORT_PATCHES_NAME, path) || port_file_among(names, folder, PORT_PATCH_NAME, path);
}

/* a folder that is a pack, or else the packs in the folders below it, DEEPER levels of them */
static void port_packs_below(struct port_packs *found, const char *folder, int deeper)
{
	struct port_names names = port_names_in(folder);
	const int is_pack = port_is_pack(&names, folder);
	char inner[PORT_PATH_SIZE];
	int i;
	if (is_pack)
		port_pack_look(found, folder, &names, PACK_IS_GOOD);
	for (i = 0; !is_pack && deeper && i < names.count; i++)
		if (port_join(inner, folder, names.names[i]) && port_is_folder(inner))
			port_packs_below(found, inner, deeper - 1);
	port_names_free(&names);
}

/* Searches the folder and up to DEEPER levels below it to explain why
   the normal search finds no pack. Returns PACK_IS_TOO_DEEP if it finds
   a pack there. Otherwise returns PACK_IS_PACKED if it finds an archive,
   or PACK_IS_GOOD if it finds neither. */
static enum port_pack_fault port_pack_instead(const char *folder, int deeper)
{
	struct port_names names = port_names_in(folder);
	enum port_pack_fault fault = port_is_pack(&names, folder) ? PACK_IS_TOO_DEEP : PACK_IS_GOOD;
	char inner[PORT_PATH_SIZE];
	int i;
	for (i = 0; i < names.count; i++)
	{
		if (port_is_archive(folder, names.names[i]))
			port_blame(&fault, PACK_IS_PACKED);
		else if (deeper && port_join(inner, folder, names.names[i]) && port_is_folder(inner))
			port_blame(&fault, port_pack_instead(inner, deeper - 1));
	}
	port_names_free(&names);
	return fault;
}

/* the packs in a folder "content". One whose files lie in that folder itself, with none of its own, counts too. A
   folder there with no pack in it is looked at as one that lacks its files */
static void port_packs_in(struct port_packs *found, const char *content)
{
	const int before = found->packs;
	struct port_names names = port_names_in(content);
	struct port_line line = {"", 0};
	char folder[PORT_PATH_SIZE];
	int i, archives = 0;
	if (port_is_pack(&names, content) || port_has_maps(&names, content))
		port_pack_look(found, content, &names, PACK_IS_GOOD);
	for (i = 0; i < names.count; i++)
	{
		const int here = found->packs;
		archives += port_is_archive(content, names.names[i]);
		if (!port_join(folder, content, names.names[i]) || !port_is_folder(folder))
			continue;
		port_packs_below(found, folder, PACK_DEPTH - 1);
		if (found->packs == here)
		{
			struct port_names inside = port_names_in(folder);
			port_pack_look(found, folder, &inside, port_pack_instead(folder, PACK_DEPTH - 1 + PACK_DEPTH_TOLD));
			port_names_free(&inside);
		}
	}
	if (names.count && found->packs == before)
	{
		port_shown(content, folder, sizeof(folder));
		LINE_ADD(&line, "fault: there is no pack among these files. Each needs a folder of its own there, with all its files as they "
			"are, and not packed into one. The folder: %s", folder);
		port_line_end(&found->faults, &line);
	}
	else if (archives)
	{
		LINE_ADD(&line, "%d packed file%s, such as a ZIP, beside the packs. The game reads only what is unpacked.", archives,
			port_plural(archives));
		port_line_end(&found->facts, &line);
	}
	port_names_free(&names);
}

/* Returns 1 if FOLDER has a folder named "content" in any letter case
   and the search finds a pack or an archive there or within PACK_DEPTH
   levels below it. */
static int port_has_content(const char *folder)
{
	struct port_names names = port_names_in(folder);
	char content[PORT_PATH_SIZE];
	int i, has = 0;
	for (i = 0; i < names.count && !has; i++)
		has = strcasecmp(names.names[i], "content") == 0 && port_join(content, folder, names.names[i]) &&
			port_pack_instead(content, PACK_DEPTH) != PACK_IS_GOOD;
	port_names_free(&names);
	return has;
}

/* The folder "content" that belongs to the player's copy: beside its maps folder. An image takes none in, so with one it
   is the folder HALO2_PORT_CONTENT names, or d/content with the saves, where a copy of the image would have it. Returns 1,
   or 0 when the name does not fit. */
static int port_content_of_copy(char *content)
{
	const char *const named = port_setting("HALO2_PORT_CONTENT");
	char root[PORT_PATH_SIZE];
	if (port_host_path("d:\\content", content, PORT_PATH_SIZE) != 0)
		return 0;
	if (!port_disc_in_image(content))
		return 1;
	if (named)
		return snprintf(content, PORT_PATH_SIZE, "%s", named) < PORT_PATH_SIZE;
	return port_root_folder(root, sizeof(root)) == 0 && port_join(content, root, "d/content");
}

/* Looks for a misplaced "content" folder and logs where it belongs
   if it contains a pack or an archive. The caller has found no "content"
   folder in either place the game searches. */
static void port_packs_elsewhere(struct port_packs *found)
{
	const char *where;
	char folder[PORT_PATH_SIZE], shown[PORT_PATH_SIZE], root[PORT_PATH_SIZE];
	struct port_line line = {"", 0};
	if (port_host_program_folder(folder, sizeof(folder)) == 0 && port_has_content(folder))
		where = "beside its program";
	else if (port_root_folder(folder, sizeof(folder)) == 0 && port_has_content(folder))
		where = "with your saves";
	else if (port_host_path("d:\\maps", folder, sizeof(folder)) == 0 && port_has_content(folder))
		where = "inside the maps folder";
	else
		return;
	if (!port_content_of_copy(folder))
		return;
	port_shown(folder, shown, sizeof(shown));
	LINE_ADD(&line, "fault: the game does not read the folder content %s. Its place is %s: move it there. The folder: %s", where,
		port_host_path("d:", root, sizeof(root)) == 0 && port_disc_in_image(root) ? "in the folder d with your saves, as you play "
		"from the image of your disc" : "beside the maps folder of your copy of the game", shown);
	port_line_end(&found->faults, &line);
}

static void port_packs_free(struct port_packs *packs)
{
	int i;
	if (!packs)
		return;
	for (i = 0; i < packs->count; i++)
		free(packs->packages[i].made);
	free(packs->packages);
	free(packs);
}

/* Searches both "content" folders and replaces the shared list of packages.
   The first folder is beside the player's maps folder. For a disc image,
   it is the folder named by HALO2_PORT_CONTENT or, if that setting is
   absent, d/content with the saves. The second is on the port's drive t:.
   A search for a saved map copy writes no report. Other searches report
   what they find. If neither folder exists, they report only a misplaced
   "content" folder that contains a pack or an archive. */
static void port_packs_search(enum port_packs_asker asker)
{
	struct port_packs *found = (struct port_packs *)calloc(1, sizeof(*found)), *before;
	char content[PORT_PATH_SIZE];
	int place, there = 0;
	if (!found)
		return;
	found->asker = asker;
	for (place = 0; place < 2; place++)
		if ((place ? port_host_path("t:\\content", content, sizeof(content)) == 0 : port_content_of_copy(content)) &&
			port_is_folder(content))
		{
			there = 1;
			port_packs_in(found, content);
		}
	if (asker != ASKED_BY_START)
	{
		if (!there)
			port_packs_elsewhere(found);
		if (there || found->faults.length)
			port_packs_say(found);
	}
	pthread_mutex_lock(&port_packs_lock);
	before = port_packs;
	port_packs = found;
	pthread_mutex_unlock(&port_packs_lock);
	port_packs_free(before);
}

/* Returns 1 if the console path names a package with a patch file.
   On success, copies the package into PACKAGE and points REST at the
   part of the console path after the package name. Do not use the
   pointer in PACKAGE->made. A new search can free that record as soon
   as this function releases the lock. If the caller supplies MADE,
   it gets a separate copy of the made record, or NULL if there is no
   such record or allocation fails. The caller frees that copy.
   Returns 0 for other paths and for packages the game is to refuse. */
static int port_package_behind(const char *console_path, struct port_package *package, const char **rest, unsigned char **made)
{
	const size_t place = sizeof(PORT_PACKS_PLACE) - 1;
	const struct port_package *named = NULL;
	int searched, found;
	if (strncmp(console_path, PORT_PACKS_PLACE, place) != 0)
		return 0;
	pthread_mutex_lock(&port_packs_lock);
	searched = port_packs != NULL;
	pthread_mutex_unlock(&port_packs_lock);
	/* the start asks for the pack of a kept copy before the game has searched (port_copies_compare, map_copies.c) */
	if (!searched)
		port_packs_search(ASKED_BY_START);
	console_path += place;
	*rest = console_path + strcspn(console_path, "\\");
	pthread_mutex_lock(&port_packs_lock);
	if (port_packs)
		named = port_package_named(port_packs, console_path, (size_t)(*rest - console_path));
	found = named && named->patch[0];
	if (found)
		*package = *named;
	/* (a search may free the list's own record as soon as the lock is gone) */
	if (made)
		*made = found && named->made ? (unsigned char *)malloc(PATCH_BYTES) : NULL;
	if (made && *made)
		memcpy(*made, named->made, PATCH_BYTES);
	pthread_mutex_unlock(&port_packs_lock);
	return found;
}

static int port_is_patch(const char *rest)
{
	return strcasecmp(rest, "\\" PORT_PATCH_NAME) == 0;
}

size_t port_map_pack_path(const char *console_path, char *host_path, size_t size)
{
	struct port_package package;
	const char *rest, *source_path = package.folder;
	if (!port_package_behind(console_path, &package, &rest, NULL))
		return 0;
	if (port_is_patch(rest))
	{
		source_path = package.patch;
		rest += strlen(rest);
	}
	return snprintf(host_path, size, "%s", source_path) < (int)size ? (size_t)(rest - console_path) : 0;
}

long port_map_pack_start(const char *console_path)
{
	struct port_package package;
	const char *rest;
	return port_package_behind(console_path, &package, &rest, NULL) && port_is_patch(rest) ? package.start : 0;
}

unsigned char *port_map_pack_made(const char *console_path, size_t *size)
{
	struct port_package package;
	unsigned char *made = NULL;
	const char *rest;
	*size = 0;
	if (!port_package_behind(console_path, &package, &rest, &made) || !made)
		return NULL;
	if (port_is_patch(rest))
	{
		*size = PATCH_BYTES;
		return made;
	}
	free(made);
	return NULL;
}

/* During the startup check of the player's files, report the packs
   just after port_drives_check in drives.c (priority 205). */
#define PORT_PACK_CHECK_PRIORITY 206
static void __attribute__((constructor(PORT_PACK_CHECK_PRIORITY))) port_packs_check(void)
{
	const int saved = errno;
	if (port_setting("HALO2_PORT_DATA_CHECK"))
		port_packs_search(ASKED_BY_CHECK);
	errno = saved;
}

/* ---- the game's calls ---- */

/* a search the game has begun: the place of the next package in the list */
struct port_content_search
{
	int next;
};

/* the next package of a search; 0 at the end. content_find_first copies the display name, which the game shows
   nowhere. It holds up to 127 bytes of the folder's name, each in a separate wide character.
   (A folder that HALO2_PORT_CONTENT names can be a pack itself, and have no slash in its name) */
static int port_content_next(struct port_content_search *search, XCONTENT_FIND_DATA *data)
{
	int found;
	pthread_mutex_lock(&port_packs_lock);
	found = port_packs && search->next < port_packs->count;
	if (found)
	{
		const struct port_package *package = &port_packs->packages[search->next++];
		const char *const slash = strrchr(package->folder, '/'), *const shown = slash ? slash + 1 : package->folder;
		size_t i;
		memset(data, 0, sizeof(*data));
		/* The directory has no trailing backslash because level_apply_map_package adds its own. */
		snprintf(data->szContentDirectory, sizeof(data->szContentDirectory), PORT_PACKS_PLACE "%s", package->name);
		for (i = 0; shown[i] && i + 1 < MAX_CONTENT_DISPLAY_NAME; i++)
			data->szDisplayName[i] = (unsigned char)shown[i];
	}
	pthread_mutex_unlock(&port_packs_lock);
	return found;
}

/* Starts a new search, fills DATA with the first package and returns a
   search handle. Returns INVALID_HANDLE_VALUE on failure.
   The game asks for t: alone and passes 0 as flags.
   An empty search must give ERROR_FILE_NOT_FOUND. The next call after
   the last package must give ERROR_NO_MORE_FILES. content_find_first and
   content_find_next (src/network/online/online_content.cpp) treat any other error as a
   failed read, and the main menu reports it. */
PORT_EXPORT(XFindFirstContent, "_XFindFirstContent@12");
HANDLE WINAPI port_XFindFirstContent(const char *root, DWORD flags, XCONTENT_FIND_DATA *data)
{
	struct port_content_search *search;
	HANDLE handle;
	(void)flags;
	if (!root || port_path_drive(root) != 't')
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	port_packs_search(ASKED_BY_GAME);
	search = (struct port_content_search *)calloc(1, sizeof(*search));
	if (!search || !port_content_next(search, data))
	{
		free(search);
		port_set_error(ERROR_FILE_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	handle = port_handle_new(PORT_HANDLE_CONTENT_FIND, search, free);
	if (!handle)
	{
		free(search);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(XFindNextContent, "_XFindNextContent@8");
BOOL WINAPI port_XFindNextContent(HANDLE handle, XCONTENT_FIND_DATA *data)
{
	struct port_content_search *search = (struct port_content_search *)port_handle_hold(handle, PORT_HANDLE_CONTENT_FIND);
	BOOL more;
	if (!search)
		return FALSE;
	more = port_content_next(search, data);
	port_handle_drop(handle);
	if (!more)
		port_set_error(ERROR_NO_MORE_FILES);
	return more;
}
