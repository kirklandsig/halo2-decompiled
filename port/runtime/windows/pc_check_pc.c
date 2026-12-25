/* port/runtime/windows/pc_check_pc.c: the parts of check-pc.exe on the PC itself and what lies on its disks: Windows, the
   game's memory, its program, the last game, the copy of its files, the folder of the saves and its lock, the clocks. */

#include "pc_check.h"
#include "../host_memory.h"
#include "log_words.h"
#include "new_process.h"
#include "report.h"

/* ---- Windows, the game's memory, its program and its files ---- */

void part_system(void)
{
	void *ntdll = dlopen("ntdll.dll", RTLD_NOW);
	long (__stdcall *version_of)(struct port_version *) = NULL;
	struct port_version version;
	int sixty_four = 0;
	memset(&version, 0, sizeof(version));
	version.size = sizeof(version);
	if (ntdll)
		*(void **)&version_of = dlsym(ntdll, "RtlGetVersion");
	if (version_of)
		version_of(&version);
	if (ntdll && dlsym(ntdll, "wine_get_version"))
		result(TO_KNOW, "This is Wine, not Windows: what follows says nothing of a real Windows PC.");
	IsWow64Process(GetCurrentProcess(), &sixty_four);
	if (sixty_four)
		result(PASSED, "A 64-bit Windows, version %lu.%lu, build %lu.", version.major, version.minor, version.build);
	else
		result(FAILED, "A 32-bit Windows, version %lu.%lu, build %lu. The game needs a 64-bit one: only that gives a "
			"32-bit program the addresses the game's memory is at.", version.major, version.minor, version.build);
	if (version.major < 10)
		result(TO_KNOW, "The port is written for Windows 10 and 11, and this one is older.");
	if (GetACP() == 65001)
		result(PASSED, "Folders with letters of any language in their names can be used.");
	else
		result(TO_KNOW, "Only folders with the letters of this Windows's own language can be used (Windows 10 version "
			"1903 and later take them all): keep the game in a folder with plain letters.");
	if (IsProcessorFeaturePresent(10))
		result(PASSED, "The processor has what the game asks of it (%ld processors, %lu MB of memory free).",
			sysconf(_SC_NPROCESSORS_ONLN), (unsigned long)(port_host_free_memory() >> 20));
	else
		result(FAILED, "The processor lacks the SSE2 instructions, without which the game cannot run.");
}

/* what sits in a place, from the runtime's words for it ("the library NAME
   sits there", port_host_place_holder), with the name as the text file may
   hold it */
#define HOLDER_ROOM 100
static const char *who_sits(char *to, size_t size, const char *words)
{
	static const char *const kinds[] = {"the library ", "the file "}, *const said[] = {"a library, ", "a file, "};
	static const char end[] = " sits there";
	char name[HOLDER_ROOM], plain[80];
	size_t i, length = strlen(words), start;
	for (i = 0; i < 2; i++)
	{
		start = strlen(kinds[i]);
		if (strncmp(words, kinds[i], start) || length < start + sizeof(end) || strcmp(words + length - sizeof(end) + 1, end))
			continue;
		snprintf(name, sizeof(name), "%.*s", (int)(length - start - sizeof(end) + 1), words + start);
		snprintf(to, size, "%s%s", said[i], outside_words(plain, sizeof(plain), name));
		return to;
	}
	snprintf(to, size, "%s", !strncmp(words, "nothing", 7) ? "nothing by now" : "other memory of the program");
	return to;
}

/* the places of the game's memory, which the runtime holds before main as
   in the game, then the graphics memory's two views, where the graphics
   device puts them; says what is wrong and gives 1, or 0 */
static int look_at_memory(void)
{
	const struct port_host_place *places;
	const char *before;
	char words[HOLDER_ROOM], who[120], starts[60] = "";
	int count, i, twin, lacking = 0, again = port_host_places_again(&before);
	places = port_host_places(&count);
	if (again)
		snprintf(starts, sizeof(starts), " in %d starts, one after another", again + 1);
	if (port_host_highest_address() < 0x83145000u)
	{
		result(FAILED, "The game's fixed memory lies past the highest address this Windows gives a program. It needs a "
			"64-bit Windows.");
		return 1;
	}
	for (i = 0; i < count; i++)
	{
		if (places[i].held)
			continue;
		lacking = 1;
		port_host_place_holder(places[i].start, places[i].length, words, sizeof(words));
		result(FAILED, "%s could not be had%s: something sits there (%s). It may belong to a program that puts itself into others (an "
			"overlay, a screen recorder): end that program and try again. A virus scanner can do it too: leave that one on, and send "
			"this file when you ask for help.",
			i ? "The graphics memory's fixed place" : "The game's fixed memory", starts, who_sits(who, sizeof(who), words));
	}
	if (lacking)
		return 1;
	twin = port_host_map_twin((void *)0x83145000u, (void *)0xf3145000u, 0x4000000u - 0x3145000u);
	if (twin != 0)
	{
		result(FAILED, "The graphics memory could not be made (error %d): the PC may be out of memory. "
			"End other programs, or restart the PC, and try again.", errno);
		return 1;
	}
	*(volatile unsigned long *)0x83145000u = 0x68616c6fu;
	if (*(volatile unsigned long *)0xf3145000u != 0x68616c6fu)
	{
		result(FAILED, "The graphics memory's two views do not show the same bytes. "
			"Restart the PC and try again. If it comes again, send this file when you ask for help.");
		return 1;
	}
	if (again)
		result(AGAIN, "%d %s", again, who_sits(who, sizeof(who), before));
	return 0;
}

