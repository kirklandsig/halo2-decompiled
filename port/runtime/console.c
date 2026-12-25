/* port/runtime/console.c: the console calls the game needs to start and run
   offline: the settings it reads (language, video standard and flags, game
   region), launch data and launching, loadable sections, the floating-point
   state around a callback, saved games, downloaded content and save
   signatures.

   Values the game's code shows:
   - XGetLanguage: language_from_console_setting maps 1 English, 2 Japanese, 3 German,
     4 French, 5 Spanish, 6 Italian, 7 Korean, 8 Chinese, 9 Portuguese (to
     English), anything else to English.
   - XGetAutoLogonFlag (declared by the game in profile_selection_callbacks.cpp):
     online_can_sign_in_automatically signs in automatically when it is 1.
   - XGetGameRegion: console_get_region knows NA 1, Japan 2, rest of world 4
     and manufacturing 0x80000000.
   - XGetVideoStandard and XGetVideoFlags: video_settings_read treats standard 3
     as the 50 Hz one (60 Hz with flag 0x40) and reads flags 1, 8 and 0x10.
   - XGetLaunchInfo: launch_data_check_demo wants ERROR_SUCCESS, LDT_TITLE and the
     text "XDEMOS" before it marks a demo launch.
   - XCreateSaveGame: ERROR_SUCCESS (0) on success, anything else a failure
     (saved_game_file_allocate_disk_slot, saved_game_find_free_name); the game passes
     CREATE_NEW (1) for a new save and OPEN_EXISTING (3) for an old one. The
     directory it returns, and szSaveGameDirectory, get file names appended
     with no separator (saved_game_compose_file_path, file_copy_open), so they end in a
     backslash; the game keeps at most 19 characters of them
     (saved_game_storage_list_files).
   - The content search: content_find_first treats INVALID_HANDLE_VALUE with
     ERROR_FILE_NOT_FOUND as "no content" and anything else as an error.
   - Signatures: XCalculateSignatureBegin returns INVALID_HANDLE_VALUE on
     failure (saved_preferences.cpp), Update and End return ERROR_SUCCESS, End
     with NULL abandons one (saved_game_file_tasks.cpp), and the game compares a
     computed signature with a stored one byte for byte. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "monotonic.h"
#include "host_settings.h"

#ifdef __linux__
#include "host_faults.h" /* port_host_end_limit */
/* null in a program without sse_fixup.c (the ARM hosts') */
#pragma weak port_host_end_limit
#endif

#define PORT_PATH_SIZE 1024

/* ---- settings ---- */

/* the languages the game has, by language_from_console_setting's numbers; 0 for one it
   has not */
static DWORD port_language_of(const char *locale)
{
	static const struct { const char *prefix; DWORD language; } locales[] = {
		{"en", 1}, {"ja", 2}, {"de", 3}, {"fr", 4}, {"es", 5},
		{"it", 6}, {"ko", 7}, {"zh", 8}, {"pt", 9},
	};
	size_t i;
	for (i = 0; i < sizeof(locales) / sizeof(locales[0]); i++)
		if (strncmp(locale, locales[i].prefix, 2) == 0 && !(locale[2] >= 'a' && locale[2] <= 'z'))
			return locales[i].language;
	return 0;
}

/* the language: $HALO2_PORT_LANGUAGE (1-9), else the host's locale (on
   Windows the language of the system's own windows, when no variable names
   one), else English (1). On Linux $LANGUAGE goes before the locale, as
   for the desktop's own programs: a list, "de:en", of the languages the
   player wants, most wanted first, where the locale (which then says how
   dates and numbers look) is another country's. It says nothing where the
   locale is the C one */
PORT_EXPORT(XGetLanguage, "_XGetLanguage@0");
DWORD WINAPI port_XGetLanguage(void)
{
	const char *locale;
	DWORD language = port_setting_number("HALO2_PORT_LANGUAGE", 0);
	if (language >= 1 && language <= 9)
		return language;
	locale = getenv("LC_ALL");
	if (!locale || !*locale)
		locale = getenv("LC_MESSAGES");
	if (!locale || !*locale)
		locale = getenv("LANG");
#ifdef _WIN32
	/* Windows sets none of the three: the language its own windows are in */
	if (!locale || !*locale)
		locale = port_host_language();
#endif
#ifndef _WIN32
	if (locale && *locale && strcmp(locale, "POSIX") != 0 && !(locale[0] == 'C' && (!locale[1] || locale[1] == '.')))
	{
		const char *wanted = getenv("LANGUAGE");
		for (; wanted && *wanted; wanted += strcspn(wanted, ":"), wanted += *wanted == ':')
			if ((language = port_language_of(wanted)) != 0)
				return language;
	}
#endif
	language = locale ? port_language_of(locale) : 0;
	return language ? language : 1;
}

/* the video standard: $HALO2_PORT_VIDEO_STANDARD, else 1 (the port's
   choice: any value but 3, the 50 Hz standard, gives the 60 Hz path) */
PORT_EXPORT(XGetVideoStandard, "_XGetVideoStandard@0");
DWORD WINAPI port_XGetVideoStandard(void)
{
	return port_setting_number("HALO2_PORT_VIDEO_STANDARD", 1);
}

/* the video flags. The wide picture is the player's setting: the game draws for
   it, and the window has its shape from the same setting (window/window_draw.c).
   The others that video_settings_read asks for (8, 0x10, 0x40) are
   $HALO2_PORT_VIDEO_FLAGS, else none */
#define PORT_VIDEO_WIDE 1u
PORT_EXPORT(XGetVideoFlags, "_XGetVideoFlags@0");
DWORD WINAPI port_XGetVideoFlags(void)
{
	const DWORD others = port_setting_number("HALO2_PORT_VIDEO_FLAGS", 0) & ~PORT_VIDEO_WIDE;
	return port_setting_on("HALO2_PORT_WIDESCREEN") ? others | PORT_VIDEO_WIDE : others;
}

/* the game's own reading of the two (video_settings_read) */
int port_video_fifty(void)
{
	return port_XGetVideoStandard() == 3 && !(port_XGetVideoFlags() & 0x40);
}

/* how many players one screen's campaign takes: the original's two, or three or four
   where $HALO2_PORT_CAMPAIGN_PLAYERS asks for them (include/campaign_players.h) */
long PORT_HOST_CALL port_campaign_players(void)
{
	const unsigned long players = port_setting_number("HALO2_PORT_CAMPAIGN_PLAYERS", 2);
	return players == 3 || players == 4 ? (long)players : 2;
}

/* the game region: $HALO2_PORT_GAME_REGION, else North America (1) */
PORT_EXPORT(XGetGameRegion, "_XGetGameRegion@0");
DWORD WINAPI port_XGetGameRegion(void)
{
	return port_setting_number("HALO2_PORT_GAME_REGION", XC_GAME_REGION_NA);
}

/* automatic sign-in to the online service (online_can_sign_in_automatically signs in when
   it is 1): never on the port, which is offline (0), unless
   $HALO2_PORT_AUTO_LOGON says otherwise */
unsigned long __stdcall port_XGetAutoLogonFlag(void) PORT_SYMBOL(XGetAutoLogonFlag, "_XGetAutoLogonFlag@0");
unsigned long __stdcall port_XGetAutoLogonFlag(void)
{
	return port_setting_number("HALO2_PORT_AUTO_LOGON", 0);
}

/* ---- launching ---- */

/* launch data: none on the port, unless $HALO2_PORT_LAUNCH_DATA gives a
   title's text (launch_data_check_demo looks for "XDEMOS"); without it the call
   fails, as for a program started from nothing */
PORT_EXPORT(XGetLaunchInfo, "_XGetLaunchInfo@8");
DWORD WINAPI port_XGetLaunchInfo(DWORD *type, LAUNCH_DATA *data)
{
	const char *text = port_setting("HALO2_PORT_LAUNCH_DATA");
	if (!text)
		return PORT_ERROR_HOST(ENOENT);
	*type = LDT_TITLE;
	memset(data, 0, sizeof(*data));
	strncpy((char *)data->port_data, text, sizeof(data->port_data) - 1);
	return ERROR_SUCCESS;
}

