/* port/link/first_start.c: finds the player's own copy of the game, and asks
   for it when it is not known.

   The program holds nothing of the game's data. A player who starts it for
   the first time has a disc image or a folder with the disc's files, and has
   not told the program where. A player's start (runtime/launch_windows.c,
   play.sh) therefore has HALO2_PORT_DRIVE_D set to a word in the place of a
   copy:

   - "ask": the copy of last time, which data-folder.txt beside the saves
     names; without one, or when it is gone, the player is asked;
   - "ask:NAME": NAME first, a name the player gives or the program's own
     folder when it contains maps; when it is of no use the player is told
     why, and asked.

   Start at first_start. It calls start_with_question for "ask" and
   "ask:NAME". For a plain file name it calls start_with_file, which uses
   the file without asking or saving the choice for next time. If that name
   is an image whose files an earlier start has copied, and
   HALO2_PORT_COPY_IMAGE is on, start_with_copied plays from the copy
   (is_copied_before), even when the image is gone. copied-from.txt beside
   the copied files says which image they are from. A plain folder name or
   no setting leaves the drive unchanged.

   The player chooses a disc image or default.xbe in the folder that holds the
   disc's files (ask_player.c). For an image, port_disc_image_check first
   checks the files and reports any problem. Then the game plays from the
   image where it lies (port/runtime/disc_files.c), or its files are copied:
   the maps folder, the films folder if present and the executable
   (copy_image). HALO2_PORT_COPY_IMAGE says which; without it a player who
   has just chosen the image is asked. The files go to the folder d beside
   the saves, or to "game files" beside the program if the player who is
   asked wants them there (where_to_copy). While they are copied a note,
   copy-begun.txt, lies beside them.

   Both paths set HALO2_PORT_DRIVE_D to the folder or the image for this run.
   Only start_with_question remembers it in data-folder.txt for the next
   start: its name, and for an image in a second line what tells it from
   another one. If the player gives up, the program ends with
   PORT_NO_COPY_STATUS.

   On Windows the saves of the first test build lie in a folder "drives" beside
   its start file. A player who unpacks a newer version somewhere near it
   finds them: with no saves of their own yet, the newest among the first
   such folders found are copied (bring_saves).

   A constructor. Its number puts it after the runtime's own start (101) and
   before the look at the drives (205) and the map packs (206). */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#endif

#include "../runtime/game_files.h"
#include "../runtime/host_player.h"
#include "../runtime/host_settings.h"
#include "ask_player.h"
#include "disc_copy.h"

/* the program's status when no copy of the game was given */
#define PORT_NO_COPY_STATUS 6

#define DATA_SETTING "HALO2_PORT_DRIVE_D"
#define COPY_SETTING "HALO2_PORT_COPY_IMAGE"
#define ASK "ask"
#define SPEAKER "port link: "
#define COPY_SPEAKER "port link: disc image: "
#define BEGUN "In %s are files of a copy that was begun earlier."
#define GB(bytes) ((double)(bytes) / 1e9)
#define REMEMBERED "data-folder.txt" /* the player's choice, beside the saves */
#define COPIED_FROM "copied-from.txt" /* beside an image's files: the image whose files are all there */

enum
{
	NAME = 4096,
	TEXT = 3 * NAME,
	STEP = 5 /* a line for so many hundredths of the copy */
};

/* port/runtime/paths.c: the folder of the saves, and the one the program is in */
int port_root_folder(char *folder, size_t size);
int port_host_program_folder(char *folder, size_t size);

static char root[NAME], disc_folder[NAME + 8]; /* the saves' folder, and the one in it for a copied image */
static char beside_folder[NAME + 16]; /* the one beside the program for it; empty where it is no choice (find_beside_folder) */

/* a player's copy of the game: a folder, or an image to play from */
struct game_copy
{
	char name[NAME];
	char mark[64]; /* what tells an image from another one (mark_image); "" for a folder */
};

/* ---- names ---- */

#ifdef _WIN32
#define SEPARATORS "/\\"
#define SEPARATOR "\\" /* (the player may paste a name into the file manager) */
#else
#define SEPARATORS "/"
#define SEPARATOR "/"
#endif

