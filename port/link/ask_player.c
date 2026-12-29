/* port/link/ask_player.c: the program's questions to the player before the
   game starts, and the window that shows how far a copy is.

   first_start.c asks for the player's copy of the game through it, and
   whether an image's files are to be copied. Start at port_ask_for_copy and
   port_ask_to_copy. Each is there twice: first for Windows, then for the
   other systems.

   How it asks: on Windows with the system's own windows. On Linux with the
   desktop's program for it, zenity or kdialog, which works where the system
   lacks every 32-bit library; without a desktop in the terminal, when there
   is one. The desktop dialogs choose either files or folders, so the program
   asks for one file: a disc image, or default.xbe in the folder that holds
   the disc's files. The copy's progress goes to a window of zenity's; on
   Windows the text window shows the program's lines. */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#include "../runtime/windows/dlfcn.h"
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

#include "ask_player.h"

#define TITLE "Halo 2 (native port)"
#define FILE_CHOOSER_TITLE "Your copy of the game: its disc image, or default.xbe in its folder"
#define FILE_URI_PREFIX "file://"

enum
{
	NAME = 4096,
	TEXT = 3 * NAME
};

#ifdef _WIN32
/* Changes nothing: a name dropped into Windows's text window has none of the marks below. */
static size_t join_marked_parts(char *text, size_t length)
{
	(void)text;
	return length;
}
#else
/* Turns each '\'' of a text into one '. A terminal puts ' around the name of a dropped file and writes a ' within it so, as
   a shell needs it: the marks end, \' follows, and they begin again. Returns the text's new length. */
static size_t join_marked_parts(char *text, size_t length)
{
	static const char between[] = "'\\''";
	const size_t size = sizeof(between) - 1;
	size_t from, to = 0;
	for (from = 0; from < length; from++)
	{
		if (length - from >= size && memcmp(text + from, between, size) == 0)
			from += size - 1;
		text[to++] = text[from];
	}
	return to;
}
#endif

void port_bare_name(char *name)
{
	size_t length = strlen(name), first = 0;
	while (length && strchr(" \t\r\n", name[length - 1]))
		length--;
	while (first < length && strchr(" \t", name[first]))
		first++;
	if (length - first >= 2 && (name[first] == '"' || name[first] == '\'') && name[length - 1] == name[first])
	{
		first++, length--;
		if (name[first - 1] == '\'')
			length = first + join_marked_parts(name + first, length - first);
	}
#ifndef _WIN32
	else
	{
		size_t from, to = first;
		for (from = first; from < length; from++)
			if (name[from] != '\\' || ++from < length)
				name[to++] = name[from];
		length = to;
	}
	const size_t scheme_length = sizeof(FILE_URI_PREFIX) - 1;
	if (length - first > scheme_length && strncmp(name + first, FILE_URI_PREFIX, scheme_length) == 0)
		first += scheme_length;
#endif
	memmove(name, name + first, length - first);
	name[length - first] = 0;
}

#ifdef _WIN32

/* the libraries of the system's windows (a test has its own) */
#ifndef PORT_LINK_WINDOWS_MESSAGES
#define PORT_LINK_WINDOWS_MESSAGES "user32.dll"
#define PORT_LINK_WINDOWS_FILES "comdlg32.dll"
#endif

enum
{
	MB_OKCANCEL = 0x1,
	MB_YESNO = 0x4,
	MB_ICONINFORMATION = 0x40,
	MB_SECOND_IS_USUAL = 0x100, /* the button that Enter takes */
	MB_SETFOREGROUND = 0x10000,
	MB_TOPMOST = 0x40000,
	MESSAGE_FAILED = 0,
	IDOK = 1,
	IDYES = 6
};

enum
{
	OFN_HIDEREADONLY = 0x4,
	OFN_NOCHANGEDIR = 0x8,
	OFN_PATHMUSTEXIST = 0x800,
	OFN_FILEMUSTEXIST = 0x1000,
	OFN_EXPLORER = 0x80000,
	OFN_DONTADDTORECENT = 0x2000000
};

/* What GetOpenFileNameA takes, the system's window for choosing a file (a
   32-bit program's layout, 88 bytes) */
struct file_window
{
	unsigned long size;
	void *owner, *program;
	const char *kinds;
	char *own_kind;
	unsigned long own_kind_size, kind;
	char *name;
	unsigned long name_size;
	char *title_of_file;
	unsigned long title_of_file_size;
	const char *folder, *title;
	unsigned long flags;
	unsigned short name_place, ending_place;
	const char *ending;
	void *data, *hook, *form, *reserved;
	unsigned long reserved_number, more_flags;
};
typedef char file_window_has_88_bytes[sizeof(struct file_window) == 88 ? 1 : -1];

