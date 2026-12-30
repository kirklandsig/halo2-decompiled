/* port/runtime/windows/pc_check_game.c: the parts of check-pc.exe on the game: whether its program is whole and starts, how
   the last game went by the words of its log, and the player's copy of its files with the map packs and the films.

   Start at the four parts, each of which pc_check.c runs in a process of its own: part_program, part_start, part_last and
   part_data. A part tells what it finds with result (pc_check_base.c). part_start and part_data start the game's program
   for its own look at the player's files, after which it ends (start_image).

   In find_image, start_image and IMAGE_STARTS an image is the game's program. In take_image and in the words for the
   player it is the image of a disc. */

#include "pc_check.h"
#include "../disc_files.h"
#include "../disc_image.h"
#include "log_words.h"
#include "new_process.h"
#include "report.h"

/* ---- the game's program ---- */

/* whether Windows has marked a file as downloaded: the mark is a second stream
   of the file with this name */
static int marked_as_downloaded(const char *path)
{
	char stream[PATH_ROOM + 32];
	port_wide wide[PORT_HOST_WIDE_SIZE];
	snprintf(stream, sizeof(stream), "%s:Zone.Identifier", path);
	if (port_host_wide_name(stream, wide, PORT_HOST_WIDE_SIZE) != 0)
		return 0;
	return GetFileAttributesW(wide) != NOT_THERE;
}

/* 1 when a file can be opened and begins as a Windows program does, else
   0 with errno (0: it can be opened) */
static int looks_whole(const char *image)
{
	unsigned char start[2] = {0, 0};
	int file = open(image, O_RDONLY), good;
	if (file < 0)
		return 0;
	good = read(file, start, 2) == 2 && start[0] == 'M' && start[1] == 'Z';
	close(file);
	errno = 0;
	return good;
}

void part_program(void)
{
	char own[PATH_ROOM], path[PATH_ROOM + 300], image[PATH_ROOM + 300], build[PORT_BUILD_NAME_SIZE], start_build[PORT_BUILD_NAME_SIZE];
	if (port_host_program_inside(L"TEMP"))
	{
		/* a program opened inside a ZIP file runs from there, alone */
		result(FAILED, "This program runs from Windows's temporary folder, as one opened inside a ZIP file does. Unpack the "
			"whole ZIP file into a folder of your own first, and start check-pc.exe there.");
		return;
	}
	if (find_image(image, sizeof(image)) < 0 || port_host_program_folder(own, sizeof(own)) != 0)
	{
		result(FAILED, "This program's own folder cannot be listed (error %d). "
			"Copy the game's folder to a place of your own, such as Documents.", errno);
		return;
	}
	snprintf(path, sizeof(path), "%s\\play.cmd", own);
	if (!*image && !is_file(path))
	{
		result(NOT_CHECKED, "The game's program is not beside this one, so nothing was said of it. Put this file into the "
			"game's folder, beside halo2-port.exe.");
		return;
	}
	if (!*image)
	{
		result(FAILED, "play.cmd is here and the game's program, halo2-port.exe, is not: a virus scanner may have taken it away. Look at 31 in "
			"by-hand.txt, which says what to compare before you take the file back.");
		return;
	}
	if (!looks_whole(image))
	{
		result(FAILED, "The game's program cannot be opened (error %d): a virus scanner may hold it back (31 in by-hand.txt), or its "
			"copy is cut short.", errno);
		return;
	}
	if (marked_as_downloaded(image))
		result(TO_KNOW, "Windows has marked the game's program as downloaded, and may ask before its first start: choose "
			"\"More info\", then \"Run anyway\".");
	else
		result(PASSED, "The game's program is here and can be opened.");
	port_build_named(image, build);
	port_build_named(path, start_build);
	if (*start_build && strcmp(build, start_build) != 0)
		result(FAILED, "The game's program is not the one of %s, which play.cmd here belongs to%s%s. One of the two stayed from another "
			"version, or a virus scanner took the new one away while the files were unpacked (31 in by-hand.txt). Unpack the whole ZIP "
			"file into a new folder and start the game there.", start_build, *build ? ": it is of " : "", build);
	else if (*build)
		result(PASSED, "This is %s%s.", build, *start_build ? ": the program and play.cmd are of one build" : "");
}

/* the status with which the game's program ends at its start where it cannot use what it was given as the player's copy
   (PORT_NO_COPY_STATUS, port/link/first_start.c) */
#define ENDED_WITHOUT_COPY 6
/* and the one with which it ends itself when the seconds of HALO2_PORT_WINDOWS_SECONDS are over. A look at the player's
   files gets LOOK_SECONDS of them (look_begins) */
#define ENDED_AT_LIMIT 5
#define LOOK_SECONDS 20

/* Windows's reasons not to start a program, by Windows's own names, and the status of one that lacks a library */
enum
{
	ERROR_VIRUS_INFECTED = 225,
	ERROR_VIRUS_DELETED = 226,
	ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION = 4551,
	ERROR_ACCESS_DISABLED_BY_POLICY = 1260,
	ERROR_ACCESS_DISABLED_NO_SAFER_UI_BY_POLICY = 786,
	ERROR_BAD_FORMAT = 11,
	ERROR_BAD_EXE_FORMAT = 193,
	ERROR_EXE_MACHINE_TYPE_MISMATCH = 216
};
#define STATUS_DLL_NOT_FOUND 0xc0000135ul

