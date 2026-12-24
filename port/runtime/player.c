/* port/runtime/player.c: the program's lines and the player who started it
   with no terminal.

   Every part of the port writes what it has to say to the standard error.
   On a Linux desktop a game started from the file manager, a menu or a
   panel has none the player can see: it is the null device, or the
   system's own log. What happened there before this file:

   - no line was kept, so a game that ended by itself left nothing to look
     at or to send;
   - the reasons the runtime has for the player (the disk is full, another
     copy runs, the memory's place is taken) were said to nobody: the game
     was just not there, or showed the console's words, which name another
     reason;
   - a standard stream the starter had closed left its number to the next
     file the game opened, and the port's next line went into that file: a
     saved game, a copy of a map;
   - a line written to a pipe whose reader had ended (a log's program, the
     system's log started anew) ended the game at once, in the middle of a
     save too: that is what the system's signal for it does.

   So, on Linux:

   - port_player_start, the first thing the program does (memory.c's
     start-up function): the three standard streams that are closed are
     opened on the null device, and the signal of a broken pipe is ignored
     where nothing else was asked for;
   - where nobody reads the standard error the lines are kept: first in
     memory, since a program that ends before the game begins must leave
     nothing behind, and from the game's start on (port_player_keep), or
     from the first line for the player, in log.txt in the folder of the
     game's drives. The log of the game before stays as log-before.txt. A
     second copy of the game, which only says that it is one, writes
     log-second.txt and leaves the first one's log alone;
   - port_host_player_say shows its line in a message window there, by the
     program the desktop has for it (zenity, kdialog, xmessage, or a
     notification), which is a program of the system's own kind: it works
     where the system lacks every 32-bit library. A crash is shown the same
     way (port_player_crashed, called by sse_fixup.c's handler).

   "Nobody reads" is the null device; the system's own log, by the socket at
   the other end (a desktop may give each program a stream of its own, and
   JOURNAL_STREAM, which names the one of a service, then names another);
   the file older desktops collect every program's lines in
   (.xsession-errors); and the text screen a desktop was started from, which
   lies behind it. A terminal's window, a pipe and any other file have a
   reader, and nothing changes for them. HALO2_PORT_LOG=0 leaves the lines
   where they go and shows no window; the look at the player's data
   (HALO2_PORT_DATA_CHECK) keeps and shows nothing either.

   On Windows a program with no text window gets one (windows/start.c), so
   there only the calls for host code are needed, and the log's length: a
   start file sends the lines to log.txt beside the program. But a game's
   own window hides the text window, so a line for the player comes in a
   message window there too (port_player_message_on), the system's own.

   A game with no window to open (port_host_player_no_window, which
   port/window calls) went on unseen and unheard of until the player looked
   for the program and ended it: now it says why and ends, where a player
   and not a test started it.

   On both systems the log has a limit (port_log_watch): a line that comes
   back with every frame would fill the player's disk.

   And on both it says which settings the game was started with
   (port_player_settings). A player who asks for help sends the log, and most
   ways the port can go are chosen by a setting. */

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

/* ---- the log's length ---- */

/* The most the log may grow to, in MB: HALO2_PORT_LOG_MB, 0 for no limit.
   Past it the middle goes: the first lines say what the game began with
   (the graphics card, the settings), the last ones how it ended, and one
   line between them how much is left out. The log's size is looked at once
   a second, by a thread of its own, since a game that hangs may write
   too. */
#define PORT_LOG_MB 8
#define PORT_LOG_MB_MOST 2000
#define PORT_LOG_PART 262144 /* bytes kept of the beginning, and of the end */
#define PORT_LOG_WORDS 200
/* the log's line on the player's copy of the game; the two that make the file
   for a helper look for these words */
#define PORT_LOG_COPY "port runtime: your copy of the game: "

static int port_log_file = 2, port_log_reads = 2; /* the log to write, and to read */
static long long port_log_most;
static int port_log_busy, port_log_settled;

/* one at a time: the cut, and the lines' way from the memory to the log. 0
   when it is another's for longer than this; no lock of the C library's,
   since the crash's handler comes here */
