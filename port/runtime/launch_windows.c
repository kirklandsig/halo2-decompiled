/* port/runtime/launch_windows.c: the game started by a player, with a double
   click on halo2-port.exe or through play.cmd, which also reports a failed start.

   This process is not the game. It starts the program again, twice, each time
   as a process of its own with its lines in log.txt beside the program, and
   waits for it in the text window:

   1. look calls run to start the program with HALO2_PORT_DATA_CHECK set.
      The program finds the player's copy or asks for it
      (port/link/first_start.c). It checks the files, prints the folder
      name and exits. The launcher reports problems before the game starts.
   2. The launcher starts the game with that folder.

   It is a process beside the game because the game does not always have the
   last word: a graphics driver or Windows can end it in the middle of
   anything. This one is still there then, reads the status and the log, and
   says in plain words what happened.

   The defaults it chooses for the player (the graphics card, the sound) it
   names in HALO2_PORT_FILE_FIRST, so that the player's settings file goes
   before them (settings.c). It asks for a window itself.

   Start with port_launch. If it does not recognize a player's start, as
   with a test that sets HALO2_PORT_WINDOW, it returns PORT_LAUNCH_NOT
   without a message. The caller continues in the same process. */

#ifdef _WIN32

#include "host_windows.h"
#include "game_files.h"
#include "host_settings.h"
#include "launch_windows.h"
#include "windows/log_words.h"
#include "windows/new_process.h"

#define PORT_IMPORT __declspec(dllimport)

PORT_IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, unsigned short *name, unsigned long size);
PORT_IMPORT void *__stdcall CreateFileW(const unsigned short *name, unsigned long access, unsigned long share, void *rules,
	unsigned long disposition, unsigned long flags, void *form);
PORT_IMPORT unsigned long __stdcall RtlGetLastWin32Error(void);
PORT_IMPORT unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
PORT_IMPORT long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable, const int64_t *timeout);
PORT_IMPORT long __stdcall NtClose(void *handle);
PORT_IMPORT void *__stdcall GetStdHandle(unsigned long which);
PORT_IMPORT void *__stdcall LoadLibraryA(const char *name);
PORT_IMPORT int __stdcall FreeLibrary(void *library);
PORT_IMPORT int __stdcall SetConsoleCtrlHandler(int (__stdcall *handler)(unsigned long event), int add);
PORT_IMPORT unsigned long __stdcall GetConsoleProcessList(unsigned long *list, unsigned long size);
PORT_IMPORT int __stdcall GetConsoleMode(void *console, unsigned long *mode);
PORT_IMPORT int __stdcall FlushConsoleInputBuffer(void *console);
PORT_IMPORT int __stdcall WriteConsoleW(void *console, const unsigned short *text, unsigned long length,
	unsigned long *written, void *reserved);
PORT_IMPORT int __stdcall MultiByteToWideChar(unsigned int letters, unsigned long flags, const char *from, int from_size,
	unsigned short *to, int to_size);
void __cdecl port_settings_load(void); /* settings.c */
intptr_t __cdecl _get_osfhandle(int file);
int __cdecl _open_osfhandle(intptr_t file, int flags);

#define NO_HANDLE ((void *)-1)
#define MAY_WRITE 0x40000000ul    /* GENERIC_WRITE */
#define OTHERS_READ 1             /* FILE_SHARE_READ */
#define OPEN_OR_MAKE 4            /* OPEN_ALWAYS */
#define ERROR_HELD_BY_ANOTHER 32  /* ERROR_SHARING_VIOLATION */
#define THE_INPUT ((unsigned long)-10)

/* how the game ends (port/docs/trouble.md) */
#define ENDED_BY_CLOSE 0xc000013aul /* Ctrl+C, and the close of a window */
#define ENDED_BY_TASK_MANAGER 1
#define ENDED_WITHOUT_ANSWER 0xcffffffful /* by Windows, once the player let it close a window that answered no more */
#define ENDED_AT_LIMIT 5            /* HALO2_PORT_WINDOWS_SECONDS were over */
#define ENDED_WITHOUT_PLACE 2       /* another copy has one of the game's folders, or a memory reservation failed */
#define ENDED_AT_FAULT 3
#define ENDED_WITHOUT_WINDOW 4
#define ENDED_WITHOUT_COPY 6