static int is_folder(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

static int is_file(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 && S_ISREG(status.st_mode);
}

/* the last part of a name: a file's name without its folder */
static const char *last_name(const char *path)
{
	const char *last = path + strlen(path);
	while (last > path && !strchr(SEPARATORS, last[-1]))
		last--;
	return last;
}

/* Cuts the separators at a folder's end off, but for the one of a disk ("C:\", "/"). With two in a row before the next
   name, a network share's own folder ("\\server\share\") may not be found. */
static void cut_separators(char *path)
{
	size_t length = strlen(path);
	while (length > 1 && strchr(SEPARATORS, path[length - 1]) && path[length - 2] != ':')
		length--;
	path[length] = 0;
}

/* cuts a name's last part off: what is left is the folder it is in */
static void cut_last(char *path)
{
	size_t length = strlen(path);
	while (length > 1 && strchr(SEPARATORS, path[length - 1]))
		length--;
	while (length && !strchr(SEPARATORS, path[length - 1]))
		length--;
	path[length] = 0;
	cut_separators(path);
	if (!length)
		strcpy(path, ".");
}

/* whether a folder has a folder of this name, letters' case aside */
static int has_folder(const char *folder, const char *name)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int found = 0;
	char path[NAME];
	while (directory && !found && (entry = readdir(directory)) != NULL)
		if (strcasecmp(entry->d_name, name) == 0)
		{
			snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
			found = is_folder(path);
		}
	if (directory)
		closedir(directory);
	return found;
}

/* Returns 1 if path contains a maps folder or its last component is
   named maps. In the second case, replaces path with its parent.
   Both tests ignore case. Returns 0 and leaves path unchanged otherwise. */
static int is_copy(char *path)
{
	if (has_folder(path, "maps"))
		return 1;
	/* the maps folder itself: its name says so, not another folder's beside it */
	if (strcasecmp(last_name(path), "maps") != 0)
		return 0;
	cut_last(path);
	return 1;
}

/* ---- the copy of last time ---- */

/* what tells an image from another one: its length and the sum of its lists of files */
static void mark_image(const struct port_disc_image *image, char *mark, size_t size)
{
	snprintf(mark, size, "image %lld %llx", image->length, image->list_sum);
}

/* Reads a note from a file in a folder. The first line is the name of a folder or an image, the second an image's mark. The
   notes are data-folder.txt (REMEMBERED) and copied-from.txt (COPIED_FROM). Returns true if the file has a name. */
static int read_note(const char *folder, const char *file, struct game_copy *copy)
{
	char path[NAME + 32], text[NAME + 80], *end;
	long got;
	int fd;
	snprintf(path, sizeof(path), "%s/%s", folder, file);
	fd = open(path, O_RDONLY);
	if (fd < 0)
		return 0;
	got = (long)read(fd, text, sizeof(text) - 1);
	close(fd);
	text[got > 0 ? got : 0] = 0;
	end = text + strcspn(text, "\r\n");
	snprintf(copy->mark, sizeof(copy->mark), "%s", end + strspn(end, "\r\n"));
	copy->mark[strcspn(copy->mark, "\r\n")] = 0;
	*end = 0;
	return snprintf(copy->name, sizeof(copy->name), "%s", text) > 0;
}

/* Writes a note that read_note can read. The folder has to be there. Says nothing if the note cannot be written.
   Writes a temporary file first so a full disk leaves the old note intact. */
static void write_note(const char *folder, const char *file, const struct game_copy *copy)
{
	char path[NAME + 32], part[NAME + 40], text[NAME + 80];
	int fd, good, length;
	snprintf(path, sizeof(path), "%s/%s", folder, file);
	snprintf(part, sizeof(part), "%s.part", path);
	length = snprintf(text, sizeof(text), *copy->mark ? "%s\n%s\n" : "%s\n", copy->name, copy->mark);
	fd = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd < 0)
		return;
	good = write(fd, text, (size_t)length) == length && port_disc_flushed(fd);
	if (close(fd) != 0 || !good || rename(part, path) != 0)
		unlink(part);
}

/* ---- taking what was given ---- */

static int last_reported_percent;

/* Report changes in percent and return 1 on cancellation. Round log entries down to a multiple of STEP. */
static int say_progress(void *user, long long done, long long all)
{
	int hundredths = all ? (int)(done * 100 / all) : 100;
	char line[64];
	(void)user;
	if (hundredths >= last_reported_percent + STEP)
	{
		last_reported_percent = hundredths - hundredths % STEP;
		snprintf(line, sizeof(line), "%d%% copied", last_reported_percent);
		port_host_player_note(COPY_SPEAKER, line);
	}
	return port_progress_say(hundredths);
}

/* Turns a name that starts from the current folder into a whole one, since the
   player may start the game somewhere else next time. */