static void part_memory(void) { exit(look_at_memory()); }

/* a program's file from the net carries the system's mark, a second stream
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
	if (find_image(image, sizeof(image)) < 0 || own_folder(own, sizeof(own)) != 0)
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

#define IMAGE_STARTS 3
#define IMAGE_SECONDS 25
#define NOT_ENDED (-1)

/* starts the game's program once: 0 with its status and how long it took,
   Windows's error when it would not start it, or NOT_ENDED. What it says
   goes into SAID (no more than fits a pipe, so it never waits for a reader),
   or with none nowhere: it may name folders */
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
	memset(&start, 0, sizeof(start));
	start.size = sizeof(start);
	start.flags = START_USES_HANDLES;
	if (nowhere >= 0)
	{
		start.input = start.output = start.errors = (void *)_get_osfhandle(nowhere);
		SetHandleInformation(start.output, HANDLE_INHERITED, HANDLE_INHERITED);
	}
	if (said && _pipe(ends, 0x10000, 0x8000 | O_CLOEXEC) == 0)
	{
		start.errors = (void *)_get_osfhandle(ends[1]);
		SetHandleInformation(start.errors, HANDLE_INHERITED, HANDLE_INHERITED);
	}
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

/* The settings with which a player's start (launch_windows.c) has the program
   look at a copy of the game's files and end. The folder for the saves is the
   same, since the program looks at it too (drives.c); with no copy named it
   looks in a folder d of its own there */
struct look
{
	char folder[PATH_ROOM], inner[PATH_ROOM + 8];
	int there, inner_there;
};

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
	_putenv("HALO2_PORT_DATA_CHECK=1");
	_putenv("HALO2_PORT_WINDOW=0");
	_putenv("HALO2_PORT_WINDOWS_SECONDS=20");
}

/* an empty folder that a program made there is taken away again: beside
   the program it would be the one that the next game keeps its saves in */
static void look_ends(const struct look *look)
{
	if (!look->inner_there)
		rmdir(look->inner);
	if (!look->there)
		rmdir(look->folder);
}

/* the game's own program, started as for a player (launch_windows.c) for its look at
   the folder of the game's files, after which it ends: everything Windows,
   a scanner or a missing library could have against the program shows
   there. The time limit is for a program that would go on */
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
		if (error || status > 1)
			break;
		if (took > slowest)
			slowest = took;
	}
	look_ends(&look);
	if (i == IMAGE_STARTS)
		result(PASSED, "The game's program starts here: %d of %d times, the slowest in %ld ms.", i, IMAGE_STARTS, slowest);
	else if (error == NOT_ENDED || (!error && status == 5))
		result(FAILED, "The game's program started and did not come back from its look at the game's files in %d s. "
			"The disk they are on may be asleep or very slow: copy them to a disk inside the PC.",
			error ? IMAGE_SECONDS : 20);
	else if (error == 225 || error == 226)
		result(FAILED, "A virus scanner does not let the game's program start. Look at 31 in by-hand.txt, which says what to compare "
			"before you allow the file.");
	else if (error == 4551 || error == 1260 || error == 786)
		result(FAILED, "This Windows starts only programs it knows (Smart App Control, or a rule of the PC's owner), and the "
			"game's is not one (error %ld). On a PC of your own that is in Windows's security settings, under app control; on "
			"another's, ask its owner.", error);
	else if (error == 193 || error == 216 || error == 11)
		result(FAILED, "The game's program is not whole: its copy was cut short. Unpack the ZIP file again.");
	else if (error)
		result(FAILED, "Windows does not start the game's program (error %ld): you may not start programs in this folder, or a "
			"virus scanner holds it back. Copy the game's folder to a place of your own, such as Documents; about a scanner "
			"look at 31 in by-hand.txt.", error);
	else if (status == 0xc0000135ul)
		result(FAILED, "The game's program does not start: Windows lacks a library it needs. "
			"Install Windows's updates, then unpack the game's ZIP file again.");
	else
		result(FAILED, "The game's program ended at its start (status %lx, start %d of %d): a program that puts itself into "
			"others (an overlay, a screen recorder) may be the reason. "
			"End such programs and try again.", status, i + 1, IMAGE_STARTS);
}

/* how the last game went, by the lines it left in log.txt and window.txt
   beside the game's program. They may name folders, so only their kinds are told */
#define RATE_MOST 1000
static unsigned long rates[RATE_MOST + 1]; /* how often a hundred of its pictures came so many a second */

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
	SILENT, SILENT_BY_ITSELF, KEYS, KEYS_FILE, LOG_KINDS };