/* the game launches the demo player or the downloader by path and, if that
   returns, the dashboard (NULL) (xbox_image_launch.cpp). The port cannot run
   console programs, so a path returns at once; the dashboard ends the
   program through exit with status 0, the host's way of leaving a game
   (the port's choice), saying so on the standard error with the launch
   data's first four words as xbox_open_system_menu fills them for the dashboard
   (the page's reason, a context, two parameters; zeros after a demo or
   downloader launch) and the page the reason names, so a run's log tells
   this end from others, and why the game asked: a "no" to the legal
   text, changed settings (disc_error_overlay.cpp), too little room for saves,
   the network problems dialog's troubleshooter or the online menu
   (dialog_callbacks.cpp), the new account sign up (online_account_picker.cpp). */
static const char *port_dashboard_page(unsigned long reason)
{
	/* xbox_open_system_menu's table: each page (include/dialog_callbacks.h) and
	   its reason */
	switch (reason)
	{
	case XLD_LAUNCH_DASHBOARD_MAIN_MENU:
		return "main menu";
	case XLD_LAUNCH_DASHBOARD_MEMORY:
		return "memory";
	case XLD_LAUNCH_DASHBOARD_NETWORK_CONFIGURATION:
		return "network configuration";
	case XLD_LAUNCH_DASHBOARD_NEW_ACCOUNT_SIGNUP:
		return "new account sign up";
	case XLD_LAUNCH_DASHBOARD_ACCOUNT_MANAGEMENT:
		return "account management";
	case XLD_LAUNCH_DASHBOARD_ONLINE_MENU:
		return "online menu";
	}
	return "a page the game does not name";
}

/* The same in words for the player, whose choice in the game's own window
   it was: that window is gone a moment later. Nothing for the main menu's
   page, which is the console's way of leaving the game. */
static void port_dashboard_say(const LD_LAUNCH_DASHBOARD *dashboard)
{
	const char *line = NULL;
	switch (dashboard ? dashboard->dwReason : XLD_LAUNCH_DASHBOARD_MAIN_MENU)
	{
	case XLD_LAUNCH_DASHBOARD_MEMORY:
		/* the drive's letter and the blocks wanted; neither for the limit on
		   the number of saves, which are on u: too */
		port_drives_want_room(dashboard->dwParameter1 ? (char)dashboard->dwParameter1 : 'u', dashboard->dwParameter2);
		return;
	case XLD_LAUNCH_DASHBOARD_NETWORK_CONFIGURATION:
		line = "the game asked for the console's network settings. A PC has its own, so there is no such page here, and the "
			"game has ended. Look at the PC's network connection, then start the game again.";
		break;
	case XLD_LAUNCH_DASHBOARD_NEW_ACCOUNT_SIGNUP:
	case XLD_LAUNCH_DASHBOARD_ACCOUNT_MANAGEMENT:
	case XLD_LAUNCH_DASHBOARD_ONLINE_MENU:
		line = "the game asked for the console's page for online accounts. There is no online service here, so there is no "
			"such page, and the game has ended. Start it again; to play with others, choose split screen or system link.";
		break;
	default:
		return;
	}
	port_player_say_end("port runtime: ", line);
}

PORT_EXPORT(XLaunchNewImage, "_XLaunchNewImage@8");
void WINAPI port_XLaunchNewImage(const char *path, PLAUNCH_DATA data)
{
	const LD_LAUNCH_DASHBOARD *dashboard = (const LD_LAUNCH_DASHBOARD *)data;
	unsigned long reason = dashboard ? (unsigned long)dashboard->dwReason : 0ul;
	if (path)
	{
		port_set_error(ERROR_FILE_NOT_FOUND);
		return;
	}
	fprintf(stderr, "port runtime: the game asked for the dashboard (reason %lu, context %lu, parameters %lu %lu): "
		"its %s page; the port has no dashboard, so the program ends through exit with status 0\n", reason,
		dashboard ? (unsigned long)dashboard->dwContext : 0ul,
		dashboard ? (unsigned long)dashboard->dwParameter1 : 0ul,
		dashboard ? (unsigned long)dashboard->dwParameter2 : 0ul, port_dashboard_page(reason));
	port_dashboard_say(dashboard);
	fflush(NULL);
#ifdef __linux__
	/* after the message, which stays until the player has read it */
	if (port_host_end_limit)
		port_host_end_limit(0);
#endif
	exit(0);
}

/* ---- sections ---- */

/* every part of the port's image is always in memory, so a section loads
   at once; the game only tests the result for NULL (sound_effects_load_image,
   sound_effects_reload_image) before the sound device reads the DSP image by name.
   The result is a stand-in address (the port's choice). */
static char port_section_stand_in[16];

PORT_EXPORT(XLoadSection, "_XLoadSection@4");
void *WINAPI port_XLoadSection(const char *name)
{
	if (!name || !*name)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
	return port_section_stand_in;
}

PORT_EXPORT(XFreeSection, "_XFreeSection@4");
void WINAPI port_XFreeSection(const char *name)
{
	(void)name;
}

/* ---- the floating-point state (exposure_histogram_read_back wraps a callback in these) ---- */

/* each thread's own stack of saved states (fxsave's 512 bytes, 16-byte
   aligned) */
#define PORT_FPU_DEPTH 8
struct port_fpu_stack
{
	unsigned char states[PORT_FPU_DEPTH][512];
	int depth;
};

/* Windows places a thread's variables at 4 or 8 bytes, whatever they ask
   for, and fxsave faults off 16: the stack takes its own place in room for
   it. */
static __thread unsigned char port_fpu_room[sizeof(struct port_fpu_stack) + 15];

static struct port_fpu_stack *port_fpu_own(void)
{
	return (struct port_fpu_stack *)(((uintptr_t)port_fpu_room + 15) & ~(uintptr_t)15);
}

/* A state is all of the unit's registers on x86. By ARM's calling convention a
   call may change every such register but eight, and those eight each function
   puts back itself, so there the control register is all that has to be kept
   (two in 64-bit code). */
#if defined(__arm__)
#define PORT_FPU_SAVE(state) __asm__ __volatile__("vmrs %0, fpscr" : "=r"(*(unsigned int *)(state)))
#define PORT_FPU_RESTORE(state) __asm__ __volatile__("vmsr fpscr, %0" : : "r"(*(unsigned int *)(state)))
#elif defined(__aarch64__)
#define PORT_FPU_SAVE(state) __asm__ __volatile__("mrs %0, fpcr\n\tmrs %1, fpsr" : "=r"(((uint64_t *)(state))[0]), \
	"=r"(((uint64_t *)(state))[1]))
#define PORT_FPU_RESTORE(state) __asm__ __volatile__("msr fpcr, %0\n\tmsr fpsr, %1" : : "r"(((uint64_t *)(state))[0]), \
	"r"(((uint64_t *)(state))[1]))
#else
#define PORT_FPU_SAVE(state) __asm__ __volatile__("fxsave %0" : "=m"(*(state)))
#define PORT_FPU_RESTORE(state) __asm__ __volatile__("fxrstor %0" : : "m"(*(state)))
#endif

PORT_EXPORT(XSaveFloatingPointStateForDpc, "_XSaveFloatingPointStateForDpc@0");
void WINAPI port_XSaveFloatingPointStateForDpc(void)
{
	struct port_fpu_stack *stack = port_fpu_own();
	if (stack->depth < PORT_FPU_DEPTH)
		PORT_FPU_SAVE(&stack->states[stack->depth]);
	stack->depth++;
}

PORT_EXPORT(XRestoreFloatingPointStateForDpc, "_XRestoreFloatingPointStateForDpc@0");
void WINAPI port_XRestoreFloatingPointStateForDpc(void)
{
	struct port_fpu_stack *stack = port_fpu_own();
	if (stack->depth == 0)
		return;
	stack->depth--;
	if (stack->depth < PORT_FPU_DEPTH)
		PORT_FPU_RESTORE(&stack->states[stack->depth]);
}

/* ---- saved games ----

   A saved game is a folder in the root's drive, named by 8 hex digits (the
   port's choice), holding the game's files and one more, savename.port,
   with the display name (the game's 16-bit text, as given). */

#define PORT_SAVE_NAME_FILE "savename.port"
#define PORT_SAVE_NAME_LENGTH (sizeof(((XGAME_FIND_DATA *)0)->szSaveGameName) / sizeof(WCHAR))