#ifdef _WIN32
static void make_whole(char *name, size_t size)
{
	char whole[NAME];
	if (_fullpath(whole, name, sizeof(whole)) && strlen(whole) < size)
		strcpy(name, whole);
}
#else
static void make_whole(char *name, size_t size)
{
	char whole[NAME];
	if (*name != '/' && getcwd(whole, sizeof(whole)) && strlen(whole) + strlen(name) + 2 < sizeof(whole) &&
		strlen(whole) + strlen(name) + 2 < size)
	{
		strcat(strcat(whole, "/"), name);
		strcpy(name, whole);
	}
}
#endif

/* Use the chosen copy as drive D, making its name absolute when possible. The runtime looks for it in the environment. */
static void set_drive_d(struct game_copy *chosen)
{
	make_whole(chosen->name, sizeof(chosen->name));
	setenv(DATA_SETTING, chosen->name, 1);
}

/* Copies an image's files to a folder and reports progress.
   Sets copy->name to the folder. The note copy-begun.txt lies there until
   all files do. On success, records the source image in copied-from.txt if
   possible and returns 0.
   Returns -1 on failure or 1 if the player stops the copy.
   In either case, why gets a message for the player. */
static int copy_image(const struct port_disc_image *image, const char *name, const char *folder, struct game_copy *copy, char *why,
	size_t why_size)
{
	static char fault[PORT_DISC_WHY], text[2 * NAME + 512];
	static struct game_copy from;
	int answer;
	snprintf(copy->name, sizeof(copy->name), "%s", folder);
	snprintf(text, sizeof(text), "the game's files (%.1f GB) are copied from %s to %s. That is done once and takes some minutes; "
		"then the game starts, and the image is not needed any more.", GB(image->bytes), last_name(name), folder);
	port_host_player_note(COPY_SPEAKER, text);
	text[0] = 'T';
	snprintf(from.name, sizeof(from.name), "%s", name);
	mark_image(image, from.mark, sizeof(from.mark));
	port_disc_folders(copy->name);
	write_note(folder, PORT_COPY_BEGUN, &from);
	port_progress_begin(text);
	last_reported_percent = 0;
	answer = port_disc_image_copy(image, folder, say_progress, NULL, fault, sizeof(fault));
	port_progress_end();
	if (answer == 0)
	{
		port_host_player_note(COPY_SPEAKER, "all files are copied, and whole");
		write_note(folder, COPIED_FROM, &from);
		snprintf(text, sizeof(text), "%s/" PORT_COPY_BEGUN, folder);
		unlink(text);
	}
	else if (answer < 0)
		snprintf(why, why_size, "%s", fault);
	else
		snprintf(why, why_size, "The copy was stopped. Choose the same image again to go on with it.");
	return answer;
}

/* Has the game play from an image where it lies, and says so. */
static void play_from_image(const struct port_disc_image *image, const char *name, struct game_copy *copy)
{
	static char text[NAME + 256];
	size_t i;
	snprintf(copy->name, sizeof(copy->name), "%s", name);
	make_whole(copy->name, sizeof(copy->name));
	mark_image(image, copy->mark, sizeof(copy->mark));
	snprintf(text, sizeof(text), "the game plays straight from the image of your disc, which has to stay in its place: %s",
		copy->name);
	port_host_player_note(SPEAKER, text);
	for (i = 0; i < image->count && strncasecmp(image->files[i].name, "bink/", 5) != 0; i++)
		;
	if (i == image->count)
		port_host_player_note(SPEAKER, "the image of your disc has no films, and the game leaves them out.");
}

/* ---- where an image's files go ---- */

#ifdef _WIN32
/* whether a folder is the outer one or lies in it, letters' case aside */
static int is_inside(const char *folder, const char *outer)
{
	const size_t length = strlen(outer);
	return strncasecmp(folder, outer, length) == 0 && (!folder[length] || strchr(SEPARATORS, folder[length]));
}
#else
/* whether a folder is the outer one or lies in it. The folder's name has no links in it, as the program's own has none */
static int is_inside(const char *folder, const char *outer)
{
	char *whole = realpath(outer, NULL);
	const size_t length = whole ? strlen(whole) : 0;
	const int inside = length && strncmp(folder, whole, length) == 0 && (!folder[length] || folder[length] == '/');
	free(whole);
	return inside;
}
#endif

/* Finds the folder beside the program that the player can have an image's files copied to. There is none, and they go to the
   saves, where HALO2_PORT_ROOT names a folder for all (the start files set it for a folder "drives" too), where another
   launcher may replace the program's folder, and where that folder lies among the saves or takes no new folder. */