/* A window with a text, in front of the text window: the button's number,
   MESSAGE_FAILED where the system shows none. (The forms here take the
   program's own letters: UTF-8, windows/start.c) */
static int message(const char *text, unsigned int kind)
{
	int(__stdcall * show)(void *owner, const char *text, const char *title, unsigned int kind) = NULL;
	void *messages = dlopen(PORT_LINK_WINDOWS_MESSAGES, RTLD_NOW);
	if (messages)
		*(void **)&show = dlsym(messages, "MessageBoxA");
	return show ? show(NULL, text, TITLE, kind | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST) : MESSAGE_FAILED;
}

int port_ask_to_copy(const char *text)
{
	const int button = message(text, MB_YESNO | MB_SECOND_IS_USUAL);
	return button == MESSAGE_FAILED ? -1 : button == IDYES;
}

enum port_answer port_ask_for_copy(const char *text, char *name, size_t size)
{
	int(__stdcall * choose)(struct file_window *window) = NULL;
	unsigned long(__stdcall * fault)(void) = NULL;
	struct file_window window = {0};
	void *files = dlopen(PORT_LINK_WINDOWS_FILES, RTLD_NOW);
	int button;
	if (files)
	{
		*(void **)&choose = dlsym(files, "GetOpenFileNameA");
		*(void **)&fault = dlsym(files, "CommDlgExtendedError");
	}
	if (!choose)
		return PORT_ANSWER_NO_WAY;
	button = message(text, MB_OKCANCEL);
	if (button == MESSAGE_FAILED)
		return PORT_ANSWER_NO_WAY;
	if (button != IDOK)
		return PORT_ANSWER_END;
	*name = 0;
	window.size = sizeof(window);
	window.kinds = "A disc image, or default.xbe\0*.iso;*.xiso;default.xbe\0Every file\0*.*\0";
	window.kind = 1;
	window.name = name;
	window.name_size = (unsigned long)size;
	window.title = FILE_CHOOSER_TITLE;
	/* a file that is there; the current folder stays; no list of recent files */
	window.flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY |
		OFN_EXPLORER | OFN_DONTADDTORECENT;
	if (choose(&window))
		return PORT_ANSWER_NAME;
	return fault && fault() ? PORT_ANSWER_NO_WAY : PORT_ANSWER_END;
}

/* the copy's own window: none, the text window shows the lines */
void port_progress_begin(const char *text) { (void)text; }
int port_progress_say(int hundredths) { (void)hundredths; return 0; }
void port_progress_end(void) {}

#else

static pid_t progress_program;
static int progress_pipe = -1;
static int progress_percent;

static int is_there(const char *program)
{
	const char *at = getenv("PATH"), *end;
	char path[NAME];
	for (at = at ? at : "/usr/bin:/bin"; *at; at = *end ? end + 1 : end)
	{
		end = strchrnul(at, ':');
		snprintf(path, sizeof(path), "%.*s/%s", (int)(end - at), at, program);
		if (access(path, X_OK) == 0)
			return 1;
	}
	return 0;
}

/* Starts a desktop program and returns the caller's end of a pipe.
   If writes is zero, the caller reads the program's standard output.
   Otherwise the caller writes to its standard input. The program's
   other stream and standard error go to /dev/null.
   The child starts with no signals blocked and the default action for
   SIGPIPE. Stores its process ID in *child. Returns -1 on failure. */
static int start(const char *const *words, int writes, pid_t *child)
{
	posix_spawn_file_actions_t actions;
	posix_spawnattr_t attributes;
	sigset_t signals;
	int ends[2], failed, theirs = writes ? 0 : 1;
	if (pipe2(ends, O_CLOEXEC) != 0)
		return -1;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_addopen(&actions, writes ? 1 : 0, "/dev/null", O_RDWR, 0);
	posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_RDWR, 0);
	posix_spawn_file_actions_adddup2(&actions, ends[theirs], theirs);
	posix_spawnattr_init(&attributes);
	sigemptyset(&signals);
	posix_spawnattr_setsigmask(&attributes, &signals);
	sigaddset(&signals, SIGPIPE);
	posix_spawnattr_setsigdefault(&attributes, &signals);
	posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
	failed = posix_spawnp(child, words[0], &actions, &attributes, (char *const *)words, environ);
	posix_spawnattr_destroy(&attributes);
	posix_spawn_file_actions_destroy(&actions);
	close(ends[theirs]);
	if (failed)
	{
		close(ends[!theirs]);
		return -1;
	}
	return ends[!theirs];
}

