/* port/link/first_start.c: finds the player's own copy of the game, and asks
   for it when it is not known.

   The program holds nothing of the game's data. A player who starts it for
   the first time has a disc image or a folder with the disc's files, and has
   not told the program where. A player's start (runtime/launch_windows.c,
   play.sh) therefore has HALO2_PORT_DRIVE_D set to a word in the place of a
   folder:

   - "ask": the folder of last time, which data-folder.txt beside the saves
     names; without one, or when it is gone, the player is asked;
   - "ask:NAME": NAME first, a folder or a disc image that was dropped on
     the program; when it is of no use the player is told why, and asked.

   Start at first_start. It calls start_with_question for "ask" and
   "ask:NAME". For a plain file name it calls start_with_file, which uses
   the file without asking or saving the choice for next time. A plain
   folder name or no setting leaves the drive unchanged.

   The desktop dialogs choose either files or folders, so the program asks
   for one file. The player chooses a disc image or default.xbe in the
   folder that holds the disc's files. For an image, port_disc_image_check first
   checks the files and reports any problem. The program copies the maps
   folder, the films folder if present and the executable to the folder d
   beside the saves. It keeps complete files from an earlier copy.

   Both paths set HALO2_PORT_DRIVE_D to the game folder for this run.
   Only start_with_question remembers the folder in data-folder.txt for
   the next start. If the player gives up, the program ends with
   PORT_NO_COPY_STATUS.

   How it asks: on Windows with the system's own windows. On Linux with the
   desktop's program for it, zenity or kdialog, which works where the system
   lacks every 32-bit library; without a desktop in the terminal, when there
   is one. The copy's progress goes to a window of zenity's, and to the
   program's lines, which the text window shows on Windows.

   On Windows the saves of the first test build lie in a folder "drives" beside
   its start file. A player who unpacks a newer version somewhere near it
   finds them: with no saves of their own yet, the newest among the first
   such folders found are copied (bring_saves).

   A constructor. Its number puts it after the runtime's own start (101) and
   before the look at the drives (205) and the map packs (206). */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#include "../runtime/windows/dlfcn.h"
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <dirent.h>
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

#include "../runtime/host_player.h"
#include "disc_copy.h"

/* the program's status when no copy of the game was given */
#define PORT_NO_COPY_STATUS 6

#define DATA_SETTING "HALO2_PORT_DRIVE_D"
#define ASK "ask"
#define SPEAKER "port link: "
#define COPY_SPEAKER "port link: disc image: "
#define TITLE "Halo 2 (native port)"
#define FILE_CHOOSER_TITLE "Your copy of the game: its disc image, or default.xbe in its folder"
#define REMEMBERED "data-folder.txt"

enum
{
	NAME = 4096,
	TEXT = 3 * NAME,
	STEP = 5 /* a line for so many hundredths of the copy */
};

/* port/runtime/paths.c: the folder of the saves */
int port_root_folder(char *folder, size_t size);

static char root[NAME], disc_folder[NAME + 8];

/* ---- names ---- */

#ifdef _WIN32
#define SEPARATORS "/\\"
#else
#define SEPARATORS "/"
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

/* cuts a name's last part off: what is left is the folder it is in */
static void cut_last(char *path)
{
	size_t length = strlen(path);
	while (length > 1 && strchr(SEPARATORS, path[length - 1]))
		length--;
	while (length && !strchr(SEPARATORS, path[length - 1]))
		length--;
	while (length > 1 && strchr(SEPARATORS, path[length - 1]) && path[length - 2] != ':')
		length--;
	if (length)
		path[length] = 0;
	else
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
	char name[NAME];
	size_t first, last;
	if (has_folder(path, "maps"))
		return 1;
	/* the maps folder itself: its name says so, not another folder's beside it */
	for (last = strlen(path); last && strchr(SEPARATORS, path[last - 1]); last--)
		;
	for (first = last; first && !strchr(SEPARATORS, path[first - 1]); first--)
		;
	snprintf(name, sizeof(name), "%.*s", (int)(last - first), path + first);
	if (strcasecmp(name, "maps") != 0)
		return 0;
	cut_last(path);
	return 1;
}

/* A name as a player gives it: without the marks around it, those a
   terminal puts there for a file that is dropped into it, or an address's
   form of it. */