#define IMAGE_STARTS 3
#define IMAGE_SECONDS 25
#define NOT_ENDED (-1)

/* Starts the game's program once and waits for its end, IMAGE_SECONDS at most.
   Returns 0 with its status and how many milliseconds it took, Windows's error
   when it would not start it, errno's number when the path cannot be given to
   Windows, or NOT_ENDED when its time was over and it was ended.
   What it writes on its standard error goes into SAID, or nowhere when SAID is
   NULL: it may name folders. SAID is read after the program's end, so what it
   writes has to fit the pipe, 64 KB: with more it waits until its time is over */
static long start_image(const char *image, unsigned long *status, long *took, char *said, size_t room)
{
	static port_wide program[PORT_HOST_WIDE_SIZE], line[PORT_HOST_WIDE_SIZE + 3];
	struct port_start_up start;
	struct port_process process;
	struct timespec began;
	size_t length = 0;
	long answer = NOT_ENDED;
	int nowhere, ends[2] = {-1, -1};
	if (said)
		said[0] = 0;
	if (port_host_wide_name(image, program, PORT_HOST_WIDE_SIZE) != 0)
		return errno;
	line[0] = '"';
	for (; program[length]; length++)
		line[length + 1] = program[length];
	line[length + 1] = '"';
	line[length + 2] = 0;
	nowhere = open("NUL", O_RDWR);
	if (said && _pipe(ends, 0x10000, PORT_O_BINARY | O_CLOEXEC) != 0)
		ends[0] = ends[1] = -1;
	prepare_handles(&start, nowhere, nowhere, ends[1] >= 0 ? ends[1] : nowhere);
	clock_gettime(CLOCK_MONOTONIC, &began);
	if (!CreateProcessW(program, line, NULL, NULL, 1, NO_WINDOW, NULL, NULL, &start, &process))
		answer = (long)RtlGetLastWin32Error();
	else
	{
		while (milliseconds_since(&began) < IMAGE_SECONDS * 1000L)
		{
			if (GetExitCodeProcess(process.process, status) && *status != STILL_RUNNING)
			{
				answer = 0;
				break;
			}
			pause_ms(2);
		}
		if (answer == NOT_ENDED)
			TerminateProcess(process.process, STATUS_TOO_LONG);
		NtClose(process.process);
		NtClose(process.thread);
	}
	*took = milliseconds_since(&began);
	if (ends[0] >= 0)
	{
		size_t used = 0;
		int got;
		close(ends[1]);
		while (answer == 0 && used + 1 < room && (got = (int)_read(ends[0], said + used, (unsigned int)(room - 1 - used))) > 0)
			used += (size_t)got;
		said[used] = 0;
		close(ends[0]);
	}
	if (nowhere >= 0)
		close(nowhere);
	return answer;
}

/* the saves folder that the program gets for its look, the folder d in it, and
   whether each of the two was there before (look_begins, look_ends) */
struct look
{
	char folder[PATH_ROOM], inner[PATH_ROOM + 8];
	int there, inner_there;
};

/* Makes the settings with which a player's start (launch_windows.c) has the
   program look at a copy of the game's files and end. The folder for the saves
   is the same, since the program looks at it too (drives.c). With no copy named
   that folder stands for the copy. The image of a disc is looked at where it
   lies, whatever the player wants of it for the game */
static void look_begins(struct look *look, const char *copy)
{
	char setting[PATH_ROOM + 20];
	look->there = look->inner_there = 1;
	if (saves_folder(look->folder, sizeof(look->folder)) >= 0)
	{
		snprintf(setting, sizeof(setting), "HALO2_PORT_ROOT=%s", look->folder);
		_putenv(setting);
		snprintf(look->inner, sizeof(look->inner), "%s\\d", look->folder);
		look->there = is_folder(look->folder);
		look->inner_there = is_folder(look->inner);
		if (!(copy && *copy))
			copy = look->folder;
	}
	if (copy && *copy)
	{
		snprintf(setting, sizeof(setting), "HALO2_PORT_DRIVE_D=%s", copy);
		_putenv(setting);
	}
	_putenv("HALO2_PORT_COPY_IMAGE=0");
	_putenv("HALO2_PORT_DATA_CHECK=1");
	_putenv("HALO2_PORT_WINDOW=0");
	snprintf(setting, sizeof(setting), "HALO2_PORT_WINDOWS_SECONDS=%d", LOOK_SECONDS);
	_putenv(setting);
}

/* Takes away the empty folders that the program made in its look: beside the
   program such a folder would be the one that the next game keeps its saves in.
   An older program may make them. The present one makes no drive's folder in a
   look (drives.c) */
static void look_ends(const struct look *look)
{
	if (!look->inner_there)
		rmdir(look->inner);
	if (!look->there)
		rmdir(look->folder);
}