#define DATA_SETTING "HALO2_PORT_DRIVE_D"
#define OUTPUT "output.txt" /* what the program prints */
#define WRONG_FILES "What is wrong with the folder of the game's files:\n"
#define WRONG_PACKS "What is wrong with your map packs:\n"

#ifdef PORT_BUILD_NAME
#define BUILD ": " PORT_BUILD_NAME
#define BUILD_LINE "port build: " PORT_BUILD_NAME
#else
#define BUILD ""
#define BUILD_LINE "port build: "
#endif

enum
{
	NAME = PORT_HOST_WIDE_SIZE,
	LINE = 4096
};

/* what a start has told the player */
enum told
{
	TOLD_NOTHING, /* the game ended as it should */
	TOLD_ADVICE,  /* it did, and something could be better */
	TOLD_WRONG
};

static char here[NAME]; /* the program's own folder; empty when its name cannot be had */

/* the log, open except while the last game's is renamed: nobody else can write
   it while it is open, and so a second start finds out that there is a first */
static int log_file = -1;

/* the first line of a log that holds a look: such a log is no game's, and the
   next start does not keep it. A look that ended by a fault is worth keeping,
   and its line is written over by the second, which has the same length */
static const char look_line[] = "port start: this start got as far as the look at your copy of the game\n";
static const char look_kept[] = "port start: this start ended by itself while it looked at your copy   \n";
typedef char look_lines_have_one_length[sizeof(look_line) == sizeof(look_kept) ? 1 : -1];

/* ---- words ---- */

/* The text window takes 16-bit letters, whatever page it reads bytes in.
   Output that goes elsewhere gets the original bytes in the process's code page. */
static void say(const char *text)
{
	static unsigned short wide[LINE];
	void *output = (void *)_get_osfhandle(1);
	unsigned long mode, written;
	int length;
	if (output == NO_HANDLE || !GetConsoleMode(output, &mode))
		_write(1, text, (unsigned int)strlen(text));
	else if ((length = MultiByteToWideChar(0, 0, text, -1, wide, LINE)) > 1)
		WriteConsoleW(output, wide, (unsigned long)length - 1, &written, NULL);
}

/* Prints the prompt and waits for the player to press Enter or close
   the window. An Enter from before the prompt does not count: the window
   keeps what is typed while the game runs. If RECOMPLAUNCHER is set,
   another launcher starts the program with nobody at the keyboard, so skip
   the prompt and the wait. */
static void let_read(const char *words)
{
	char letter;
	if (getenv("RECOMPLAUNCHER"))
		return;
	FlushConsoleInputBuffer(GetStdHandle(THE_INPUT)); /* (fails, and does nothing, where the input is no window's) */
	say(words);
	while (_read(0, &letter, 1) == 1 && letter != '\n')
		;
}

/* 1 once the player has pressed Ctrl+C or Ctrl+Break in this text window
   (leave_it_to_the_game sets it). These and the window's close are the
   game's to answer, but for the questions here. The system ends this process
   at the close by itself. After Ctrl+C it stays, and so does the window: a
   player whose game shows none presses it to read why */
static int ended_from_here;

/* Asks whether the game is to start although something is wrong.
   Returns 0 if the handler has recorded Ctrl+C or Ctrl+Break since
   the launcher installed it. Otherwise returns 1. */
static int is_to_start(const char *words)
{
	enum { HANDLER_MS = 200 }; /* Ctrl+C can end the read before the handler, on a thread of its own, has set ended_from_here */
	let_read(words);
	SleepEx(HANDLER_MS, 0);
	return !__atomic_load_n(&ended_from_here, __ATOMIC_SEQ_CST);
}

/* ---- the folder and its files ---- */

/* Returns the path to name in the program's folder.
   The next call overwrites the path. */
static const char *beside(const char *name)
{
	static char path[NAME];
	snprintf(path, sizeof(path), "%s\\%s", here, name);
	return path;
}

static int is_beside(const char *name, int kind)
{
	struct stat status;
	return stat(beside(name), &status) == 0 && (int)(status.st_mode & S_IFMT) == kind;
}

/* how many lines of the log have these words (log_words.h); SHOWN: each is
   said */