static void bare_name(char *name)
{
	size_t length = strlen(name), first = 0;
	while (length && strchr(" \t\r\n", name[length - 1]))
		length--;
	while (first < length && strchr(" \t", name[first]))
		first++;
	if (length - first >= 2 && (name[first] == '"' || name[first] == '\'') && name[length - 1] == name[first])
		first++, length--;
#ifndef _WIN32
	else
	{
		size_t from, to = first;
		for (from = first; from < length; from++)
			if (name[from] != '\\' || ++from < length)
				name[to++] = name[from];
		length = to;
	}
	if (length - first > 7 && strncmp(name + first, "file://", 7) == 0)
		first += 7;
#endif
	memmove(name, name + first, length - first);
	name[length - first] = 0;
}

/* ends a text at its first end of line */
static void cut_line(char *text)
{
	while (*text && *text != '\r' && *text != '\n')
		text++;
	*text = 0;
}

/* ---- the folder of last time ---- */

static int remembered(char *folder, size_t size)
{
	char path[NAME + 32];
	long got;
	int fd;
	snprintf(path, sizeof(path), "%s/" REMEMBERED, root);
	fd = open(path, O_RDONLY);
	if (fd < 0)
		return 0;
	got = (long)read(fd, folder, size - 1);
	close(fd);
	folder[got > 0 ? got : 0] = 0;
	cut_line(folder);
	return *folder != 0;
}

/* Asks the disk to store the file's bytes before the file gets its name.
   This keeps a power failure from leaving a name without the bytes.
   Returns true if fsync succeeds or reports EINVAL or EBADF. Some network
   folders lack this operation and store the bytes in their own time. */
static int on_the_disk(int fd)
{
	return fsync(fd) == 0 || errno == EINVAL || errno == EBADF;
}

/* a new file in the old one's place, so a full disk leaves the old one */
static void remember(const char *folder)
{
	char path[NAME + 32], part[NAME + 40];
	size_t length = strlen(folder);
	int fd, good;
	port_disc_folders(root);
	snprintf(path, sizeof(path), "%s/" REMEMBERED, root);
	snprintf(part, sizeof(part), "%s.part", path);
	fd = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd < 0)
		return;
	good = write(fd, folder, length) == (long)length && write(fd, "\n", 1) == 1 && on_the_disk(fd);
	if (close(fd) != 0 || !good || rename(part, path) != 0)
		unlink(part);
}

static void set_drive_d_folder(const char *folder)
{
#ifdef _WIN32
	char setting[NAME + 32];
	snprintf(setting, sizeof(setting), DATA_SETTING "=%s", folder);
	_putenv(setting);
#else
	setenv(DATA_SETTING, folder, 1);
#endif
}

/* ---- asking ---- */

enum answer
{
	ANSWER_NAME,  /* a name was given */
	ANSWER_END,   /* the player wants none */
	ANSWER_NO_WAY /* nobody can be asked */
};

#ifdef _WIN32

/* the libraries of the system's windows (a test has its own) */
#ifndef PORT_LINK_WINDOWS_MESSAGES
#define PORT_LINK_WINDOWS_MESSAGES "user32.dll"
#define PORT_LINK_WINDOWS_FILES "comdlg32.dll"
#endif

