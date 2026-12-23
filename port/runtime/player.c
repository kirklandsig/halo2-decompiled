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
   there only the calls for host code are needed. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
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
#include "host_player.h"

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
   that ends */
static int port_player_open(void)
{
	struct stat status;
	int file, turn;
	port_make_folders(port_player_folder);
	for (turn = 0; turn < 2; turn++)
	{
		file = open(port_player_log, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0666);
		if (file < 0)
			return -1;
		if (flock(file, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK)
		{
			close(file);
			port_player_named = port_player_second;
			return open(port_player_second, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0666);
		}
		port_player_named = port_player_log;
		if (turn || fstat(file, &status) != 0 || status.st_size == 0 || rename(port_player_log, port_player_before) != 0)
			break;
		close(file); /* that was the last game's: a new one */
	}
	return file;
}

void port_player_keep(void)
{
	char block[512];
	int kept, file, saved = errno;
	off_t at = 0;
	ssize_t n;
	/* one thread alone moves them */
	enum port_player_lines before = PORT_LINES_MEMORY;
	if (!__atomic_compare_exchange_n(&port_player_lines, &before, PORT_LINES_FILE, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
		return;
	kept = fcntl(2, F_DUPFD_CLOEXEC, 3);
	file = kept < 0 ? -1 : port_player_open();
	if (file < 0)
	{
		/* no place for a log: they stay in memory */
		if (kept >= 0)
			close(kept);
		__atomic_store_n(&port_player_lines, PORT_LINES_MEMORY, __ATOMIC_RELEASE);
		port_player_named = NULL;
		errno = saved;
		return;
	}
	while ((n = pread(kept, block, sizeof(block), at)) > 0)
	{
		port_player_write(file, block, (size_t)n);
		at += n;
	}
	dup2(file, 2); /* kept over an exec, as the standard error is */
	/* what other threads wrote in between */
	while ((n = pread(kept, block, sizeof(block), at)) > 0)
	{
		port_player_write(2, block, (size_t)n);
		at += n;
	}
	close(file);
	close(kept);
	if (port_player_first >= 0)
	{
		static const char words[] = "port runtime: the game's lines go to ";
		port_player_write(port_player_first, words, sizeof(words) - 1);
		port_player_write(port_player_first, port_player_named, strlen(port_player_named));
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

void port_player_start(void)
{
	static int started;
	const char *setting = getenv("HALO2_PORT_LOG"), *look = getenv("HALO2_PORT_DATA_CHECK");
	char name[64];
	struct stat status, log;
	struct sigaction broken;
	ssize_t length;
	int i, memory;
	if (__atomic_exchange_n(&started, 1, __ATOMIC_ACQ_REL))
		return;
	/* the lowest free number is the closed one's */
	for (i = 0; i < 3; i++)
		if (fcntl(i, F_GETFD) < 0 && errno == EBADF && open("/dev/null", O_RDWR) != i)
			break; /* no null device: a system that is only half there */
	if (sigaction(SIGPIPE, NULL, &broken) == 0 && !(broken.sa_flags & SA_SIGINFO) && broken.sa_handler == SIG_DFL)
	{
		broken.sa_handler = SIG_IGN;
		sigaction(SIGPIPE, &broken, NULL);
	}
	if ((setting && strcmp(setting, "0") == 0) || (look && *look) || fstat(2, &status) != 0)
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
		if (S_ISSOCK(status.st_mode))
			port_player_first = fcntl(2, F_DUPFD_CLOEXEC, 3);
		memory = memfd_create(PORT_PLAYER_MEMORY, MFD_CLOEXEC);
		if (memory < 0)
			return;
		dup2(memory, 2);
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
	const char *const parts[] = {text, "\n\n", "The game's log: ", port_player_named};
	for (i = 0; i < (port_player_named ? 4 : 1); i++)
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
	static char message[PORT_PLAYER_PATH + 256];
	static int said;
	if (port_player_lines == PORT_LINES_READ || __atomic_exchange_n(&said, 1, __ATOMIC_ACQ_REL))
		return;
	port_player_keep();
	port_player_message(message, sizeof(message), "the game stopped at a fault and has ended. Its log says where: send that file "
		"when you ask for help. The next start keeps it as log-before.txt; the one after that writes over it.");
	port_player_show(message);
}

#endif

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

int PORT_HOST_CALL port_host_player_unread(void)
{
#ifdef _WIN32
	return 0;
#else
	return port_player_lines != PORT_LINES_READ;
#endif
}

void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text)
{
	port_host_player_note(prefix, text);
#ifndef _WIN32
	if (port_player_lines != PORT_LINES_READ)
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