static int port_log_take(int milliseconds)
{
	/* by the clock and not by the turns: a moment may take 16 ms on Windows */
	long long until = -1;
	while (__atomic_exchange_n(&port_log_busy, 1, __ATOMIC_ACQUIRE))
	{
		const struct timespec moment = {0, 1000000};
		struct timespec now;
		long long at;
		clock_gettime(CLOCK_MONOTONIC, &now);
		at = (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
		if (until < 0)
			until = at + milliseconds;
		if (at >= until)
			return 0;
		nanosleep(&moment, NULL);
	}
	return 1;
}

static void port_log_give(void)
{
	__atomic_store_n(&port_log_busy, 0, __ATOMIC_RELEASE);
}

/* The middle taken out, in place: no second file, so it works on a full
   disk, and while a start file holds the log. Every write of the program's
   goes where the last one ended (the descriptor's one position), so that
   is set back to the end of the first part; a line of another thread's then
   goes there and is not lost, and this one's own, with the last part behind
   it, comes after. What lies past that is cut off.
   The lines wait meanwhile, by the lock the port's texts for the standard
   error have (the C library's on Linux, host_windows.c's on Windows). One
   written between the last two calls would be cut off, and leave zeros in its
   place at the next one. A line written past the lock (a crash's, and the
   others the Windows start-up ends the program with) waits for the whole cut
   instead, two seconds at most: port_log_settle. */
static void port_log_cut(void)
{
	static long long first, left_out;
	struct stat status;
	long long at;
	ssize_t got, from = 0, words;
	char line[PORT_LOG_WORDS], *part = (char *)malloc(PORT_LOG_WORDS + PORT_LOG_PART);
#ifdef _WIN32
	int held;
#endif
	if (!part)
		return;
	if (!first)
	{
		/* whole lines: the first part stays the same from here on */
		got = pread(port_log_reads, part, PORT_LOG_PART, 0);
		if (got != PORT_LOG_PART)
		{
			free(part);
			return;
		}
		while (got > 0 && part[got - 1] != '\n')
			got--;
		first = got > 0 ? got : PORT_LOG_PART;
	}
#ifdef _WIN32
	held = port_host_errors_hold();
	if (!held)
	{
		free(part);
		return;
	}
#else
	flockfile(stderr);
#endif
	/* Leave the write position alone until both parts are accounted for. */
	if (fstat(port_log_reads, &status) == 0 && status.st_size > port_log_most &&
		(got = pread(port_log_reads, part + PORT_LOG_WORDS, PORT_LOG_PART,
			status.st_size - PORT_LOG_PART)) == PORT_LOG_PART &&
		lseek(port_log_file, first, SEEK_SET) == first)
	{
		long long omitted;
		while (from < got && part[PORT_LOG_WORDS + from] != '\n')
			from++;
		from = from < got ? from + 1 : 0;
		omitted = left_out + status.st_size - got + from - first;
		words = snprintf(line, sizeof(line), "port runtime: the log had grown past %lld MB: %lld KB of lines are left out here "
			"(HALO2_PORT_LOG_MB says how long it may get)\n", port_log_most >> 20, (omitted + 1023) >> 10);
		memcpy(part + PORT_LOG_WORDS + from - words, line, (size_t)words);
		at = PORT_LOG_WORDS + from - words;
		while (at < PORT_LOG_WORDS + got)
		{
			const ssize_t n = write(port_log_file, part + at, (size_t)(PORT_LOG_WORDS + got - at));
			if (n <= 0)
				break;
			at += n;
		}
		if (at == PORT_LOG_WORDS + got && (at = lseek(port_log_file, 0, SEEK_CUR)) >= first &&
			ftruncate(port_log_file, at) == 0)
			left_out = omitted;
		else
			(void)lseek(port_log_file, 0, SEEK_END);
	}
#ifdef _WIN32
	port_host_errors_free();
#else
	funlockfile(stderr);
#endif
	free(part);
}

static void *port_log_look(void *argument)
{
	const struct timespec second = {1, 0};
	struct stat status;
	(void)argument;
	for (;;)
	{
		nanosleep(&second, NULL);
		if (fstat(port_log_reads, &status) == 0 && status.st_size > port_log_most && port_log_take(0))
		{
			if (!__atomic_load_n(&port_log_settled, __ATOMIC_SEQ_CST))
				port_log_cut();
			port_log_give();
		}
	}
	return NULL;
}

void port_log_settle(void)
{
	__atomic_store_n(&port_log_settled, 1, __ATOMIC_SEQ_CST);
	if (port_log_take(2000))
		port_log_give();
}

#ifndef _WIN32
static int port_log_own(void);
#endif

/* what whoever reads the log asks first: which folder the game reads, whose
   name the file for a helper then leaves out (windows/report.c,
   linux/check-pc.sh). The settings come next (port_player_settings) */
static void port_log_head(void)
{
	static int written;
	const char *copy = port_setting("HALO2_PORT_DRIVE_D");
	if (__atomic_exchange_n(&written, 1, __ATOMIC_ACQ_REL))
		return;
	if (copy)
		fprintf(stderr, PORT_LOG_COPY "%s\n", copy);
}

void port_log_watch(void)
{
	static int watched;
	const char *setting = port_setting("HALO2_PORT_LOG_MB");
	char *end;
	long most = PORT_LOG_MB;
	pthread_attr_t attributes;
	pthread_t thread;
#ifdef _WIN32
	if (!port_host_own_log("log.txt", &port_log_file, &port_log_reads))
		return;
#else
	if (!port_log_own())
		return;
#endif
	port_log_head();
	if (setting)
	{
		most = strtol(setting, &end, 10);
		if (*end || most < 0 || most > PORT_LOG_MB_MOST)
		{
			fprintf(stderr, "port runtime: HALO2_PORT_LOG_MB is no whole number from 0 to %d: the log may get %d MB long\n",
				PORT_LOG_MB_MOST, PORT_LOG_MB);
			most = PORT_LOG_MB;
		}
	}
	if (!most || __atomic_exchange_n(&watched, 1, __ATOMIC_ACQ_REL))
		return;
	port_log_most = (long long)most << 20;
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, 262144);
	pthread_create(&thread, &attributes, port_log_look, NULL); /* without it the log has no limit */
	pthread_attr_destroy(&attributes);
}