static const char *const log_words[] = {LOG_BEGAN, LOG_CRASH, LOG_BY_CARD, LOG_BY_PROCESSOR, LOG_LOST_SOUND, LOG_SOUND_BACK,
	LOG_PORT_TAKEN, LOG_DISK_FULL, LOG_NOT_WRITABLE, LOG_FOLDER_GONE, LOG_DISK_FAILS, LOG_STARTED_AGAIN, LOG_NO_PLACE,
	LOG_OTHER_PORTS, LOG_NO_MUSIC, LOG_FRAMES, LOG_BY_SOFTWARE, LOG_SILENT, LOG_SILENT_BY_ITSELF, LOG_KEYS, LOG_KEYS_FILE};

/* whether its window opened, and whether it stopped at a fault or for want of
   a place in memory */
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

static void tell_sound_and_network(const unsigned long *log)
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
	if (log[PORT_TAKEN])
		result(TO_KNOW, "The last game could not have all of its network ports (it was refused one %lu times), so no system link "
			"game was open to it: more copies of the game ran at once than there are ports for, or another program holds them.",
			log[PORT_TAKEN]);
	if (log[OTHER_PORTS])
		result(TO_KNOW, "The last game took other network ports than the usual ones, which another program or a second copy of the "
			"game had. That is no fault.");
	if (log[KEYS])
		result(TO_KNOW, "Your own keys, HALO2_PORT_WINDOW_MAP in settings.txt, have something that the last game could not use "
			"(%lu part%s of the line). log.txt, beside this program, names it and what would be right: look there for "
			"\"is left out\".", log[KEYS], log[KEYS] == 1 ? "" : "s");
	if (log[KEYS_FILE])
		result(TO_KNOW, "The last game could use nothing of your file of keys, HALO2_PORT_WINDOW_MAP_FILE in settings.txt. See "
			"whether it is there under just that name: Windows may hide the end of a name, so that a file shown as keys.txt is "
			"keys.txt.txt.");
	if (log[NO_MUSIC])
		result(FAILED, "The last game had no music: this Windows has no decoder for it. On an edition with an N in its name, "
			"install the Media Feature Pack from the optional features in Windows's settings.");
}

void part_last(void)
{
	unsigned long log[LOG_KINDS] = {0};
	char own[PATH_ROOM];
	if (own_folder(own, sizeof(own)) != 0)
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
	tell_sound_and_network(log);
}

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

/* the copy the last start used, as the program wrote it down beside the
   saves (port/link/first_start.c): 1, or 0 when there is none */
static int remembered_copy(char *folder, size_t size)
{
	char saves[PATH_ROOM], path[PATH_ROOM + 32];
	FILE *file;
	size_t length;
	*folder = 0;
	if (saves_folder(saves, sizeof(saves)) < 0)
		return 0;
	snprintf(path, sizeof(path), "%s\\data-folder.txt", saves);
	file = fopen(path, "rb");
	if (!file)
		return 0;
	if (!fgets(folder, (int)size, file))
		*folder = 0;
	fclose(file);
	for (length = strlen(folder); length && (folder[length - 1] == '\n' || folder[length - 1] == '\r'); length--)
		;
	folder[length] = 0;
	return length != 0;
}

/* whether a folder has a file whose name begins (in small letters) and ends
   so; its name */
static int has_file(const char *folder, const char *begins, const char *ends, char *name, size_t size)
{
	struct dirent *entry;
	DIR *list = opendir(folder);
	int found = 0;
	while (list && !found && (entry = readdir(list)) != NULL)
	{
		size_t length = strlen(entry->d_name), end = strlen(ends), i;
		found = length > end && strcasecmp(entry->d_name + length - end, ends) == 0;
		for (i = 0; found && begins[i]; i++)
			found = lower(entry->d_name[i]) == begins[i];
		if (found)
			snprintf(name, size, "%s", entry->d_name);
	}
	if (list)
		closedir(list);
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
	if (own_folder(own, sizeof(own)) != 0 || find_image(path, sizeof(path)) <= 0)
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

/* The game's own look at a copy whose files are all there: the program knows
   what a listing does not show, a map of another build or cut short, a font
   that is missing, an executable that is not the game's. Its lines name
   folders, so they are for the window alone. What it has against default.xbe
   names none, and look_at_executable tells it */
#define EXECUTABLE_WORDS "the game's executable, default.xbe, "
enum { EXECUTABLE_GOOD, EXECUTABLE_SHUT, EXECUTABLE_OTHER };

static int look_at_copy(const char *folder)
{
	static char said[0x10000];
	char image[PATH_ROOM + 300], *at, *end;
	struct look look;
	unsigned long status = 0;
	long took, error;
	int lines = 0, executable = EXECUTABLE_GOOD;
	if (find_image(image, sizeof(image)) <= 0 || !looks_whole(image))
		return 0;
	look_begins(&look, folder);
	error = start_image(image, &status, &took, said, sizeof(said));
	look_ends(&look);
	if (error || status != 1)
		return 0; /* (how it ends is another part's) */
	for (at = said; *at; at = end)
	{
		end = at + up_to(at, "\r\n");
		while (*end == '\r' || *end == '\n')
			*end++ = 0;
		if (strncmp(at, LOG_DATA, sizeof(LOG_DATA) - 1) != 0)
			continue;
		at += sizeof(LOG_DATA) - 1;
		if (strncmp(at, EXECUTABLE_WORDS, sizeof(EXECUTABLE_WORDS) - 1) == 0)
		{
			at += sizeof(EXECUTABLE_WORDS) - 1;
			if (strncmp(at, "is not one ", 11) == 0)
				executable = EXECUTABLE_OTHER;
			else if (strncmp(at, "cannot be opened", 16) == 0)
				executable = EXECUTABLE_SHUT;
			continue;
		}
		if (!lines++)
			result(FAILED, "Something is wrong with your copy of the game's files. What it is stands at the end of this window: "
				"it names your folders, so pc-check.txt leaves it out.");
		result(ALOUD, "%s", at);
	}
	return executable;
}

/* the folder that was given for the game's files, the one beside this program,
   or the last start's. The answer: whether there is one to look at; if not, the
   result says why */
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
		snprintf(folder, size, "%s", own_folder(own, sizeof(own)) == 0 ? own : ".");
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
	if (remembered && !is_folder(folder))
	{
		result(FAILED, "The folder with your copy of the game's files, which the last start used, is not there now. Is it on a "
			"stick or a drive that is unplugged? If you moved it, start the game: it asks for your copy again.");
		return 0;
	}
	/* default.xbe, which the game's own question asks for, stands for the folder it is in */
	if (is_file(folder) && length > 12 && strcasecmp(folder + length - 11, "default.xbe") == 0 &&
		(folder[length - 12] == '\\' || folder[length - 12] == '/'))
		folder[length - 12] = 0;
	if (!is_folder(folder))
	{
		result(FAILED, !is_file(folder) ? "The folder given for the game's files is not there, or may not be opened." :
			saves_folder(path, sizeof(path)) == SAVES_BESIDE ? "What was given as the folder with the game's files is a file. "
			"Give the folder that holds the maps folder; a disc image has to be unpacked into a folder first." :
			"What was given as the folder with the game's files is a file. The image of your disc is for halo2-port.exe: drop it "
			"there, and the game takes its files out of it once. This program looks at them after that, when you start it "
			"again.");
		return 0;
	}
	return 1;
}