/* Tells whether the game's program starts here. It is started as for a player
   (launch_windows.c) for its look at the folder of the game's files, after which
   it ends: everything Windows, a scanner or a missing library could have against
   the program shows there. Status 0 and 1 are the look's own ends: nothing is
   wrong with the files, or something is. The time limit is for a program that
   would go on: it ends with ENDED_AT_LIMIT then */
void part_start(void)
{
	char image[PATH_ROOM + 300];
	struct look look;
	unsigned long status = 0;
	long took = 0, slowest = 0, error = 0;
	int i;
	if (port_host_program_inside(L"TEMP") || find_image(image, sizeof(image)) <= 0 || !looks_whole(image))
		return; /* said by the part before */
	look_begins(&look, getenv("HALO2_PORT_DRIVE_D"));
	for (i = 0; i < IMAGE_STARTS; i++)
	{
		error = start_image(image, &status, &took, NULL, 0);
		if (error || (status > 1 && status != ENDED_WITHOUT_COPY)) /* (the part about the copy tells of that one) */
			break;
		if (took > slowest)
			slowest = took;
	}
	look_ends(&look);
	if (i == IMAGE_STARTS)
		result(PASSED, "The game's program starts here: %d of %d times, the slowest in %ld ms.", i, IMAGE_STARTS, slowest);
	else if (error == NOT_ENDED || (!error && status == ENDED_AT_LIMIT))
		result(FAILED, "The game's program started and did not come back from its look at the game's files in %d s. "
			"The disk they are on may be asleep or very slow: copy them to a disk inside the PC.",
			error ? IMAGE_SECONDS : LOOK_SECONDS);
	else if (error == ERROR_VIRUS_INFECTED || error == ERROR_VIRUS_DELETED)
		result(FAILED, "A virus scanner does not let the game's program start. Look at 31 in by-hand.txt, which says what to compare "
			"before you allow the file.");
	else if (error == ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION || error == ERROR_ACCESS_DISABLED_BY_POLICY ||
		error == ERROR_ACCESS_DISABLED_NO_SAFER_UI_BY_POLICY)
		result(FAILED, "This Windows starts only programs it knows (Smart App Control, or a rule of the PC's owner), and the "
			"game's is not one (error %ld). On a PC of your own that is in Windows's security settings, under app control; on "
			"another's, ask its owner.", error);
	else if (error == ERROR_BAD_EXE_FORMAT || error == ERROR_EXE_MACHINE_TYPE_MISMATCH || error == ERROR_BAD_FORMAT)
		result(FAILED, "The game's program is not whole: its copy was cut short. Unpack the ZIP file again.");
	else if (error)
		result(FAILED, "Windows does not start the game's program (error %ld): you may not start programs in this folder, or a "
			"virus scanner holds it back. Copy the game's folder to a place of your own, such as Documents; about a scanner "
			"look at 31 in by-hand.txt.", error);
	else if (status == STATUS_DLL_NOT_FOUND)
		result(FAILED, "The game's program does not start: Windows lacks a library it needs. "
			"Install Windows's updates, then unpack the game's ZIP file again.");
	else
		result(FAILED, "The game's program ended at its start (status %lx, start %d of %d): a program that puts itself into "
			"others (an overlay, a screen recorder) may be the reason. "
			"End such programs and try again.", status, i + 1, IMAGE_STARTS);
}

/* ---- how the last game went ---- */

/* It is told by the lines the game left in log.txt and window.txt beside its
   program. They may name folders, so only their kinds are told */

/* the most pictures a second with a count of their own: a higher number counts as this one */
#define RATE_MOST 1000
/* [N]: how many of the log's lines, each on a hundred pictures, gave N pictures a second */
static unsigned long rates[RATE_MOST + 1];

/* Counts the lines of the file NAME in the folder OWN by their kinds: a line
   that has WORDS[i] in it adds one to COUNTS[i]. A line on the pictures shown
   also adds one to rates. Returns how many lines there are, or -1 when the file
   cannot be opened */
static int count_lines(const char *own, const char *name, const char *const *words, unsigned long *counts, int kinds)
{
	static char line[4096];
	const char *rate;
	char path[PATH_ROOM + 32];
	FILE *file;
	int i, lines = 0;
	snprintf(path, sizeof(path), "%s\\%s", own, name);
	file = fopen(path, "rb");
	if (!file)
		return -1;
	while (fgets(line, sizeof(line), file))
	{
		lines++;
		for (i = 0; i < kinds; i++)
			counts[i] += strstr(line, words[i]) != NULL;
		if ((rate = strstr(line, LOG_FRAMES)) != NULL)
		{
			i = atoi(rate + sizeof(LOG_FRAMES) - 1);
			rates[i < 0 ? 0 : i > RATE_MOST ? RATE_MOST : i]++;
		}
	}
	fclose(file);
	return lines;
}

/* the kinds of the log's lines, and the words by which each is known (log_words.h).
   The first is in every game that begins, and in no look at the player's files,
   which has the same log (launch_windows.c) */