#ifndef _WIN32

#define PORT_PLAYER_PATH 1024
/* the name of the memory the lines are kept in at first: a program that
   starts itself again (memory.c) knows its own lines by it */
#define PORT_PLAYER_MEMORY "halo2-port-log"

enum port_player_lines
{
	PORT_LINES_READ,   /* somebody may read them: left alone */
	PORT_LINES_MEMORY, /* nobody does: kept in memory so far */
	PORT_LINES_FILE    /* and in the log since */
};
static enum port_player_lines port_player_lines;

/* the log's names, made at the start: the crash's handler may not make
   them */
static char port_player_folder[PORT_PLAYER_PATH];
static char port_player_log[PORT_PLAYER_PATH + 32], port_player_before[PORT_PLAYER_PATH + 32],
	port_player_second[PORT_PLAYER_PATH + 32];
static const char *port_player_named; /* the one that is written */
static int port_player_first = -1;    /* the system's log, for one line that says where the rest is */

/* whether the lines are in a log, or a memory, of the program's own */
static int port_log_own(void)
{
	return __atomic_load_n(&port_player_lines, __ATOMIC_ACQUIRE) != PORT_LINES_READ;
}

/* ---- the message window ---- */

/* The programs the desktops have for it: the one of the player's desktop
   first. The shell starts it behind itself and is gone at once, so the
   game waits for nothing and has no child left. $1 the title, $2 the text,
   $3 the desktop's name. */
static const char port_player_script[] =
	"(case \"$3\" in *KDE*) order='kdialog zenity xmessage';; *) order='zenity kdialog xmessage';; esac\n"
	"for program in $order; do\n"
	"command -v $program > /dev/null || continue\n"
	"case $program in\n"
	"zenity) exec zenity --error --no-markup --width=520 --title=\"$1\" --text=\"$2\";;\n"
	"kdialog) exec kdialog --title \"$1\" --error \"$2\";;\n"
	"xmessage) [ \"$DISPLAY\" ] && exec xmessage -center \"$(printf '%s\\n' \"$2\" | fold -s -w 72)\";;\n"
	"esac\n"
	"done\n"
	"exec notify-send -u critical -- \"$1\" \"$2\") &";
