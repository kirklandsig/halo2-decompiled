/* port/runtime/console.c implements the console calls the game needs to
   start and run offline. It also reads the port's campaign and split-screen
   settings and logs messages from the game.

   - Start with port_XGetLanguage for language, video standard and flags,
     game region and automatic sign-in.
   - port_campaign_players and port_split_screen_full_detail read the
     port's settings. port_game_note logs each message once.
   - port_XGetLaunchInfo reads launch data. port_XLaunchNewImage handles
     requests to start another program or open the dashboard.
   - port_XLoadSection handles requests for loadable sections.
   - port_XSaveFloatingPointStateForDpc saves the floating-point state
     that the callback restores before it returns.

   Saved games are in save_folders.c, their signatures in save_signatures.c
   and map packs in map_packs.c.

   Values the game's code shows:
   - XGetLanguage: language_from_console_setting maps 1 English, 2 Japanese, 3 German,
     4 French, 5 Spanish, 6 Italian, 7 Korean, 8 Chinese, 9 Portuguese (to
     English), anything else to English.
   - XGetAutoLogonFlag (declared by the game in profile_selection_callbacks.cpp):
     online_can_sign_in_automatically requires 1 for an automatic sign-in attempt.
   - XGetGameRegion: console_get_region knows NA 1, Japan 2, rest of world 4
     and manufacturing 0x80000000.
   - XGetVideoStandard and XGetVideoFlags: video_settings_read treats standard 3
     as the 50 Hz one (60 Hz with flag 0x40) and reads flags 1, 8 and 0x10.
   - XGetLaunchInfo: launch_data_check_demo wants ERROR_SUCCESS, LDT_TITLE and the
     text "XDEMOS" before it marks a demo launch. */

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
/* null in a program without sse_fixup.c or arm_faults.c (the phone's app) */
#pragma weak port_host_end_limit
#endif

#ifdef __APPLE__
/* port/macos/host/language.c: the languages this Mac is set to, as a list */
const char *port_host_language(void);
#endif

/* ---- settings ---- */

/* a locale's language by language_from_console_setting's numbers; 0 for one that the
   game has not */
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

/* Return the console number of the first recognized language in a list
   such as "de:en", or 0 if none is recognized. The player lists languages
   in order of preference. A single locale is a list of one. */
static DWORD port_language_wanted(const char *list)
{
	while (*list)
	{
		DWORD language = port_language_of(list);
		if (language)
			return language;
		list += strcspn(list, ":");
		if (*list == ':')
			list++;
	}
	return 0;
}

#if defined(_WIN32) || defined(__APPLE__)
static const char *port_default_locale(void) { return port_host_language(); }
#else
static const char *port_default_locale(void) { return NULL; }
#endif

#ifdef _WIN32
static DWORD port_language_override(const char *locale) { (void)locale; return 0; }
#else
static DWORD port_language_override(const char *locale)
{
	const char *wanted;
	if (!locale || !*locale || !strcmp(locale, "POSIX") || (locale[0] == 'C' && (!locale[1] || locale[1] == '.')))
		return 0;
	wanted = getenv("LANGUAGE");
	return wanted ? port_language_wanted(wanted) : 0;
}
#endif

/* Return the game's language number. Use $HALO2_PORT_LANGUAGE if it is
   between 1 and 9. Otherwise take the first nonempty locale from LC_ALL,
   LC_MESSAGES and LANG. On Windows and Mac, use the system language if
   none of these names a locale.
   Outside Windows, try the player's LANGUAGE list before the locale.
   Desktop programs do this because the locale may only describe how to
   display dates and numbers. Ignore LANGUAGE if the locale is missing,
   is POSIX or C, or starts with "C.".
   Fall back to English (1) if no language is recognized. */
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
	if (!locale || !*locale)
		locale = port_default_locale();
	language = port_language_override(locale);
	if (language)
		return language;
	language = locale ? port_language_wanted(locale) : 0;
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

/* Return 1 when the game uses 50 Hz. As in video_settings_read, this
   requires standard 3 with the 60 Hz flag clear. */
int port_video_fifty(void)
{
	return port_XGetVideoStandard() == 3 && !(port_XGetVideoFlags() & 0x40);
}