static size_t port_wide_length(const WCHAR *text)
{
	size_t length = 0;
	while (text[length])
		length++;
	return length;
}

/* one save made or deleted at a time: two threads that make a save of one
   name at once would each find none and make one. The same goes for two
   copies of the game on one drive folder, so the folder is locked against
   other programs too for as long as one call takes: on Linux the folder
   itself (drives.c), on Windows by a file in it that goes with the lock
   (host_windows.c). The system lets the lock of a program that ended go. A
   lock that another program keeps longer than a save call takes (it was
   stopped in the middle) is waited for this long, and then the call goes on
   without it, as it does on a drive that cannot be locked */
#define PORT_SAVE_PATIENCE_MS 2000
/* a save with nothing in its files is left alone for this long. Another
   program with the same saves may be about to write them; and in a folder
   that a service keeps the same on two PCs a save comes file by file, its
   name perhaps long before the rest: taken away here, it would go from the
   other PC too */
#define PORT_SAVE_BARE_SECONDS (24 * 60 * 60)
/* and a change of a save's name that was not finished for this long, where
   the folder cannot be locked: another program may be making it just now */
#define PORT_SAVE_PAIR_MS 3000

static pthread_mutex_t port_save_lock = PTHREAD_MUTEX_INITIALIZER;
static intptr_t port_save_folder; /* the folder's lock, -1 for none; under the mutex */

static int port_save_root(const char *root, char *host_root, size_t size);
static void port_save_put_right(const char *host_root);

/* around each save call of a root; one whose folder is not there needs no
   lock (the call itself says so) */
static void port_save_begin(const char *root)
{
	char host_root[PORT_PATH_SIZE];
	const struct timespec pause = {0, 1000000};
	struct timespec start, now;
	pthread_mutex_lock(&port_save_lock);
	port_save_folder = -1;
	if (port_save_root(root, host_root, sizeof(host_root)) != 0)
		return;
	clock_gettime(CLOCK_MONOTONIC, &start);
	while (port_host_folder_lock(host_root, &port_save_folder) == 0)
	{
		clock_gettime(CLOCK_MONOTONIC, &now);
		if ((now.tv_sec - start.tv_sec) * 1000 + (now.tv_nsec - start.tv_nsec) / 1000000 >= PORT_SAVE_PATIENCE_MS)
			break;
		nanosleep(&pause, NULL);
	}
	port_save_put_right(host_root);
}

static void port_save_end(void)
{
	if (port_save_folder != -1)
		port_host_folder_unlock(port_save_folder);
	pthread_mutex_unlock(&port_save_lock);
}

/* whether a folder has a name the runtime gives a save's: 8 hex digits */
static int port_save_folder_named(const char *name)
{
	int i;
	for (i = 0; (name[i] >= '0' && name[i] <= '9') || (name[i] >= 'A' && name[i] <= 'F'); i++)
		;
	return i == 8 && !name[i];
}

/* what a file in a save's folder is. A profile's folder has the campaign too,
   in a file of its own, and the console's menu has a picture of each save,
   which the game writes before the rest (saved_game_storage.cpp). What is
   left is the save's own file: the profile, the game type */
#define PORT_SAVE_PICTURE_FILE "SaveImage.xbx"
#define PORT_SAVE_CAMPAIGN_FILE "auxilary.bin"

enum port_save_entry { PORT_SAVE_ENTRY_NONE, PORT_SAVE_ENTRY_CAMPAIGN, PORT_SAVE_ENTRY_OWN };

static enum port_save_entry port_save_entry_of(const char *name)
{
	if (name[0] == '.' || strncmp(name, "savename.", 9) == 0 || strstr(name, ".port-new-") ||
		strncmp(name, PORT_SAVE_PICTURE_FILE, sizeof(PORT_SAVE_PICTURE_FILE) - 1) == 0)
		return PORT_SAVE_ENTRY_NONE;
	return strncmp(name, PORT_SAVE_CAMPAIGN_FILE, sizeof(PORT_SAVE_CAMPAIGN_FILE) - 1) == 0 ? PORT_SAVE_ENTRY_CAMPAIGN :
		PORT_SAVE_ENTRY_OWN;
}

/* whether a file has a byte that is not 0 (yes too where it cannot be read).
   A new name for a save begins with a file of zeros as long as the save */
static int port_file_has_bytes(const char *path)
{
	char bytes[0x1000];
	ssize_t got, i;
	int found = 0, file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
		return 1;
	while (!found && (got = read(file, bytes, sizeof(bytes))) != 0)
	{
		found = got < 0;
		for (i = 0; i < got && !found; i++)
			found = bytes[i] != 0;
	}
	close(file);
	return found;
}

/* the size and the last bytes of a save's campaign, which are the signature
   of the rest: 1, or 0 when it has none */
static int port_save_campaign_mark(const char *folder, long long *size, unsigned char mark[20])
{
	char path[PORT_PATH_SIZE + 128];
	struct stat status;
	int file, good;
	/* (its second name first: a whole file that is still to take its own) */
	snprintf(path, sizeof(path), "%s/%s.port-whole", folder, PORT_SAVE_CAMPAIGN_FILE);
	file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, PORT_SAVE_CAMPAIGN_FILE);
		file = open(path, O_RDONLY | O_CLOEXEC);
	}
	if (file < 0)
		return 0;
	good = fstat(file, &status) == 0 && status.st_size > 20 && lseek(file, status.st_size - 20, SEEK_SET) >= 0 &&
		read(file, mark, 20) == 20;
	if (good)
		*size = status.st_size;
	close(file);
	return good;
}

/* whether another save has the same campaign: a new name for a save begins
   with a copy of it */
static int port_save_campaign_is_a_copy(const char *folder)
{
	char other[PORT_PATH_SIZE + 64];
	const char *own = strrchr(folder, '/') + 1;
	unsigned char mark[20], other_mark[20];
	long long size, other_size;
	struct dirent *entry;
	DIR *directory;
	int found = 0;
	if (!port_save_campaign_mark(folder, &size, mark))
		return 0;
	snprintf(other, sizeof(other), "%.*s", (int)(own - 1 - folder), folder);
	directory = opendir(other);
	while (directory && !found && (entry = readdir(directory)) != NULL)
	{
		if (!port_save_folder_named(entry->d_name) || strcmp(entry->d_name, own) == 0)
			continue;
		snprintf(other, sizeof(other), "%.*s%.8s", (int)(own - folder), folder, entry->d_name);
		found = port_save_campaign_mark(other, &other_size, other_mark) && other_size == size && memcmp(mark, other_mark, 20) == 0;
	}
	if (directory)
		closedir(directory);
	return found;
}

/* whether the folder holds something of the player's: a file of the game's
   with something in it, its picture apart (yes too where that cannot be
   seen). A campaign beside an own file with nothing in it counts, unless
   another save has it as well */
static int port_save_has_files(const char *folder)
{
	char path[PORT_PATH_SIZE + 256];
	struct stat status;
	struct dirent *entry;
	DIR *directory = opendir(folder);
	int found = 0, own = 0, campaign = 0;
	if (!directory)
		return 1;
	while (!found && (entry = readdir(directory)) != NULL)
	{
		const enum port_save_entry kind = port_save_entry_of(entry->d_name);
		if (kind == PORT_SAVE_ENTRY_NONE)
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		if (stat(path, &status) != 0)
			found = 1;
		else if (!S_ISREG(status.st_mode))
			continue;
		else if (kind == PORT_SAVE_ENTRY_CAMPAIGN)
			campaign |= status.st_size > 0;
		else
		{
			own = 1;
			found = status.st_size > 0 && port_file_has_bytes(path);
		}
	}
	closedir(directory);
	return found || (campaign && (!own || !port_save_campaign_is_a_copy(folder)));
}

/* the folders of the saves this program made last and has not deleted; under
   the lock */
#define PORT_SAVES_MADE 16
static char port_save_made[PORT_SAVES_MADE][9];

static void port_save_made_note(const char *folder_name)
{
	static unsigned int oldest;
	int i;
	for (i = 0; i < PORT_SAVES_MADE && port_save_made[i][0]; i++)
		;
	strcpy(port_save_made[i < PORT_SAVES_MADE ? (unsigned int)i : oldest++ % PORT_SAVES_MADE], folder_name);
}