/* the maps folder and the files in it. The answer: 1 when all is there, so that
   the game itself can look at it; 0 when something is amiss; -1 when there is no
   such folder */
static int look_at_maps(const char *folder)
{
	unsigned long away = 0, shut = 0, files = 0, map_files = 0, empty = 0;
	char path[PATH_ROOM + 800];
	struct dirent *entry;
	DIR *maps;
	size_t length;
	snprintf(path, sizeof(path), "%s\\maps", folder);
	maps = opendir(path);
	if (!maps)
	{
		result(FAILED, is_folder(path) ? "The maps folder may not be opened by this user." : maps_one_further_in(folder) ?
			"The folder given for the game's files holds no maps folder, but a folder in it does. Give that one." :
			"The folder given for the game's files holds no maps folder. Give the folder that holds it, not the maps folder "
			"itself.");
		return -1;
	}
	while ((entry = readdir(maps)) != NULL)
	{
		int file;
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(path, sizeof(path), "%s\\maps\\%s", folder, entry->d_name);
		if (!is_file(path))
			continue;
		files++;
		length = strlen(entry->d_name);
		if (length > 4 && strcasecmp(entry->d_name + length - 4, ".map") == 0)
		{
			struct stat status;
			map_files++;
			empty += stat(path, &status) == 0 && status.st_size == 0;
		}
		if (on_the_net(attributes(path)))
		{
			away++;
			continue;
		}
		file = open(path, O_RDONLY);
		if (file < 0)
			shut++;
		else
			close(file);
	}
	closedir(maps);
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
		result(PASSED, "The game's folder and its maps folder are there%s.", away ? "" : ", and every file can be opened");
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

/* EXECUTABLE: what the game said of it (look_at_copy) */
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

/* the letters of three languages and a space, in UTF-8 */
#define LETTERS "pc-check \xc3\xa9 \xd0\x98\xd0\xb3\xd1\x80\xd1\x8b \xe6\x97\xa5\xe6\x9c\xac"
#define PLAIN_LETTERS "pc-check plain"

static int put_file(const char *path, const char *text)
{
	int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666), good;
	if (file < 0)
		return -1;
	good = write(file, text, strlen(text)) == (ssize_t)strlen(text);
	return close(file) == 0 && good ? 0 : -1;
}

/* the names in a folder that start as the host layer's own second names do */
static int second_names(const char *folder)
{
	DIR *list = opendir(folder);
	struct dirent *entry;
	int count = 0;
	while (list && (entry = readdir(list)) != NULL)
		count += strncmp(entry->d_name, "port~", 5) == 0;
	if (list)
		closedir(list);
	return count;
}