static int log_lines(const char *words, int shown)
{
	static char line[LINE];
	FILE *file = fopen(beside("log.txt"), "rb");
	int found = 0;
	while (file && fgets(line, sizeof(line), file))
		if (strstr(line, words))
		{
			found++;
			if (shown)
				say(line);
		}
	if (file)
		fclose(file);
	return found;
}

/* the log's lines that have these words, under a title; 0, and nothing said,
   when there are none */
static int say_lines(const char *title, const char *words)
{
	if (!log_lines(words, 0))
		return 0;
	say(title);
	return log_lines(words, 1);
}

static int log_open(void)
{
	unsigned short wide[NAME];
	void *file;
	if (port_host_wide_name(beside("log.txt"), wide, NAME) != 0)
		return 0;
	file = CreateFileW(wide, MAY_WRITE, OTHERS_READ, NULL, OPEN_OR_MAKE, 0, NULL);
	log_file = file == NO_HANDLE ? -1 : _open_osfhandle((intptr_t)file, 0);
	return log_file >= 0;
}

/* Tells the player why the log cannot be opened.
   Always returns 0 so the caller can return it as a failure. */
static int log_refused(void)
{
	if (RtlGetLastWin32Error() == ERROR_HELD_BY_ANOTHER)
		say("A game started from this folder still runs, on this PC or on another one that\n"
			"uses the same folder. Close that one first. (Two games at once need a folder\n"
			"each: READ ME FIRST.txt says how.)\n");
	else
		say("The game cannot write into its own folder, where it keeps its log. Copy the\n"
			"folder to a place of your own, such as Documents, and start the game there.\n");
	return 0;
}

/* Opens the log for this start. Returns 1 with the log open for writing
   or 0 after telling the player why it cannot be opened.
   Try to save the last game's log as log-before.txt because a player
   may restart after a crash before looking for the cause. Skip an empty
   log or one that still starts with look_line. If the rename fails
   even after retries, continue with the old log in place. */
static int log_take(void)
{
	char before[NAME], first[sizeof(look_line)];
	FILE *file;
	size_t length;
	int tries;
	if (!log_open())
		return log_refused();
	file = fopen(beside("log.txt"), "rb");
	length = file ? fread(first, 1, sizeof(first) - 1, file) : 0;
	if (file)
		fclose(file);
	first[length] = 0;
	if (length && strcmp(first, look_line) != 0)
	{
		close(log_file);
		snprintf(before, sizeof(before), "%s", beside("log-before.txt"));
		/* A virus scanner or a reader may have either file open.
		   This loop requests up to two seconds of sleep in all.
		   Each rename can also wait while it retries. */
		for (tries = 0; tries < 20 && rename(beside("log.txt"), before) != 0; tries++)
			SleepEx(100, 0);
		if (!log_open())
			return log_refused(); /* (by a second start, in this moment) */
	}
	return 1;
}

static void log_empty(void)
{
	lseek(log_file, 0, SEEK_SET);
	ftruncate(log_file, 0);
}

/* ---- what the player gets ---- */

/* Sets a default if the environment has no value for this setting.
   Adds its name to HALO2_PORT_FILE_FIRST so the player's settings file
   can override the default. */
static void choose(const char *name, const char *value)
{
	char names[NAME];
	const char *before = getenv("HALO2_PORT_FILE_FIRST");
	if (port_setting(name))
		return;
	snprintf(names, sizeof(names), "%s %s", before ? before : "", name);
	setenv("HALO2_PORT_FILE_FIRST", names, 1);
	setenv(name, value, 1);
}

/* port/link/player_folder.py --set records the folder's settings as
   NAME=VALUE pairs separated by | after the FOLDER_SETTINGS marker.
   (Not static, so the compiler takes no value of it for known) */
#define FOLDER_SETTINGS "port folder settings:"
extern char port_folder_settings[1024];
char port_folder_settings[1024] = FOLDER_SETTINGS;