static void port_save_made_forget(const char *folder_name)
{
	int i;
	for (i = 0; i < PORT_SAVES_MADE; i++)
		if (strcmp(port_save_made[i], folder_name) == 0)
			port_save_made[i][0] = 0;
}

/* how far a folder's last change is from now, in milliseconds. Its time may lie
   ahead of the PC's clock: a server has a clock of its own, and the PC's may
   have been set back */
static int64_t port_save_change_apart(const struct stat *status)
{
	const struct timespec now = port_wall_time();
	const int64_t apart = ((int64_t)now.tv_sec - status->st_mtim.tv_sec) * 1000 + (now.tv_nsec - status->st_mtim.tv_nsec) / 1000000;
	return apart < 0 ? -apart : apart;
}

/* whether the save was being made when a program ended. The game makes a
   file that is empty, or all zeros, closes it, and writes it after that;
   listed, such a save would only be one the game calls damaged. One that this program is making, or
   that another one may be making just now, is none of these: the game takes
   20 ms at most from one step to the other. (Not longer: it asks for its
   saves as soon as it starts, and a player may start it again at once.) */
#define PORT_SAVE_MAKING_MS 200

static int port_save_half_made(const char *folder)
{
	const char *own = strrchr(folder, '/') + 1;
	struct stat status;
	int i;
	if (!port_save_folder_named(own))
		return 0;
	for (i = 0; i < PORT_SAVES_MADE; i++)
		if (strcmp(port_save_made[i], own) == 0)
			return 0;
	return stat(folder, &status) == 0 && port_save_change_apart(&status) >= PORT_SAVE_MAKING_MS && !port_save_has_files(folder);
}

/* the display name stored in a save's folder: 1; 0 when it has none, as a
   save that was being made when the program ended; -1 (errno set) when it
   could not be read just now (another program holds it, the disk failed, or
   there is no room for another open file).

   A save whose name the disk lost is not listed under a name made up here:
   the game reads a save only when its name begins with the game's own word
   for its kind, in one of its languages. Any other it calls damaged, and
   offers to delete it. */
static int port_save_name(const char *folder, WCHAR *name, size_t count)
{
	char path[PORT_PATH_SIZE + 32];
	struct stat status;
	int file, e;
	ssize_t got;
	snprintf(path, sizeof(path), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
	{
		e = errno;
		/* (Windows opens no folder, with the word it has for a held file) */
		if (e == ENOENT || e == ENOTDIR || (stat(path, &status) == 0 && S_ISDIR(status.st_mode)))
			return 0;
		errno = e;
		return -1;
	}
	got = read(file, name, (count - 1) * sizeof(WCHAR));
	e = errno;
	close(file);
	name[got > 0 ? (size_t)got / sizeof(WCHAR) : 0] = 0;
	if (got < 0 && e != EISDIR)
	{
		errno = e;
		return -1;
	}
	return *name != 0 && !port_save_half_made(folder);
}

static int port_same_name(const WCHAR *a, const WCHAR *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}
	return *a == *b;
}

/* the host folder of a root ("u:\") */
static int port_save_root(const char *root, char *host_root, size_t size)
{
	struct stat status;
	if (!root || !*root)
	{
		port_set_error(ERROR_PATH_NOT_FOUND);
		return -1;
	}
	if (port_host_path(root, host_root, size) != 0)
		return -1;
	if (stat(host_root, &status) != 0 || !S_ISDIR(status.st_mode))
	{
		port_set_error(ERROR_PATH_NOT_FOUND);
		return -1;
	}
	return 0;
}

/* the folder name of the save with that display name; 0 when none, -1
   (errno set) when it may be one that could not be read: "none" would then
   let a second save of the name be made. Should two folders hold the same
   name (the runtime never makes two, but a user's copy might), the first in
   the save search's order (by folder name) is the one, whatever the host's
   order. */
static int port_save_find(const char *host_root, const WCHAR *name, char *folder_name, size_t size)
{
	DIR *directory = opendir(host_root);
	struct dirent *entry;
	int found = 0, unread = 0;
	if (!directory)
		return -1;
	while ((entry = readdir(directory)) != NULL)
	{
		char folder[PORT_PATH_SIZE + 256];
		WCHAR stored[PORT_SAVE_NAME_LENGTH];
		int named;
		if (entry->d_name[0] == '.' || strlen(entry->d_name) >= size ||
			(found && strcmp(entry->d_name, folder_name) >= 0))
			continue;
		snprintf(folder, sizeof(folder), "%s/%s", host_root, entry->d_name);
		named = port_save_name(folder, stored, PORT_SAVE_NAME_LENGTH);
		if (named > 0 && port_same_name(stored, name))
		{
			strcpy(folder_name, entry->d_name);
			found = 1;
		}
		else if (named < 0 && port_save_folder_named(entry->d_name))
			unread = errno;
	}
	closedir(directory);
	if (found || !unread)
		return found;
	errno = unread;
	return -1;
}

/* the console directory of a save: the root, the folder and a backslash */
static int port_save_directory(const char *root, const char *folder_name, char *path, size_t size)
{
	size_t length = strlen(root);
	int n = snprintf(path, size, "%s%s%s\\", root, (length && root[length - 1] != '\\') ? "\\" : "", folder_name);
	return n < 0 || (size_t)n >= size ? -1 : 0;
}

/* ---- a save that takes another's place, and one that goes ----

   A save gets another name in this order: the game makes a new one, with a
   file of zeros and a copy of the campaign, deletes the old one, and only
   then writes the new one's file (saved_game_file_copy_update,
   saved_game_file_tasks.cpp). A program that ended after the delete left neither.
   So a delete that comes while a save made just before has nothing in its
   file but zeros only takes the old save's name away: its name file becomes
   PORT_SAVE_OLD and the new save's folder. The old save goes when the new
   one's file is whole and on the disk (port_save_file_done).

   Any other delete does the same with PORT_SAVE_NO_NEXT in the new one's
   place, and the name file goes last: the name is free at once, and a
   program that ended in between leaves no nameless files for good.

   What an ended program left of either is put right at the next one's first
   save call: with the new save whole the old one goes, else the old one has
   its name back and the new one, which holds nothing, goes. */
#define PORT_SAVE_OLD "savename.old-"
#define PORT_SAVE_NO_NEXT "00000000"
#define PORT_SAVE_PAIRS 4 /* one for each player */

/* the host folders of the saves made last whose own file is not whole yet,
   and of the old one that waits for each; empty for none. Under the lock */
static struct port_save_pair
{
	char next[PORT_PATH_SIZE + 64], old[PORT_PATH_SIZE + 64];
} port_save_pairs[PORT_SAVE_PAIRS];

/* the folder's entries on the disk (Windows keeps its names in a journal and
   has no such call) */
static void port_save_folder_flush(const char *folder)
{
#ifndef _WIN32
	const int file = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (file >= 0)
	{
		fsync(file);
		close(file);
	}
#else
	(void)folder;
#endif
}

/* a save's own file, whole: 2 for one that ends in its signature, 1 for one
   with nothing but zeros in it, as a new name for a save has it at first; 0 */
static int port_save_state(const char *folder)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int state = 0;
	while (directory && state != 2 && (entry = readdir(directory)) != NULL)
	{
		char path[PORT_PATH_SIZE + 320];
		struct stat status;
		if (port_save_entry_of(entry->d_name) != PORT_SAVE_ENTRY_OWN)
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		if (port_save_file_whole(path))
			state = 2;
		else if (stat(path, &status) == 0 && S_ISREG(status.st_mode) && status.st_size > 0 && !port_file_has_bytes(path))
			state = 1;
	}
	if (directory)
		closedir(directory);
	return state;
}

/* a folder and everything in it, away; the file LAST after all others, and
   only when they are gone */
static void port_remove_tree(const char *folder, const char *last)
{
	char path[PORT_PATH_SIZE + 256];
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int left = 0;
	while (directory && (entry = readdir(directory)) != NULL)
	{
		struct stat status;
		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0 || (last && strcmp(entry->d_name, last) == 0))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		if (lstat(path, &status) == 0 && S_ISDIR(status.st_mode))
			port_remove_tree(path, NULL);
		else if (unlink(path) != 0 && errno != ENOENT)
			left = 1;
	}
	if (directory)
		closedir(directory);
	if (last && !left)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, last);
		unlink(path);
	}
	rmdir(folder);
}

