/* port/runtime/windows/pc_check_pc.c checks whether Windows can run the game,
   reserve its memory, keep its saves and meet its timing needs.
   Start with part_system for Windows and the processor, part_memory for fixed
   addresses, part_drives for saves and settings, part_lock for two copies
   sharing a saves folder or part_clock for power settings and short waits. */

#include "pc_check.h"
#include "../host_memory.h"

/* ---- Windows and the game's memory ---- */

void part_system(void)
{
	enum { PF_XMMI64_INSTRUCTIONS_AVAILABLE = 10 }; /* SSE2 */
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
	if (GetACP() == UTF_8)
		result(PASSED, "Folders with letters of any language in their names can be used.");
	else
		result(TO_KNOW, "Only folders with the letters of this Windows's own language can be used (Windows 10 version "
			"1903 and later take them all): keep the game in a folder with plain letters.");
	if (IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE))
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

/* The game's two views start 0x5000 bytes into the Windows mappings
   described in host_memory.h. Test the first word the graphics device sees. */
#define GRAPHICS_VIEW 0x83145000u
#define GRAPHICS_SECOND_VIEW 0xf3145000u
#define GRAPHICS_VIEW_BYTES (0x84000000u - GRAPHICS_VIEW)
#define GRAPHICS_TEST_WORD 0x68616c6fu

/* Checks the fixed memory ranges the runtime reserves before main, as it does
   in the game. Then maps the two views of graphics memory at the addresses
   the graphics device uses and checks that a write through one is visible
   through the other.
   Reports the problem and returns 1 on failure. Returns 0 on success. */
static int look_at_memory(void)
{
	const struct port_host_place *places;
	const char *before;
	char words[HOLDER_ROOM], who[120], starts[60] = "";
	int count, i, twin, lacking = 0, again = port_host_places_again(&before);
	places = port_host_places(&count);
	if (again)
		snprintf(starts, sizeof(starts), " in %d starts, one after another", again + 1);
	if (port_host_highest_address() < GRAPHICS_VIEW)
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
	twin = port_host_map_twin((void *)GRAPHICS_VIEW, (void *)GRAPHICS_SECOND_VIEW, GRAPHICS_VIEW_BYTES);
	if (twin != 0)
	{
		result(FAILED, "The graphics memory could not be made (error %d): the PC may be out of memory. "
			"End other programs, or restart the PC, and try again.", errno);
		return 1;
	}
	*(volatile unsigned long *)GRAPHICS_VIEW = GRAPHICS_TEST_WORD;
	if (*(volatile unsigned long *)GRAPHICS_SECOND_VIEW != GRAPHICS_TEST_WORD)
	{
		result(FAILED, "The graphics memory's two views do not show the same bytes. "
			"Restart the PC and try again. If it comes again, send this file when you ask for help.");
		return 1;
	}
	if (again)
		result(AGAIN, "%d %s", again, who_sits(who, sizeof(who), before));
	return 0;
}

void part_memory(void) { exit(look_at_memory()); }

/* ---- the folder of the saves ---- */

/* letters from three languages and spaces, in UTF-8 */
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

/* Counts entries in this folder whose names begin with port~.
   The Windows file layer uses this prefix for temporary names when it
   moves an old file aside to replace it. */
static int count_temporary_names(const char *folder)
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

/* Tests whether open files can be replaced and deleted, checks for
   temporary names left behind and times repeated small file operations.
   This test overwrites and deletes one.bin and two.bin in folder. */
static void look_at_files(const char *folder)
{
	enum { SMALL_FILE_COUNT = 200, SLOW_FILE_MS = 250 };
	char one[PATH_ROOM + 40], two[PATH_ROOM + 40], back[16];
	struct timespec start;
	long slowest = 0, took;
	int held, i, failed = 0;
	snprintf(one, sizeof(one), "%s\\one.bin", folder);
	snprintf(two, sizeof(two), "%s\\two.bin", folder);
	/* a file replaced while it is open, as a game's save may be, and one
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
	if (count_temporary_names(folder))
		result(FAILED, "The files' second names (port~...) stayed behind. "
			"With no game running they can be deleted.");
	/* many small files: a virus scanner may look at each */
	for (i = 0; i < SMALL_FILE_COUNT; i++)
	{
		clock_gettime(CLOCK_MONOTONIC, &start);
		if (put_file(two, "a small file") || rename(two, one) != 0 || (i % 2 && unlink(one) != 0))
			failed++;
		took = milliseconds_since(&start);
		if (took > slowest)
			slowest = took;
	}
	if (failed)
		result(FAILED, "%d of %d small files could not be written, renamed or deleted (the last error %d): another program "
			"holds them. End programs that copy or sync the folder, or copy it to a place of your own. A virus scanner can do it "
			"too: leave that one on, and send this file when you ask for help.", failed, SMALL_FILE_COUNT, errno);
	else if (slowest > SLOW_FILE_MS)
		result(TO_KNOW, "%d small files were written, but one took %ld ms: a virus scanner may be looking at each. That "
			"is no fault; the game may stand still for a moment when it saves.", SMALL_FILE_COUNT, slowest);
	else
		result(PASSED, "%d small files were written, renamed and deleted, none in more than %ld ms.", SMALL_FILE_COUNT, slowest);
	unlink(one);
	unlink(two);
}