static void choose_settings(void)
{
	char *at = port_folder_settings + sizeof(FOLDER_SETTINGS) - 1, *value, *end;
	while (*at)
	{
		end = strchr(at, '|');
		if (end)
			*end = 0;
		value = strchr(at, '=');
		*value = 0;
		choose(at, value + 1);
		at = end ? end + 1 : value + 1 + strlen(value + 1);
	}
	/* Two games at once on one PC need a folder for their saves each. One
	   named drives beside the program is this copy's; else the saves are the
	   user's, where every newer version finds them (paths.c) */
	if (is_beside("drives", S_IFDIR))
		choose("HALO2_PORT_ROOT", beside("drives"));
	choose("HALO2_PORT_GRAPHICS", "vulkan");
	choose("HALO2_PORT_SOUND_OUTPUT", "auto");
	choose("HALO2_PORT_WINDOW_COUNTS", "100");
	choose("HALO2_PORT_WINDOW_SCALE", "auto");
	choose("HALO2_PORT_WINDOW_TITLE_RATE", "1");
	setenv("HALO2_PORT_WINDOW", "1", 1);
	setenv("HALO2_PORT_WINDOW_STATE_FILE", beside("window.txt"), 1);
}

/* The first name dropped on play.cmd, cut out in place. The command interpreter
   treats & ^ % , ; = as special, so play.cmd passes on the original command line
   after its own name. Names containing spaces are quoted, and the line ends
   with one extra quotation mark. */
static const char *dropped_name(char *line)
{
	size_t length = strlen(line);
	char *end;
	if (length && line[length - 1] == '"')
		line[length - 1] = 0;
	end = *line == '"' ? strchr(++line, '"') : line + strcspn(line, " \t");
	if (end)
		*end = 0;
	return line;
}

/* a name without quotation marks, which no name has: one typed in a prompt
   may bring them along */
static void bare_name(char *name)
{
	char *to = name;
	for (; *name; name++)
		if (*name != '"')
			*to++ = *name;
	*to = 0;
}

/* Chooses how the program finds the player's copy of the game.
   Returns 1 when play should use the folder the check reports, or ask
   again if it reports none. Returns 0 to keep the copy named in the
   environment, which another launcher may have set.

   A dropped or typed name takes priority over the environment.
   Next comes the settings file, then a maps folder beside the program and
   the files of a disc image that were all copied beside it (game_files.h).
   Otherwise the program uses the last copy it remembers or asks. */
static int choose_copy(int argc, char **argv)
{
	static char line[2 * LINE], name[NAME], asked[NAME + 8];
	const char *dropped = getenv(PORT_DROPPED_SETTING);
	snprintf(line, sizeof(line), "%s", dropped ? dropped : "");
	snprintf(name, sizeof(name), "%s", dropped_name(line));
	if (!*name && argc > 1)
		snprintf(name, sizeof(name), "%s", argv[1]);
	bare_name(name);
	if (*name)
	{
		snprintf(asked, sizeof(asked), "ask:%s", name);
		setenv(DATA_SETTING, asked, 1);
		return 1;
	}
	if (port_setting(DATA_SETTING))
		return 0;
	strcpy(asked, "ask");
	if (is_beside("maps", S_IFDIR))
		snprintf(asked, sizeof(asked), "ask:%s", here);
	else if (is_beside(PORT_GAME_FILES "\\maps", S_IFDIR) && !is_beside(PORT_GAME_FILES "\\" PORT_COPY_BEGUN, S_IFREG))
		snprintf(asked, sizeof(asked), "ask:%s", beside(PORT_GAME_FILES));
	choose(DATA_SETTING, asked);
	return 1;
}

/* ---- the program, started again ---- */

static int __stdcall leave_it_to_the_game(unsigned long event)
{
	if (event < 2) /* Ctrl+C and Ctrl+Break */
		__atomic_store_n(&ended_from_here, 1, __ATOMIC_SEQ_CST);
	return 1;
}

static void *handed_on(void *handle)
{
	SetHandleInformation(handle, HANDLE_INHERITABLE, HANDLE_INHERITABLE);
	return handle;
}

/* Starts another copy of this program and waits for it to exit.
   Uses the named input and output files and sends errors to the log.
   If the output file cannot be opened, it tries NUL instead.
   A null input name selects this program's own input.
   Returns 1 after the child exits and puts its exit code in *status.
   If Windows cannot start the child, prints the reason and returns 0. */