static void look_at_files(const char *folder)
{
	char one[PATH_ROOM + 40], two[PATH_ROOM + 40], back[16];
	struct timespec start;
	long slowest = 0, took;
	int held, i, failed = 0;
	snprintf(one, sizeof(one), "%s\\one.bin", folder);
	snprintf(two, sizeof(two), "%s\\two.bin", folder);
	/* a file replaced while it is open, as the game's saves are, and one
	   deleted while it is open */
	memset(back, 0, sizeof(back));
	if (put_file(one, "first") || put_file(two, "second"))
	{
		result(FAILED, "A file could not be written there (error %d). "
			"Copy the game's folder to a place of your own, such as Documents.", errno);
		return;
	}
	held = open(one, O_RDONLY);
	if (held < 0 || rename(two, one) != 0 || read(held, back, 5) != 5 || memcmp(back, "first", 5))
		result(FAILED, "A file could not be replaced while it is open (error %d). "
			"The game's saves may fail there: copy its folder to a disk inside the PC.", errno);
	else
		result(PASSED, "A file can be replaced while it is open.");
	if (held >= 0)
		close(held);
	held = open(one, O_RDONLY);
	if (held < 0 || unlink(one) != 0 || is_file(one))
		result(FAILED, "A file could not be deleted while it is open (error %d). "
			"The game's saves may fail there: copy its folder to a disk inside the PC.", errno);
	if (held >= 0)
		close(held);
	if (second_names(folder))
		result(FAILED, "The files' second names (port~...) stayed behind. "
			"With no game running they can be deleted.");
	/* many small files: a virus scanner looks at each */
	for (i = 0; i < 200; i++)
	{
		clock_gettime(CLOCK_MONOTONIC, &start);
		if (put_file(two, "a small file") || rename(two, one) != 0 || (i % 2 && unlink(one) != 0))
			failed++;
		took = milliseconds_since(&start);
		if (took > slowest)
			slowest = took;
	}
	if (failed)
		result(FAILED, "%d of 200 small files could not be written, renamed or deleted (the last error %d): another program "
			"holds them. End programs that copy or sync the folder, or copy it to a place of your own. A virus scanner can do it "
			"too: leave that one on, and send this file when you ask for help.", failed, errno);
	else if (slowest > 250)
		result(TO_KNOW, "200 small files were written, but one took %ld ms: a virus scanner may be looking at each. That "
			"is no fault; the game may stand still for a moment when it saves.", slowest);
	else
		result(PASSED, "200 small files were written, renamed and deleted, none in more than %ld ms.", slowest);
	unlink(one);
	unlink(two);
}

/* how many bytes the game's copies of its maps have that are there already:
   two on z and four on n (port/runtime/drives.c) */
static uint64_t bytes_of_copies(const char *root)
{
	char path[PATH_ROOM + 40];
	struct stat status;
	uint64_t bytes = 0;
	int i;
	for (i = 0; i < 6; i++)
	{
		snprintf(path, sizeof(path), "%s\\%c\\cache%03d.map", root, i < 2 ? 'z' : 'n', i);
		if (stat(path, &status) == 0)
			bytes += (uint64_t)status.st_size;
	}
	return bytes;
}

/* the room the game's copies of its maps want, and the files of a disc's
   image when the player gives one, in MB */
#define COPIES_MB 1600
#define IMAGE_MB 5000

/* folder: a folder of the check's own in root, where the game's saves are */
static void look_at_drive(const char *folder, const char *root, int place)
{
	port_wide path[PORT_HOST_WIDE_SIZE], volume[300], kind[64];
	char plain[80], word[80], file_name[PATH_ROOM + 40];
	struct statvfs room;
	struct port_file_times times = {1700000001, 1700000001}; /* an odd second */
	struct stat status;
	unsigned int drive;
	int file, coarse = 0;
	kind[0] = 0;
	if (port_host_wide_name(folder, path, PORT_HOST_WIDE_SIZE) != 0 || !GetVolumePathNameW(path, volume, 300))
	{
		result(TO_KNOW, "The kind of drive could not be told.");
		return;
	}
	GetVolumeInformationW(volume, NULL, 0, NULL, NULL, NULL, kind, 64);
	narrow(word, sizeof(word), kind);
	drive = GetDriveTypeW(volume);
	snprintf(file_name, sizeof(file_name), "%s\\time.bin", folder);
	if (put_file(file_name, "x") == 0 && (file = open(file_name, O_RDWR)) >= 0)
	{
		if (_futime64(file, &times) == 0 && fstat(file, &status) == 0)
			coarse = status.st_mtim.tv_sec != 1700000001;
		close(file);
	}
	unlink(file_name);
	result(TO_KNOW, "The folder is on %s with the file system %s; its files' times are kept to %s.",
		drive == 2 ? "a drive that can be taken out" : drive == 4 ? "a drive on the network" :
		drive == 3 ? "a fixed drive" : "a drive", outside_words(plain, sizeof(plain), word),
		coarse ? "two seconds" : "a second or better");
	if (statvfs(folder, &room) == 0)
	{
		unsigned long free_mb = (unsigned long)(room.f_bavail >> 20), kept_mb = 0;
		char copy[PATH_ROOM];
		if (room.f_bavail >> 20 > 0xffffffffu)
			free_mb = 0xffffffffu;
		if (stands_in("small-disk"))
			free_mb = 900;
		if (stands_in("half-disk"))
			free_mb = 3000;
		/* the copies of earlier games have their room already */
		if (free_mb < COPIES_MB)
			kept_mb = (unsigned long)(bytes_of_copies(root) >> 20);
		if (free_mb + kept_mb < COPIES_MB)
			result(FAILED, "Only %lu MB are free there. The game keeps up to about 1,500 MB of copies. Make room first.", free_mb);
		else if (free_mb < COPIES_MB)
			result(PASSED, "%lu MB are free there, beside the game's copies that are there already.", free_mb);
		else
			result(PASSED, "There is room for the game's copies and saves (about 1,500 MB; %lu GB are free).", free_mb >> 10);
		if (place == SAVES_USERS && free_mb >= COPIES_MB && free_mb < COPIES_MB + IMAGE_MB &&
			!(getenv("HALO2_PORT_DRIVE_D") && *getenv("HALO2_PORT_DRIVE_D")) && !remembered_copy(copy, sizeof(copy)))
			result(TO_KNOW, "If you play from the image of your disc, its files are copied there too, once: that takes about "
				"5 GB more, and %lu MB are free. A folder with the disc's files is used where it is.", free_mb);
	}
}