static void find_beside_folder(void)
{
	char program[NAME];
	*beside_folder = 0;
	if (port_setting("HALO2_PORT_ROOT") || getenv("RECOMPLAUNCHER") || port_host_program_folder(program, sizeof(program)) != 0 ||
		is_inside(program, root))
		return;
	snprintf(beside_folder, sizeof(beside_folder), "%s" SEPARATOR PORT_GAME_FILES, program);
	if (mkdir(beside_folder, 0777) == 0)
		rmdir(beside_folder);
	else if (!is_folder(beside_folder))
		*beside_folder = 0;
}

/* The free bytes on a folder's disk. The folder itself may not be there yet. A disk that does not say counts as full. */
static long long free_room(const char *folder)
{
	char path[sizeof(beside_folder)];
	struct statvfs room;
	snprintf(path, sizeof(path), "%s", folder);
	if (statvfs(path, &room) != 0)
		cut_last(path);
	return statvfs(path, &room) == 0 ? (long long)(room.f_bavail * room.f_frsize) : 0;
}

/* whether a folder's disk has room for an image's files. Those that an earlier copy left there in their length need none */
static int has_room(const struct port_disc_image *image, const char *folder)
{
	char path[sizeof(beside_folder) + PORT_DISC_NAME];
	long long missing = image->bytes;
	struct stat status;
	size_t i;
	for (i = 0; i < image->count; i++)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, image->files[i].name);
		if (stat(path, &status) == 0 && status.st_size == (long long)image->files[i].size)
			missing -= image->files[i].size;
	}
	return free_room(folder) >= missing;
}

/* The one place for an image's files, or NULL where the player has the choice. Where the other place has too little room,
   why_there gets a sentence that says so. */
static const char *only_place(const struct port_disc_image *image, char *why_there, size_t size)
{
	const char *full;
	int beside;
	*why_there = 0;
	if (!*beside_folder)
		return disc_folder;
	port_disc_folders(root);
	beside = has_room(image, beside_folder);
	if (beside == has_room(image, disc_folder))
		return NULL;
	full = beside ? disc_folder : beside_folder;
	snprintf(why_there, size, "The disk of %s has too little room for the game's files: %.1f GB are free.", full, GB(free_room(full)));
	return beside ? beside_folder : disc_folder;
}

/* Asks where an image's files go. Beside the program is the usual answer, but a copy that was broken off goes on where it is. */
static const char *ask_place(void)
{
	static char text[TEXT], begun[NAME + 128];
	const char *begun_in = has_folder(beside_folder, "maps") ? beside_folder : has_folder(disc_folder, "maps") ? disc_folder : NULL;
	const int usual = begun_in != disc_folder;
	const struct port_question question = {.text = text, .yes = "Beside the game", .no = "In my user's folder", .usual = usual,
		.word = usual ? "user" : "game", .prompt = usual ?
			"The word user for your user's folder, or nothing to put them beside the game" :
			"The word game to put them beside the game, or nothing for your user's folder"};
	*begun = 0;
	if (begun_in)
		snprintf(begun, sizeof(begun), BEGUN " What is there and whole is kept.\n\n", begun_in);
	snprintf(text, sizeof(text), "There are two places for the files.\n\n"
		"Beside the game, so that they come along when you move the game's folder to another disk or PC (%.1f GB are free):\n%s\n\n"
		"In your user's folder, where they stay when you delete the game's folder (%.1f GB are free):\n%s\n\n%s"
		"Put them beside the game? If not, they go into your user's folder.",
		GB(free_room(beside_folder)), beside_folder, GB(free_room(disc_folder)), disc_folder, begun);
	return port_ask_yes_or_no(&question) == 1 ? beside_folder : disc_folder;
}

/* Where an image's files are to be copied to, or NULL to play from the image: as the setting says, else as the player who has
   just chosen it does. */
static const char *where_to_copy(const struct port_disc_image *image, int chosen_now)
{
	static char text[TEXT], why_there[NAME + 128];
	const struct port_question question = {.text = text, .yes = "Copy the files", .no = "Play from the image", .word = "copy",
		.prompt = "The word copy to copy the files, or nothing to play from the image"};
	const char *place;
	if (port_setting(COPY_SETTING))
		return port_setting_on(COPY_SETTING) ? disc_folder : NULL;
	if (!chosen_now)
		return NULL;
	place = only_place(image, why_there, sizeof(why_there));
	snprintf(text, sizeof(text), "The game can play straight from this image. Then the image has to stay in its place.\n\n"
		"Or its files are copied to this device once: that takes %.1f GB and some minutes, and you can delete the image after it. "
		"That is the better way when the image lies on a slow drive, or on one that you unplug. %s%s%s%s\n\n"
		"Copy the files?", GB(image->bytes), place ? "They go to\n" : "Where to is the next question.", place ? place : "",
		*why_there ? "\n" : "", why_there);
	if (port_ask_yes_or_no(&question) != 1)
		return NULL;
	if (*why_there)
		port_host_player_note(COPY_SPEAKER, why_there);
	return place ? place : ask_place();
}