static int run(const char *input, const char *output, unsigned long *status)
{
	unsigned short program[NAME], line[NAME + 3];
	struct port_start_up start = {0};
	struct port_process process;
	unsigned long length = GetModuleFileNameW(NULL, program, NAME), i;
	int in = input ? open(input, O_RDONLY) : -1, out = open(output, O_WRONLY | O_CREAT | O_TRUNC), started;
	char words[200];
	if (out < 0)
		out = open("NUL", O_WRONLY);
	line[0] = line[length + 1] = '"';
	line[length + 2] = 0;
	for (i = 0; i < length; i++)
		line[i + 1] = program[i];
	start.size = sizeof(start);
	start.flags = START_USES_HANDLES;
	start.input = handed_on(input ? (void *)_get_osfhandle(in) : GetStdHandle(THE_INPUT));
	start.output = handed_on((void *)_get_osfhandle(out));
	start.errors = handed_on((void *)_get_osfhandle(log_file));
	started = CreateProcessW(program, line, NULL, NULL, 1, 0, NULL, NULL, &start, &process);
	if (!started)
	{
		snprintf(words, sizeof(words), "Windows or a virus scanner did not let the game start (error %lu).\n", RtlGetLastWin32Error());
		say(words);
	}
	if (in >= 0)
		close(in);
	if (out >= 0)
		close(out);
	if (!started)
		return 0;
	NtWaitForSingleObject(process.process, 0, NULL);
	GetExitCodeProcess(process.process, status);
	NtClose(process.thread);
	NtClose(process.process);
	return 1;
}

/* ---- what is said ---- */

static void say_check(void)
{
	say("Double-click check-pc.exe in this folder: it looks for the cause and says what\n"
		"to do.\n");
}

static enum told ask_for_help(void)
{
	say("To ask for help, double-click make-report.cmd in this folder and send the file\n"
		"it makes, report.txt. Do it before you play twice more; you can read it first.\n"
		"Where to send it: https://github.com/kirklandsig/halo2-decompiled/issues/2316\n");
	return TOLD_WRONG;
}

/* Explains why the game or the file check ended.
   Returns TOLD_NOTHING for a normal exit or a close that needs no advice,
   TOLD_ADVICE for a close the log attributes to exhausted address space,
   or TOLD_WRONG for a failure or an expired time limit. */
static enum told say_end(unsigned long status)
{
	static const struct
	{
		unsigned long status;
		const char *words;
	} windows_ends[] = {
		{0xc0000005ul, "it stopped at a fault that its own report did not catch"},
		{0xc0000022ul, "Windows or a virus scanner did not let it run"},
		{0xc0000142ul, "a library it needs could not start"},
		{0xc0000374ul, "its memory was damaged, by itself or by a program that adds itself to others"},
		{0xc0000409ul, "a library it uses, often the graphics card's driver, stopped it at a fault"},
		{ENDED_WITHOUT_ANSWER, "its window had not answered for some seconds. A slow PC can take so long to\n"
			"begin a level. Wait 15 seconds the next time: then the log says where it was"},
	};
	const char *limit = port_setting("HALO2_PORT_WINDOWS_SECONDS");
	char words[NAME + 200];
	size_t i;
	if (status == ENDED_BY_CLOSE && log_lines(LOG_OUT_OF_ADDRESSES, 0))
	{
		say("The game closed itself: its own words above say why.\n");
		return TOLD_ADVICE;
	}
	if ((status == ENDED_BY_CLOSE || status == ENDED_BY_TASK_MANAGER || status == ENDED_WITHOUT_ANSWER) &&
		log_lines(LOG_STANDSTILL, 0) > log_lines(LOG_WENT_ON, 0))
	{
		say("The game had shown no new picture for a while when it was ended. Its log says\nwhere it was.\n");
		return ask_for_help();
	}
	if (status == 0 || status == ENDED_BY_CLOSE)
	{
		say(status ? "The game was ended by its window's close or by Ctrl+C.\n" : "The game ended by itself.\n");
		return TOLD_NOTHING;
	}
	if (status == ENDED_AT_LIMIT && limit)
	{
		snprintf(words, sizeof(words), "The game ended because its time was up. Nothing is broken: the setting\n"
			"HALO2_PORT_WINDOWS_SECONDS on this PC ends every game after that many seconds,\n"
			"here %s. Take the setting away to play without an end.\n", limit);
		say(words);
		return TOLD_WRONG;
	}
	for (i = 0; i < sizeof(windows_ends) / sizeof(windows_ends[0]); i++)
		if (status == windows_ends[i].status)
		{
			snprintf(words, sizeof(words), "Windows ended the game with status 0x%lx:\n%s.\n", status, windows_ends[i].words);
			say(words);
			say_check();
			return ask_for_help();
		}
	if (say_lines("The game cannot run on this PC as it is now:\n", LOG_CANNOT_RUN))
		return ask_for_help();
	if (status == ENDED_WITHOUT_PLACE)
	{
		say("The game did not start: another copy of it runs with the same folder for its\n"
			"saves. Close that one first.\n");
		return TOLD_WRONG;
	}
	if (status == ENDED_AT_FAULT)
	{
		snprintf(words, sizeof(words), "The game stopped at a fault: the end of \"%s\" says where.\n", beside("log.txt"));
		say(words);
		log_lines(LOG_CRASH_IN_WORDS, 1);
		if (log_lines(LOG_NO_PHYSICS, 0))
			say("The physics library's start-up values were not found, which every game needs:\n"
				"put your copy of the game's executable, default.xbe, beside the maps folder.\n");
	}
	else if (status == ENDED_WITHOUT_WINDOW)
		say("The game's window could not be opened, so the game ended. The reason stands\n"
			"above.\n");
	else
	{
		snprintf(words, sizeof(words), status >> 31 ? "The game ended with status 0x%lx: the end of \"%s\" may say why.\n" :
			"The game ended with status %lu: the end of \"%s\" may say why.\n", status, beside("log.txt"));
		say(words);
	}
	return ask_for_help();
}