enum { BEGAN, FAULT, BY_CARD, BY_PROCESSOR, LOST_SOUND, SOUND_BACK, PORT_TAKEN, DISK_FULL, NOT_WRITABLE,
	FOLDER_GONE, DISK_FAILS, STARTED_AGAIN, NO_PLACE, OTHER_PORTS, NO_MUSIC, FRAMES, BY_SOFTWARE,
	SILENT, SILENT_BY_ITSELF, KEYS, KEYS_FILE, OTHER_BUILD, STANDSTILL, WENT_ON, LOG_KINDS };
static const char *const log_words[LOG_KINDS] = {
	[BEGAN] = LOG_BEGAN, [FAULT] = LOG_CRASH, [BY_CARD] = LOG_VULKAN_ON, [BY_PROCESSOR] = LOG_BY_PROCESSOR,
	[LOST_SOUND] = LOG_LOST_SOUND, [SOUND_BACK] = LOG_SOUND_BACK, [PORT_TAKEN] = LOG_PORT_NOT_BOUND,
	[DISK_FULL] = LOG_DISK_FULL, [NOT_WRITABLE] = LOG_NOT_WRITABLE, [FOLDER_GONE] = LOG_FOLDER_GONE,
	[DISK_FAILS] = LOG_DISK_FAILS, [STARTED_AGAIN] = LOG_STARTED_AGAIN, [NO_PLACE] = LOG_NO_PLACE,
	[OTHER_PORTS] = LOG_OTHER_PORTS, [NO_MUSIC] = LOG_NO_MUSIC, [FRAMES] = LOG_FRAMES, [BY_SOFTWARE] = LOG_BY_SOFTWARE,
	[SILENT] = LOG_SILENT, [SILENT_BY_ITSELF] = LOG_SILENT_BY_ITSELF, [KEYS] = LOG_KEYS, [KEYS_FILE] = LOG_KEYS_FILE,
	[OTHER_BUILD] = LOG_OTHER_BUILD, [STANDSTILL] = LOG_STANDSTILL, [WENT_ON] = LOG_WENT_ON};

/* Tells whether the last game's window opened, and whether the game stopped at a
   fault, stood still at its end or had no place in memory. LOG: how many lines
   of each kind the game's log has */
static void tell_start(const char *own, const unsigned long *log)
{
	enum { OPENED, NOT_OPENED, WINDOW_KINDS };
	static const char *const window_words[] = {"open: ", "none: "};
	unsigned long window[WINDOW_KINDS] = {0};
	count_lines(own, "window.txt", window_words, window, WINDOW_KINDS);
	/* (in a folder that Windows protects the game may not write window.txt) */
	if (window[OPENED] || log[FRAMES])
		result(PASSED, "The last game opened its window.");
	else if (window[NOT_OPENED])
		result(FAILED, "The last game could open no window: window.txt, beside this program, says why. "
			"Install the card's current driver, from the card's maker, and restart the PC.");
	else
		result(FAILED, "The last game ended before its window opened: log.txt, beside this program, may say why. "
			"When you ask for help, send report.txt, which make-report.cmd makes.");
	if (log[FAULT])
		result(FAILED, "The last game stopped at a fault. When you ask for help, send report.txt, which make-report.cmd makes: it "
			"says where.");
	else if (log[STANDSTILL] > log[WENT_ON])
		result(FAILED, "The last game showed no new picture for 10 seconds or more, and none came until it ended. When you ask for "
			"help, send report.txt, which make-report.cmd makes: it says where the game was.");
	if (log[NO_PLACE])
		result(FAILED, "The last game could not have a place in memory it needs, in any of its starts: see above, \"The game's "
			"fixed memory\", and log.txt, which "
			"names what sat there. End that program and start the game again.");
	else if (log[STARTED_AGAIN])
		result(TO_KNOW, "The last game found one of its places in memory taken as it began, and started again by itself. That is "
			"no fault.");
}

static void tell_disk(const unsigned long *log)
{
	char saves[PATH_ROOM];
	const char *where = saves_words(saves_folder(saves, sizeof(saves)));
	if (log[DISK_FULL])
		result(FAILED, "The disk ran full in the last game. The game's own words for that are a dirty or damaged disc, or a "
			"profile that cannot be saved. Make room, 1.5 GB and more, on the disk where it keeps them: in %s.", where);
	if (log[NOT_WRITABLE])
		result(FAILED, "The last game could not write in the folder it keeps its saves and its copies of the maps in. Look "
			"below, under \"The folder for saves and settings\".");
	if (log[FOLDER_GONE] || log[DISK_FAILS])
		result(FAILED, "In the last game a disk went away or failed: its stick was pulled out, or its network was down. Copy "
			"the game's files to a disk inside the PC.");
}

/* what drew the pictures, and how many a second there were */
static void tell_pictures(const unsigned long *log)
{
	if (log[BY_PROCESSOR] || log[BY_SOFTWARE])
		result(FAILED, "The processor drew the last game, many times slower than a graphics card. Install "
			"the card's current driver, from the card's maker: it brings what the game needs.");
	else if (log[BY_CARD])
		result(PASSED, "The last game was drawn through the graphics driver.");
	if (log[FRAMES] >= 5)
	{
		unsigned long seen = 0;
		int slowest = -1, middle = 0;
		for (; seen < (log[FRAMES] + 1) / 2; middle++)
		{
			seen += rates[middle];
			if (seen && slowest < 0)
				slowest = middle;
		}
		result(TO_KNOW, "The last game showed %d pictures a second as a rule and %d at the slowest (the menus and the loading "
			"count too).", middle - 1, slowest);
	}
}