/* bytes of map copies already in the usual folders under ROOT,
   two on z and four on n (port/runtime/map_copies.c) */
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

/* The six map copies total 1420 MiB. Allow 1500 plus 200 to spare, and
   another 5000 for the files copied from a disc image.
   linux/check-pc.sh uses the same allowances. */
#define COPIES_MB 1700
#define IMAGE_MB 5000

/* Reports the drive type, file system, precision of file times and available
   space for map copies and saves. Also reports when unpacking a disc image
   may need more space.
   folder is the check's own directory inside root, the game's saves folder.
   place identifies which saves folder the game uses. */
static void look_at_drive(const char *folder, const char *root, int place)
{
	port_wide path[PORT_HOST_WIDE_SIZE], volume[300], kind[64];
	char plain[80], word[80], file_name[PATH_ROOM + 40];
	struct statvfs room;
	enum { DRIVE_REMOVABLE = 2, DRIVE_FIXED = 3, DRIVE_REMOTE = 4 };
	const int64_t odd_second = 1700000001;
	struct port_file_times times = {odd_second, odd_second};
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
			coarse = status.st_mtim.tv_sec != odd_second;
		close(file);
	}
	unlink(file_name);
	result(TO_KNOW, "The folder is on %s with the file system %s; its files' times are kept to %s.",
		drive == DRIVE_REMOVABLE ? "a drive that can be taken out" : drive == DRIVE_REMOTE ? "a drive on the network" :
		drive == DRIVE_FIXED ? "a fixed drive" : "a drive", outside_words(plain, sizeof(plain), word),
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
			!port_setting("HALO2_PORT_DRIVE_D") && !copy_beside(copy, sizeof(copy)) &&
			!remembered_copy(copy, sizeof(copy)))
			result(TO_KNOW, "If you want the files of your disc's image copied, that takes about 5 GB more, there or beside the "
				"game, and %lu MB are free there. The game can also play from the image where it lies, or from a folder with the "
				"disc's files.", free_mb);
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

/* Counts names beginning with port~ without descending into those folders.
   The room kept for a save does not count. DEPTH is 0 for the first folder
   and grows by one with each folder further in. At 12 the search goes no deeper. */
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
			continue; /* room kept for one more save (save_full_disk.c) when the disk allows */
		if (strncmp(entry->d_name, "port~", 5) == 0)
			count++;
		else if (snprintf(path, sizeof(path), "%s\\%s", folder, entry->d_name) < (int)sizeof(path) && is_folder(path))
			count += names_left(path, depth + 1);
	}
	if (list)
		closedir(list);
	return count;
}

/* Tries whether a file can be written into the game's own folder, and reports
   it when not. This is for a game whose saves are elsewhere: it keeps its log
   beside its program all the same, and does not start where it cannot
   (launch_windows.c) */
static void look_at_own_folder(void)
{
	char own[PATH_ROOM], path[PATH_ROOM + 300];
	if (port_host_program_folder(own, sizeof(own)) != 0 || find_image(path, sizeof(path)) <= 0)
		return;
	snprintf(path, sizeof(path), "%s\\pc-check.tmp", own);
	if (put_file(path, "x") != 0)
		result(FAILED, folders_protected() ? PROTECTED_WORDS : "Windows does not let a program write into the game's own folder (as "
			"under Program Files), and the game does not start there, since it keeps its log beside its program. Copy the "
			"folder to a place of your own, such as Documents.");
	unlink(path);
}