/* whether the log says the game fell silent, or the sound device went away
   more often than one came back */
static int was_silent(void)
{
	return log_lines(LOG_SILENT, 0) || log_lines(LOG_SILENT_BY_ITSELF, 0) ||
		log_lines(LOG_LOST_SOUND, 0) > log_lines(LOG_SOUND_BACK, 0);
}

/* Reports what the window and log say about the game's display, files,
   graphics, disk, sound and settings. Returns TOLD_ADVICE if the player
   gets advice or a warning, or TOLD_NOTHING for routine information alone. */
static enum told say_game(void)
{
	static char line[LINE];
	FILE *file = fopen(beside("window.txt"), "rb");
	const int opened = file && fgets(line, sizeof(line), file);
	enum told told = TOLD_NOTHING;
	if (file)
		fclose(file);
	say("What the window said when it opened:\n");
	say(opened ? line : "nothing: the game ended before its first frame.\n");
	if (say_lines(WRONG_FILES, LOG_DATA))
		told = TOLD_ADVICE;
	if (say_lines(WRONG_PACKS, LOG_PACK_FAULT))
		told = TOLD_ADVICE;
	if (!say_lines("What drew the game:\n", LOG_DRAWN) && opened)
		say("The port's own drawing, on the processor, drew the game.\n");
	if (log_lines(LOG_BY_PROCESSOR, 0))
	{
		say("So no graphics card drew it: the processor did, many times slower. The graphics\n"
			"card's current driver, from the card's maker, brings its 32-bit Vulkan driver.\n");
		told = TOLD_ADVICE;
	}
	if (log_lines(LOG_DRIVES, 0))
	{
		/* (the program has said the line itself, in this window) */
		say("Something was wrong with a disk or a folder: the game's own words above say\n"
			"what, and what to do.\n");
		told = TOLD_ADVICE;
	}
	if (was_silent())
	{
		say("The game had no sound as it ended. See whether another program is heard now. If\n"
			"none is, plug in or switch on speakers or headphones, or choose a device in\n"
			"Windows's sound settings. check-pc.exe in this folder looks for the cause.\n");
		told = TOLD_ADVICE;
	}
	if (say_lines("The game had no music:\n", LOG_NO_MUSIC))
		told = TOLD_ADVICE;
	if (say_lines("What the game could not use of your settings file, settings.txt:\n", LOG_SETTINGS))
		told = TOLD_ADVICE;
	if (say_lines("What it could not use of your own keys in that file:\n", LOG_KEYS))
		told = TOLD_ADVICE;
	if (say_lines("What was wrong with your file of keys:\n", LOG_KEYS_FILE))
		told = TOLD_ADVICE;
	return told;
}