/* ---- what the player gave ---- */

/* Finds what a name gives the game: a folder that holds the disc's files, a
   file in it, or a disc image, which is checked, and copied where that is
   wanted. chosen_now: the player has just picked it, and can be asked.
   For a file, store its kind in file_kind if requested, even on failure.
   Returns 0 with the copy, -1 with the problem in why, or 1 if the player
   stops the copy. */
static int take(const char *name, int chosen_now, struct game_copy *copy, char *why, size_t why_size, enum port_disc_kind *file_kind)
{
	static char fault[PORT_DISC_WHY];
	struct port_disc_image image;
	enum port_disc_kind kind;
	const char *folder;
	int answer = 0;
	memset(copy, 0, sizeof(*copy));
	snprintf(copy->name, sizeof(copy->name), "%s", name);
	if (is_folder(name))
	{
		cut_separators(copy->name);
		if (is_copy(copy->name))
			return 0;
		snprintf(why, why_size, "There is no maps folder in %s.", name);
		return -1;
	}
	kind = port_disc_image_open(&image, name, fault, sizeof(fault));
	if (file_kind)
		*file_kind = kind;
	if (kind == PORT_DISC_BAD)
	{
		snprintf(why, why_size, "%s", fault);
		return -1;
	}
	if (kind == PORT_DISC_NOT)
	{
		/* default.xbe, or another file of the copy's folder */
		cut_last(copy->name);
		if (is_copy(copy->name))
			return 0;
		snprintf(why, why_size, "%s And there is no maps folder beside it.", fault);
		return -1;
	}
	if (port_disc_image_check(&image, fault, sizeof(fault)) != 0)
	{
		snprintf(why, why_size, "%s cannot be used: %s", last_name(name), fault);
		answer = -1;
	}
	else if ((folder = where_to_copy(&image, chosen_now)) != NULL)
		answer = copy_image(&image, name, folder, copy, why, why_size);
	else
		play_from_image(&image, name, copy);
	port_disc_image_close(&image);
	return answer;
}

/* ---- the saves of an older version (Windows) ---- */

#ifdef _WIN32

/* a file or a folder with all but the saves lock in it; 0 when it is copied */
static int copy_tree(const char *from, const char *to)
{
	static char block[65536];
	DIR *directory;
	struct dirent *entry;
	int in, out, failed = 0;
	long got;
	if (is_folder(from))
	{
		if ((mkdir(to, 0777) != 0 && !is_folder(to)) || (directory = opendir(from)) == NULL)
			return -1;
		while (!failed && (entry = readdir(directory)) != NULL)
		{
			char *names;
			size_t suffix_size = strlen(entry->d_name) + 2; /* slash, name and terminating zero */
			size_t from_size = strlen(from) + suffix_size;
			size_t to_size = strlen(to) + suffix_size;
			/* the lock a running game has there is its own */
			if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0 || strcasecmp(entry->d_name, "port~saves.lock") == 0)
				continue;
			names = malloc(from_size + to_size);
			if (!names)
				failed = 1;
			else
			{
				snprintf(names, from_size, "%s/%s", from, entry->d_name);
				snprintf(names + from_size, to_size, "%s/%s", to, entry->d_name);
				failed = copy_tree(names, names + from_size) != 0;
			}
			free(names);
		}
		closedir(directory);
		return failed ? -1 : 0;
	}
	in = open(from, O_RDONLY);
	if (in < 0)
		return -1;
	out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	while (out >= 0 && !failed && (got = (long)read(in, block, sizeof(block))) != 0)
		failed = got < 0 || write(out, block, (size_t)got) != got;
	close(in);
	/* (on the disk before the folder has its name: that says it is whole) */
	failed = failed || (out >= 0 && !port_disc_flushed(out));
	if (out < 0 || close(out) != 0 || failed)
		return -1;
	return 0;
}

/* Searches up to depth levels below folder for an older installation
   with play.cmd and drives/u. If a u folder has a modification time
   later than *newest, stores its drives path in found and its time in
   *newest. Examines at most 1000 entries in each folder. */