/* Warn about unusable settings and problems with the game's folder. */
static void check_saves_location(int kind)
{
	const unsigned unusable = port_settings_unusable();
	if (unusable)
		result(TO_KNOW, "The settings file, settings.txt, has lines that the game cannot use (%u of them): its own values count there. "
			"The game's log, log.txt, says of each what is wrong with it.", unusable);
	if (port_settings_beside())
		result(TO_KNOW, "There is a settings.txt in this folder, beside the game's program, and the game does not read it. It reads the "
			"one in %s: put your lines into that one.", saves_words(kind));
	if (kind == SAVES_BESIDE && (port_host_program_inside(L"OneDrive") ||
		port_host_program_inside(L"OneDriveConsumer") || port_host_program_inside(L"OneDriveCommercial")))
		result(TO_KNOW, "This folder is in a synced one (OneDrive). The game writes up to 1.5 GB into \"drives\" beside its program, "
			"which would all be sent to the net, and it cannot write a file while the sync holds it. Better copy the game's "
			"folder to a place that is not synced.");
	if (kind != SAVES_BESIDE)
		look_at_own_folder();
}

/* Reports temporary names in an existing saves folder before the check
   creates its test files there. */
static void check_leftover_files(const char *root, int kind)
{
	unsigned long left = names_left(root, 0);
	if (left)
		result(FAILED, "%lu files with a name that begins with port~ are left from an earlier game, in %s: a game that "
			"was cut off (or one that runs now) leaves them, no other should. With no game running they can be deleted.",
			left, saves_words(kind));
	else
		result(PASSED, "Earlier games left no half-written files.");
}

/* Check that the directory listing preserves the test folder's exact name. */
static void check_folder_name(const char *root, const char *letters, int utf8)
{
	int seen = 0;
	struct dirent *entry;
	DIR *list = opendir(root);
	while (list && (entry = readdir(list)) != NULL)
		seen |= strcmp(entry->d_name, letters) == 0;
	if (list)
		closedir(list);
	if (!seen)
		result(FAILED, "A folder with letters of other languages in its name did not come back as it was made. Keep the game in "
			"a folder with plain letters.");
	else if (utf8)
		result(PASSED, "The folder for saves and settings can be written to, and one with a space and letters of other "
			"languages in its name works.");
	else
		result(PASSED, "The folder for saves and settings can be written to.");
}

enum { DRIVE_ROOT = 3 }; /* the length of a drive's root, as C:\ */

/* Cuts the last name off a path of AT bytes with its separator, leaving at least LEAST bytes. Returns the new
   length. */
static size_t cut_last_name(char *path, size_t at, size_t least)
{
	while (at > least && path[at - 1] != '\\' && path[at - 1] != '/')
		at--;
	if (at > least)
		at--;
	path[at] = 0;
	return at;
}

/* Makes the folder for the saves, ROOT, and those above it that are not there yet, as the game does (port_make_folders).
   Returns 0, or -1 with errno set. *THERE becomes the length of the part of ROOT that was there before.
   The caller gives it to remove_made to clean up even after a failure. */
static int make_saves_folder(const char *root, size_t *there)
{
	char path[PATH_ROOM];
	size_t at = strlen(root);
	const size_t least = at >= DRIVE_ROOT && root[1] == ':' && (root[2] == '\\' || root[2] == '/') ? DRIVE_ROOT : 0;
	snprintf(path, sizeof(path), "%s", root);
	while (at > least && !is_folder(path))
		at = cut_last_name(path, at, least);
	*there = at;
	while (root[at])
	{
		for (at++; root[at] && root[at] != '\\' && root[at] != '/'; at++)
			;
		if (root[at - 1] == '\\' || root[at - 1] == '/')
			continue; /* no name between two separators, or after the last one */
		snprintf(path, sizeof(path), "%.*s", (int)at, root);
		if (mkdir(path, 0777) != 0)
			return -1;
	}
	return 0;
}

/* Takes away the folders that make_saves_folder made. One with something in it stays. */
static void remove_made(const char *root, size_t there)
{
	char path[PATH_ROOM];
	size_t at = strlen(root);
	snprintf(path, sizeof(path), "%s", root);
	while (at > there)
	{
		rmdir(path);
		at = cut_last_name(path, at, there);
	}
}