/* ---- the start ---- */

static int is_vulkan_here(void)
{
	void *library = LoadLibraryA("vulkan-1.dll");
	if (library)
		FreeLibrary(library);
	return library != NULL;
}

/* the folder the look found the copy in, which it prints at its end; empty when
   it did not come to that */
static char found[NAME];

static void read_found(void)
{
	FILE *file = fopen(beside(OUTPUT), "rb");
	*found = 0;
	if (file && fgets(found, sizeof(found), file))
		found[strcspn(found, "\r\n")] = 0;
	if (file)
		fclose(file);
}

/* Checks the player's copy in a separate process and reports any problems.
   Returns 1 if the game may start, even if some files are missing.
   Returns 0 if the launcher must stop. */
static int look(void)
{
	unsigned long status = 0;
	int copying;
	say("Looking at your copy of the game's files; this takes a few seconds. The first\n"
		"time a small window asks for it. When you have the files of a disc's image\n"
		"copied, which takes some minutes, this window says how far it is.\n");
	log_empty();
	write(log_file, look_line, sizeof(look_line) - 1);
	setenv("HALO2_PORT_DATA_CHECK", "1", 1);
	if (!run("NUL", beside(OUTPUT), &status))
		return 0;
	unsetenv("HALO2_PORT_DATA_CHECK");
	if (status == ENDED_WITHOUT_COPY)
	{
		say("The game needs your copy of its files, so it did not start. Start it again to\n"
			"be asked again: choose the image of your disc, or the file default.xbe in the\n"
			"folder that holds the disc's files.\n");
		return 0;
	}
	/* (where a copy failed and the player chose another one, the look has come to
	   its end) */
	read_found();
	copying = !*found && log_lines(LOG_COPY, 0) && !log_lines(LOG_COPY_WHOLE, 0);
	if (copying)
		say("The copy of your disc's files was broken off before its end, so the game did\n"
			"not start. Start it again and choose the same image. The game keeps complete\n"
			"files and resumes copying the rest.\n");
	/* 0 and 1 are the look's own ends: nothing is wrong, or something is */
	if (status > 1 && !(copying && status == ENDED_BY_CLOSE))
	{
		lseek(log_file, 0, SEEK_SET);
		write(log_file, look_kept, sizeof(look_kept) - 1);
		say_end(status);
		return 0;
	}
	if (copying)
		return 0;
	say_lines(WRONG_PACKS, LOG_PACK_FAULT); /* (the game plays without them) */
	if (say_lines(WRONG_FILES, LOG_DATA))
		return is_to_start("\nThe game starts all the same when you press Enter, but it stays black or stops\n"
			"where it needs what is missing. To put it right first, close this window.\n");
	if (log_lines(LOG_DRIVES, 0))
		/* (the program has said the line itself, in this window) */
		return is_to_start("\nRead the line above first. To put that right before the game starts, close this\n"
			"window. Enter starts the game as it is.\n");
	return 1;
}