/* the game's window has the same (port/window/window_backend.h) */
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
	/* the program's own session, so nothing that ends the game's ends the
	   window; no signal held or ignored in it */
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

/* the log opened, the one of the game before kept; the descriptor, or -1.
   The file is locked as long as a program writes it, by the system, however
   that ends. It is read too, and not opened to append: port_log_cut */
static int port_player_open(const char **name)
{
	struct stat status;
	int file, turn;
	port_make_folders(port_player_folder);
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
		if (turn || fstat(file, &status) != 0 || status.st_size == 0 || rename(port_player_log, port_player_before) != 0)
			break;
		close(file); /* that was the last game's: a new one */
	}
	return file;
}

void port_player_keep(void)
{
	char block[512];
	int kept, file, taken, saved = errno;
	const char *name = NULL;
	off_t at = 0;
	ssize_t n;
	/* one thread alone moves them */
	enum port_player_lines before = PORT_LINES_MEMORY;
	if (!__atomic_compare_exchange_n(&port_player_lines, &before, PORT_LINES_FILE, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
		return;
	taken = port_log_take(2000);
	kept = fcntl(2, F_DUPFD_CLOEXEC, 3);
	file = kept < 0 ? -1 : port_player_open(&name);
	if (file < 0)
	{
failed:
		/* The lines stay in memory until the switch succeeds. */
		if (file >= 0)
			close(file);
		if (kept >= 0)
			close(kept);
		if (taken)
			port_log_give();
		__atomic_store_n(&port_player_lines, PORT_LINES_MEMORY, __ATOMIC_RELEASE);
		errno = saved;
		return;
	}
	while ((n = pread(kept, block, sizeof(block), at)) > 0)
	{
		port_player_write(file, block, (size_t)n);
		at += n;
	}
	if (n < 0 || dup2(file, 2) < 0)
		goto failed;
	__atomic_store_n(&port_player_named, name, __ATOMIC_RELEASE);
	/* what other threads wrote in between */
	while ((n = pread(kept, block, sizeof(block), at)) > 0)
	{
		port_player_write(2, block, (size_t)n);
		at += n;
	}
	close(file);
	close(kept);
	if (taken)
		port_log_give();
	if (port_player_first >= 0)
	{
		static const char words[] = "port runtime: the game's lines go to ";
		port_player_write(port_player_first, words, sizeof(words) - 1);
		port_player_write(port_player_first, name, strlen(name));
		port_player_write(port_player_first, "\n", 1);
		close(port_player_first);
		port_player_first = -1;
	}
	errno = saved;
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
	return length < sizeof(peer.sun_path) && length > sizeof(begins) + sizeof(ends) - 3 &&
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
		/* the null device, or one of the text screens (4, 1 to 63) with a
		   desktop in front of it */
		return status->st_rdev == makedev(1, 3) || (major(status->st_rdev) == 4 && minor(status->st_rdev) < 64 &&
			(getenv("DISPLAY") || getenv("WAYLAND_DISPLAY")));
	if (S_ISSOCK(status->st_mode) && port_player_journal())
		return 1;
	if (S_ISSOCK(status->st_mode))
		return journal && sscanf(journal, "%llu:%llu", &device, &node) == 2 && device == (unsigned long long)status->st_dev &&
			node == (unsigned long long)status->st_ino;
	if (!S_ISREG(status->st_mode) || (length = readlink("/proc/self/fd/2", name, sizeof(name) - 1)) <= 0)
		return 0;
	name[length] = 0;
	last = strrchr(name, '/');
	return last && strncmp(last + 1, ".xsession-errors", 16) == 0;
}

/* looked for at the start: the fault's handler only asks */
static int port_player_report;

static void port_player_report_look(void)
{
	char path[PORT_PLAYER_PATH + 32], *slash;
	const ssize_t length = readlink("/proc/self/exe", path, PORT_PLAYER_PATH);
	if (length <= 0 || length >= PORT_PLAYER_PATH)
		return;
	path[length] = 0;
	slash = strrchr(path, '/');
	strcpy(slash ? slash + 1 : path, "make-report.sh");
	port_player_report = access(path, R_OK) == 0;
}

int port_player_has_report(void)
{
	return port_player_report;
}

void port_player_start(void)
{
	static int started;
	const char *look = port_setting("HALO2_PORT_DATA_CHECK");
	char name[64];
	struct stat status, log;
	struct sigaction broken;
	ssize_t length;
	int i, memory;
	if (__atomic_exchange_n(&started, 1, __ATOMIC_ACQ_REL))
		return;
	port_player_report_look();
	/* the lowest free number is the closed one's */
	for (i = 0; i < 3; i++)
		if (fcntl(i, F_GETFD) < 0 && errno == EBADF && open("/dev/null", O_RDWR) != i)
			break; /* no null device: a system that is only half there */
	if (sigaction(SIGPIPE, NULL, &broken) == 0 && !(broken.sa_flags & SA_SIGINFO) && broken.sa_handler == SIG_DFL)
	{
		broken.sa_handler = SIG_IGN;
		sigaction(SIGPIPE, &broken, NULL);
	}
	if (port_setting_off("HALO2_PORT_LOG") || look || fstat(2, &status) != 0)
		return;
	if (port_root_folder(port_player_folder, sizeof(port_player_folder)) != 0)
		return;
	snprintf(port_player_log, sizeof(port_player_log), "%s/log.txt", port_player_folder);
	snprintf(port_player_before, sizeof(port_player_before), "%s/log-before.txt", port_player_folder);
	snprintf(port_player_second, sizeof(port_player_second), "%s/log-second.txt", port_player_folder);
	/* the program started itself again: its lines are where the start before
	   this one put them */
	length = readlink("/proc/self/fd/2", name, sizeof(name) - 1);
	name[length > 0 ? length : 0] = 0;
	if (strncmp(name, "/memfd:" PORT_PLAYER_MEMORY, sizeof("/memfd:" PORT_PLAYER_MEMORY) - 1) == 0)
		port_player_lines = PORT_LINES_MEMORY;
	else if (stat(port_player_log, &log) == 0 && log.st_dev == status.st_dev && log.st_ino == status.st_ino)
	{
		port_player_lines = PORT_LINES_FILE;
		port_player_named = port_player_log;
	}
	else if (!port_player_unread(&status))
		return;
	else
	{
		memory = memfd_create(PORT_PLAYER_MEMORY, MFD_CLOEXEC);
		if (memory < 0)
			return;
		if (S_ISSOCK(status.st_mode))
			port_player_first = fcntl(2, F_DUPFD_CLOEXEC, 3);
		if (dup2(memory, 2) < 0)
		{
			close(memory);
			if (port_player_first >= 0)
				close(port_player_first);
			port_player_first = -1;
			return;
		}
		close(memory);
		port_player_lines = PORT_LINES_MEMORY;
	}
	port_player_window_ready();
}

/* the text a window shows: the line's first letter made a capital, and
   where the log is */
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
	if (message[0] >= 'a' && message[0] <= 'z')
		message[0] = (char)(message[0] - 'a' + 'A');
}

void port_player_crashed(void)
{
	static char message[PORT_PLAYER_PATH + 320];
	static int said;
	if (__atomic_load_n(&port_player_lines, __ATOMIC_ACQUIRE) == PORT_LINES_READ || __atomic_exchange_n(&said, 1, __ATOMIC_ACQ_REL))
		return;
	port_player_keep();
	port_player_message(message, sizeof(message), port_player_report ? "the game stopped at a fault and has ended. To ask for help, "
		"start make-report.sh, beside the game's program, before you play twice more: it puts what a helper needs into one file, "
		"report.txt, without your name or your folders." :
		"the game stopped at a fault and has ended. Its log says where: send that file "
		"when you ask for help. The next start keeps it as log-before.txt; the one after that writes over it.");
	port_player_show(message);
}

#endif

/* ---- the settings of this start ---- */

#ifdef _WIN32
char ***__cdecl __p__environ(void);
#define PORT_ENVIRONMENT (*__p__environ())
#else
extern char **environ;
#define PORT_ENVIRONMENT environ
#endif

/* whether a text has no other letters than these */
static int port_only(const char *text, const char *letters)
{
	while (*text && strchr(letters, *text))
		text++;
	return !*text;
}

/* whether a setting's value can be shown: numbers and lists of them, or one
   plain word in small letters, digits in it too (10s, check4, f11). Not one
   that may be a name: a folder, a file, a device, an account, a computer's
   address (a number with two dots or colons) */
static int port_setting_plain(const char *name, const char *value)
{
	static const char *const named[] = {"ROOT", "DRIVE_", "XBE", "FILE", "DIR", "LIBRARY", "SCRIPT", "MAP", "DEVICE", "DRIVER",
		"ACCOUNT", "ADDRESS", "BROADCAST", "PREFIX", "WAV", "SHAPES", "MICROPHONE", "EARPIECE", "RECORD", "TIMES", "LOGON"};
	const size_t length = strlen(value);
	size_t i;
	int marks = 0;
	if (length <= 24 && port_only(value, "0123456789.,:-+"))
	{
		for (i = 0; i < length; i++)
			if ((marks = value[i] == '.' || value[i] == ':' ? marks + 1 : value[i] == ',' ? 0 : marks) > 1)
				return 0;
		return 1;
	}
	for (i = 0; i < sizeof(named) / sizeof(named[0]); i++)
		if (strstr(name, named[i]))
			return 0;
	return length <= 16 && port_only(value, "abcdefghijklmnopqrstuvwxyz0123456789");
}

void port_player_settings(void)
{
	static const char *const ours[] = {"HALO2_PORT_", "PORT_ONLINE_"};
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
		snprintf(shown, sizeof(shown), "%s%s%s%s", used ? ", " : "", name, port_setting_plain(name, equals + 1) ? equals : " (given)",
			port_settings_from(name) == PORT_SETTING_FILE ? " (settings.txt)" : "");
		if (more || used + strlen(shown) + 32 > sizeof(line))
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
#endif

/* how long a program that ends waits for its message window to be closed */
#define PORT_PLAYER_WAIT 600

/* the line, and the window for it; the program ends after it, or goes on */
static void port_player_say(const char *prefix, const char *text, int ends)
{
	port_host_player_note(prefix, text);
#ifdef _WIN32
	if (port_player_message_on())
	{
		char *message = strdup(text);
		if (message)
		{
			if (message[0] >= 'a' && message[0] <= 'z')
				message[0] = (char)(message[0] - 'a' + 'A');
			port_host_message(message, ends ? PORT_PLAYER_WAIT : 0);
			free(message);
		}
	}
#else
	(void)ends; /* the desktop's program stays when this one ends */
	if (__atomic_load_n(&port_player_lines, __ATOMIC_ACQUIRE) != PORT_LINES_READ)
	{
		const size_t most = strlen(text) + PORT_PLAYER_PATH + 64;
		char *message = (char *)malloc(most);
		port_player_keep();
		if (message)
		{
			port_player_message(message, most, text);
			port_player_show(message);
			free(message);
		}
	}
#endif
}

void PORT_HOST_CALL port_host_player_no_window(const char *why)
{
	const char *setting = port_setting("HALO2_PORT_WINDOW_NEEDED");
	const int ends = setting ? strcmp(setting, "0") != 0 : port_host_player_unread();
	char text[640];
	if (ends)
		snprintf(text, sizeof(text), "the game's window could not be opened, so the game has ended. The reason: %s. "
#ifdef _WIN32
			"Restart the PC and try again; check-pc.exe, beside the game, says what the game lacks on this PC.", why);
#else
			"check-pc.sh, beside the game, says what the game lacks on this PC.", why);
#endif
	else
#ifdef _WIN32
		snprintf(text, sizeof(text), "the game's window could not be opened. The reason: %s. The game runs on without one: "
			"close its text window to end it.", why);
#else
		return; /* somebody reads the window's own line */
#endif
	port_player_say("port runtime: ", text, ends);
	if (!ends)
		return;
	/* the first frame: nothing of the game's is half written yet, and its
	   threads go on until the end, so no exit-time function runs */
	fflush(NULL);
	_exit(PORT_NO_WINDOW_STATUS);
}

int PORT_HOST_CALL port_host_player_unread(void)
{
#ifdef _WIN32
	return 0;
#else
	return __atomic_load_n(&port_player_lines, __ATOMIC_ACQUIRE) != PORT_LINES_READ;
#endif
}

void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text)
{
	port_player_say(prefix, text, 0);
}

void port_player_say_end(const char *prefix, const char *text)
{
	port_player_say(prefix, text, 1);
}