static void find_saves(const char *folder, int depth, char *found, size_t size, long long *newest)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	enum { SUFFIX_ROOM = 16 }; /* room for "/drives/u" or "/play.cmd" and the terminating zero */
	int count = 0;
	while (directory && (entry = readdir(directory)) != NULL && count++ < 1000)
	{
		char path[NAME];
		struct stat status;
		size_t length;
		if (entry->d_name[0] == '.')
			continue;
		length = (size_t)snprintf(path, sizeof(path) - SUFFIX_ROOM, "%s/%s", folder, entry->d_name);
		if (length >= sizeof(path) - SUFFIX_ROOM || !is_folder(path))
			continue;
		strcpy(path + length, "/drives/u");
		if (stat(path, &status) == 0 && S_ISDIR(status.st_mode))
		{
			strcpy(path + length, "/play.cmd");
			if (is_file(path) && (long long)status.st_mtim.tv_sec > *newest)
			{
				*newest = status.st_mtim.tv_sec;
				path[length] = 0;
				snprintf(found, size, "%s/drives", path);
			}
		}
		path[length] = 0;
		if (depth > 1)
			find_saves(path, depth - 1, found, size, newest);
	}
	if (directory)
		closedir(directory);
}

/* the file the runtime keeps among the saves for a full disk (port/runtime/save_full_disk.c) */
#define KEPT_ROOM "port~saves.room"

/* whether a folder has more in it than the runtime makes at a start without
   saves; one that cannot be looked at may have */
static int has_saves(const char *folder)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int more = 0;
	if (!directory)
		return 1;
	while (!more && (entry = readdir(directory)) != NULL)
		more = strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0 && strcmp(entry->d_name, KEPT_ROOM) != 0;
	closedir(directory);
	return more;
}

/* The copied saves get their folder's name: 0, or -1. Windows renames no
   folder while another program has one of its files open, and a virus scanner
   opens new files. So it is tried for some seconds. */
static int put_in_place(const char *part, const char *to)
{
	enum { RENAME_DELAY_NS = 50000000, RENAME_RETRIES = 40 };
	const struct timespec moment = {0, RENAME_DELAY_NS};
	char room[NAME + 48];
	int tries;
	snprintf(room, sizeof(room), "%s/" KEPT_ROOM, to);
	unlink(room);
	rmdir(to);
	for (tries = 0; rename(part, to) != 0; tries++)
	{
		if ((errno != EACCES && errno != EBUSY) || tries == RENAME_RETRIES)
			return -1;
		nanosleep(&moment, NULL);
	}
	return 0;
}

/* Copies an older version's saves if the player has none here yet.
   Drive u holds the saves. It is copied last, into u.part, which gets
   the name u only when the copy is complete. If u already exists, the
   next start retries only if u.part is still there and u has no saves
   of its own. Drive z is skipped. The game rebuilds its map cache,
   but the old preferences on z are not copied. */
static void bring_saves(void)
{
	char near[NAME], found[NAME] = "", from[NAME + 8], to[NAME + 16], part[NAME + 16], text[2 * NAME + 256];
	const char *setting = getenv("HALO2_PORT_ROOT");
	long long newest = -1;
	char letter;
	int level, failed = 0;
	if (setting && *setting)
		return;
	snprintf(to, sizeof(to), "%s/u", root);
	snprintf(part, sizeof(part), "%s/u.part", root);
	if (is_folder(to) && (!is_folder(part) || has_saves(to)))
		return;
	if (port_host_program_folder(near, sizeof(near)) != 0)
		return;
	/* unpacked beside the old one, or each in a folder of its own */
	for (level = 0; level < 2 && newest < 0; level++)
	{
		cut_last(near);
		if (strlen(near) <= 3)
			return; /* a whole disk is not searched */
		find_saves(near, 2, found, sizeof(found), &newest);
	}
	if (newest < 0)
		return;
	port_disc_folders(part);
	for (letter = 'a'; letter <= 'y' && !failed; letter++)
	{
		snprintf(from, sizeof(from), "%s/%c", found, letter);
		if (letter == 'd' || letter == 'u' || !is_folder(from))
			continue;
		snprintf(to, sizeof(to), "%s/%c", root, letter);
		failed = copy_tree(from, to) != 0;
	}
	snprintf(from, sizeof(from), "%s/u", found);
	snprintf(to, sizeof(to), "%s/u", root);
	failed = failed || copy_tree(from, part) != 0 || put_in_place(part, to) != 0;
	if (failed)
		snprintf(text, sizeof(text), "the saved games of the older version in %s could not be copied to %s. The game starts without them; "
			"they are still where they were. To have them copied after all, end the game before you make a new profile, and start it again.",
			found, root);
	else
		snprintf(text, sizeof(text), "the saved games of the older version in %s are copied to %s, where every newer version finds them. "
			"The old folder is not needed any more.", found, root);
	(failed ? port_host_player_say : port_host_player_note)(SPEAKER, text);
}