static void tell_sound(const unsigned long *log)
{
	if (log[SILENT] || log[SILENT_BY_ITSELF])
		result(FAILED, "The last game had no sound: no way to the speakers opened. Look below, under \"Sound\". If nothing is wrong "
			"there, restart the PC and start the game again.");
	else if (log[LOST_SOUND] > log[SOUND_BACK])
		result(FAILED, "The last game had no sound device at its end (it was without one %lu time%s, and found one again %lu "
			"time%s). See whether another program is heard now. If none is, plug in or switch on speakers or headphones, or choose "
			"a device in Windows's sound settings.", log[LOST_SOUND], log[LOST_SOUND] == 1 ? "" : "s", log[SOUND_BACK],
			log[SOUND_BACK] == 1 ? "" : "s");
	else if (log[LOST_SOUND])
		result(TO_KNOW, "The last game was without a sound device %lu time%s and found one again %lu time%s.",
			log[LOST_SOUND], log[LOST_SOUND] == 1 ? "" : "s", log[SOUND_BACK], log[SOUND_BACK] == 1 ? "" : "s");
}

static void tell_network(const unsigned long *log)
{
	if (log[PORT_TAKEN])
		result(TO_KNOW, "The last game could not have all of its network ports (it was refused one %lu times), so no system link "
			"game was open to it: more copies of the game ran at once than there are ports for, or another program holds them.",
			log[PORT_TAKEN]);
	if (log[OTHER_PORTS])
		result(TO_KNOW, "The last game took other network ports than the usual ones, which another program or a second copy of the "
			"game had. That is no fault.");
	if (log[OTHER_BUILD])
		result(TO_KNOW, "The last game met a copy of the game on your network that is of another build of the port: the two cannot "
			"play together. Everybody needs a folder of the same build.");
}

/* what the last game could not use of the player's own keys */
static void tell_keys(const unsigned long *log)
{
	if (log[KEYS])
		result(TO_KNOW, "Your own keys, HALO2_PORT_WINDOW_MAP in settings.txt, have something that the last game could not use "
			"(%lu part%s of the line). log.txt, beside this program, names it and what would be right: look there for "
			"\"is left out\".", log[KEYS], log[KEYS] == 1 ? "" : "s");
	if (log[KEYS_FILE])
		result(TO_KNOW, "The last game could use nothing of your file of keys, HALO2_PORT_WINDOW_MAP_FILE in settings.txt. See "
			"whether it is there under just that name: Windows may hide the end of a name, so that a file shown as keys.txt is "
			"keys.txt.txt.");
}

static void tell_music(const unsigned long *log)
{
	if (log[NO_MUSIC])
		result(FAILED, "The last game had no music: this Windows has no decoder for it, or one that does not take it. On an "
			"edition with an N in its name, install the Media Feature Pack from the optional features in Windows's settings, on "
			"another one Windows's updates. Then restart the PC.");
}

void part_last(void)
{
	unsigned long log[LOG_KINDS] = {0};
	char own[PATH_ROOM];
	if (port_host_program_folder(own, sizeof(own)) != 0)
		return;
	/* (without its fixed places a game ends before it says its settings) */
	if (count_lines(own, "log.txt", log_words, log, LOG_KINDS) < 0 || !(log[BEGAN] || log[NO_PLACE] || log[FAULT]))
	{
		result(NOT_CHECKED, "No game was played from this folder yet. Start this program again after one: it then says how "
			"that game went.");
		return;
	}
	tell_start(own, log);
	tell_disk(log);
	tell_pictures(log);
	tell_sound(log);
	tell_network(log);
	tell_keys(log);
	tell_music(log);
}

/* ---- the player's copy of the game's files ---- */

/* whether one of a folder's own folders holds a maps folder: the player
   gave the folder around the right one */
