/* Route messages to the player and record the active settings.
   On Linux, start at port_player_start. It keeps early messages in memory
   if nobody reads standard error. When the game starts or fails,
   port_player_keep moves them to a log. It waits up to two seconds for
   the lock that the watcher in log_limit.c uses to trim the log.
   If the wait expires, it moves the messages anyway.
   On both systems, start at port_player_say to see how a message reaches
   the log and the player's screen. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_settings.h"
#include "host_player.h"
#include "log_limit.h"

/* Capitalize an initial ASCII letter in the window text, leaving the log unchanged. */
static void port_player_capitalize(char *message)
{
	if (message[0] >= 'a' && message[0] <= 'z')
		message[0] = (char)(message[0] - 'a' + 'A');
}

#ifndef _WIN32

#define PORT_PLAYER_PATH 1024
#define PORT_LOG_WAIT_MS 2000 /* Same wait as port_log_settle in log_limit.c. */
/* The name of the initial log buffer includes the system log descriptor
   after this prefix (-1 if absent). When the program restarts itself, it
   can recognize the buffer and recover the descriptor (places_linux.c). */
#define PORT_PLAYER_MEMORY "halo2-port-log"

enum port_player_lines
{
	PORT_LINES_READ,   /* somebody may read them: left alone */
	PORT_LINES_MEMORY, /* nobody does: kept in memory so far */
	PORT_LINES_FILE    /* one thread is moving the lines to the log, or they go there already */
};
static enum port_player_lines port_player_lines;

/* the log's names, made at the start: the crash's handler may not make
   them */
static char port_player_folder[PORT_PLAYER_PATH];
static char port_player_log[PORT_PLAYER_PATH + 32], port_player_before[PORT_PLAYER_PATH + 32],
	port_player_second[PORT_PLAYER_PATH + 32];
static const char *port_player_named; /* the one that is written */
static int port_player_system_log = -1;    /* the system's log, for one line that says where the rest is */

/* whether the lines are in a log, or a memory, of the program's own */
int port_log_own(void)
{
	return __atomic_load_n(&port_player_lines, __ATOMIC_ACQUIRE) != PORT_LINES_READ;
}

/* ---- the message window ---- */

/* Start a message program in the background. Try the one for the player's
   desktop first. The game waits for the shell to exit so it has no child
   left. It does not wait for the player to close the window.
   $1 is the title, $2 the text and $3 the desktop's name. */
static const char port_player_script[] =
	"(case \"$3\" in *KDE*) order='kdialog zenity xmessage';; *) order='zenity kdialog xmessage';; esac\n"
	"for program in $order; do\n"
	"command -v $program > /dev/null || continue\n"
	"case $program in\n"
	"zenity) exec zenity --error --no-markup --width=520 --title=\"$1\" --text=\"$2\";;\n"
	"kdialog) exec kdialog --title \"$1\" --error \"$2\";;\n"
	"xmessage) [ \"$DISPLAY\" ] && exec xmessage -center -title \"$1\" \"$(printf '%s\\n' \"$2\" | fold -s -w 72)\";;\n"
	"esac\n"
	"done\n"
	"exec notify-send -u critical -- \"$1\" \"$2\") &";
/* the game's window has the same title before the build name (port/window/window_backend.h) */
#define PORT_PLAYER_TITLE "Halo 2 (native port)"

static posix_spawnattr_t port_player_attributes;
static posix_spawn_file_actions_t port_player_actions;
static const char *port_player_desktop; /* its name; NULL: no desktop to show anything on */