#else
static void bring_saves(void) {}
#endif

/* ---- the start ---- */

#ifdef _WIN32
static void end_without_copy(void) { exit(PORT_NO_COPY_STATUS); }

static void set_disc_folder(void)
{
	/* The player may paste this name into the file manager. */
	for (char *mark = root; (mark = strchr(mark, '/')) != NULL;)
		*mark = '\\';
	snprintf(disc_folder, sizeof(disc_folder), "%s\\d", root);
}
#else
static void end_without_copy(void) { _exit(PORT_NO_COPY_STATUS); }

static void set_disc_folder(void)
{
	snprintf(disc_folder, sizeof(disc_folder), "%s/d", root);
}
#endif

static void no_copy(const char *text)
{
	if (text)
		port_host_player_say(SPEAKER, text);
	else
		port_host_player_note(SPEAKER, "no copy of the game was given, so the game has not started. Start it again to be asked again.");
	fflush(NULL);
	end_without_copy();
}

#define NEEDS "The game needs the files of your own copy of Halo 2 for the Xbox. They are not part of this program."
#define CHOOSE "Choose one of these:\n" \
	"- the image of your disc, a file whose name mostly ends in .iso. The game plays from it where it lies, or its files are " \
	"copied once (about 4.5 GB)\n   to %s%s%s\n" \
	"- the file default.xbe, in the folder that holds your disc's files: the folder maps, and the folder bink with the films. That folder is " \
	"then used as it is."

/* the player's copy, and that of last time; why there is no copy yet, for the
   player; room for a longer text */
static struct game_copy copy, last;
static char why[NAME + PORT_DISC_WHY], text[TEXT];

/* Builds the paths for the save folder (root) and the extracted game
   files (disc_folder). Returns 0 on success or -1 if the runtime cannot
   supply the save path. Neither folder needs to exist yet. */
static int find_places(void)
{
	if (port_root_folder(root, sizeof(root)) != 0)
		return -1;
	set_disc_folder();
	return 0;
}

/* Opens the remembered image at its saved path and checks its length
   and file list sum against the saved mark. If they match, the game
   uses the image directly unless the copy setting requests extraction.
   Returns 0 with the choice in copy, -1 on failure or 1 if the player
   stops the copy. Both nonzero results put a message in why. */
static int take_remembered_image(void)
{
	static char fault[PORT_DISC_WHY];
	struct port_disc_image image;
	char mark[sizeof(last.mark)];
	const enum port_disc_kind kind = port_disc_image_open(&image, last.name, fault, sizeof(fault));
	int answer = -1;
	if (kind != PORT_DISC_IS)
	{
		snprintf(why, sizeof(why), "The image of your disc is not what or where it was last time. %s If it is on a drive that is not "
			"connected, end the game, connect the drive and start again. If you moved the image, choose it again.", fault);
		return -1;
	}
	mark_image(&image, mark, sizeof(mark));
	if (strcmp(mark, last.mark) != 0)
		snprintf(why, sizeof(why), "%s is another image than last time. Choose it again to play from this one, or choose the right "
			"one.", last.name);
	else if (port_setting_on(COPY_SETTING))
		answer = copy_image(&image, last.name, disc_folder, &copy, why, sizeof(why));
	else
	{
		play_from_image(&image, last.name, &copy);
		answer = 0;
	}
	port_disc_image_close(&image);
	return answer;
}

/* Tries the player's saved choice. A mark identifies an image.
   For a folder, checks for a maps subfolder. If there is none but
   the path itself ends in a component named maps, it accepts the
   parent folder without checking that the path exists.
   Returns 0 with the choice in copy, -1 on failure or 1 if the player
   stops copying an image. Both nonzero results put a message in why. */
static int take_remembered(void)
{
	if (*last.mark)
		return take_remembered_image();
	copy = last;
	if (is_copy(copy.name))
		return 0;
	snprintf(why, sizeof(why), "Your copy of the game is not where it was last time: there is no maps folder in %s now. If it is on a disk "
		"that is not connected, end the game, connect the disk and start again.", last.name);
	return -1;
}