/* Windows's protection of a user's own folders (Documents, Pictures, the
   desktop) against programs it does not know: whether it is on */
static int folders_protected(void)
{
	char text[32];
	return setting_at(1, "SOFTWARE\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access",
		"EnableControlledFolderAccess", 0, text, sizeof(text)) && !strcmp(text, "1");
}

#define PROTECTED_WORDS "Windows keeps programs from writing here: its protection of folders against ransomware is on, and it " \
	"covers Documents, Pictures and the desktop. Copy the game's folder to another place, such as a new folder on the drive C, " \
	"or allow the game's program in Windows's security settings."

/* the same for a folder among the user's own programs' data, where nothing
   keeps a program of the user's from writing as a rule */
#define USERS_WORDS "The game cannot write in \"halo2-port\" in your programs' data (type %%LOCALAPPDATA%% into the Explorer's " \
	"address line; error %d), so it can keep no saves there. Make an empty folder named drives beside halo2-port.exe: the game " \
	"then keeps them in that one."

/* the files' second names (port~...) an earlier game left: a game that
   ended by itself or was closed leaves none */
static unsigned long names_left(const char *folder, int depth)
{
	char path[PATH_ROOM + 300];
	DIR *list = depth < 12 ? opendir(folder) : NULL;
	struct dirent *entry;
	unsigned long count = 0;
	while (list && (entry = readdir(list)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		if (strcmp(entry->d_name, "port~saves.room") == 0)
			continue; /* room kept for one more save (files.c): there after every game */
		if (strncmp(entry->d_name, "port~", 5) == 0)
			count++;
		else if (snprintf(path, sizeof(path), "%s\\%s", folder, entry->d_name) < (int)sizeof(path) && is_folder(path))
			count += names_left(path, depth + 1);
	}
	if (list)
		closedir(list);
	return count;
}

/* the game's own folder, where the saves are elsewhere: the game keeps its log
   beside its program, and does not start where it cannot (launch_windows.c) */
static void look_at_own_folder(void)
{
	char own[PATH_ROOM], path[PATH_ROOM + 300];
	if (own_folder(own, sizeof(own)) != 0 || find_image(path, sizeof(path)) <= 0)
		return;
	snprintf(path, sizeof(path), "%s\\pc-check.tmp", own);
	if (put_file(path, "x") != 0)
		result(FAILED, folders_protected() ? PROTECTED_WORDS : "Windows does not let a program write into the game's own folder (as "
			"under Program Files), and the game does not start there, since it keeps its log beside its program. Copy the "
			"folder to a place of your own, such as Documents.");
	unlink(path);
}

void part_drives(void)
{
	char root[PATH_ROOM], folder[PATH_ROOM + 40];
	const char *letters = GetACP() == 65001 ? LETTERS : PLAIN_LETTERS;
	DIR *list;
	struct dirent *entry;
	int was_there, seen = 0, kind = saves_folder(root, sizeof(root));
	if (kind < 0)
	{
		result(FAILED, "This folder's name is too long, or has letters this Windows does not give the game. Put the game's folder "
			"nearer to the top of the drive, in a folder with plain letters.");
		return;
	}
	if (port_settings_unusable())
		result(TO_KNOW, "The settings file, settings.txt, has lines that the game cannot use (%u of them): its own values count there. "
			"The game's log, log.txt, says of each what is wrong with it.", port_settings_unusable());
	if (kind == SAVES_BESIDE && (port_host_program_inside(L"OneDrive") ||
		port_host_program_inside(L"OneDriveConsumer") || port_host_program_inside(L"OneDriveCommercial")))
		result(TO_KNOW, "This folder is in a synced one (OneDrive). The game writes up to 1.5 GB into \"drives\" beside its program, "
			"which would all be sent to the net, and it cannot write a file while the sync holds it. Better copy the game's "
			"folder to a place that is not synced.");
	if (kind != SAVES_BESIDE)
		look_at_own_folder();
	was_there = is_folder(root);
	if (was_there)
	{
		unsigned long left = names_left(root, 0);
		if (left)
			result(FAILED, "%lu files with a name that begins with port~ are left from an earlier game, in %s: a game that "
				"was cut off (or one that runs now) leaves them, no other should. With no game running they can be deleted.",
				left, saves_words(kind));
		else
			result(PASSED, "Earlier games left no half-written files.");
	}
	if (!was_there && mkdir(root, 0777) != 0)
	{
		int no = errno;
		if (kind == SAVES_USERS)
			result(FAILED, USERS_WORDS, no);
		else if (folders_protected())
			result(FAILED, PROTECTED_WORDS);
		else if (no == EACCES || no == EPERM || no == EROFS)
			result(FAILED, "Windows does not let a program write here (as under Program Files), so the game could keep no saves. "
				"Copy the game's folder to a place of your own, such as Documents.");
		else
			result(FAILED, "The folder for saves and settings could not be made (error %d). "
			"Copy the game's folder to a place of your own, such as Documents.", no);
		return;
	}
	snprintf(folder, sizeof(folder), "%s\\%s", root, letters);
	if (!is_folder(folder) && mkdir(folder, 0777) != 0)
	{
		result(FAILED, kind == SAVES_USERS ? USERS_WORDS : folders_protected() ? PROTECTED_WORDS :
			errno == EACCES || errno == EPERM || errno == EROFS ?
			"Windows does not let a program write into the folder for saves and settings. Copy the game's folder to a place of "
			"your own, such as Documents. (Error %d.)" : "A folder could not be made there (error %d).", errno);
	}
	else
	{
		list = opendir(root);
		while (list && (entry = readdir(list)) != NULL)
			seen |= strcmp(entry->d_name, letters) == 0;
		if (list)
			closedir(list);
		if (!seen)
			result(FAILED, "A folder with letters of other languages in its name did not come back as it was made. Keep the game in "
				"a folder with plain letters.");
		else if (letters[9] != 'p')
			result(PASSED, "The folder for saves and settings can be written to, and one with a space and letters of other "
				"languages in its name works.");
		else
			result(PASSED, "The folder for saves and settings can be written to.");
		look_at_files(folder);
		look_at_drive(folder, root, kind);
		if (rmdir(folder) != 0)
		{
			int no = errno;
			result(TO_KNOW, "The check's own folder, its name beginning with pc-check, could not be taken away (error %d): delete "
				"it by hand, in %s.", no, saves_words(kind));
		}
	}
	if (!was_there)
		rmdir(root);
}

/* ---- the lock on the saves, between two processes ---- */

static int lock_folder(char *folder, size_t size)
{
	char root[PATH_ROOM];
	if (saves_folder(root, sizeof(root)) < 0)
		return -1;
	return snprintf(folder, size, "%s\\pc-check lock", root) < (int)size ? 0 : -1;
}

/* the PC's own time in milliseconds, the same for every program on it */
static unsigned long pc_time(void)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return (unsigned long)now.tv_sec * 1000 + (unsigned long)(now.tv_nsec / 1000000);
}