enum
{
	MB_OKCANCEL = 0x1,
	MB_ICONINFORMATION = 0x40,
	MB_SETFOREGROUND = 0x10000,
	MB_TOPMOST = 0x40000,
	MESSAGE_FAILED = 0,
	IDOK = 1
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

/* what the system's window for choosing a file is given (a 32-bit
   program's layout, 88 bytes) */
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

static enum answer ask(const char *text, char *name, size_t size)
{
	int(__stdcall * message)(void *owner, const char *text, const char *title, unsigned int kind) = NULL;
	int(__stdcall * choose)(struct file_window *window) = NULL;
	unsigned long(__stdcall * fault)(void) = NULL;
	struct file_window window = {0};
	void *messages = dlopen(PORT_LINK_WINDOWS_MESSAGES, RTLD_NOW), *files = dlopen(PORT_LINK_WINDOWS_FILES, RTLD_NOW);
	int button;
	/* the forms that take the program's own letters: UTF-8 (windows/start.c) */
	if (messages)
		*(void **)&message = dlsym(messages, "MessageBoxA");
	if (files)
	{
		*(void **)&choose = dlsym(files, "GetOpenFileNameA");
		*(void **)&fault = dlsym(files, "CommDlgExtendedError");
	}
	if (!message || !choose)
		return ANSWER_NO_WAY;
	/* two buttons, the sign for a word, in front of the text window */
	button = message(NULL, text, TITLE, MB_OKCANCEL | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
	if (button == MESSAGE_FAILED)
		return ANSWER_NO_WAY;
	if (button != IDOK)
		return ANSWER_END;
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
		return ANSWER_NAME;
	return fault && fault() ? ANSWER_NO_WAY : ANSWER_END;
}

/* the copy's own window: none, the text window shows the lines */
static void progress_begin(const char *text) { (void)text; }
static int progress_say(int hundredths) { (void)hundredths; return 0; }
static void progress_end(void) {}

#else

static pid_t progress_program;
static int progress_pipe = -1;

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
	cut_line(output);
	return status_of(child);
}

static enum answer ask_window(int kde, const char *text, char *name, size_t size)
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
		return ANSWER_END;
	if (status != 0)
		return ANSWER_NO_WAY; /* the question failed */
	status = answer_of(kde ? kde_file : zenity_file, name, size);
	if (status == 0)
		return *name ? ANSWER_NAME : ANSWER_END;
	return status == 1 ? ANSWER_END : ANSWER_NO_WAY;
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

static enum answer ask(const char *text, char *name, size_t size)
{
	FILE *screen;
	char *given;
	if (has_display())
	{
		const char *desktop = getenv("XDG_CURRENT_DESKTOP");
		int kde = desktop && strstr(desktop, "KDE") != NULL, turn;
		for (turn = 0; turn < 2; turn++, kde = !kde)
			if (is_there(kde ? "kdialog" : "zenity"))
			{
				enum answer answer = ask_window(kde, text, name, size);
				if (answer != ANSWER_NO_WAY)
					return answer;
			}
	}
	screen = terminal();
	if (!screen)
		return ANSWER_NO_WAY;
	fprintf(screen, "\n%s\n\nThe file's name (a file dropped into this window writes it), or nothing to end: ", text);
	fflush(screen);
	given = fgets(name, (int)size, stdin);
	if (screen != stderr)
		fclose(screen);
	if (!given)
		return ANSWER_END;
	bare_name(name);
	return *name ? ANSWER_NAME : ANSWER_END;
}

/* Opens a progress window if zenity and a display are available.
   progress_say ignores SIGPIPE while writing to the window so closing
   it cannot end the game. If the write fails and zenity exits with
   status 1, progress_say tells the copy to stop. */
static void progress_begin(const char *text)
{
	static char marked[5 * TEXT];
	const char *const words[] = {"zenity", "--progress", "--auto-close", "--width=520", "--title=" TITLE,
		"--percentage=0", "--text", marked, NULL};
	const char *part;
	char one[2] = "";
	size_t used = 0;
	/* This window of zenity's takes its text as markup, whatever --no-markup says, and a backslash as the start of a
	   sign: with a name such as "A & B.iso" it would show "Running..." and none of the text. */
	for (; *text && used < sizeof(marked) - 8; text++, used += strlen(part))
	{
		one[0] = *text;
		part = *text == '&' ? "&amp;" : *text == '<' ? "&lt;" : *text == '\\' ? "\\\\" : one;
		strcpy(marked + used, part);
	}
	if (has_display() && is_there("zenity"))
		progress_pipe = start(words, 1, &progress_program);
}

static int progress_say(int hundredths)
{
	struct sigaction ignored, before;
	char line[16];
	int length, failed;
	if (progress_pipe < 0 || hundredths > 99) /* 100 closes the window: that is for the end */
		return 0;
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

static void progress_end(void)
{
	if (progress_pipe < 0)
		return;
	close(progress_pipe); /* its input's end closes it */
	progress_pipe = -1;
	kill(progress_program, SIGTERM);
	status_of(progress_program);
}

#endif

/* ---- taking what was given ---- */

static int last_reported_percent;

/* Report changes in percent and return 1 on cancellation. Round log entries down to a multiple of STEP. */
static int say_progress(void *user, long long done, long long all)
{
	static int before = -1;
	int hundredths = all ? (int)(done * 100 / all) : 100;
	char line[64];
	(void)user;
	if (last_reported_percent < 0)
		before = last_reported_percent = 0;
	if (hundredths == before)
		return 0;
	before = hundredths;
	if (hundredths >= last_reported_percent + STEP)
	{
		last_reported_percent = hundredths - hundredths % STEP;
		snprintf(line, sizeof(line), "%d%% copied", last_reported_percent);
		port_host_player_note(COPY_SPEAKER, line);
	}
	return progress_say(hundredths);
}

/* Finds the game folder from a folder name, a file in it or a disc image.
   For an image, checks the files and copies them into disc_folder.
   For a file, store its kind in file_kind if requested, even on failure.
   Returns 0 with the game folder in folder, -1 with the problem in why,
   or 1 if the player stops the copy. */
static int take(const char *name, char *folder, size_t size, char *why, size_t why_size, enum port_disc_kind *file_kind)
{
	static char fault[PORT_DISC_WHY], text[NAME + 512];
	struct port_disc_image disc;
	enum port_disc_kind kind;
	const char *last = name + strlen(name);
	int answer;
	snprintf(folder, size, "%s", name);
	if (is_folder(name))
	{
		if (is_copy(folder))
			return 0;
		snprintf(why, why_size, "There is no maps folder in %s.", name);
		return -1;
	}
	kind = port_disc_image_open(&disc, name, fault, sizeof(fault));
	if (file_kind)
		*file_kind = kind;
	switch (kind)
	{
	case PORT_DISC_BAD:
		snprintf(why, why_size, "%s", fault);
		return -1;
	case PORT_DISC_NOT:
		/* default.xbe, or another file of the copy's folder */
		cut_last(folder);
		if (is_copy(folder))
			return 0;
		snprintf(why, why_size, "%s And there is no maps folder beside it.", fault);
		return -1;
	case PORT_DISC_IS:
		break;
	}
	while (last > name && !strchr(SEPARATORS, last[-1]))
		last--;
	if (port_disc_image_check(&disc, fault, sizeof(fault)) != 0)
	{
		port_disc_image_close(&disc);
		snprintf(why, why_size, "%s cannot be used: %s", last, fault);
		return -1;
	}
	snprintf(folder, size, "%s", disc_folder);
	snprintf(text, sizeof(text), "the game's files (%.1f GB) are copied from %s to %s. That is done once and takes some minutes; "
		"then the game starts, and the image is not needed any more.", (double)disc.bytes / 1e9, last, disc_folder);
	port_host_player_note(COPY_SPEAKER, text);
	text[0] = 'T';
	progress_begin(text);
	last_reported_percent = -1;
	answer = port_disc_image_copy(&disc, disc_folder, say_progress, NULL, fault, sizeof(fault));
	progress_end();
	port_disc_image_close(&disc);
	if (answer == 0)
		port_host_player_note(COPY_SPEAKER, "all files are copied, and whole");
	else if (answer < 0)
		snprintf(why, why_size, "%s", fault);
	else
		snprintf(why, why_size, "The copy was stopped. Choose the same image again to go on with it.");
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
			size_t size = strlen(from) + strlen(to) + 2 * strlen(entry->d_name) + 4, half = strlen(from) + strlen(entry->d_name) + 2;
			/* the lock a running game has there is its own */
			if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0 || strcasecmp(entry->d_name, "port~saves.lock") == 0)
				continue;
			names = malloc(size);
			if (!names)
				failed = 1;
			else
			{
				snprintf(names, half, "%s/%s", from, entry->d_name);
				snprintf(names + half, size - half, "%s/%s", to, entry->d_name);
				failed = copy_tree(names, names + half) != 0;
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
	failed = failed || (out >= 0 && !on_the_disk(out));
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
	int count = 0;
	while (directory && (entry = readdir(directory)) != NULL && count++ < 1000)
	{
		char path[NAME];
		struct stat status;
		size_t length;
		if (entry->d_name[0] == '.')
			continue;
		length = (size_t)snprintf(path, sizeof(path) - 16, "%s/%s", folder, entry->d_name);
		if (length >= sizeof(path) - 16 || !is_folder(path))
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
   of its own. The game rebuilds drive z from the maps. */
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

static void no_copy(const char *text)
{
	if (text)
		port_host_player_say(SPEAKER, text);
	else
		port_host_player_note(SPEAKER, "no copy of the game was given, so the game has not started. Start it again to be asked again.");
	fflush(NULL);
#ifdef _WIN32
	exit(PORT_NO_COPY_STATUS);
#else
	_exit(PORT_NO_COPY_STATUS);
#endif
}

#define NEEDS "The game needs the files of your own copy of Halo 2 for the Xbox. They are not part of this program."
#define CHOOSE "Choose one of these:\n" \
	"- the image of your disc, a file whose name mostly ends in .iso. The game's files are copied out of it once (about 4.5 GB)\n   to %s\n" \
	"- the file default.xbe, in the folder that holds your disc's files: the folder maps, and the folder bink with the films. That folder is " \
	"then used as it is."

/* the copy's folder, and that of last time; why there is no copy yet, for the
   player; room for a longer text */
static char folder[NAME], last[NAME], why[NAME + PORT_DISC_WHY], text[TEXT];

/* Builds the paths for the save folder (root) and the extracted game
   files (disc_folder). Returns 0 on success or -1 if the runtime cannot
   supply the save path. Neither folder needs to exist yet. */
static int find_places(void)
{
#ifdef _WIN32
	char *mark;
#endif
	if (port_root_folder(root, sizeof(root)) != 0)
		return -1;
#ifdef _WIN32
	/* the player reads this name, and may copy it into the file manager's address line */
	for (mark = root; (mark = strchr(mark, '/')) != NULL;)
		*mark = '\\';
	snprintf(disc_folder, sizeof(disc_folder), "%s\\d", root);
#else
	snprintf(disc_folder, sizeof(disc_folder), "%s/d", root);
#endif
	return 0;
}

/* the folder of last time, as take() answers for a name */
static int take_remembered(void)
{
	snprintf(folder, sizeof(folder), "%s", last);
	if (is_copy(folder))
		return 0;
	snprintf(why, sizeof(why), "Your copy of the game is not where it was last time: there is no maps folder in %s now. If it is on a disk "
		"that is not connected, end the game, connect the disk and start again.", last);
	return -1;
}

/* why the player is asked at a first start */
static void say_first(void)
{
	if (has_folder(disc_folder, "maps"))
		snprintf(why, sizeof(why), "In %s are files of a copy that was begun earlier. Choose the same disc image again, and what "
			"is there and whole is kept.", disc_folder);
	else
		strcpy(why, NEEDS);
}

/* asks until the player gives a copy that can be used, or ends the program */
static void ask_for_copy(void)
{
	static char given[NAME];
	int answer = -1;
	while (answer != 0)
	{
		snprintf(text, sizeof(text), "%s\n\n" CHOOSE, why, disc_folder);
		switch (ask(text, given, sizeof(given)))
		{
		case ANSWER_NAME:
			answer = take(given, folder, sizeof(folder), why, sizeof(why), NULL);
			break;
		case ANSWER_END:
			no_copy(NULL);
			break;
		case ANSWER_NO_WAY:
			snprintf(text, sizeof(text), "%s Start it with your copy's name behind the start file's: the image of your disc (a file that "
				"mostly ends in .iso), or the folder that holds the maps folder. It is remembered.", why);
			no_copy(text);
		}
	}
}

/* Tries to turn folder into an absolute path. A player may type a path
   relative to the current folder and start the game somewhere else next time. */
static void make_whole(void)
{
#ifdef _WIN32
	if (_fullpath(why, folder, sizeof(why)) && strlen(why) < sizeof(folder))
		strcpy(folder, why);
#else
	if (*folder != '/' && getcwd(why, sizeof(why)) && strlen(why) + strlen(folder) + 2 < sizeof(why))
	{
		strcat(strcat(why, "/"), folder);
		snprintf(folder, sizeof(folder), "%s", why);
	}
#endif
}

/* the plain name of a file: an image's files are taken, another file can
   name the copy's folder. A bad image ends the program. */
static void start_with_file(const char *name)
{
	enum port_disc_kind kind = PORT_DISC_BAD;
	if (find_places() != 0)
		return;
	if (take(name, folder, sizeof(folder), why, sizeof(why), &kind) != 0)
	{
		if (kind == PORT_DISC_NOT)
			return;
		no_copy(why);
	}
	make_whole();
	set_drive_d_folder(folder);
}

/* Finds the player's copy of the game and remembers its folder for the next start.
   Tries the name after "ask:" or, with no name, the remembered folder before asking the player.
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
		bare_name(given);
	if (*given)
		answer = take(given, folder, sizeof(folder), why, sizeof(why), NULL);
	else if (remembered(last, sizeof(last)))
		answer = take_remembered();
	else
		say_first();
	if (answer != 0)
		ask_for_copy();
	make_whole();
	set_drive_d_folder(folder);
	if (strcmp(folder, last) != 0)
		remember(folder);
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
	else if (is_file(setting))
		start_with_file(setting);
	errno = saved;
}