/* why the player is asked at a first start */
static void say_first(void)
{
	const char *begun = has_folder(beside_folder, "maps") ? beside_folder : disc_folder;
	if (has_folder(begun, "maps"))
		snprintf(why, sizeof(why), BEGUN " Choose the same disc image again, and what is there and whole is kept.", begun);
	else
		strcpy(why, NEEDS);
}

/* Asks until the player gives a copy that can be used, or ends the program. why is empty at a first start. */
static void ask_for_copy(void)
{
	static char given[NAME];
	int answer = -1;
	find_beside_folder();
	if (!*why)
		say_first();
	while (answer != 0)
	{
		snprintf(text, sizeof(text), "%s\n\n" CHOOSE, why, *beside_folder ? beside_folder : disc_folder,
			*beside_folder ? "\n   or " : "", *beside_folder ? disc_folder : "");
		switch (port_ask_for_copy(text, given, sizeof(given)))
		{
		case PORT_ANSWER_NAME:
			answer = take(given, 1, &copy, why, sizeof(why), NULL);
			break;
		case PORT_ANSWER_END:
			no_copy(NULL);
			break;
		case PORT_ANSWER_NO_WAY:
			snprintf(text, sizeof(text), "%s Put the name of your disc image or game folder after the start file's name. "
				"The image usually ends in .iso. The game folder contains the maps folder. "
				"The game remembers your choice.", why);
			no_copy(text);
		}
	}
}

/* the plain name of a file: the game plays from an image or copies its
   files if the setting requests it. Another file can name the copy's
   folder. A bad image ends the program. */
static void start_with_file(const char *name)
{
	enum port_disc_kind kind = PORT_DISC_BAD;
	if (find_places() != 0)
		return;
	if (take(name, 0, &copy, why, sizeof(why), &kind) != 0)
	{
		if (kind == PORT_DISC_NOT)
			return;
		no_copy(why);
	}
	set_drive_d(&copy);
}

/* Finds the player's copy of the game and remembers it for the next start.
   Tries the name after "ask:" or, with no name, the remembered one before asking the player.
   Giving up ends the program. */
static void start_with_question(const char *name)
{
	static char given[NAME];
	int answer = -1;
	if (find_places() != 0)
		return;
	bring_saves();
	snprintf(given, sizeof(given), "%s", name);
	/* a start file's name is exact; one typed by hand may have marks around it */
	if (!is_folder(given) && !is_file(given))
		port_bare_name(given);
	if (*given)
		answer = take(given, 0, &copy, why, sizeof(why), NULL);
	else if (read_note(root, REMEMBERED, &last))
		answer = take_remembered();
	if (answer != 0)
		ask_for_copy();
	set_drive_d(&copy);
	if (strcmp(copy.name, last.name) != 0 || strcmp(copy.mark, last.mark) != 0)
	{
		port_disc_folders(root);
		write_note(root, REMEMBERED, &copy);
	}
}

/* Whether the setting names an image to copy whose files were all copied at an earlier start. The image may be gone since
   then, as the player read that it is not needed any more. One that is there has to be the same. */
static int is_copied_before(const char *name)
{
	static char fault[PORT_DISC_WHY];
	static struct game_copy from;
	struct port_disc_image image;
	char mark[sizeof(from.mark)];
	if (!port_setting_on(COPY_SETTING) || is_folder(name) || find_places() != 0 || !read_note(disc_folder, COPIED_FROM, &from) ||
		strcmp(from.name, name) != 0 || !has_folder(disc_folder, "maps"))
		return 0;
	if (port_disc_image_open(&image, name, fault, sizeof(fault)) != PORT_DISC_IS)
		return !is_file(name);
	mark_image(&image, mark, sizeof(mark));
	port_disc_image_close(&image);
	return strcmp(mark, from.mark) == 0;
}

/* Has the game play from the files that were copied at an earlier start. Call is_copied_before first: it finds disc_folder. */
static void start_with_copied(void)
{
	snprintf(copy.name, sizeof(copy.name), "%s", disc_folder);
	set_drive_d(&copy);
}

static void __attribute__((constructor(150))) first_start(void)
{
	static const char ask_first[] = ASK ":";
	const char *setting = getenv(DATA_SETTING);
	int saved = errno;
	if (!setting)
		return;
	if (strcmp(setting, ASK) == 0)
		start_with_question("");
	else if (strncmp(setting, ask_first, sizeof(ask_first) - 1) == 0)
		start_with_question(setting + sizeof(ask_first) - 1);
	else if (is_copied_before(setting))
		start_with_copied();
	else if (is_file(setting))
		start_with_file(setting);
	errno = saved;
}
