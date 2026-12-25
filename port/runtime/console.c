/* port/runtime/console.c: the console calls the game needs to start and run
   offline: the settings it reads (language, video standard and flags, game
   region), launch data and launching, loadable sections, the floating-point
   state around a callback, and downloaded content. The saved games are in
   save_folders.c, their signatures in save_signatures.c.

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
   - The content search: content_find_first treats INVALID_HANDLE_VALUE with
     ERROR_FILE_NOT_FOUND as "no content" and anything else as an error. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <string.h>
#endif

#include "runtime.h"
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