/* the first copy: takes the lock, says so and since when, and is gone half a
   second later without letting go, as a copy ended from the task list is */
#define LOCK_HELD_MS 500
void part_lock_holder(void)
{
	char folder[PATH_ROOM], line[40];
	intptr_t lock;
	if (lock_folder(folder, sizeof(folder)) != 0 || (!stands_in("no-lock") && port_host_folder_take(folder, &lock) != 1))
		exit(1);
	_write(1, line, (unsigned int)snprintf(line, sizeof(line), "held %lu.\n", pc_time()));
	pause_ms(LOCK_HELD_MS);
	TerminateProcess(GetCurrentProcess(), STATUS_LET_GO);
}

struct holder
{
	char text[64];
	unsigned long status;
	int answer;
};

static void *run_holder(void *argument)
{
	struct holder *holder = argument;
	holder->answer = run_part("lock-holder", holder->text, sizeof(holder->text), &holder->status, 10);
	return NULL;
}

void part_lock(void)
{
	char root[PATH_ROOM], folder[PATH_ROOM];
	struct holder holder;
	struct timespec start;
	pthread_t thread;
	intptr_t lock = -1;
	int was_there, answer = 0, refused = 0, late = 0, turn;
	long waited = 0;
	memset(&holder, 0, sizeof(holder));
	if (saves_folder(root, sizeof(root)) < 0 || lock_folder(folder, sizeof(folder)) != 0)
		return;
	was_there = is_folder(root);
	if ((!was_there && mkdir(root, 0777) != 0) || (!is_folder(folder) && mkdir(folder, 0777) != 0))
	{
		result(NOT_CHECKED, "Two copies on one folder were not tried: the folder could not be made.");
		if (!was_there)
			rmdir(root);
		return;
	}
	/* A PC with much to do may look only when the other process is gone again:
	   the lock is free by then, and that shows nothing. So it is tried anew */
	for (turn = 0; turn < 3 && (!turn || late); turn++)
	{
		memset(&holder, 0, sizeof(holder));
		answer = refused = late = 0;
		if (pthread_create(&thread, NULL, run_holder, &holder) != 0)
			return;
		clock_gettime(CLOCK_MONOTONIC, &start);
		/* until the other process has it; then until it is gone */
		while (milliseconds_since(&start) < 10000 && !strstr(holder.text, "."))
			pause_ms(5);
		if (stands_in("busy"))
			pause_ms(2 * LOCK_HELD_MS);
		clock_gettime(CLOCK_MONOTONIC, &start);
		while (milliseconds_since(&start) < 5000 && (answer = port_host_folder_take(folder, &lock)) == 0)
		{
			refused = 1;
			pause_ms(1);
		}
		waited = milliseconds_since(&start);
		if (answer == 1)
		{
			const char *since = strstr(holder.text, "held ");
			late = !refused && since && pc_time() - strtoul(since + 5, NULL, 10) >= LOCK_HELD_MS;
			port_host_folder_let_go(lock);
		}
		pthread_join(thread, NULL);
	}
	if (!strstr(holder.text, "held"))
		result(FAILED, "The folder for the saves could not be locked (error %d), so two copies on it could make a save twice. "
			"Play with one copy of the game at a time, or copy its folder to a disk inside the PC.",
			errno);
	else if (late)
		result(NOT_CHECKED, "Whether two copies on one folder take turns was not seen: this PC had too much else to do. Start this "
			"program again when it has less.");
	else if (!refused)
		result(FAILED, "Two copies held the saves at once. "
			"Play with one copy of the game at a time.");
	else if (answer != 1)
		result(FAILED, "A copy that ended while it saved kept the saves locked for more than 5 s. "
			"After a game that was cut off, wait a minute before you start the next.");
	else if (second_names(folder))
		result(FAILED, "The lock's file (port~saves.lock) stayed behind. "
			"With no game running it can be deleted.");
	else
		result(PASSED, "Two copies on one folder take turns, and one that is ended while it saves lets the other go on (after %ld "
			"ms).", waited > LOCK_HELD_MS ? waited - LOCK_HELD_MS : 0);
	rmdir(folder);
	if (!was_there)
		rmdir(root);
}