/* how many players one screen's campaign takes: the original's two, or three or four
   where $HALO2_PORT_CAMPAIGN_PLAYERS asks for them (include/players/campaign_players.h) */
long PORT_HOST_CALL port_campaign_players(void)
{
	const unsigned long players = port_setting_number("HALO2_PORT_CAMPAIGN_PLAYERS", 2);
	return players == 3 || players == 4 ? (long)players : 2;
}

/* whether every window of a split screen has one player's material detail
   (include/rendering/split_screen_detail.h). Two of the game's files ask, each once */
long PORT_HOST_CALL port_split_screen_full_detail(void)
{
	return port_setting_on("HALO2_PORT_SPLIT_SCREEN_DETAIL");
}

/* a line of the log for what the game has to say, once for each text (include/base/game_notes.h).
   The address of a text identifies it, so the caller passes a string literal.
   After 64 texts nothing more is said */
void PORT_HOST_CALL port_game_note(const char *text)
{
	static const char *said[64];
	size_t i;
	for (i = 0; i < sizeof(said) / sizeof(said[0]); i++)
	{
		const char *before = NULL;
		if (__atomic_compare_exchange_n(&said[i], &before, text, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		{
			fprintf(stderr, "port runtime: the game: %s\n", text);
			return;
		}
		if (before == text)
			return;
	}
}

/* the game region: $HALO2_PORT_GAME_REGION, else North America (1) */
PORT_EXPORT(XGetGameRegion, "_XGetGameRegion@0");
DWORD WINAPI port_XGetGameRegion(void)
{
	return port_setting_number("HALO2_PORT_GAME_REGION", XC_GAME_REGION_NA);
}

/* the automatic sign-in flag (online_can_sign_in_automatically requires 1):
   off on the port, which is offline (0), unless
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

/* the dashboard's page that a launch's reason stands for, by xbox_open_system_menu's
   table (include/menus_and_screens/dialog_callbacks.h has the pages) */
static const char *port_dashboard_page(unsigned long reason)
{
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

/* Tells the player why the game ends: the page was their choice in the game's own
   window, which is gone a moment later. Nothing for the main menu's page, which
   is the console's way of leaving the game. */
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

/* For a launch by path, set the last error to ERROR_FILE_NOT_FOUND and
   return. For a dashboard request, end the program through exit with
   status 0. The port cannot run console programs. The game first tries
   the demo player or downloader by path. If that call returns, it requests
   the dashboard with no path (xbox_image_launch.cpp). The port treats
   this as a normal exit on the host.

   The log says so, with the page and the first words of the launch data (zeros
   after a demo or downloader launch). So a run's log tells this end from others.
   The main menu request looks the same after a "no" to the legal text
   (main_menu.cpp) and a button press on the disc error screen (disc_error_overlay.cpp).
   Other pages indicate trouble saving or too little room for saves, the network problems
   dialog's troubleshooter or the online menu (dialog_callbacks.cpp), or the new
   account sign up (online_account_picker.cpp). */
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
	/* Limit the exit to 15 seconds. This comes after the message, which stays until the player has read it. */
	if (port_host_end_limit)
		port_host_end_limit(0);
#endif
	exit(0);
}

/* ---- sections ---- */

/* Every part of the port's image is always in memory, so a section loads at once.
   The game only tests the result for NULL (sound_effects_load_image,
   sound_effects_reload_image) before asking the sound device for the DSP image by name:
   it gets a stand-in's address (the port's choice). */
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

/* ---- the floating-point state (the callback exposure_histogram_read_back wraps its work in these) ---- */

/* each thread's own stack of saved states (fxsave's 512 bytes, 16-byte
   aligned). Beyond eight levels, saves and matching restores do nothing */
#define PORT_FPU_DEPTH 8
struct port_fpu_stack
{
	unsigned char states[PORT_FPU_DEPTH][512];
	int depth;
};

/* fxsave faults at an address that is no multiple of 16, and Windows aligns a
   thread's variables to 4 or 8 bytes, whatever they ask for: so there is room to
   move the stack up to the next such address. */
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