static void port_player_window_ready(void)
{
	const char *display = getenv("DISPLAY"), *wayland = getenv("WAYLAND_DISPLAY"), *name = getenv("XDG_CURRENT_DESKTOP");
	sigset_t signals;
	int i;
	if (!(display && *display) && !(wayland && *wayland))
		return;
	if (posix_spawnattr_init(&port_player_attributes) != 0 || posix_spawn_file_actions_init(&port_player_actions) != 0)
		return;
	/* The message program gets a session of its own, so nothing that ends the
	   game's ends the window. No signal is held or ignored in it. */
	sigemptyset(&signals);
	posix_spawnattr_setsigmask(&port_player_attributes, &signals);
	sigfillset(&signals);
	posix_spawnattr_setsigdefault(&port_player_attributes, &signals);
	posix_spawnattr_setflags(&port_player_attributes, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
	for (i = 0; i < 3; i++)
		posix_spawn_file_actions_addopen(&port_player_actions, i, "/dev/null", O_RDWR, 0);
	port_player_desktop = name ? name : "";
}

/* the text in a window of its own. No allocation and no lock on the way,
   since the crash's handler comes here too */
static void port_player_show(const char *text)
{
	char *const arguments[] = {(char *)"sh", (char *)"-c", (char *)port_player_script, (char *)"sh", (char *)PORT_PLAYER_TITLE,
		(char *)text, (char *)port_player_desktop, NULL};
	pid_t child;
	int status;
	if (!port_player_desktop || posix_spawn(&child, "/bin/sh", &port_player_actions, &port_player_attributes, arguments, environ) != 0)
		return;
	while (waitpid(child, &status, 0) < 0 && errno == EINTR)
		;
}

/* ---- the log ---- */

static void port_player_write(int file, const char *text, size_t length)
{
	while (length > 0)
	{
		ssize_t n = write(file, text, length);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			return; /* a full disk: the lines are lost, the game goes on */
		text += n;
		length -= (size_t)n;
	}
}

/* Opens the log and tries to keep the previous game's log. Returns the
   file descriptor or -1 on failure. Sets *name to the chosen log on success.
   Try to lock the main log for as long as the program writes it.
   If another process holds the lock, open the second log empty and
   without a lock. On other lock errors, keep using the main log.
   Open either log for reading and writing without append mode so
   port_log_cut can trim it. */
static int port_player_open(const char **name)
{
	struct stat status;
	int file, turn;
	port_make_folders(port_player_folder);
	port_make_writable(port_player_log);
	for (turn = 0; turn < 2; turn++)
	{
		file = open(port_player_log, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
		if (file < 0)
			return -1;
		if (flock(file, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK)
		{
			close(file);
			*name = port_player_second;
			return open(port_player_second, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
		}
		*name = port_player_log;
		if (turn || fstat(file, &status) != 0 || status.st_size == 0)
			break;
		if (rename(port_player_log, port_player_before) != 0)
		{
		/* Try to discard the last game's lines if the log cannot be put away.
		   If that fails, write this game's lines after them. */
			if (ftruncate(file, 0) != 0)
				lseek(file, 0, SEEK_END);
			break;
		}
		close(file); /* that was the last game's: a new one */
	}
	return file;
}

/* Copy the lines from memory to file starting at *at. Advance *at by
   the number of bytes read. Return 1 at the end of the input and 0 on
   a read error. A write error can lose lines without changing the result. */
static int port_player_copy(int memory, int file, off_t *at)
{
	char block[512];
	ssize_t n;
	while ((n = pread(memory, block, sizeof(block), *at)) > 0)
	{
		port_player_write(file, block, (size_t)n);
		*at += n;
	}
	return n == 0;
}

/* Copy the buffered lines to the log and redirect standard error to it.
   Return 1 if the first copy reaches the end of its input and the
   redirection succeeds. Otherwise return 0 and leave standard error
   unchanged. A write error can lose lines even on success. The final
   copy picks up lines written during the move and does not affect
   the result. */
static int port_player_move(void)
{
	const int memory = fcntl(2, F_DUPFD_CLOEXEC, 3);
	const char *name = NULL;
	const int file = memory < 0 ? -1 : port_player_open(&name);
	off_t at = 0;
	const int moved = file >= 0 && port_player_copy(memory, file, &at) && dup2(file, 2) >= 0;
	if (moved)
	{
		__atomic_store_n(&port_player_named, name, __ATOMIC_RELEASE);
		port_player_copy(memory, 2, &at); /* what other threads wrote in between */
	}
	if (file >= 0)
		close(file);
	if (memory >= 0)
		close(memory);
	return moved;
}

/* the one line of the game's that the system's log still gets */
static void port_player_tell_system_log(void)
{
	static const char words[] = "port runtime: the game's lines go to ";
	port_player_write(port_player_system_log, words, sizeof(words) - 1);
	port_player_write(port_player_system_log, port_player_named, strlen(port_player_named));
	port_player_write(port_player_system_log, "\n", 1);
	close(port_player_system_log);
	port_player_system_log = -1;
}

void port_player_keep(void)
{
	const int saved = errno;
	int taken, moved;
	/* one thread alone moves them */
	enum port_player_lines before = PORT_LINES_MEMORY;
	if (!__atomic_compare_exchange_n(&port_player_lines, &before, PORT_LINES_FILE, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
		return;
	taken = port_log_take(PORT_LOG_WAIT_MS);
	moved = port_player_move();
	if (taken)
		port_log_give();
	if (!moved)
		__atomic_store_n(&port_player_lines, PORT_LINES_MEMORY, __ATOMIC_RELEASE);
	else if (port_player_system_log >= 0)
		port_player_tell_system_log();
	errno = saved;
}

/* When the disk returns, reopen the log and seek to its end. Do nothing if another program reads the lines
   or the log was never created. */
void port_player_log_back(void)
{
	int file, taken;
	if (__atomic_load_n(&port_player_lines, __ATOMIC_ACQUIRE) != PORT_LINES_FILE || !port_player_named)
		return;
	file = open(port_player_named, O_RDWR | O_CLOEXEC);
	if (file < 0)
		return;
	taken = port_log_take(PORT_LOG_WAIT_MS);
	lseek(file, 0, SEEK_END);
	/* The new opening takes the old one's place before it asks for the lock: a log that never left its disk is still
	   locked by the old one. */
	if (dup2(file, 2) >= 0 && port_player_named == port_player_log)
		flock(2, LOCK_EX | LOCK_NB);
	if (taken)
		port_log_give();
	close(file);
}

/* whether the standard error's other end is the system's log, whose socket
   has this name (journal.NAME for a log of its own that a group of services
   has) */
static int port_player_journal(void)
{
	static const char begins[] = "/run/systemd/journal", ends[] = "/stdout";
	struct sockaddr_un peer;
	socklen_t size = sizeof(peer);
	size_t length;
	memset(&peer, 0, sizeof(peer));
	if (getpeername(2, (struct sockaddr *)&peer, &size) != 0 || peer.sun_family != AF_UNIX)
		return 0;
	length = strnlen(peer.sun_path, sizeof(peer.sun_path));
	return length < sizeof(peer.sun_path) && length >= (sizeof(begins) - 1) + (sizeof(ends) - 1) &&
		strncmp(peer.sun_path, begins, sizeof(begins) - 1) == 0 &&
		strcmp(peer.sun_path + length - (sizeof(ends) - 1), ends) == 0;
}

/* whether the standard error is one of those nobody reads */
static int port_player_unread(const struct stat *status)
{
	const char *journal = getenv("JOURNAL_STREAM");
	char name[PORT_PLAYER_PATH], *last;
	unsigned long long device, node;
	ssize_t length;
	if (S_ISCHR(status->st_mode))
		/* the null device (1, 3), or one of the text screens (4, 0 to 63)
		   with a desktop in front of it */
		return status->st_rdev == makedev(1, 3) || (major(status->st_rdev) == 4 && minor(status->st_rdev) < 64 &&
			(getenv("DISPLAY") || getenv("WAYLAND_DISPLAY")));
	if (S_ISSOCK(status->st_mode) && port_player_journal())
		return 1;
	if (S_ISSOCK(status->st_mode)) /* systemd names the stream that goes to its log */
		return journal && sscanf(journal, "%llu:%llu", &device, &node) == 2 && device == (unsigned long long)status->st_dev &&
			node == (unsigned long long)status->st_ino;
	if (!S_ISREG(status->st_mode) || (length = readlink("/proc/self/fd/2", name, sizeof(name) - 1)) <= 0)
		return 0;
	name[length] = 0;
	last = strrchr(name, '/');
	return last && strncmp(last + 1, ".xsession-errors", 16) == 0;
}

/* Whether make-report.sh is beside the program. It is looked for at the
   start: the fault's handler only asks. */
static int port_player_report;

static void port_player_report_look(void)
{
	char path[PORT_PLAYER_PATH + 32];
	if (port_host_program_folder(path, PORT_PLAYER_PATH) != 0)
		return;
	strcat(path, "/make-report.sh");
	port_player_report = access(path, R_OK) == 0;
}

int port_player_has_report(void)
{
	return port_player_report;
}

/* a standard file that is closed becomes the null device, so that no file of
   the game's gets its number; and a write to a program that has ended is an
   error and not the game's end */
static void port_player_mend_files(void)
{
	struct sigaction broken;
	int i;
	/* the lowest free number is the closed one's */
	for (i = 0; i < 3; i++)
		if (fcntl(i, F_GETFD) < 0 && errno == EBADF && open("/dev/null", O_RDWR) != i)
			break; /* no null device: a system that is only half there */
	if (sigaction(SIGPIPE, NULL, &broken) == 0 && !(broken.sa_flags & SA_SIGINFO) && broken.sa_handler == SIG_DFL)
	{
		broken.sa_handler = SIG_IGN;
		sigaction(SIGPIPE, &broken, NULL);
	}
}

/* the standard error to a memory of the program's own; 0 when that fails */
static int port_player_to_memory(int system_log)
{
	char name[sizeof(PORT_PLAYER_MEMORY) + 16];
	int memory, changed;
	if (system_log)
		port_player_system_log = fcntl(2, F_DUPFD, 3); /* (a new start of the program keeps it) */
	snprintf(name, sizeof(name), PORT_PLAYER_MEMORY " %d", port_player_system_log);
	memory = memfd_create(name, MFD_CLOEXEC);
	changed = memory >= 0 && dup2(memory, 2) >= 0;
	if (memory >= 0)
		close(memory);
	if (!changed && port_player_system_log >= 0)
	{
		close(port_player_system_log);
		port_player_system_log = -1;
	}
	return changed;
}

/* Says where the lines go from here on, and moves the standard error to
   memory when nobody reads it. Recognizes memory from an earlier start
   and standard error already directed to the log. Otherwise returns
   PORT_LINES_READ if somebody may read the lines or the move fails. */
static enum port_player_lines port_player_find_lines(void)
{
	static const char again[] = "/memfd:" PORT_PLAYER_MEMORY;
	struct stat status, log;
	char name[64];
	ssize_t length;
	if (fstat(2, &status) != 0)
		return PORT_LINES_READ;
	/* the program started itself again: its lines are in the memory of the
	   start before this one */
	length = readlink("/proc/self/fd/2", name, sizeof(name) - 1);
	name[length > 0 ? length : 0] = 0;
	if (strncmp(name, again, sizeof(again) - 1) == 0)
	{
		port_player_system_log = (int)strtol(name + sizeof(again) - 1, NULL, 10);
		return PORT_LINES_MEMORY;
	}
	/* whoever started the program sends its lines to the log itself */
	if (stat(port_player_log, &log) == 0 && log.st_dev == status.st_dev && log.st_ino == status.st_ino)
	{
		port_player_named = port_player_log;
		return PORT_LINES_FILE;
	}
	return port_player_unread(&status) && port_player_to_memory(S_ISSOCK(status.st_mode)) ? PORT_LINES_MEMORY : PORT_LINES_READ;
}

void port_player_start(void)
{
	static int started;
	if (__atomic_exchange_n(&started, 1, __ATOMIC_ACQ_REL))
		return;
	port_player_report_look();
	port_player_mend_files();
	if (port_setting_off("HALO2_PORT_LOG") || port_setting("HALO2_PORT_DATA_CHECK") ||
		port_root_folder(port_player_folder, sizeof(port_player_folder)) != 0)
		return;
	snprintf(port_player_log, sizeof(port_player_log), "%s/log.txt", port_player_folder);
	snprintf(port_player_before, sizeof(port_player_before), "%s/log-before.txt", port_player_folder);
	snprintf(port_player_second, sizeof(port_player_second), "%s/log-second.txt", port_player_folder);
	port_player_lines = port_player_find_lines();
	if (port_player_lines != PORT_LINES_READ)
		port_player_window_ready();
}

/* the text a window shows: the line's first letter made a capital, and
   where the log is if it has a name */
static void port_player_message(char *message, size_t size, const char *text)
{
	int i, length = 0;
	const char *const parts[] = {text, "\n\n", "The game's log: ",
		__atomic_load_n(&port_player_named, __ATOMIC_ACQUIRE)};
	for (i = 0; i < (parts[3] ? 4 : 1); i++)
	{
		const char *part = parts[i];
		while (*part && length + 1 < (int)size)
			message[length++] = *part++;
	}
	message[length] = 0;
	port_player_capitalize(message);
}

/* The text a player gets after a crash: how to ask for help. START says how to start the script that makes the file to
   send. The log itself is not that file, since it has names of the player's folders. */
#define PORT_ASK_WITH(start) "the game stopped at a fault and has ended. To ask for help, " start " before you play twice more: it " \
	"puts what a helper needs into one file, report.txt, without your name or your folders."

void port_player_crashed(void)
{
	static char message[PORT_PLAYER_PATH + 384];
	static int said;
	if (!port_log_own() || __atomic_exchange_n(&said, 1, __ATOMIC_ACQ_REL))
		return;
	port_player_keep();
	port_player_message(message, sizeof(message), port_player_report ?
		PORT_ASK_WITH("start make-report.sh, beside the game's program,") :
		PORT_ASK_WITH("run sh check-pc.sh --report in a terminal (from the game's download, or port/runtime/linux of its source)"));
	port_player_show(message);
}

#else

/* On Windows the launcher opens the log for the game's standard error (launch_windows.c).
   Nothing is opened again here. */
void port_player_log_back(void)
{
}

#endif

/* ---- the settings of this start ---- */

#ifdef _WIN32
char ***__cdecl __p__environ(void);
#define PORT_ENVIRONMENT (*__p__environ())
#else
#define PORT_ENVIRONMENT environ
#endif

void port_player_settings(void)
{
	static const char *const ours[] = {"HALO2_PORT_", "PORT_ONLINE_"};
	enum { MORE_COUNT_BYTES = 32 }; /* Room for " and %d more" and the terminating zero. */
	char line[1024];
	size_t used = 0;
	int more = 0;
	char **next;
	for (next = PORT_ENVIRONMENT; next && *next; next++)
	{
		char name[64], shown[128];
		const char *equals = strchr(*next, '=');
		const size_t length = equals ? (size_t)(equals - *next) : 0;
		if (!length || length >= sizeof(name) || !equals[1] ||
			(strncmp(*next, ours[0], strlen(ours[0])) != 0 && strncmp(*next, ours[1], strlen(ours[1])) != 0))
			continue;
		memcpy(name, *next, length);
		name[length] = 0;
		if (strcmp(name, "HALO2_PORT_START_AGAIN") == 0 || strcmp(name, "HALO2_PORT_FILE_FIRST") == 0)
			continue; /* the program's own notes to itself */
		snprintf(shown, sizeof(shown), "%s%s%s%s", used ? ", " : "", name, port_setting_shown(name, equals + 1) ? equals : " (given)",
			port_settings_from(name) == PORT_SETTING_FILE ? " (settings.txt)" : "");
		if (more || used + strlen(shown) + MORE_COUNT_BYTES > sizeof(line))
		{
			more++;
			continue;
		}
		memcpy(line + used, shown, strlen(shown) + 1);
		used += strlen(shown);
	}
	if (!used)
		return;
	if (more)
		snprintf(line + used, sizeof(line) - used, " and %d more", more);
	port_host_player_note("port runtime: this game's settings: ", line);
}

void PORT_HOST_CALL port_host_player_note(const char *prefix, const char *text)
{
	const size_t size = strlen(prefix) + strlen(text) + 2;
	char *line = (char *)malloc(size);
	if (line)
	{
		/* in one write, so no other thread's line comes between */
		snprintf(line, size, "%s%s\n", prefix, text);
		fputs(line, stderr);
	}
	fflush(stderr);
#ifdef _WIN32
	if (line)
		port_host_console_say(line);
#endif
	free(line);
}

#ifdef _WIN32
/* whether a line for the player comes in a message window: a game with a
   window, not one that a test or a script runs without, nor the look at the
   data, whose start file shows the lines and waits; HALO2_PORT_LOG=0 shows
   none, as on Linux */
static int port_player_message_on(void)
{
	const char *window = port_setting("HALO2_PORT_WINDOW");
	return window && strcmp(window, "1") == 0 && !port_setting("HALO2_PORT_DATA_CHECK") && !port_setting_off("HALO2_PORT_LOG");
}

/* how long a program that ends waits for its message window to be closed */
#define PORT_PLAYER_WAIT_SECONDS 600

/* Shows the text in a message window, when enabled. If the program ENDS after this, it waits for the player to close the
   window or for the time limit. */
static void port_player_show_message(const char *text, int ends)
{
	char *message = port_player_message_on() ? strdup(text) : NULL;
	if (message)
	{
		port_player_capitalize(message);
		port_host_message(message, ends ? PORT_PLAYER_WAIT_SECONDS : 0);
		free(message);
	}
}
#else
/* Shows the text in a message of the desktop's, when the game keeps its lines itself, in its log or, without one, in memory.
   Waits for the shell that starts the desktop's program, but not for the player: that program can keep the message open after
   this one ENDS. */
static void port_player_show_message(const char *text, int ends)
{
	const size_t most = strlen(text) + PORT_PLAYER_PATH + 64;
	char *message;
	(void)ends;
	if (!port_log_own())
		return;
	message = (char *)malloc(most);
	port_player_keep();
	if (message)
	{
		port_player_message(message, most, text);
		port_player_show(message);
		free(message);
	}
}
#endif

/* Writes the line and shows it in a message window when enabled. ENDS: the caller ends the program after this call. */
static void port_player_say(const char *prefix, const char *text, int ends)
{
	port_host_player_note(prefix, text);
	port_player_show_message(text, ends);
}

/* what a player can do about a window that does not open */
#ifdef _WIN32
#define PORT_NO_WINDOW_HELP "Restart the PC and try again; check-pc.exe, beside the game, says what the game lacks on this PC."
int PORT_HOST_CALL port_host_player_unread(void) { return 0; }
static void port_player_without_window(const char *why)
{
	char text[640];
	snprintf(text, sizeof(text), "the game's window could not be opened. The reason: %s. The game runs on without one: "
		"close its text window to end it.", why);
	port_player_say("port runtime: ", text, 0);
}
#else
#define PORT_NO_WINDOW_HELP "check-pc.sh, beside the game, says what the game lacks on this PC."
int PORT_HOST_CALL port_host_player_unread(void) { return port_log_own(); }
static void port_player_without_window(const char *why) { (void)why; }
#endif

void PORT_HOST_CALL port_host_player_no_window(const char *why)
{
	const char *setting = port_setting("HALO2_PORT_WINDOW_NEEDED");
	const int ends = setting ? strcmp(setting, "0") != 0 : port_host_player_unread();
	char text[640];
	if (!ends)
	{
		port_player_without_window(why);
		return;
	}
	snprintf(text, sizeof(text), "the game's window could not be opened, so the game has ended. The reason: %s. "
			PORT_NO_WINDOW_HELP, why);
	port_player_say("port runtime: ", text, 1);
	/* the first frame: nothing of the game's is half written yet, and its
	   threads go on until the end, so no exit-time function runs */
	fflush(NULL);
	_exit(PORT_NO_WINDOW_STATUS);
}

void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text)
{
	port_player_say(prefix, text, 0);
}

void port_player_say_end(const char *prefix, const char *text)
{
	port_player_say(prefix, text, 1);
}