static enum told play(int argc, char **argv)
{
	unsigned long status = 0;
	const char *graphics;
	int asked;
	enum told game, end;
	say("Halo 2, the native port" BUILD ".\n");
	if (!*here)
	{
		say("This folder's name is too long, or has letters that this Windows cannot give\n"
			"the game. Move the folder to another place, such as C:\\Games.\n");
		return TOLD_WRONG;
	}
	if (port_host_program_inside(L"TEMP") && !is_beside(PORT_START_FILE, S_IFREG))
	{
		say("This program runs from Windows's temporary folder, as one opened inside a ZIP\n"
			"file does. Unpack the whole ZIP file into a folder of your own first, and start\n"
			"the game there.\n");
		return TOLD_WRONG;
	}
	if (!log_take())
		return TOLD_WRONG;
	unlink(beside("window.txt"));
	asked = choose_copy(argc, argv);
	choose_settings();
	/* the notes are for this process alone */
	unsetenv(PORT_START_FILE_SETTING);
	unsetenv(PORT_DROPPED_SETTING);
	/* the player's own come before those chosen here */
	port_settings_load();
	graphics = port_setting("HALO2_PORT_GRAPHICS");
	if (graphics && strcmp(graphics, "vulkan") == 0 && !is_vulkan_here())
		say("This PC has no Vulkan loader for 32-bit programs, so no graphics card can draw\n"
			"the game: the processor will, many times slower. The graphics card's current\n"
			"driver, from the card's maker, brings the loader.\n\n");
	if (!look())
		return TOLD_WRONG;
	/* the copy that was dropped or chosen now, whatever the settings file names,
	   and also where its place could not be written down for the next start */
	if (asked)
		setenv(DATA_SETTING, *found ? found : "ask", 1);
	/* what is wrong with the copy has been said, so no message window says it
	   once more; and a game that nobody can see is of no use */
	setenv("HALO2_PORT_DATA_SAID", "1", 1);
	if (!port_setting("HALO2_PORT_WINDOW_NEEDED"))
		setenv("HALO2_PORT_WINDOW_NEEDED", "1", 1);
	say("The game starts; its window opens in a moment. Close the game's window to end\n"
		"it, not this text window, which belongs to the game and would end it at once.\n"
		"In a game, press Escape first and leave by the menu that opens: by its last\n"
		"line in the campaign, by its first in a game of several players.\n"
		"If no window has opened after a minute, press Ctrl+C here, to read what the\n"
		"game said.\n"
		"At the game's title press Escape, or start on a gamepad: whichever you press\n"
		"first is player one's. On the keyboard the arrow keys move then, Enter\n"
		"chooses, Backspace goes back. A new profile's name is picked on the screen's\n"
		"own keyboard: Escape there takes the name offered.\n"
		"READ ME FIRST.txt has all the controls.\n\n");
	log_empty();
	if (!run(NULL, beside(OUTPUT), &status))
	{
		say_check();
		return ask_for_help();
	}
	game = say_game();
	end = say_end(status);
	return end > game ? end : game;
}

/* whether a program of this name is the game's: a player's, or the link's own */
static int is_the_games_name(const char *program)
{
	static const char *const names[] = {"halo2-port", "image-"};
	const char *name = program;
	size_t i, at;
	/* The program name starts after the last directory separator or drive colon. */
	for (; *program; program++)
		if (strchr("\\/:", *program))
			name = program + 1;
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		/* a capital letter counts as its small one */
		for (at = 0; names[i][at] && (name[at] >= 'A' && name[at] <= 'Z' ? name[at] + 32 : name[at]) == names[i][at]; at++)
			;
		if (!names[i][at])
			return 1;
	}
	return 0;
}

/* Returns 1 if the launcher should handle this start for a player.
   A start through play.cmd always qualifies. Otherwise the program's
   name must begin with halo2-port or image-, ignoring case, and
   HALO2_PORT_WINDOW must have no value. This launcher, tools and the PC
   check set that value when they start the game itself.

   The program must also have a text window to itself, as after a double
   click, or have play.cmd beside it with neither the game's copy nor
   the saves folder named in the environment. */
static int is_for_a_player(const char *program, int alone)
{
	if (port_setting(PORT_START_FILE_SETTING))
		return 1;
	if (!is_the_games_name(program) || port_setting("HALO2_PORT_WINDOW"))
		return 0;
	return alone || (!port_setting(DATA_SETTING) && !port_setting("HALO2_PORT_ROOT") && is_beside(PORT_START_FILE, S_IFREG));
}

int __cdecl port_launch(int argc, char **argv)
{
	unsigned long list[2];
	/* the programs that share this one's text window */
	const int alone = GetConsoleProcessList(list, 2) == 1;
	const char *start_file = port_setting(PORT_START_FILE_SETTING);
	enum told told;
	if (port_host_program_folder(here, sizeof(here)) != 0)
		*here = 0;
	if (argc < 1 || !is_for_a_player(argv[0], alone))
		return PORT_LAUNCH_NOT;
	if (start_file && strcmp(start_file, BUILD_LINE) != 0)
		return PORT_LAUNCH_OTHER_BUILD;
	SetConsoleCtrlHandler(leave_it_to_the_game, 1);
	told = play(argc, argv);
	if (alone && (told != TOLD_NOTHING || __atomic_load_n(&ended_from_here, __ATOMIC_SEQ_CST)))
		let_read("\nPress Enter to close this window.");
	return told == TOLD_WRONG ? PORT_LAUNCH_TOLD_WRONG : 0;
}

#endif