static int maps_one_further_in(const char *folder)
{
	char path[PATH_ROOM + 800];
	struct dirent *entry;
	DIR *list = opendir(folder);
	int found = 0, looked = 0;
	while (list && !found && looked++ < 2000 && (entry = readdir(list)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(path, sizeof(path), "%s\\%s\\maps", folder, entry->d_name);
		found = is_folder(path);
	}
	if (list)
		closedir(list);
	return found;
}

/* Whether a folder has a file whose name begins with BEGINS and ends with ENDS,
   large and small letters alike. BEGINS has to be in small letters. The name of
   the first such file goes into NAME */
static int has_file(const char *folder, const char *begins, const char *ends, char *name, size_t size)
{
	const char *entry;
	struct port_disc_folder *list = port_disc_folder_open(folder);
	int found = 0;
	while (list && !found && (entry = port_disc_folder_next(list)) != NULL)
	{
		size_t length = strlen(entry), end = strlen(ends), i;
		found = length > end && strcasecmp(entry + length - end, ends) == 0;
		for (i = 0; found && begins[i]; i++)
			found = lower(entry[i]) == begins[i];
		if (found)
			snprintf(name, size, "%s", entry);
	}
	if (list)
		port_disc_folder_close(list);
	return found;
}

/* the films of the player's copy, and the two files beside the program that
   play them: loaded as the game loads them (port/library/movie_decoder.h),
   and asked for the films' three decoders */
static void look_at_films(const char *copy)
{
	static const char *const decoders[] = {"binkvideo", "binkaudio_rdft", "binkaudio_dct"};
	static const char again[] = "the ZIP file again, and look at the virus scanner's list of what it took.";
	char own[PATH_ROOM], path[PATH_ROOM + 300], first[260], second[260];
	const void *(__cdecl *find)(const char *) = NULL;
	void *tools, *codec;
	int films, one, two, i;
	if (port_host_program_folder(own, sizeof(own)) != 0 || find_image(path, sizeof(path)) <= 0)
		return; /* no game beside this program */
	snprintf(path, sizeof(path), "%s\\bink", copy);
	films = has_file(path, "", ".bik", first, sizeof(first));
	if (!films)
	{
		result(TO_KNOW, "Your copy has no films (the disc's folder bink, beside the maps folder): the game passes them over.");
		return;
	}
	one = has_file(own, "avutil-", ".dll", first, sizeof(first));
	two = has_file(own, "avcodec-", ".dll", second, sizeof(second));
	if (!one && !two)
	{
		result(TO_KNOW, "Your copy has the game's films, and the game's folder has no decoder for them (two files whose names "
			"begin with av): the game passes them over.");
		return;
	}
	if (!one || !two)
	{
		result(FAILED, "One of the two files of the films' decoder is gone: the one whose name begins with %s. "
			"The game passes its films over. Unpack %s",
			one ? "avcodec" : "avutil", again);
		return;
	}
	snprintf(path, sizeof(path), "%s\\%s", own, first);
	tools = dlopen(path, RTLD_NOW);
	snprintf(path, sizeof(path), "%s\\%s", own, second);
	codec = tools ? dlopen(path, RTLD_NOW) : NULL;
	if (codec)
		*(void **)&find = dlsym(codec, "avcodec_find_decoder_by_name");
	for (i = 0; find && i < 3 && find(decoders[i]); i++)
		;
	if (i == 3)
		result(PASSED, "Your copy has the game's films, and the decoder beside the game can play them.");
	else
		result(FAILED, "Windows does not load the films' decoder beside the game, or it is not the one that came with it. "
			"The game passes its films over. Unpack %s", again);
}

/* what the program's look has against default.xbe: nothing, that it cannot be opened, or that it is not the game's */
enum { EXECUTABLE_GOOD, EXECUTABLE_SHUT, EXECUTABLE_OTHER };

/* Returns the rest of LINE after the words BEGINNING, or NULL when it does not begin with them. */
static const char *words_after(const char *line, const char *beginning)
{
	const size_t length = strlen(beginning);
	return strncmp(line, beginning, length) == 0 ? line + length : NULL;
}

/* Tells of one line on the map packs that the program's look wrote (LOG_PACKS): the line that has all of them in
   numbers, or what is wrong with one. A line with the details of one pack is for the log alone */
static void tell_packs(const char *line)
{
	const char *fault = words_after(line, LOG_PACK_FAULT);
	if (fault)
	{
		const char *folder = strstr(fault, LOG_PACK_FOLDER);
		result(FAILED, "Map packs: %.*s", (int)(folder ? (size_t)(folder - fault) : strlen(fault)), fault);
		result(ALOUD, "Map packs: %s", fault);
	}
	else if (!words_after(line, LOG_PACK_DETAILS))
		result(TO_KNOW, "Map packs: %s", words_after(line, LOG_PACKS));
}

/* Tells of a copy that the program cannot play from at all, such as an image that was cut short. The last line that the
   program SAID of it tells why and what to do. 0 when there is none. */
static int tell_refusal(char *said)
{
	static const char speaker[] = "port link: ";
	char *line = NULL;
	while ((said = strstr(said, speaker)))
		line = said += sizeof(speaker) - 1;
	if (!line)
		return 0;
	line[strcspn(line, "\r\n")] = 0;
	result(FAILED, "The game's program cannot play from what was given as the game's files. Look at the end of this window for "
		"what to do: it may name your folders, so pc-check.txt leaves it out.");
	result(ALOUD, "%s", line);
	return 1;
}

/* Has the game's program look at a copy whose files are all there, and tells
   what it finds. The program knows what a listing does not show, a map of
   another build or cut short, a font that is missing, an executable that is not
   the game's. Its lines name folders, so they are for the window alone. What it
   has against default.xbe names none: that is returned (EXECUTABLE_GOOD and the
   others), and look_at_executable tells it. EXECUTABLE_GOOD is also the answer
   when the look did not come to its end */
static int look_at_copy(const char *folder)
{
	static char said[0x10000];
	char image[PATH_ROOM + 300], *at, *end;
	struct look look;
	unsigned long status = 0;
	long took, error;
	int lines = 0, executable = EXECUTABLE_GOOD;
	if (find_image(image, sizeof(image)) <= 0 || !looks_whole(image))
		return EXECUTABLE_GOOD;
	look_begins(&look, folder);
	error = start_image(image, &status, &took, said, sizeof(said));
	look_ends(&look);
	if (error || status > 1)
	{
		if (error || status != ENDED_WITHOUT_COPY || !tell_refusal(said))
			result(NOT_CHECKED, "The game's own look at these files did not come to its end, so a map that is cut short or of "
				"another build would not be told of here.");
		return EXECUTABLE_GOOD;
	}
	for (at = said; *at; at = end)
	{
		const char *words, *of_executable;
		end = at + strcspn(at, "\r\n");
		while (*end == '\r' || *end == '\n')
			*end++ = 0;
		if (words_after(at, LOG_PACKS))
			tell_packs(at);
		words = words_after(at, LOG_DATA);
		if (!words)
			continue;
		of_executable = words_after(words, LOG_EXECUTABLE);
		if (of_executable)
		{
			if (words_after(of_executable, LOG_EXECUTABLE_OTHER))
				executable = EXECUTABLE_OTHER;
			else if (words_after(of_executable, LOG_EXECUTABLE_SHUT))
				executable = EXECUTABLE_SHUT;
			continue;
		}
		if (!lines++)
			result(FAILED, "Something is wrong with your copy of the game's files. What it is stands at the end of this window: "
				"it names your folders, so pc-check.txt leaves it out.");
		result(ALOUD, "%s", words);
	}
	return executable;
}

/* Whether a file that was given is the image of a disc that the game can play from. It is drive d: from here on, for this
   program's own look too (disc_files.c). What is wrong with another one is told in the window alone, since the words name it. */
static int take_image(const char *path)
{
	static char why[PORT_DISC_WHY], setting[PATH_ROOM + 32];
	struct port_disc_image image;
	const enum port_disc_kind kind = port_disc_image_open(&image, path, why, sizeof(why));
	if (kind == PORT_DISC_IS)
	{
		port_disc_image_close(&image);
		snprintf(setting, sizeof(setting), "HALO2_PORT_DRIVE_D=%s", path);
		_putenv(setting);
		return 1;
	}
	result(FAILED, "What was given as the game's files is a file, and none that the game can play from. Give the image of your disc, "
		"or the folder that holds the maps folder. What this file is stands at the end of this window.");
	result(ALOUD, "%s", why);
	return 0;
}

/* Finds the copy of the game's files to look at and puts its path into FOLDER:
   the one that was given, the one beside this program, or the last start's. It
   is a folder or the image of a disc. A path to default.xbe becomes the path of
   the folder it is in. Returns 1 when there is a copy to look at, or 0 after a
   result that says why not */
static int choose_copy(char *folder, size_t size)
{
	const char *set = port_setting("HALO2_PORT_DRIVE_D");
	char own[PATH_ROOM], path[PATH_ROOM + 800];
	int remembered = 0;
	size_t length;
	if (set && *set)
	{
		if (snprintf(folder, size, "%s", set) >= (int)size)
		{
			result(FAILED, "The name of the folder with the game's files is too long. "
			"Move the folder nearer to the top of the drive.");
			return 0;
		}
	}
	else
	{
		snprintf(folder, size, "%s", port_host_program_folder(own, sizeof(own)) == 0 ? own : ".");
		snprintf(path, sizeof(path), "%s\\maps", folder);
		remembered = !is_folder(path) && remembered_copy(folder, size);
		if (!remembered && !is_folder(path))
		{
			result(NOT_CHECKED, saves_folder(folder, size) != SAVES_BESIDE ? "No folder with the game's files was "
				"given. The game asks for your copy at its first start; start this program again after that, and it looks at "
				"it. (Or drag the folder that holds the game's own maps folder onto this program now.)" :
				"No folder with the game's files was given. Drag the folder that holds the game's own maps "
				"folder onto this program to have it looked at.");
			return 0;
		}
	}
	length = strlen(folder);
	while (length > 3 && (folder[length - 1] == '\\' || folder[length - 1] == '/'))
		folder[--length] = 0;
	if (remembered && !is_folder(folder) && !is_file(folder))
	{
		result(FAILED, "The folder or the image with your copy of the game's files, which the last start used, is not there now. Is it on a "
			"stick or a drive that is unplugged? If you moved it, start the game: it asks for your copy again.");
		return 0;
	}
	/* default.xbe, which the game's own question asks for, stands for the folder it is in */
	if (is_file(folder) && length > 12 && strcasecmp(folder + length - 11, "default.xbe") == 0 &&
		(folder[length - 12] == '\\' || folder[length - 12] == '/'))
		folder[length > 14 ? length - 12 : 3] = 0; /* (C:\ keeps its mark) */
	if (is_file(folder))
	{
		if (!take_image(folder))
			return 0;
	}
	else if (!is_folder(folder)) /* (is_folder is also true of a disc's image that HALO2_PORT_DRIVE_D names) */
	{
		result(FAILED, "The folder or the image given for the game's files is not there, or may not be opened. Give the one that "
			"has them now: drop it on this program, or on halo2-port.exe, which remembers it.");
		return 0;
	}
	if (port_disc_in_image(folder) && on_the_net(attributes(folder)))
		result(FAILED, "The image of your disc is on the net until it is read (a synced folder): the game would stand still while "
			"it is fetched. Copy it to a place that is not synced.");
	return 1;
}

/* Looks at the maps folder and the files in it, and tells what is wrong. Returns
   1 when all is there, so that the game itself can look at it; 0 when something
   is amiss; -1 when there is no such folder or it may not be opened */
static int look_at_maps(const char *folder)
{
	unsigned long away = 0, shut = 0, files = 0, map_files = 0, empty = 0;
	char path[PATH_ROOM + 800];
	const char *entry;
	struct port_disc_folder *maps;
	size_t length;
	snprintf(path, sizeof(path), "%s\\maps", folder);
	maps = port_disc_folder_open(path);
	if (!maps)
	{
		result(FAILED, is_folder(path) ? "The maps folder may not be opened by this user." : maps_one_further_in(folder) ?
			"The folder given for the game's files holds no maps folder, but a folder in it does. Give that one." :
			"The folder given for the game's files holds no maps folder. Give the folder that holds it, not the maps folder "
			"itself.");
		return -1;
	}
	while ((entry = port_disc_folder_next(maps)) != NULL)
	{
		struct port_disc_status status;
		struct port_disc_file file;
		snprintf(path, sizeof(path), "%s\\maps\\%s", folder, entry);
		if (port_disc_look(path, &status) != 0 || !status.is_file)
			continue;
		files++;
		length = strlen(entry);
		if (length > 4 && strcasecmp(entry + length - 4, ".map") == 0)
		{
			map_files++;
			empty += status.size == 0;
		}
		if (on_the_net(attributes(path)))
		{
			away++;
			continue;
		}
		if (port_disc_open(path, &file) != 0)
			shut++;
		port_disc_close(&file);
	}
	port_disc_folder_close(maps);
	if (!files)
		result(FAILED, "The maps folder is empty. "
			"Copy the maps folder of your own copy of the game there, whole.");
	else if (!map_files)
		result(FAILED, "The maps folder holds files, but no map file. Copy the game's own maps folder again, whole.");
	else if (empty)
		result(FAILED, "%lu of the map files are empty: a copy may have stopped half way. Copy the maps folder again, whole.",
			empty);
	else if (shut)
		result(FAILED, "%lu of the files in the maps folder may not be opened by this user, or another program holds them. "
			"Copy the game's files to a folder of your own, such as one in Documents.",
			shut);
	else
		result(PASSED, "%s there%s.", port_disc_in_image(path) ? "The image of your disc and the maps folder in it are" :
			"The game's folder and its maps folder are", away ? "" : ", and every file can be opened");
	if (away)
		result(FAILED, "%lu of the files in the maps folder are on the net until they are opened (a synced folder): the game "
			"would stand still while each is fetched. Copy the game's folder to a place that is not synced.", away);
	snprintf(path, sizeof(path), "%s\\maps\\fonts", folder);
	if (files && !is_folder(path))
		result(FAILED, "The fonts folder is missing from the maps folder: the game would show no text. Copy the maps folder again, "
			"whole.");
	else
		return map_files && !empty && !shut && !away;
	return 0;
}

/* Tells whether default.xbe is beside the maps folder and whether the game can
   use it. EXECUTABLE: what the game said of it (look_at_copy) */
static void look_at_executable(const char *folder, int executable)
{
	char path[PATH_ROOM + 800];
	snprintf(path, sizeof(path), "%s\\default.xbe", folder);
	if (is_file(path) && executable == EXECUTABLE_OTHER)
		result(FAILED, "Your copy of the game's executable (default.xbe) is not one that the game can use: it must be the console "
			"game's own, whole and unchanged. The menus work without it, and the game stops as a level or a match begins. Copy "
			"it again from your own copy of the game.");
	else if (is_file(path) && executable == EXECUTABLE_SHUT)
		result(FAILED, "Your copy of the game's executable (default.xbe) may not be opened by your account. The menus work without "
			"it, and the game stops as a level or a match begins. Give your account the right to read it, or copy it again.");
	else if (is_file(path))
		result(PASSED, "Your copy of the game's executable is beside the maps folder, for the first level.");
	else if (!port_setting("HALO2_PORT_XBE"))
		result(FAILED, "Your copy of the game's executable (default.xbe) is not beside the maps folder. The menus work without "
			"it, and the game stops as a level or a match begins: copy it there. The game's files must be the console's, "
			"not another edition's.");
}

void part_data(void)
{
	char folder[PATH_ROOM];
	int whole;
	if (!choose_copy(folder, sizeof(folder)))
		return;
	whole = look_at_maps(folder);
	if (whole < 0)
		return;
	look_at_executable(folder, whole ? look_at_copy(folder) : EXECUTABLE_GOOD);
	look_at_films(folder);
}