/* a save's folder whose name file is LAST, away */
static void port_save_remove(const char *folder, const char *last)
{
	port_remove_tree(folder, last);
	port_save_made_forget(strrchr(folder, '/') + 1);
}

/* the old save of a pair has its name back */
static void port_save_give_back(struct port_save_pair *pair)
{
	char from[PORT_PATH_SIZE + 96], to[PORT_PATH_SIZE + 96];
	if (!*pair->old)
		return;
	snprintf(from, sizeof(from), "%s/%s%s", pair->old, PORT_SAVE_OLD, strrchr(pair->next, '/') + 1);
	snprintf(to, sizeof(to), "%s/%s", pair->old, PORT_SAVE_NAME_FILE);
	if (rename(from, to) == 0)
		port_save_folder_flush(pair->old);
	*pair->old = 0;
}

/* a save was made in FOLDER: from now on an old one may wait for it */
static void port_save_pair_begin(const char *folder)
{
	static unsigned int oldest;
	int i;
	for (i = 0; i < PORT_SAVE_PAIRS && *port_save_pairs[i].next; i++)
		;
	if (i == PORT_SAVE_PAIRS)
	{
		/* (its new one was never written: the game was told) */
		i = (int)(oldest++ % PORT_SAVE_PAIRS);
		port_save_give_back(&port_save_pairs[i]);
	}
	snprintf(port_save_pairs[i].next, sizeof(port_save_pairs[i].next), "%s", folder);
	*port_save_pairs[i].old = 0;
}

/* the save in FOLDER is to go. NEXT: the folder's name of the new save it
   waits for, or PORT_SAVE_NO_NEXT; the pair, or NULL */
static struct port_save_pair *port_save_pair_for(const char *folder, const char **next)
{
	const size_t root = (size_t)(strrchr(folder, '/') + 1 - folder);
	struct port_save_pair *found = NULL;
	int i;
	*next = PORT_SAVE_NO_NEXT;
	for (i = 0; i < PORT_SAVE_PAIRS; i++)
	{
		struct port_save_pair *pair = &port_save_pairs[i];
		if (strcmp(pair->next, folder) == 0)
		{
			/* the new one goes itself: the old one stays the player's */
			port_save_give_back(pair);
			*pair->next = 0;
		}
		else if (*pair->next && !*pair->old && strncmp(pair->next, folder, root) == 0 && port_save_state(pair->next) == 1)
			found = pair;
	}
	if (found)
		*next = found->next + root;
	return found;
}

void port_save_file_done(const char *host_path)
{
	const char *end = strrchr(host_path, '/');
	char last[32];
	int i;
	if (!end)
		return;
	pthread_mutex_lock(&port_save_lock);
	for (i = 0; i < PORT_SAVE_PAIRS; i++)
	{
		struct port_save_pair *pair = &port_save_pairs[i];
		if (!*pair->next || strncmp(pair->next, host_path, (size_t)(end - host_path)) != 0 || pair->next[end - host_path] ||
			port_save_state(pair->next) != 2)
			continue;
		if (*pair->old)
		{
			snprintf(last, sizeof(last), "%s%s", PORT_SAVE_OLD, strrchr(pair->next, '/') + 1);
			port_save_remove(pair->old, last);
		}
		*pair->next = *pair->old = 0;
	}
	pthread_mutex_unlock(&port_save_lock);
}