void part_drives(void)
{
	char root[PATH_ROOM], folder[PATH_ROOM + 40];
	size_t there = 0;
	const int utf8 = GetACP() == UTF_8;
	const char *letters = utf8 ? LETTERS : PLAIN_LETTERS;
	int was_there, kind = saves_folder(root, sizeof(root));
	if (kind < 0)
	{
		result(FAILED, "This folder's name is too long, or has letters this Windows does not give the game. Put the game's folder "
			"nearer to the top of the drive, in a folder with plain letters.");
		return;
	}
	check_saves_location(kind);
	was_there = is_folder(root);
	if (was_there)
		check_leftover_files(root, kind);
	else if (make_saves_folder(root, &there) != 0)
	{
		result(FAILED, kind == SAVES_USERS ? USERS_WORDS : "The folder that HALO2_PORT_ROOT names for saves and settings is not there "
			"and could not be made (error %d). Name another one, or take the setting away.", errno);
		remove_made(root, there);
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
		check_folder_name(root, letters, utf8);
		look_at_files(folder);
		look_at_drive(folder, root, kind);
		if (rmdir(folder) != 0)
		{
			const int saved_errno = errno;
			result(TO_KNOW, "The check's own folder, its name beginning with pc-check, could not be taken away (error %d): delete "
				"it by hand, in %s.", saved_errno, saves_words(kind));
		}
	}
	if (!was_there)
		remove_made(root, there);
}

/* ---- the lock on the saves, between two processes ---- */

/* Writes the name of the folder whose lock the check tries, one inside the
   folder for the saves. It makes no folder and takes no lock. Returns 0, or -1
   when the name cannot be had or does not fit */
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

#define LOCK_HELD_MS 500
#define HOLDER_START_TIMEOUT_MS 10000
#define LOCK_RELEASE_TIMEOUT_MS 5000
#define LOCK_ATTEMPTS 3

/* Take the lock, report the time and terminate half a second later without
   releasing it. The "no-lock" test only pretends to take it. */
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
};

static void *run_holder(void *argument)
{
	struct holder *holder = argument;
	if (stands_in("slow-holder"))
		pause_ms(HOLDER_START_TIMEOUT_MS + LOCK_HELD_MS);
	(void)run_part("lock-holder", holder->text, sizeof(holder->text), &holder->status, 10);
	return NULL;
}

/* Checks that two copies of the game cannot hold one folder at once, and that
   the folder is free again when the copy that holds it is ended. The other
   copy is part_lock_holder in a process of its own, which run_holder starts on
   a second thread. This process asks for the lock until it gets it,
   an error occurs or five seconds pass. */
void part_lock(void)
{
	char root[PATH_ROOM], folder[PATH_ROOM];
	struct holder holder;
	const char *since = NULL; /* where its text says that it holds the lock */
	struct timespec start;
	pthread_t thread;
	intptr_t lock = -1;
	int was_there, started = 1, answer = 0, refused = 0, not_seen = 0, reported = 1, turn;
	unsigned long taken = 0; /* the PC's time when this process had the lock */
	long waited = 0;
	size_t there = 0;
	if (saves_folder(root, sizeof(root)) < 0 || lock_folder(folder, sizeof(folder)) != 0)
		return;
	was_there = is_folder(root);
	if ((!was_there && make_saves_folder(root, &there) != 0) || (!is_folder(folder) && mkdir(folder, 0777) != 0))
	{
		result(NOT_CHECKED, "Two copies on one folder were not tried: the folder could not be made.");
		if (!was_there)
			remove_made(root, there);
		return;
	}
	/* A PC with much to do may look only when the other process is gone again: the lock
	   is free by then, and that shows nothing (not_seen). So it is tried anew. There is no
	   second try if the other process did not report its lock in time (reported is 0): the
	   first one has taken HOLDER_START_TIMEOUT_MS already */
	for (turn = 0; turn < LOCK_ATTEMPTS && reported && (!turn || not_seen); turn++)
	{
		memset(&holder, 0, sizeof(holder));
		answer = refused = not_seen = 0;
		started = !stands_in("no-thread") && pthread_create(&thread, NULL, run_holder, &holder) == 0;
		if (!started)
			break;
		clock_gettime(CLOCK_MONOTONIC, &start);
		/* Wait up to ten seconds for the report, then try the lock. */
		while (milliseconds_since(&start) < HOLDER_START_TIMEOUT_MS && !part_has_said(holder.text, "."))
			pause_ms(5);
		reported = part_has_said(holder.text, ".");
		if (stands_in("busy"))
			pause_ms(2 * LOCK_HELD_MS);
		clock_gettime(CLOCK_MONOTONIC, &start);
		while (milliseconds_since(&start) < LOCK_RELEASE_TIMEOUT_MS && (answer = port_host_folder_take(folder, &lock)) == 0)
		{
			refused = 1;
			pause_ms(1);
		}
		waited = milliseconds_since(&start);
		taken = pc_time();
		if (answer == 1)
			port_host_folder_let_go(lock);
		pthread_join(thread, NULL);
		since = strstr(holder.text, "held ");
		not_seen = !refused && (!reported || (answer == 1 && since && taken - strtoul(since + 5, NULL, 10) >= LOCK_HELD_MS));
	}
	if (!started)
		result(NOT_CHECKED, "Two copies on one folder were not tried: a second thread of this program could not start.");
	else if (!since)
		result(FAILED, "The folder for the saves could not be locked (error %d), so two copies on it could make a save twice. "
			"Play with one copy of the game at a time, or copy its folder to a disk inside the PC.",
			errno);
	else if (not_seen)
		result(NOT_CHECKED, "Whether two copies on one folder take turns was not seen: this PC had too much else to do. Start this "
			"program again when it has less.");
	else if (!refused)
		result(FAILED, "Two copies held the saves at once. "
			"Play with one copy of the game at a time.");
	else if (answer != 1)
		result(FAILED, "A copy that ended while it saved kept the saves locked for more than 5 s. "
			"After a game that was cut off, wait a minute before you start the next.");
	else if (count_temporary_names(folder))
		result(FAILED, "The lock's file (port~saves.lock) stayed behind. "
			"With no game running it can be deleted.");
	else
		result(PASSED, "Two copies on one folder take turns, and one that is ended while it saves lets the other go on (after %ld "
			"ms).", waited > LOCK_HELD_MS ? waited - LOCK_HELD_MS : 0);
	rmdir(folder);
	if (!was_there)
		remove_made(root, there);
}