/* 200 waits of a millisecond: how long they took, and the longest */
static long wait_often(long *worst)
{
	struct timespec start, from;
	long one;
	int i;
	*worst = 0;
	clock_gettime(CLOCK_MONOTONIC, &start);
	for (i = 0; i < 200; i++)
	{
		clock_gettime(CLOCK_MONOTONIC, &from);
		pause_ms(1);
		one = milliseconds_since(&from);
		if (one > *worst)
			*worst = one;
	}
	return milliseconds_since(&start);
}

struct port_power
{
	unsigned char plugged_in, kind, percent, saver;
	unsigned long left, whole;
};

void part_clock(void)
{
	void *user = dlopen("user32.dll", RTLD_NOW), *kernel = dlopen("kernel32.dll", RTLD_NOW);
	void *(__stdcall *create)(unsigned long, const char *, const char *, unsigned long, int, int, int, int, void *, void *,
		void *, void *) = NULL;
	int (__stdcall *destroy)(void *) = NULL;
	int (__stdcall *power_of)(struct port_power *) = NULL;
	struct port_power power;
	void *window = NULL;
	long took, worst, hidden = 0;
	int tries;
	memset(&power, 0, sizeof(power));
	power.plugged_in = 1;
	if (kernel)
		*(void **)&power_of = dlsym(kernel, "GetSystemPowerStatus");
	if (power_of)
		power_of(&power);
	if (stands_in("saver"))
		power.saver = 1;
	if (power.saver == 1)
		result(TO_KNOW, "The battery saver is on, which slows the whole PC: plug it in, or switch the saver off, to play.");
	else if (!power.plugged_in)
		result(TO_KNOW, "This PC runs on its battery: many are slower then.");
	took = wait_often(&worst);
	if (took <= 600)
		result(PASSED, "Short waits are short: 200 waits of a millisecond took %ld ms, the longest %ld ms.", took, worst);
	else
		result(FAILED, "200 waits of a millisecond took %ld ms (up to 600 is right), the longest %ld ms: the game would run "
			"unevenly. End programs that keep the PC busy, take a notebook off its battery saver, and try again.", took, worst);
	/* the same with a window nobody sees, as the game's is while another
	   one covers it: Windows 11 then takes short waits from a program that
	   has not said it needs them (the start-up does, start.c) */
	if (user)
	{
		*(void **)&create = dlsym(user, "CreateWindowExA");
		*(void **)&destroy = dlsym(user, "DestroyWindow");
	}
	if (create)
		window = create(0, "STATIC", "", 0x80000000ul, 0, 0, 64, 64, NULL, NULL, NULL, NULL);
	if (!window)
	{
		result(NOT_CHECKED, "No window could be made, so the waits of a covered game were not looked at.");
		return;
	}
	pause_ms(300);
	/* a PC busy for a moment is no reason to speak: Windows's rule lengthens
	   every try, a burst of other work seldom three */
	for (tries = 0; tries < 3; tries++)
	{
		long once = wait_often(&worst) + (stands_in("covered") ? 2900 : 0);
		if (tries == 0 || once < hidden)
			hidden = once;
		if (hidden <= 600 || hidden <= took + took / 2)
			break;
		pause_ms(500);
	}
	if (destroy)
		destroy(window);
	if (hidden <= 600 || hidden <= took + took / 2)
		result(PASSED, "They stay short in a program whose window nobody sees (%ld ms).", hidden);
	else
		result(FAILED, "They get long in a program whose window nobody sees (%ld ms): the game would slow down while another "
			"window covers it. Keep the game's window in front while you play.", hidden);
}