/* one save an ended program left without its name: MARK is its name file */
static void port_save_put_right_one(const char *host_root, const char *folder, const char *mark)
{
	const char *next_name = mark + sizeof(PORT_SAVE_OLD) - 1;
	char next[PORT_PATH_SIZE + 64], from[PORT_PATH_SIZE + 128], to[PORT_PATH_SIZE + 96];
	snprintf(next, sizeof(next), "%s/%.8s", host_root, next_name);
	if (strcmp(next_name, PORT_SAVE_NO_NEXT) == 0)
	{
		port_save_remove(folder, mark);
		return;
	}
	port_save_settle(next); /* (its file may still have the name it was written under) */
	if (port_save_state(next) == 2)
	{
		port_save_remove(folder, mark);
		return;
	}
	if (!port_save_has_files(folder))
	{
		/* it was on its way out, and both are gone */
		port_save_remove(folder, mark);
		return;
	}
	snprintf(from, sizeof(from), "%s/%s", folder, mark);
	snprintf(to, sizeof(to), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	if (rename(from, to) != 0)
		return;
	port_save_folder_flush(folder);
	port_save_remove(next, PORT_SAVE_NAME_FILE);
}

/* before the first save call of a root does its work, under the lock. Where
   the folder could not be locked another program may be in the middle of its
   steps: what it changed a moment ago waits for a later call */
static void port_save_put_right(const char *host_root)
{
	static char done[PORT_PATH_SIZE];
	struct dirent *entry;
	DIR *directory;
	int all = 1, i;
	if (strcmp(done, host_root) == 0 || !(directory = opendir(host_root)))
		return;
	while ((entry = readdir(directory)) != NULL)
	{
		char folder[PORT_PATH_SIZE + 64], mark[32] = "";
		struct dirent *file;
		struct stat status;
		DIR *save;
		if (!port_save_folder_named(entry->d_name))
			continue;
		snprintf(folder, sizeof(folder), "%s/%.8s", host_root, entry->d_name);
		save = opendir(folder);
		while (save && !*mark && (file = readdir(save)) != NULL)
			if (strncmp(file->d_name, PORT_SAVE_OLD, sizeof(PORT_SAVE_OLD) - 1) == 0 &&
				port_save_folder_named(file->d_name + sizeof(PORT_SAVE_OLD) - 1))
				strcpy(mark, file->d_name);
		if (save)
			closedir(save);
		for (i = 0; i < PORT_SAVE_PAIRS; i++)
			if (strcmp(port_save_pairs[i].old, folder) == 0)
				*mark = 0; /* this program's own, under way */
		if (!*mark)
			continue;
		if (port_save_folder == -1 && (stat(folder, &status) != 0 || port_save_change_apart(&status) < PORT_SAVE_PAIR_MS))
			all = 0;
		else
			port_save_put_right_one(host_root, folder, mark);
	}
	closedir(directory);
	if (all)
		snprintf(done, sizeof(done), "%s", host_root);
}

/* the file with a new save's name, on the disk now, as the game has its own
   files: else a power cut could leave the save's data without its name. A
   full disk may show only at the flush, and then not again at the close, or
   only at the close. 0, or -1 with errno set */
static int port_save_name_write(const char *folder, const WCHAR *name)
{
	const ssize_t bytes = (ssize_t)(port_wide_length(name) * sizeof(WCHAR));
	char path[PORT_PATH_SIZE + 96];
	ssize_t written;
	int file, fault = 0;
	snprintf(path, sizeof(path), "%s/%s", folder, PORT_SAVE_NAME_FILE);
	file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (file < 0)
		return -1;
	written = write(file, name, (size_t)bytes);
	if (written != bytes)
		fault = written < 0 ? errno : ENOSPC; /* room for a part of it alone */
	/* (EINVAL is a file system that has no flush; EBADF is all that the
	   Windows C library says of any failure of it) */
	else if (fsync(file) != 0 && errno != EINVAL && errno != EBADF)
		fault = errno;
	if (close(file) != 0 && !fault)
		fault = errno;
	if (!fault)
		return 0;
	unlink(path);
	errno = fault;
	return -1;
}

/* a new save's folder, the first free number, with its name in it */
static DWORD port_save_make(const char *host_root, const WCHAR *name, char *folder_name, size_t folder_name_size)
{
	char folder[PORT_PATH_SIZE + 64];
	unsigned int number;
	for (number = 1; number != 0; number++)
	{
		snprintf(folder_name, folder_name_size, "%08X", number);
		snprintf(folder, sizeof(folder), "%s/%s", host_root, folder_name);
		if (mkdir(folder, 0777) == 0)
			break;
		if (errno != EEXIST)
			return port_error_from_errno(errno, 1);
	}
	port_save_made_note(folder_name);
	if (port_save_name_write(folder, name) != 0)
	{
		/* a save without its name is none: nothing of it stays */
		const int fault = errno;
		rmdir(folder);
		port_save_made_forget(folder_name);
		errno = fault;
		return port_error_from_errno(fault, 1);
	}
	/* (the file is on the disk; not every file system takes the folder's own
	   name along) */
	port_save_folder_flush(folder);
	port_save_folder_flush(host_root);
	port_save_pair_begin(folder);
	return ERROR_SUCCESS;
}

static DWORD port_save_create(const char *root, const WCHAR *name, DWORD creation_disposition, char *path, UINT path_size)
{
	char host_root[PORT_PATH_SIZE];
	char folder_name[64];
	int exists;
	if (!name || !*name || port_wide_length(name) >= PORT_SAVE_NAME_LENGTH)
		return PORT_ERROR_INVALID_PARAMETER;
	if (port_save_root(root, host_root, sizeof(host_root)) != 0)
		return ERROR_PATH_NOT_FOUND;
	exists = port_save_find(host_root, name, folder_name, sizeof(folder_name));
	if (exists < 0)
		return port_error_from_errno(errno, 1);
	switch (creation_disposition)
	{
	case CREATE_NEW:
		if (exists)
			return PORT_ERROR_ALREADY_EXISTS;
		break;
	case OPEN_EXISTING:
		if (!exists)
			return ERROR_FILE_NOT_FOUND;
		break;
	case OPEN_ALWAYS:
	case CREATE_ALWAYS:
		break;
	default:
		return PORT_ERROR_INVALID_PARAMETER;
	}
	if (!exists)
	{
		DWORD result;
		/* what can be refused is refused before anything is made */
		if (path && port_save_directory(root, "00000000", path, path_size) != 0)
			return PORT_ERROR_INVALID_PARAMETER;
		result = port_save_make(host_root, name, folder_name, sizeof(folder_name));
		if (result != ERROR_SUCCESS)
			return result;
	}
	else if (port_save_folder_named(folder_name))
	{
		char folder[PORT_PATH_SIZE + 64];
		snprintf(folder, sizeof(folder), "%s/%s", host_root, folder_name);
		port_save_settle(folder);
	}
	if (path && port_save_directory(root, folder_name, path, path_size) != 0)
		return PORT_ERROR_INVALID_PARAMETER;
	return ERROR_SUCCESS;
}

PORT_EXPORT(XCreateSaveGame, "_XCreateSaveGame@24");
DWORD WINAPI port_XCreateSaveGame(const char *root, const WCHAR *name, DWORD creation_disposition, DWORD flags,
	char *path, UINT path_size)
{
	DWORD result;
	(void)flags; /* the game passes 0 */
	port_writing_begin(1);
	port_save_begin(root);
	errno = 0;
	result = port_save_create(root, name, creation_disposition, path, path_size);
	if (result != ERROR_SUCCESS && result != PORT_ERROR_ALREADY_EXISTS && result != ERROR_FILE_NOT_FOUND && errno)
		port_drive_fault(port_path_drive(root), errno, PORT_DRIVE_WRITE); /* the game gives no reason, or a wrong one */
	port_save_end();
	port_writing_end(1); /* its files come next */
	return result;
}

PORT_EXPORT(XDeleteSaveGame, "_XDeleteSaveGame@8");
void WINAPI port_XDeleteSaveGame(const char *root, const WCHAR *name)
{
	char host_root[PORT_PATH_SIZE];
	char folder_name[64];
	char folder[PORT_PATH_SIZE + 64];
	char name_path[PORT_PATH_SIZE + 96];
	int found;
	if (!name || port_save_root(root, host_root, sizeof(host_root)) != 0)
		return;
	port_writing_begin(1);
	port_save_begin(root);
	found = port_save_find(host_root, name, folder_name, sizeof(folder_name));
	if (found > 0)
	{
		/* the name first ("a save that takes another's place", above): while
		   another program holds it, the save stays whole */
		struct port_save_pair *pair;
		const char *next;
		char last[32], old_path[PORT_PATH_SIZE + 96];
		snprintf(folder, sizeof(folder), "%s/%s", host_root, folder_name);
		snprintf(name_path, sizeof(name_path), "%s/%s", folder, PORT_SAVE_NAME_FILE);
		pair = port_save_pair_for(folder, &next);
		snprintf(last, sizeof(last), "%s%.8s", PORT_SAVE_OLD, next);
		snprintf(old_path, sizeof(old_path), "%s/%s", folder, last);
		if (rename(name_path, old_path) == 0)
		{
			port_save_folder_flush(folder);
			if (pair)
				snprintf(pair->old, sizeof(pair->old), "%s", folder);
			else
				port_save_remove(folder, last);
		}
		/* (a disk with no room for the longer name has room for none) */
		else if (unlink(name_path) == 0 || errno == ENOENT)
			port_save_remove(folder, NULL);
		else
			port_set_error(port_error_from_errno(errno, 1));
	}
	else
		port_set_error(found < 0 ? port_error_from_errno(errno, 1) : ERROR_FILE_NOT_FOUND);
	port_save_end();
	port_writing_end(1);
}

/* whether a save's folder holds nothing of the player's (port_save_has_files:
   a name, a picture, files with nothing in them) and was not changed for a
   day; 0 too for one that cannot be looked at. A folder in it, or a file
   nobody lists, is not the game's */
static int port_save_is_bare(const char *folder)
{
	DIR *directory;
	struct dirent *entry;
	struct stat status;
	int bare = 1;
	if (lstat(folder, &status) != 0 || !S_ISDIR(status.st_mode) ||
		port_wall_time().tv_sec - status.st_mtim.tv_sec < PORT_SAVE_BARE_SECONDS)
		return 0;
	directory = opendir(folder);
	if (!directory)
		return 0;
	errno = 0;
	while (bare && (entry = readdir(directory)) != NULL)
	{
		char path[PORT_PATH_SIZE + 256];
		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		bare = entry->d_name[0] != '.' && strncmp(entry->d_name, PORT_SAVE_OLD, sizeof(PORT_SAVE_OLD) - 1) != 0 &&
			lstat(path, &status) == 0 && S_ISREG(status.st_mode);
		errno = 0;
	}
	if (errno)
		bare = 0; /* the list may have ended early */
	closedir(directory);
	return bare && !port_save_has_files(folder);
}

/* The game asks for a save's folder and then writes its files there. A
   program that was ended between the two leaves a folder with a name and
   nothing of the player's: the game lists no such save, so nobody can choose
   or delete it. So the drives' start takes such folders away. Only folders
   named as this file names them, and only those with nothing in them: the
   first file with something in it makes it the player's */
void port_saves_start(void)
{
	char host_root[PORT_PATH_SIZE];
	DIR *directory;
	struct dirent *entry;
	port_save_begin("u:\\");
	if (port_save_folder != -1 && port_save_root("u:\\", host_root, sizeof(host_root)) == 0 &&
		(directory = opendir(host_root)) != NULL)
	{
		port_save_room_keep(host_root); /* files.c */
		while ((entry = readdir(directory)) != NULL)
		{
			char folder[PORT_PATH_SIZE + 64];
			if (!port_save_folder_named(entry->d_name))
				continue;
			snprintf(folder, sizeof(folder), "%s/%.8s", host_root, entry->d_name);
			if (port_save_is_bare(folder))
				port_save_remove(folder, PORT_SAVE_NAME_FILE);
		}
		closedir(directory);
	}
	port_save_end();
}

unsigned long port_saves_count(const char *folder, uint64_t *bytes)
{
	DIR *directory = opendir(folder), *save;
	struct dirent *entry, *file;
	unsigned long count = 0;
	*bytes = 0;
	while (directory && (entry = readdir(directory)) != NULL)
	{
		char path[PORT_PATH_SIZE + 64], file_path[PORT_PATH_SIZE + 64 + 256];
		struct stat status;
		if (!port_save_folder_named(entry->d_name))
			continue;
		snprintf(path, sizeof(path), "%s/%.8s", folder, entry->d_name);
		if ((save = opendir(path)) == NULL)
			continue;
		count++;
		while ((file = readdir(save)) != NULL)
		{
			snprintf(file_path, sizeof(file_path), "%s/%s", path, file->d_name);
			if (stat(file_path, &status) == 0 && S_ISREG(status.st_mode))
				*bytes += (uint64_t)status.st_size;
		}
		closedir(save);
	}
	if (directory)
		closedir(directory);
	return count;
}

/* a saved-game search: the root's folders that hold a display name, each
   save's find data made at the first call, then handed out in the order of
   their folders' names (byte by byte). The host's own order of a folder's
   entries is not the same on every host (a Linux file system's, Wine's),
   and the game lists a drive's profiles in the order the search gives
   them (saved_game_compare_file_indices sorts them by that place), so one drive would list
   its profiles in one order on Linux and in another on Windows. The
   runtime names a new save's folder by the first free number in 8 hex
   digits (XCreateSaveGame), so this is the order the saves were made in,
   except that a number a delete freed is taken by the next save made. */
struct port_save_search
{
	XGAME_FIND_DATA *saves;
	size_t count, next;
};

/* the longest root a search takes ("u:\" is three characters) */
#define PORT_SAVE_ROOT_SIZE 16

static void port_save_search_close(void *object)
{
	struct port_save_search *search = (struct port_save_search *)object;
	free(search->saves);
	free(search);
}

/* the folder search's current entry as a save of the root: its display
   name and console directory filled in; 0 when the entry is not a save */
static int port_save_fill(void *find, const char *root, XGAME_FIND_DATA *data)
{
	char folder[PORT_PATH_SIZE + 256];
	const char *name = data->wfd.cFileName;
	if (name[0] == '.' || !(data->wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		return 0;
	snprintf(folder, sizeof(folder), "%s/%s", port_find_folder(find), name);
	/* (the name first: a file put in its place makes the folder's time new,
	   and a half made save would look like one being made just now) */
	if (port_save_name(folder, data->szSaveGameName, PORT_SAVE_NAME_LENGTH) <= 0)
		return 0;
	if (port_save_folder_named(name))
		port_save_settle(folder); /* before the game looks which of its files are there */
	return port_save_directory(root, name, data->szSaveGameDirectory, sizeof(data->szSaveGameDirectory)) == 0;
}

static int port_save_order(const void *a, const void *b)
{
	return strcmp(((const XGAME_FIND_DATA *)a)->wfd.cFileName, ((const XGAME_FIND_DATA *)b)->wfd.cFileName);
}

/* every save of the root (the folder search's pattern), in the search,
   sorted: 1, 0 when there is none, -1 when out of memory */
static int port_save_list(struct port_save_search *search, const char *root, const char *pattern)
{
	XGAME_FIND_DATA entry;
	size_t room = 0;
	void *find;
	memset(&entry, 0, sizeof(entry));
	find = port_find_open(pattern, &entry.wfd);
	if (!find)
		return 0;
	do
	{
		if (!port_save_fill(find, root, &entry))
			continue;
		if (search->count == room)
		{
			size_t more = room ? room * 2 : 16;
			XGAME_FIND_DATA *grown = (XGAME_FIND_DATA *)realloc(search->saves, more * sizeof(*grown));
			if (!grown)
			{
				port_find_free(find);
				return -1;
			}
			search->saves = grown;
			room = more;
		}
		search->saves[search->count++] = entry;
		memset(&entry, 0, sizeof(entry));
	} while (port_find_continue(find, &entry.wfd));
	port_find_free(find);
	if (search->count > 1)
		qsort(search->saves, search->count, sizeof(*search->saves), port_save_order);
	return search->count > 0;
}

/* INVALID_HANDLE_VALUE when the root holds no save (saved_game_storage_count_directories counts
   none then) */
PORT_EXPORT(XFindFirstSaveGame, "_XFindFirstSaveGame@8");
HANDLE WINAPI port_XFindFirstSaveGame(const char *root, XGAME_FIND_DATA *data)
{
	char host_root[PORT_PATH_SIZE];
	char pattern[32];
	HANDLE handle;
	struct port_save_search *search;
	int listed;
	if (port_save_root(root, host_root, sizeof(host_root)) != 0)
		return INVALID_HANDLE_VALUE;
	search = (struct port_save_search *)calloc(1, sizeof(*search));
	if (!search || strlen(root) + 1 > PORT_SAVE_ROOT_SIZE)
	{
		free(search);
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	snprintf(pattern, sizeof(pattern), "%s%s*", root, root[strlen(root) - 1] == '\\' ? "" : "\\");
	memset(data, 0, sizeof(*data));
	port_save_begin(root);
	listed = port_save_list(search, root, pattern);
	port_save_end();
	if (listed <= 0)
	{
		port_save_search_close(search);
		port_set_error(listed < 0 ? PORT_ERROR_NOT_ENOUGH_MEMORY : ERROR_FILE_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	*data = search->saves[0];
	search->next = 1;
	handle = port_handle_new(PORT_HANDLE_SAVE_FIND, search, port_save_search_close);
	if (!handle)
	{
		port_save_search_close(search);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(XFindNextSaveGame, "_XFindNextSaveGame@8");
BOOL WINAPI port_XFindNextSaveGame(HANDLE handle, XGAME_FIND_DATA *data)
{
	struct port_save_search *search = (struct port_save_search *)port_handle_hold(handle, PORT_HANDLE_SAVE_FIND);
	size_t index;
	BOOL more;
	if (!search)
		return FALSE;
	/* each field is written again for the next save; at the end the data
	   is left as it was */
	index = __atomic_load_n(&search->next, __ATOMIC_RELAXED);
	while (index < search->count && !__atomic_compare_exchange_n(&search->next, &index, index + 1,
		0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
	more = index < search->count;
	if (more)
		*data = search->saves[index];
	else
		port_set_error(ERROR_NO_MORE_FILES);
	port_handle_drop(handle);
	return more;
}

/* closes a saved-game or content search (saved_game_storage_count_directories, content_find_next) */
PORT_EXPORT(XFindClose, "_XFindClose@4");
void WINAPI port_XFindClose(HANDLE handle)
{
	if (!port_handle_close_kind(handle, PORT_HANDLE_SAVE_FIND))
		port_handle_close_kind(handle, PORT_HANDLE_CONTENT_FIND);
}

/* ---- downloaded content ----

   The game lists the content on its drive (content_find_first:
   XFindFirstContent("t:\\", 0, ...)) and, for each package, reads
   "<directory>\\patch.lvl" (level_load_map_patch) and opens its maps as
   "<directory>\\<name>" (level_apply_map_package prints "%s\\%s"), so a
   package's directory has no backslash at its end. "None" must fail with
   ERROR_FILE_NOT_FOUND and the end of the list with ERROR_NO_MORE_FILES:
   content_find_first and content_find_next take any other error as a
   failed read (g_window_manager.music_and_content_status[4]). The game copies the display name but does
   not use it here.

   The port's choice: each folder in the root's "content" folder
   ("t:\\content", <root>/t/content on the host) is one package, its
   directory the console path of that folder ("t:\\content\\<folder>"),
   its display name the folder's name. Content a user already has (a map
   pack's files with its patch.lvl) goes in a folder there. */

struct port_content_search
{
	void *find;
	char folder[PORT_PATH_SIZE]; /* "t:\\content" */
};

static void port_content_search_close(void *object)
{
	struct port_content_search *search = (struct port_content_search *)object;
	if (search->find)
		port_find_free(search->find);
	free(search);
}

/* fills the game's data from a search result; 0 when it is not a package
   (a file, "." or "..") or does not fit */
static int port_content_fill(const struct port_content_search *search, const WIN32_FIND_DATA *found,
	XCONTENT_FIND_DATA *data)
{
	size_t i;
	int n;
	if (!(found->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || strcmp(found->cFileName, ".") == 0 ||
		strcmp(found->cFileName, "..") == 0)
		return 0;
	memset(data, 0, sizeof(*data));
	n = snprintf(data->szContentDirectory, sizeof(data->szContentDirectory), "%s\\%s", search->folder, found->cFileName);
	if (n < 0 || (size_t)n >= sizeof(data->szContentDirectory))
		return 0;
	for (i = 0; found->cFileName[i] && i + 1 < MAX_CONTENT_DISPLAY_NAME; i++)
		data->szDisplayName[i] = (unsigned char)found->cFileName[i];
	return 1;
}

/* the next package of a search; 0 at the end */
static int port_content_next(struct port_content_search *search, WIN32_FIND_DATA *found, XCONTENT_FIND_DATA *data)
{
	while (port_find_continue(search->find, found))
		if (port_content_fill(search, found, data))
			return 1;
	return 0;
}

PORT_EXPORT(XFindFirstContent, "_XFindFirstContent@12");
HANDLE WINAPI port_XFindFirstContent(const char *root, DWORD flags, XCONTENT_FIND_DATA *data)
{
	struct port_content_search *search;
	WIN32_FIND_DATA found;
	char pattern[PORT_PATH_SIZE + 8];
	size_t length;
	HANDLE handle;
	(void)flags; /* the game passes 0 */
	length = root ? strlen(root) : 0;
	search = (struct port_content_search *)calloc(1, sizeof(*search));
	if (!search || !root || length + 16 > sizeof(search->folder))
	{
		free(search);
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	snprintf(search->folder, sizeof(search->folder), "%s%scontent", root, length && root[length - 1] == '\\' ? "" : "\\");
	snprintf(pattern, sizeof(pattern), "%s\\*", search->folder);
	search->find = port_find_open(pattern, &found);
	if (!search->find || (!port_content_fill(search, &found, data) && !port_content_next(search, &found, data)))
	{
		/* no content folder, or no package in it: "none" */
		port_content_search_close(search);
		port_set_error(ERROR_FILE_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	handle = port_handle_new(PORT_HANDLE_CONTENT_FIND, search, port_content_search_close);
	if (!handle)
	{
		port_content_search_close(search);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(XFindNextContent, "_XFindNextContent@8");
BOOL WINAPI port_XFindNextContent(HANDLE handle, XCONTENT_FIND_DATA *data)
{
	struct port_content_search *search = (struct port_content_search *)port_handle_hold(handle, PORT_HANDLE_CONTENT_FIND);
	WIN32_FIND_DATA found;
	BOOL more;
	if (!search)
		return FALSE;
	more = port_content_next(search, &found, data);
	port_handle_drop(handle);
	if (!more)
		port_set_error(ERROR_NO_MORE_FILES);
	return more;
}

/* ---- save signatures ----

   A signature is the SHA-1 digest (20 bytes) of a fixed prefix, the
   non-roamable flag and the data (the port's choice of digest: the game
   needs only the same 20 bytes for the same data, and different ones when
   the data changes). SHA-1 as published in FIPS 180. */

struct port_sha1
{
	uint32_t state[5];
	uint64_t length;
	unsigned char block[64];
	size_t used;
};

static uint32_t port_rotate(uint32_t value, int bits)
{
	return (value << bits) | (value >> (32 - bits));
}

static void port_sha1_block(struct port_sha1 *sha, const unsigned char *block)
{
	uint32_t w[80], a, b, c, d, e;
	int i;
	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 | (uint32_t)block[i * 4 + 2] << 8 | block[i * 4 + 3];
	for (i = 16; i < 80; i++)
		w[i] = port_rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	a = sha->state[0]; b = sha->state[1]; c = sha->state[2]; d = sha->state[3]; e = sha->state[4];
	for (i = 0; i < 80; i++)
	{
		uint32_t f, k, t;
		if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
		else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
		else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
		else { f = b ^ c ^ d; k = 0xca62c1d6; }
		t = port_rotate(a, 5) + f + e + k + w[i];
		e = d; d = c; c = port_rotate(b, 30); b = a; a = t;
	}
	sha->state[0] += a; sha->state[1] += b; sha->state[2] += c; sha->state[3] += d; sha->state[4] += e;
}

static void port_sha1_start(struct port_sha1 *sha)
{
	sha->state[0] = 0x67452301;
	sha->state[1] = 0xefcdab89;
	sha->state[2] = 0x98badcfe;
	sha->state[3] = 0x10325476;
	sha->state[4] = 0xc3d2e1f0;
	sha->length = 0;
	sha->used = 0;
}

static void port_sha1_add(struct port_sha1 *sha, const unsigned char *data, size_t size)
{
	sha->length += size;
	while (size)
	{
		size_t n = 64 - sha->used;
		if (n > size)
			n = size;
		memcpy(sha->block + sha->used, data, n);
		sha->used += n;
		data += n;
		size -= n;
		if (sha->used == 64)
		{
			port_sha1_block(sha, sha->block);
			sha->used = 0;
		}
	}
}

static void port_sha1_end(struct port_sha1 *sha, unsigned char digest[20])
{
	uint64_t bits = sha->length * 8;
	unsigned char pad = 0x80;
	unsigned char length[8];
	int i;
	port_sha1_add(sha, &pad, 1);
	pad = 0;
	while (sha->used != 56)
		port_sha1_add(sha, &pad, 1);
	for (i = 0; i < 8; i++)
		length[i] = (unsigned char)(bits >> (56 - 8 * i));
	port_sha1_add(sha, length, 8);
	for (i = 0; i < 20; i++)
		digest[i] = (unsigned char)(sha->state[i / 4] >> (24 - 8 * (i % 4)));
}

/* the prefix every signature starts from (the port's own) */
static const char port_signature_prefix[] = "port save signature";

int port_save_file_whole(const char *host_path)
{
	int kind, whole = 0, file = open(host_path, O_RDONLY | O_CLOEXEC);
	unsigned char bytes[0x4000], digest[20];
	struct stat status;
	if (file < 0)
		return 0;
	/* (the flag is not kept with the file) */
	for (kind = 0; kind < 2 && !whole && fstat(file, &status) == 0 && S_ISREG(status.st_mode) && status.st_size > 20 &&
		lseek(file, 0, SEEK_SET) == 0; kind++)
	{
		const unsigned char flag = (unsigned char)kind;
		long long left = status.st_size - 20;
		ssize_t got = 0;
		struct port_sha1 sha;
		port_sha1_start(&sha);
		port_sha1_add(&sha, (const unsigned char *)port_signature_prefix, sizeof(port_signature_prefix));
		port_sha1_add(&sha, &flag, 1);
		while (left > 0 && (got = read(file, bytes, left < (long long)sizeof(bytes) ? (size_t)left : sizeof(bytes))) > 0)
		{
			port_sha1_add(&sha, bytes, (size_t)got);
			left -= got;
		}
		port_sha1_end(&sha, digest);
		whole = left == 0 && read(file, bytes, 20) == 20 && memcmp(bytes, digest, 20) == 0;
	}
	close(file);
	return whole;
}

PORT_EXPORT(XCalculateSignatureBegin, "_XCalculateSignatureBegin@4");
HANDLE WINAPI port_XCalculateSignatureBegin(DWORD flags)
{
	unsigned char flag = (flags & XCALCSIG_FLAG_NON_ROAMABLE) ? 1 : 0;
	HANDLE handle;
	struct port_sha1 *sha = (struct port_sha1 *)malloc(sizeof(*sha));
	if (!sha)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	port_sha1_start(sha);
	port_sha1_add(sha, (const unsigned char *)port_signature_prefix, sizeof(port_signature_prefix));
	port_sha1_add(sha, &flag, 1);
	handle = port_handle_new(PORT_HANDLE_SIGNATURE, sha, free);
	if (!handle)
	{
		free(sha);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(XCalculateSignatureUpdate, "_XCalculateSignatureUpdate@12");
DWORD WINAPI port_XCalculateSignatureUpdate(HANDLE handle, const BYTE *data, DWORD size)
{
	struct port_sha1 *sha = (struct port_sha1 *)port_handle_hold(handle, PORT_HANDLE_SIGNATURE);
	DWORD result = ERROR_SUCCESS;
	if (!sha)
		return PORT_ERROR_INVALID_HANDLE;
	if (size && !data)
		result = PORT_ERROR_INVALID_PARAMETER;
	else
		port_sha1_add(sha, data, size);
	port_handle_drop(handle);
	return result;
}

/* ends a calculation and frees its handle; NULL abandons it */
PORT_EXPORT(XCalculateSignatureEnd, "_XCalculateSignatureEnd@8");
DWORD WINAPI port_XCalculateSignatureEnd(HANDLE handle, XCALCSIG_SIGNATURE *result)
{
	struct port_sha1 *sha = (struct port_sha1 *)port_handle_hold(handle, PORT_HANDLE_SIGNATURE);
	if (!sha)
		return PORT_ERROR_INVALID_HANDLE;
	if (result)
		port_sha1_end(sha, result->port_bytes);
	port_handle_close_kind(handle, PORT_HANDLE_SIGNATURE); /* freed as the hold is dropped */
	port_handle_drop(handle);
	return ERROR_SUCCESS;
}