/* ---- the power settings and short waits ---- */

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
	const unsigned long WS_POPUP = 0x80000000ul;
	const long wait_limit_ms = 600; /* total for 200 one-millisecond waits */
	void *user = dlopen("user32.dll", RTLD_NOW), *kernel = dlopen("kernel32.dll", RTLD_NOW);
	void *(__stdcall *create)(unsigned long, const char *, const char *, unsigned long, int, int, int, int, void *, void *,
		void *, void *) = NULL;
	int (__stdcall *destroy)(void *) = NULL;
	int (__stdcall *power_of)(struct port_power *) = NULL;
	struct port_power power;
	void *window = NULL;
	long took, worst, hidden = 0;
	int tries, short_enough;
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
	if (took <= wait_limit_ms)
		result(PASSED, "Short waits are short: 200 waits of a millisecond took %ld ms, the longest %ld ms.", took, worst);
	else
		result(FAILED, "200 waits of a millisecond took %ld ms (up to 600 is right), the longest %ld ms: the game would run "
			"unevenly. End programs that keep the PC busy, take a notebook off its battery saver, and try again.", took, worst);
	/* Repeat with a hidden window. Windows 11 may ignore a request for
	   short waits while the window is hidden. The startup code in start.c
	   asks Windows to keep honoring it. */
	if (user)
	{
		*(void **)&create = dlsym(user, "CreateWindowExA");
		*(void **)&destroy = dlsym(user, "DestroyWindow");
	}
	if (create)
		window = create(0, "STATIC", "", WS_POPUP, 0, 0, 64, 64, NULL, NULL, NULL, NULL);
	if (!window)
	{
		result(NOT_CHECKED, "No window could be made, so the waits of a covered game were not looked at.");
		return;
	}
	pause_ms(300);
	/* Try up to three times so a brief delay alone need not fail the check. */
	for (tries = 0; tries < 3; tries++)
	{
		long once = wait_often(&worst) + (stands_in("covered") ? 2900 : 0);
		if (tries == 0 || once < hidden)
			hidden = once;
		short_enough = hidden <= wait_limit_ms || hidden <= took + took / 2;
		if (short_enough)
			break;
		pause_ms(500);
	}
	if (destroy)
		destroy(window);
	if (short_enough)
		result(PASSED, "They stay short in a program whose window nobody sees (%ld ms).", hidden);
	else
		result(FAILED, "They get long in a program whose window nobody sees (%ld ms): the game would slow down while another "
			"window covers it. Keep the game's window in front while you play.", hidden);
}