static int status_of(pid_t child)
{
	int status;
	while (waitpid(child, &status, 0) < 0)
		if (errno != EINTR)
			return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* a program's output, up to its first end of line, and its status */
static int answer_of(const char *const *words, char *output, size_t size)
{
	char block[512];
	size_t used = 0;
	pid_t child;
	int from = start(words, 0, &child);
	long got;
	if (from < 0)
		return -1;
	while ((got = (long)read(from, block, sizeof(block))) > 0 || (got < 0 && errno == EINTR))
		if (got > 0 && used + (size_t)got < size)
		{
			memcpy(output + used, block, (size_t)got);
			used += (size_t)got;
		}
	close(from);
	output[used] = 0;
	output[strcspn(output, "\r\n")] = 0;
	return status_of(child);
}

/* the question whether to copy, in a window of one of the desktop's programs: PORT_ANSWER_NAME for yes */
static enum port_answer ask_to_copy_window(int kde, const char *text, char *output, size_t size)
{
	const char *const zenity[] = {"zenity", "--question", "--no-markup", "--default-cancel", "--width=560", "--title=" TITLE,
		"--ok-label=Copy the files", "--cancel-label=Play from the image", "--text", text, NULL};
	const char *const kdialog[] = {"kdialog", "--title", TITLE, "--yes-label", "Copy the files", "--no-label",
		"Play from the image", "--yesno", text, NULL};
	const int status = answer_of(kde ? kdialog : zenity, output, size);
	return status == 0 ? PORT_ANSWER_NAME : status == 1 ? PORT_ANSWER_END : PORT_ANSWER_NO_WAY;
}

/* the text and then the window for a file, by one of the desktop's programs */
static enum port_answer ask_window(int kde, const char *text, char *name, size_t size)
{
	const char *home = getenv("HOME");
	const char *const zenity_words[] = {"zenity", "--question", "--no-markup", "--width=560", "--title=" TITLE, "--ok-label=Choose",
		"--cancel-label=End", "--text", text, NULL};
	const char *const zenity_file[] = {"zenity", "--file-selection", "--title=" FILE_CHOOSER_TITLE,
		"--file-filter=A disc image, or default.xbe | *.iso *.ISO *.xiso default.xbe DEFAULT.XBE Default.xbe",
		"--file-filter=Every file | *", NULL};
	const char *const kde_words[] = {"kdialog", "--title", TITLE, "--yes-label", "Choose", "--no-label", "End", "--yesno", text, NULL};
	const char *const kde_file[] = {"kdialog", "--title", FILE_CHOOSER_TITLE,
		"--getopenfilename", home ? home : "/", "*.iso *.ISO *.xiso default.xbe DEFAULT.XBE|A disc image, or default.xbe\n*|Every file", NULL};
	int status = answer_of(kde ? kde_words : zenity_words, name, size);
	if (status == 1)
		return PORT_ANSWER_END;
	if (status != 0)
		return PORT_ANSWER_NO_WAY; /* the question failed */
	status = answer_of(kde ? kde_file : zenity_file, name, size);
	if (status == 0)
		return *name ? PORT_ANSWER_NAME : PORT_ANSWER_END;
	return status == 1 ? PORT_ANSWER_END : PORT_ANSWER_NO_WAY;
}

/* The terminal the player sits at, or NULL. In a player's folder the start
   file reads the program's lines there, for the log, and hands them on: the
   program's own end is a pipe then, and the question goes to the terminal by
   its name. (Not for a file or the null device: a desktop may have been
   started from a text screen that lies behind it, where nobody would see the
   question) */
static FILE *terminal(void)
{
	struct stat status;
	if (!isatty(0))
		return NULL;
	if (isatty(2))
		return stderr;
	return fstat(2, &status) == 0 && S_ISFIFO(status.st_mode) ? fopen("/dev/tty", "we") : NULL;
}

/* A nonempty X11 or Wayland display name lets us try a desktop dialog. */
static int has_display(void)
{
	const char *display = getenv("DISPLAY"), *wayland = getenv("WAYLAND_DISPLAY");
	return (display && *display) || (wayland && *wayland);
}

/* Asks in a window of the desktop's own program. Tries the other program if the first is absent or fails. */
static enum port_answer ask_desktop(enum port_answer (*question)(int kde, const char *text, char *name, size_t size),
	const char *text, char *name, size_t size)
{
	const char *desktop = getenv("XDG_CURRENT_DESKTOP");
	int kde = desktop && strstr(desktop, "KDE") != NULL, turn;
	enum port_answer answer = PORT_ANSWER_NO_WAY;
	for (turn = 0; has_display() && turn < 2 && answer == PORT_ANSWER_NO_WAY; turn++, kde = !kde)
		if (is_there(kde ? "kdialog" : "zenity"))
			answer = question(kde, text, name, size);
	return answer;
}

/* Asks in the terminal. An empty line is PORT_ANSWER_END. */
static enum port_answer ask_terminal(const char *text, const char *prompt, char *name, size_t size)
{
	FILE *screen = terminal();
	char *given;
	if (!screen)
		return PORT_ANSWER_NO_WAY;
	fprintf(screen, "\n%s\n\n%s: ", text, prompt);
	fflush(screen);
	given = fgets(name, (int)size, stdin);
	if (screen != stderr)
		fclose(screen);
	if (!given)
		return PORT_ANSWER_END;
	port_bare_name(name);
	return *name ? PORT_ANSWER_NAME : PORT_ANSWER_END;
}

enum port_answer port_ask_for_copy(const char *text, char *name, size_t size)
{
	const enum port_answer answer = ask_desktop(ask_window, text, name, size);
	return answer != PORT_ANSWER_NO_WAY ? answer : ask_terminal(text,
		"The file's name (a file dropped into this window writes it), or nothing to end", name, size);
}

int port_ask_to_copy(const char *text)
{
	char given[NAME];
	enum port_answer answer = ask_desktop(ask_to_copy_window, text, given, sizeof(given));
	if (answer != PORT_ANSWER_NO_WAY)
		return answer == PORT_ANSWER_NAME;
	answer = ask_terminal(text, "The word copy to copy the files, or nothing to play from the image", given, sizeof(given));
	return answer == PORT_ANSWER_NO_WAY ? -1 : answer == PORT_ANSWER_NAME && strcasecmp(given, "copy") == 0;
}

#define MARKED_AMPERSAND "&amp;"

/* Opens a progress window if zenity and a display are available. Without a
   window port_progress_say and port_progress_end do nothing. */
void port_progress_begin(const char *text)
{
	/* The longest replacement is &amp; (five bytes). Keep a margin that also covers the final zero. */
	enum { MARKUP_RESERVE = 8 };
	static char marked[(sizeof(MARKED_AMPERSAND) - 1) * TEXT];
	const char *const words[] = {"zenity", "--progress", "--auto-close", "--width=520", "--title=" TITLE,
		"--percentage=0", "--text", marked, NULL};
	const char *part;
	char one[2] = "";
	size_t used = 0;
	/* This window of zenity's takes its text as markup, whatever --no-markup says, and a backslash as the start of a
	   sign: with a name such as "A & B.iso" it would show "Running..." and none of the text. */
	for (; *text && used < sizeof(marked) - MARKUP_RESERVE; text++, used += strlen(part))
	{
		one[0] = *text;
		part = *text == '&' ? MARKED_AMPERSAND : *text == '<' ? "&lt;" : *text == '\\' ? "\\\\" : one;
		strcpy(marked + used, part);
	}
	progress_percent = 0;
	if (has_display() && is_there("zenity"))
		progress_pipe = start(words, 1, &progress_program);
}

/* Show each percentage once. Check for cancellation even while a rename waits
   after the last byte. Return 1 to stop the copy if zenity exits with status 1.
   Otherwise return 0.
   Sending 100 would close the window before the rename succeeds.
   Ignore SIGPIPE during the write so closing the window cannot end the game. */
int port_progress_say(int hundredths)
{
	struct sigaction ignored, before;
	char line[16];
	int length, failed;
	if (progress_pipe < 0)
		return 0;
	if (hundredths == progress_percent || hundredths >= 100)
	{
		int status;
		if (waitpid(progress_program, &status, WNOHANG) != progress_program)
			return 0;
		close(progress_pipe);
		progress_pipe = -1;
		return WIFEXITED(status) && WEXITSTATUS(status) == 1;
	}
	progress_percent = hundredths;
	memset(&ignored, 0, sizeof(ignored));
	ignored.sa_handler = SIG_IGN;
	sigaction(SIGPIPE, &ignored, &before);
	length = snprintf(line, sizeof(line), "%d\n", hundredths);
	failed = write(progress_pipe, line, (size_t)length) != length;
	sigaction(SIGPIPE, &before, NULL);
	if (!failed)
		return 0;
	close(progress_pipe);
	progress_pipe = -1;
	/* 1: the player closed it, or took its Cancel; else go on without it */
	return status_of(progress_program) == 1;
}

void port_progress_end(void)
{
	if (progress_pipe < 0)
		return;
	close(progress_pipe); /* its input's end closes it */
	progress_pipe = -1;
	kill(progress_program, SIGTERM);
	status_of(progress_program);
}

#endif
