/* port: the host side of the native networking on Windows
   (online_host_system.h; online_host.c has the part that every host shares,
   and online_host_posix.c is this file's twin): the game's socket calls on
   the system's socket library (ws2_32.dll, hence ws_ and WS_ in the names),
   its error numbers, the network cards and the
   random source. Host code. Built only with PORT_ONLINE_NATIVE, and empty on
   every other host.

   Start with ws_start to see how the socket library becomes available.
   Follow port_net_socket to see how the port opens and tracks a socket.
   port_net_host_send_frame and port_net_host_read_frame handle datagrams.
   port_net_host_wait checks which sockets are ready.

   The file imports nothing of the socket library (online_host.h says why).
   It loads the library at the first call, finds every call by its name and
   calls through pointers (dlopen and dlsym are the runtime's host layer's,
   over the system's loader). The library is started once and stays.

   No Windows header is used, since they would clash with the platform
   layer's console types. What the file calls is declared here, from the
   system's documented calls. The headers it includes are the compiler's own
   and the runtime's stand-ins (port/runtime/windows): C's library, POSIX's
   threads and clock, and one value for each thread.

   Where Windows's sockets differ from a POSIX host's, and what is done:
   - a socket cannot be asked whether it waits, so the answer is kept here
     for every socket port_net_socket opened, 256 at once; one more is refused,
     as by a system that has no more sockets;
   - a read has no flag for not waiting. When a datagram read sets
     no_wait, the socket is asked first whether something is there;
   - a datagram longer than the room for it is an error (with the room
     filled); here it is cut off, as on a POSIX host;
   - a datagram that could not be delivered (nothing held the far port, or
     it was passed on too often) fails the next read or send of the socket
     that sent it. Anyone on the network can cause such notices, so they
     never count as a failure of the socket. The port asks to turn both kinds
     off for each datagram socket it hands out. One that comes at a read is passed
     over, and a send that got one in place of its own answer is made again.
     At the 65th in a row a read says that nothing is there now (a blocking
     read goes on reading), and a send that it would have to wait;
   - a send for which the system has no room for the moment has an error of
     its own. Here it is a call that would have to wait.
     A cable pulled out, a network adapter that is off after a sleep
     and a far host that is known to be down have errors of their own too,
     which are no route here;
   - two programs may hold one port at once unless the first said that it
     wants it alone: the later one then gets the datagrams, or some of
     them, and nothing says so. When choosing a port base, the port
     requires exclusive use so a second copy can tell that the base is
     taken, as on a POSIX host. For the game's own bind, the port asks
     for exclusive use if it finds that sharing is off. The bind can
     still proceed if Windows refuses that request.
   - a connection attempt that failed shows in a wait's third set and not
     in its write set, which is what the game wants (online_host_system.h);
   - Windows rejects a wait with no sockets. The port pauses for the
     requested time and rejects a wait with no time limit.
   - the interface list has no word for "running", and its first entry is
     often not the network the player means (online_host_system.h says how
     one is chosen). The broadcast address the list gives is all ones, so
     it is worked out from the mask. */

#if defined(PORT_ONLINE_NATIVE) && defined(_WIN32)

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_host.h"
#include "online_host_system.h"

/* ---- the system's socket library: its calls, numbers and layouts ---- */

#define PORT_WS_CALL __stdcall

typedef uintptr_t port_ws_socket;                 /* all ones: no socket */
#define PORT_WS_NONE (~(port_ws_socket)0)

struct port_ws_piece                              /* a piece of a datagram */
{
	unsigned long length;
	char *bytes;
};

struct port_ws_time
{
	long seconds;
	long microseconds;
};

/* a set of sockets for a wait: a count and that many sockets */
struct port_ws_set
{
	unsigned int count;
	port_ws_socket sockets[PORT_NET_WAIT_MAX];
};

#define PORT_WS_IPV4 2
#define PORT_WS_IPV6 23
#define PORT_WS_STREAM 1
#define PORT_WS_DATAGRAM 2
#define PORT_WS_LEVEL_SOCKET 0xffff
#define PORT_WS_REUSE_ADDRESS 0x0004
#define PORT_WS_ALONE (~0x0004)                   /* the address for this socket alone */
#define PORT_WS_BROADCAST 0x0020
#define PORT_WS_SEND_BUFFER 0x1001
#define PORT_WS_RECEIVE_BUFFER 0x1002
#define PORT_WS_TYPE 0x1008
#define PORT_WS_BOTH 2                            /* shutdown: both directions */
#define PORT_WS_NO_WAIT ((long)0x8004667eu)       /* control: the socket waits or not */
#define PORT_WS_INTERFACE_LIST 0x4004747fu        /* control: the interfaces */
#define PORT_WS_RESET_NOTICE 0x9800000cu          /* control: the notice of an undelivered datagram */
#define PORT_WS_EXPIRED_NOTICE 0x9800000fu        /* control: the notice of one passed on too often */
#define PORT_WS_VERSION 0x0202

#define PORT_WS_INTERRUPTED 10004
#define PORT_WS_ACCESS 10013
#define PORT_WS_INVALID 10022
#define PORT_WS_NO_SOCKETS 10024                  /* no more sockets */
#define PORT_WS_WOULD_BLOCK 10035
#define PORT_WS_IN_PROGRESS 10036
#define PORT_WS_ALREADY 10037
#define PORT_WS_TOO_LONG 10040
#define PORT_WS_IN_USE 10048
#define PORT_WS_NET_DOWN 10050
#define PORT_WS_NET_UNREACHABLE 10051
#define PORT_WS_NET_RESET 10052                   /* a datagram: one sent earlier was passed on too often */
#define PORT_WS_RESET 10054
#define PORT_WS_NO_ROOM 10055                     /* no room for the moment */
#define PORT_WS_HOST_DOWN 10064
#define PORT_WS_HOST_UNREACHABLE 10065
#define PORT_WS_NOT_STARTED 10093

static int (PORT_WS_CALL *ws_startup)(unsigned short version, void *data);
static int (PORT_WS_CALL *ws_last_error)(void);
static port_ws_socket (PORT_WS_CALL *ws_socket)(int family, int type, int protocol);
static int (PORT_WS_CALL *ws_close)(port_ws_socket s);
static int (PORT_WS_CALL *ws_bind)(port_ws_socket s, const void *address, int length);
static int (PORT_WS_CALL *ws_connect)(port_ws_socket s, const void *address, int length);
static int (PORT_WS_CALL *ws_own_address)(port_ws_socket s, void *address, int *length);
static int (PORT_WS_CALL *ws_send)(port_ws_socket s, const char *buffer, int length, int flags);
static int (PORT_WS_CALL *ws_receive)(port_ws_socket s, char *buffer, int length, int flags);
static int (PORT_WS_CALL *ws_send_to)(port_ws_socket s, struct port_ws_piece *pieces, unsigned long count,
	unsigned long *sent, unsigned long flags, const void *to, int to_length, void *overlapped, void *routine);
static int (PORT_WS_CALL *ws_receive_from)(port_ws_socket s, struct port_ws_piece *pieces, unsigned long count,
	unsigned long *received, unsigned long *flags, void *from, int *from_length, void *overlapped, void *routine);
static int (PORT_WS_CALL *ws_set_option)(port_ws_socket s, int level, int name, const char *value, int length);
static int (PORT_WS_CALL *ws_get_option)(port_ws_socket s, int level, int name, char *value, int *length);
static int (PORT_WS_CALL *ws_shutdown)(port_ws_socket s, int how);
static int (PORT_WS_CALL *ws_control)(port_ws_socket s, long command, unsigned long *argument);
static int (PORT_WS_CALL *ws_select)(int unused, struct port_ws_set *read, struct port_ws_set *write,
	struct port_ws_set *failed, const struct port_ws_time *limit);
static int (PORT_WS_CALL *ws_control_more)(port_ws_socket s, unsigned long code, void *in, unsigned long in_size,
	void *out, unsigned long out_size, unsigned long *returned, void *overlapped, void *routine);

/* each pointer above and the library's name for its call */
static const struct
{
	void *pointer;
	const char *name;
} ws_calls[] = {
	{ &ws_startup, "WSAStartup" },
	{ &ws_last_error, "WSAGetLastError" },
	{ &ws_socket, "socket" },
	{ &ws_close, "closesocket" },
	{ &ws_bind, "bind" },
	{ &ws_connect, "connect" },
	{ &ws_own_address, "getsockname" },
	{ &ws_send, "send" },
	{ &ws_receive, "recv" },
	{ &ws_send_to, "WSASendTo" },
	{ &ws_receive_from, "WSARecvFrom" },
	{ &ws_set_option, "setsockopt" },
	{ &ws_get_option, "getsockopt" },
	{ &ws_shutdown, "shutdown" },
	{ &ws_control, "ioctlsocket" },
	{ &ws_select, "select" },
	{ &ws_control_more, "WSAIoctl" },
};

/* the C library's */
int __cdecl _getpid(void);

/* ---- the library's start, and the last failure of each thread ---- */

static pthread_once_t ws_once = PTHREAD_ONCE_INIT;
static int ws_up;                                 /* the library is loaded and started */
static __thread int ws_reason, ws_detail;

static void ws_start(void)
{
	/* the start-up's answer, which nothing here reads: room enough for it */
	union
	{
		unsigned char bytes[1024];
		void *aligned;
	} answer;
	void *library;
	unsigned int i;
	library = dlopen("ws2_32.dll", RTLD_NOW | RTLD_LOCAL);
	if (!library)
		return;
	for (i = 0; i < sizeof(ws_calls) / sizeof(ws_calls[0]); i++)
	{
		/* copied as bytes: C has no conversion from an object's pointer to
		   a function's */
		void *found = dlsym(library, ws_calls[i].name);
		if (!found)
		{
			dlclose(library);
			return;
		}
		memcpy(ws_calls[i].pointer, &found, sizeof(found));
	}
	memset(&answer, 0, sizeof(answer));
	if (ws_startup(PORT_WS_VERSION, &answer))
	{
		dlclose(library);
		return;
	}
	ws_up = 1;
}

static int ws_ready(void)
{
	pthread_once(&ws_once, ws_start);
	return ws_up;
}

int port_net_host_stand_in(const char *name, void *call, void *was)
{
	unsigned int i;
	if (!ws_ready())
		return 0;
	for (i = 0; i < sizeof(ws_calls) / sizeof(ws_calls[0]); i++)
	{
		if (strcmp(ws_calls[i].name, name))
			continue;
		if (was)
			memcpy(was, ws_calls[i].pointer, sizeof(void *));
		memcpy(ws_calls[i].pointer, &call, sizeof(call));
		return 1;
	}
	return 0;
}

void port_net_host_set_last(int reason, int detail)
{
	ws_reason = reason;
	ws_detail = detail;
}

int port_net_host_last_reason(void) { return ws_reason; }
int port_net_host_last_detail(void) { return ws_detail; }

int port_net_host_invalid(void) { return PORT_WS_INVALID; }
int port_net_host_would_wait(void) { return PORT_WS_WOULD_BLOCK; }

void port_net_host_error_text(int detail, char *text, int size)
{
	const char *words = detail == PORT_WS_IN_USE ? "the address is in use" :
		detail == PORT_WS_ACCESS ? "access denied: another program has it to itself, or the system keeps it" :
		"the socket library's error";
	snprintf(text, (size_t)size, "%s (%d)", words, detail);
}

/* records the reason for one of the library's error numbers and returns -1 */
static int ws_failed_with(int detail)
{
	switch (detail)
	{
	case PORT_WS_WOULD_BLOCK:
	case PORT_WS_IN_PROGRESS:
	case PORT_WS_ALREADY:
	case PORT_WS_INTERRUPTED:
		return port_net_record(PORT_NET_ERROR_WOULD_BLOCK, detail);
	case PORT_WS_HOST_UNREACHABLE:
	case PORT_WS_NET_UNREACHABLE:
	case PORT_WS_NET_DOWN:
	case PORT_WS_HOST_DOWN:
		return port_net_record(PORT_NET_ERROR_UNREACHABLE, detail);
	default:
		return port_net_record(PORT_NET_ERROR_OTHER, detail);
	}
}

static int ws_failed(void)
{
	return ws_failed_with(ws_last_error());
}

/* Records a send failure and returns -1. If the system temporarily
   has no room for the data, the reason is WOULD_BLOCK. */
static int ws_send_failed_with(int detail)
{
	return detail == PORT_WS_NO_ROOM ? port_net_record(PORT_NET_ERROR_WOULD_BLOCK, detail) : ws_failed_with(detail);
}

/* Records that the socket library is not started and returns -1. The
   game's socket calls use this when they need the library and it
   fails to load or start. */
static int ws_down(void)
{
	return port_net_record(PORT_NET_ERROR_OTHER, PORT_WS_NOT_STARTED);
}

static port_ws_socket ws_socket_of(int s)
{
	return (port_ws_socket)(unsigned int)s;
}

/* ---- addresses: the library's are bytes at fixed places ----

   IPv4, 16 bytes: the family (2 bytes, the host's order), the port (2,
   network order), the address (4), 8 unused. IPv6, 28 bytes: the family,
   the port, the flow word (4), the address (16), the scope word (4). */

union ws_address
{
	unsigned char bytes[28];
	unsigned int aligned;
};

/* Converts address to the host's format in host and returns its size
   in bytes. Returns 0 for a null address or an unsupported family. */
static int ws_to_host(const struct port_net_address *address, union ws_address *host)
{
	unsigned short family;
	memset(host, 0, sizeof(*host));
	if (!address)
		return 0;
	if (address->family == PORT_NET_FAMILY_IPV4)
	{
		family = PORT_WS_IPV4;
		memcpy(host->bytes, &family, 2);
		memcpy(host->bytes + 2, address->port, 2);
		memcpy(host->bytes + 4, address->address, 4);
		return 16;
	}
	if (address->family == PORT_NET_FAMILY_IPV6)
	{
		family = PORT_WS_IPV6;
		memcpy(host->bytes, &family, 2);
		memcpy(host->bytes + 2, address->port, 2);
		memcpy(host->bytes + 4, &address->flow, 4);
		memcpy(host->bytes + 8, address->address, 16);
		memcpy(host->bytes + 24, &address->scope, 4);
		return 28;
	}
	return 0;
}

/* Decode a Windows socket address. Return -1 for an unknown family. */
static int ws_from_host(const union ws_address *host, struct port_net_address *address)
{
	unsigned short family;
	memcpy(&family, host->bytes, 2);
	memset(address, 0, sizeof(*address));
	if (family == PORT_WS_IPV4)
	{
		address->family = PORT_NET_FAMILY_IPV4;
		memcpy(address->port, host->bytes + 2, 2);
		memcpy(address->address, host->bytes + 4, 4);
		return 0;
	}
	if (family == PORT_WS_IPV6)
	{
		address->family = PORT_NET_FAMILY_IPV6;
		memcpy(address->port, host->bytes + 2, 2);
		memcpy(&address->flow, host->bytes + 4, 4);
		memcpy(address->address, host->bytes + 8, 16);
		memcpy(&address->scope, host->bytes + 24, 4);
		return 0;
	}
	return -1;
}

/* ---- the sockets port_net_socket opened, and whether each waits ---- */

#define WS_SOCKETS 256

static pthread_mutex_t ws_lock = PTHREAD_MUTEX_INITIALIZER;
static struct
{
	port_ws_socket s;
	int used;
	int no_wait;
} ws_sockets[WS_SOCKETS];

/* the socket's place, or a free one when it has none and add is set; -1
   when there is neither. Called with the lock held */
static int ws_place(port_ws_socket s, int add)
{
	int i, free_place = -1;
	for (i = 0; i < WS_SOCKETS; i++)
	{
		if (ws_sockets[i].used && ws_sockets[i].s == s)
			return i;
		if (!ws_sockets[i].used && free_place < 0)
			free_place = i;
	}
	if (!add || free_place < 0)
		return -1;
	ws_sockets[free_place].s = s;
	ws_sockets[free_place].used = 1;
	ws_sockets[free_place].no_wait = 0;
	return free_place;
}

/* Records a socket in the table and returns 1 if it has a place there.
   Returns 0 if the table has no room. A new entry starts in blocking mode. */
static int ws_remember(port_ws_socket s)
{
	int place;
	pthread_mutex_lock(&ws_lock);
	place = ws_place(s, 1);
	pthread_mutex_unlock(&ws_lock);
	return place >= 0;
}

static void ws_record_nonblocking(port_ws_socket s, int no_wait)
{
	int place;
	pthread_mutex_lock(&ws_lock);
	place = ws_place(s, 0);
	if (place >= 0)
		ws_sockets[place].no_wait = no_wait;
	pthread_mutex_unlock(&ws_lock);
}

static void ws_forget(port_ws_socket s)
{
	int place;
	pthread_mutex_lock(&ws_lock);
	place = ws_place(s, 0);
	if (place >= 0)
		ws_sockets[place].used = 0;
	pthread_mutex_unlock(&ws_lock);
}

int port_net_host_is_nonblocking(int s)
{
	int place, no_wait;
	pthread_mutex_lock(&ws_lock);
	place = ws_place(ws_socket_of(s), 0);
	/* a socket that is not known here is not waited on, as on a POSIX host */
	no_wait = place < 0 || ws_sockets[place].no_wait;
	pthread_mutex_unlock(&ws_lock);
	return no_wait;
}

/* ---- sockets ---- */

int PORT_NET_CALL port_net_socket(int family, int kind)
{
	int host_family, host_type;
	port_ws_socket s;
	if (family == PORT_NET_FAMILY_IPV4)
		host_family = PORT_WS_IPV4;
	else if (family == PORT_NET_FAMILY_IPV6)
		host_family = PORT_WS_IPV6;
	else
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (kind == PORT_NET_DATAGRAM)
		host_type = PORT_WS_DATAGRAM;
	else if (kind == PORT_NET_STREAM)
		host_type = PORT_WS_STREAM;
	else
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (!ws_ready())
		return ws_down();
	s = ws_socket(host_family, host_type, 0);
	if (s == PORT_WS_NONE)
		return ws_failed();
	if (s > 0x7fffffffu)
	{
		/* online_host.h's sockets are numbers of 0 or more */
		ws_close(s);
		return port_net_fail(PORT_NET_ERROR_OTHER);
	}
	if (!ws_remember(s))
	{
		/* the table is full, so it could not be kept whether this socket waits */
		ws_close(s);
		return port_net_record(PORT_NET_ERROR_OTHER, PORT_WS_NO_SOCKETS);
	}
	if (host_type == PORT_WS_DATAGRAM)
	{
		/* no notice of a datagram that could not be delivered (above); a
		   system that does not know the request keeps the notice, and the
		   read and the send pass it over */
		unsigned long off = 0, returned = 0;
		ws_control_more(s, PORT_WS_RESET_NOTICE, &off, sizeof(off), NULL, 0, &returned, NULL, NULL);
		returned = 0;
		ws_control_more(s, PORT_WS_EXPIRED_NOTICE, &off, sizeof(off), NULL, 0, &returned, NULL, NULL);
	}
	return (int)s;
}

/* Closes the socket and returns 0 on success or -1 with the failure
   recorded. Removes the socket's blocking mode from the table before
   asking Windows to close it, even if the close fails. */
int port_net_host_close(int s)
{
	if (!ws_ready())
		return ws_down();
	ws_forget(ws_socket_of(s));
	return ws_close(ws_socket_of(s)) ? ws_failed() : 0;
}

int port_net_host_bind(int s, const struct port_net_address *address, int choosing)
{
	union ws_address host;
	int length = ws_to_host(address, &host);
	int shared = 0, shared_length = (int)sizeof(shared), alone = 1;
	if (!length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (!ws_ready())
		return ws_down();
	/* Ask for exclusive use of the port, but not for the game's own bind
	   when sharing is on. The game's own bind can still go ahead if the
	   system refuses the request. When choosing a base, a refusal is a
	   failure: a shared port would be no claim on a base. */
	if (choosing || (!ws_get_option(ws_socket_of(s), PORT_WS_LEVEL_SOCKET, PORT_WS_REUSE_ADDRESS,
		(char *)&shared, &shared_length) && !shared))
	{
		if (ws_set_option(ws_socket_of(s), PORT_WS_LEVEL_SOCKET, PORT_WS_ALONE,
			(const char *)&alone, (int)sizeof(alone)) && choosing)
			return ws_failed();
	}
	return ws_bind(ws_socket_of(s), host.bytes, length) ? ws_failed() : 0;
}

int PORT_NET_CALL port_net_connect(int s, const struct port_net_address *address)
{
	union ws_address host;
	int length = ws_to_host(address, &host);
	if (!length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (!ws_ready())
		return ws_down();
	return ws_connect(ws_socket_of(s), host.bytes, length) ? ws_failed() : 0;
}

/* Sends bytes on a stream and returns the number sent, or -1 on failure.
   After the peer closes the connection, a write can still succeed
   until the reset arrives. A failed write raises no signal on Windows. */
int PORT_NET_CALL port_net_send(int s, const void *buffer, int length)
{
	int sent;
	if (length < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (!ws_ready())
		return ws_down();
	sent = ws_send(ws_socket_of(s), (const char *)buffer, length, 0);
	return sent < 0 ? ws_send_failed_with(ws_last_error()) : sent;
}

int PORT_NET_CALL port_net_receive(int s, void *buffer, int length)
{
	int read;
	if (length < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (!ws_ready())
		return ws_down();
	read = ws_receive(ws_socket_of(s), (char *)buffer, length, 0);
	return read < 0 ? ws_failed() : read;
}

/* the notices passed over before a send or a nonblocking read gives up on the next */
#define WS_NOTICES 64

static int ws_is_notice(int detail)
{
	return detail == PORT_WS_RESET || detail == PORT_WS_NET_RESET;
}

/* Describe a datagram without copying its bytes. Return one piece for
   the header alone or two when the payload buffer has a nonzero length. */
static unsigned long ws_frame_pieces(struct port_ws_piece pieces[2], const struct port_net_frame *frame,
	const void *buffer, int length)
{
	pieces[0].bytes = (char *)frame;
	pieces[0].length = PORT_NET_FRAME_SIZE;
	pieces[1].bytes = (char *)buffer;
	pieces[1].length = (unsigned long)length;
	return length ? 2 : 1;
}

int port_net_host_send_frame(int s, const struct port_net_frame *frame, const void *buffer,
	int length, const struct port_net_address *to)
{
	union ws_address host;
	int host_length = ws_to_host(to, &host);
	struct port_ws_piece pieces[2];
	unsigned long count, sent = 0;
	int notices;
	if (!host_length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (!ws_ready())
		return ws_down();
	count = ws_frame_pieces(pieces, frame, buffer, length);
	for (notices = 0; ws_send_to(ws_socket_of(s), pieces, count, &sent, 0, host.bytes, host_length, NULL, NULL);
		notices++)
	{
		/* a notice of an earlier datagram: this one has not gone yet */
		int detail = ws_last_error();
		if (!ws_is_notice(detail))
			return ws_send_failed_with(detail);
		if (notices == WS_NOTICES)
			return ws_failed_with(PORT_WS_WOULD_BLOCK);
		sent = 0;
	}
	return sent < PORT_NET_FRAME_SIZE ? 0 : (int)(sent - PORT_NET_FRAME_SIZE);
}

static void ws_pause(int milliseconds)
{
	struct timespec wait;
	wait.tv_sec = milliseconds / 1000;
	wait.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	nanosleep(&wait, NULL);
}

/* One when ready, zero when idle, negative on a failed check. */
static int ws_readable(port_ws_socket s)
{
	struct port_ws_set set;
	struct port_ws_time now = { 0, 0 };
	set.count = 1;
	set.sockets[0] = s;
	return ws_select(0, &set, NULL, NULL, &now);
}

int port_net_host_read_frame(int s, struct port_net_frame *frame, void *buffer,
	int length, struct port_net_address *from, int no_wait)
{
	int notices;
	if (!ws_ready())
		return ws_down();
	for (notices = 0;; notices++)
	{
		union ws_address host;
		int host_length = (int)sizeof(host.bytes);
		struct port_ws_piece pieces[2];
		unsigned long count, read = 0, flags = 0;
		if (no_wait)
		{
			int ready = ws_readable(ws_socket_of(s));
			if (ready < 0)
				return ws_failed();
			if (!ready)
				return port_net_record(PORT_NET_ERROR_WOULD_BLOCK, PORT_WS_WOULD_BLOCK);
		}
		memset(&host, 0, sizeof(host));
		count = ws_frame_pieces(pieces, frame, buffer, length);
		if (ws_receive_from(ws_socket_of(s), pieces, count, &read, &flags, host.bytes, &host_length, NULL, NULL))
		{
			int detail = ws_last_error();
			if (ws_is_notice(detail))
			{
				/* the notice of a datagram not delivered: not a datagram */
				if (notices < WS_NOTICES)
					continue;
				if (no_wait || port_net_host_is_nonblocking(s))
					return ws_failed_with(PORT_WS_WOULD_BLOCK);
				ws_pause(1);
				notices = 0;
				continue;
			}
			if (detail != PORT_WS_TOO_LONG)
				return ws_failed_with(detail);
			/* longer than the room: the room is full, the rest is cut off */
			read = PORT_NET_FRAME_SIZE + (unsigned long)length;
		}
		if (from && ws_from_host(&host, from))
			return port_net_fail(PORT_NET_ERROR_OTHER);
		if (read < PORT_NET_FRAME_SIZE)
		{
			memset(frame, 0, PORT_NET_FRAME_SIZE);
			return 0;
		}
		read -= PORT_NET_FRAME_SIZE;
		return read > (unsigned long)length ? length : (int)read;
	}
}

static int ws_option(int option)
{
	switch (option)
	{
	case PORT_NET_OPTION_REUSE_ADDRESS: return PORT_WS_REUSE_ADDRESS;
	case PORT_NET_OPTION_BROADCAST: return PORT_WS_BROADCAST;
	case PORT_NET_OPTION_SEND_BUFFER: return PORT_WS_SEND_BUFFER;
	case PORT_NET_OPTION_RECEIVE_BUFFER: return PORT_WS_RECEIVE_BUFFER;
	default: return -1;
	}
}

int PORT_NET_CALL port_net_set_option(int s, int option, int value)
{
	int name = ws_option(option);
	if (name < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (!ws_ready())
		return ws_down();
	if (name == PORT_WS_REUSE_ADDRESS && value)
	{
		/* shared and alone exclude each other, the later one refused */
		int alone = 0;
		ws_set_option(ws_socket_of(s), PORT_WS_LEVEL_SOCKET, PORT_WS_ALONE, (const char *)&alone, (int)sizeof(alone));
	}
	return ws_set_option(ws_socket_of(s), PORT_WS_LEVEL_SOCKET, name,
		(const char *)&value, (int)sizeof(value)) ? ws_failed() : 0;
}

int PORT_NET_CALL port_net_get_option(int s, int option, int *value)
{
	int name = ws_option(option);
	int length = (int)sizeof(*value);
	if (name < 0 || !value)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	*value = 0;
	if (!ws_ready())
		return ws_down();
	return ws_get_option(ws_socket_of(s), PORT_WS_LEVEL_SOCKET, name, (char *)value, &length) ? ws_failed() : 0;
}

int PORT_NET_CALL port_net_shutdown(int s)
{
	if (!ws_ready())
		return ws_down();
	return ws_shutdown(ws_socket_of(s), PORT_WS_BOTH) ? ws_failed() : 0;
}

int PORT_NET_CALL port_net_set_nonblocking(int s, int on)
{
	unsigned long value = on != 0;
	if (!ws_ready())
		return ws_down();
	if (ws_control(ws_socket_of(s), PORT_WS_NO_WAIT, &value))
		return ws_failed();
	ws_record_nonblocking(ws_socket_of(s), on != 0);
	return 0;
}

int port_net_host_is_datagram(int s)
{
	int type = 0, length = (int)sizeof(type);
	return ws_ready() && ws_get_option(ws_socket_of(s), PORT_WS_LEVEL_SOCKET, PORT_WS_TYPE, (char *)&type, &length) == 0 &&
		type == PORT_WS_DATAGRAM;
}

/* ---- waiting ---- */

static int ws_in(const struct port_ws_set *set, port_ws_socket s)
{
	unsigned int i;
	for (i = 0; i < set->count; i++)
	{
		if (set->sockets[i] == s)
			return 1;
	}
	return 0;
}

int port_net_host_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds)
{
	/* A socket goes in failed_set when the game asks about failure
	   or a completed connection. A failed attempt shows there alone. */
	struct port_ws_set read_set, write_set, failed_set;
	struct port_ws_time limit;
	int i, found = 0;
	if (count < 0 || count > PORT_NET_WAIT_MAX)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	read_set.count = write_set.count = failed_set.count = 0;
	for (i = 0; i < count; i++)
	{
		ready[i] = 0;
		if (wanted[i] & PORT_NET_READ)
			read_set.sockets[read_set.count++] = ws_socket_of(sockets[i]);
		if (wanted[i] & PORT_NET_WRITE)
			write_set.sockets[write_set.count++] = ws_socket_of(sockets[i]);
		if (wanted[i] & (PORT_NET_WRITE | PORT_NET_ERROR))
			failed_set.sockets[failed_set.count++] = ws_socket_of(sockets[i]);
	}
	if (!read_set.count && !write_set.count && !failed_set.count)
	{
		/* nothing to look at: the wait is a pause (the library would call
		   it an error); one without an end is refused */
		if (milliseconds < 0)
			return port_net_fail(PORT_NET_ERROR_OTHER);
		ws_pause(milliseconds);
		return 0;
	}
	if (!ws_ready())
		return ws_down();
	limit.seconds = milliseconds / 1000;
	limit.microseconds = (long)(milliseconds % 1000) * 1000L;
	if (ws_select(0, read_set.count ? &read_set : NULL, write_set.count ? &write_set : NULL,
		failed_set.count ? &failed_set : NULL, milliseconds < 0 ? NULL : &limit) < 0)
		return ws_failed();
	for (i = 0; i < count; i++)
	{
		port_ws_socket s = ws_socket_of(sockets[i]);
		if ((wanted[i] & (PORT_NET_WRITE | PORT_NET_ERROR)) && ws_in(&failed_set, s))
		{
			if (wanted[i] & PORT_NET_ERROR)
				ready[i] |= PORT_NET_ERROR;
		}
		else if ((wanted[i] & PORT_NET_WRITE) && ws_in(&write_set, s))
			ready[i] |= PORT_NET_WRITE;
		if ((wanted[i] & PORT_NET_READ) && ws_in(&read_set, s))
			ready[i] |= PORT_NET_READ;
		found += ready[i] != 0;
	}
	return found;
}

/* ---- the interfaces ----

   The library lists them for any socket: for each one, 76 bytes: a flags
   word, then three addresses of 24 bytes each (the interface's own, its
   broadcast address, its mask), laid out as the addresses above. */

#define WS_INTERFACE_SIZE 76
#define WS_INTERFACE_MASK_OFFSET 48     /* from the interface address to its mask */
#define WS_INTERFACES 64
#define WS_INTERFACE_UP 0x1
#define WS_INTERFACE_BROADCAST 0x2
#define WS_INTERFACE_LOOPBACK 0x4

union ws_interface_list
{
	unsigned char bytes[WS_INTERFACES * WS_INTERFACE_SIZE];
	unsigned int aligned;
};

/* how many interfaces the list got, or -1 */
static int ws_interfaces(union ws_interface_list *list)
{
	unsigned long returned = 0;
	port_ws_socket s;
	int result;
	if (!ws_ready())
		return -1;
	s = ws_socket(PORT_WS_IPV4, PORT_WS_DATAGRAM, 0);
	if (s == PORT_WS_NONE)
		return -1;
	result = ws_control_more(s, PORT_WS_INTERFACE_LIST, NULL, 0, list->bytes, (unsigned long)sizeof(list->bytes),
		&returned, NULL, NULL);
	ws_close(s);
	return result ? -1 : (int)(returned / WS_INTERFACE_SIZE);
}

/* an interface's flags and, when its own address is an IPv4 one, a
   pointer to that address's 4 bytes (the mask's are 48 bytes on) */
static const unsigned char *ws_interface(const union ws_interface_list *list, int i, unsigned int *flags)
{
	const unsigned char *entry = list->bytes + i * WS_INTERFACE_SIZE;
	unsigned short family;
	memcpy(flags, entry, 4);
	memcpy(&family, entry + 4, 2);
	return family == PORT_WS_IPV4 ? entry + 8 : NULL;
}

/* Finds the local IPv4 address the host uses to reach the address in to.
   Returns 0 with that address in from, or -1 on failure. Connecting a
   datagram socket lets the host choose the address without sending
   anything. */
int port_net_host_way_to(const unsigned char *to, unsigned char *from)
{
	struct port_net_address destination = { .family = PORT_NET_FAMILY_IPV4, .port = { 0, 9 } };  /* any port does */
	struct port_net_address local;
	union ws_address host;
	int destination_length, length = (int)sizeof(host.bytes), result = -1;
	port_ws_socket s;
	if (!ws_ready())
		return -1;
	s = ws_socket(PORT_WS_IPV4, PORT_WS_DATAGRAM, 0);
	if (s == PORT_WS_NONE)
		return -1;
	memcpy(destination.address, to, 4);
	destination_length = ws_to_host(&destination, &host);
	if (!ws_connect(s, host.bytes, destination_length) && !ws_own_address(s, host.bytes, &length) &&
		!ws_from_host(&host, &local) && local.family == PORT_NET_FAMILY_IPV4)
	{
		memcpy(from, local.address, 4);
		result = 0;
	}
	ws_close(s);
	return result;
}

int port_net_host_cards(struct port_net_card *cards, int room)
{
	union ws_interface_list list;
	int count = ws_interfaces(&list), i, found = 0;
	if (count < 0)
		return -1;
	for (i = 0; i < count && found < room; i++)
	{
		unsigned int flags;
		const unsigned char *own = ws_interface(&list, i, &flags);
		if (!own || !(flags & WS_INTERFACE_UP) || (flags & WS_INTERFACE_LOOPBACK) || port_net_is_zero(own))
			continue;
		memcpy(cards[found].address, own, 4);
		memcpy(cards[found].mask, own + WS_INTERFACE_MASK_OFFSET, 4);
		port_net_card_broadcast(&cards[found++], (flags & WS_INTERFACE_BROADCAST) != 0);
	}
	return found;
}

/* The system's list of its adapters for IPv4, also those without an address
   now, from a library of its own, loaded at run time: records that each begin
   with a pointer to the next. The hardware address's length is 400 bytes in,
   and the address follows it. A call with too little room says how much it
   takes. */
#define WS_ADAPTER_ADDRESS_LENGTH_OFFSET 400
#define WS_ADAPTER_ADDRESS_OFFSET 404
#define WS_ADAPTER_MORE 111                       /* too little room */
#define WS_ADAPTER_INITIAL_BYTES 0x4000
#define WS_ADAPTER_MAX_TRIES 4
#define WS_ADAPTER_MAX_BYTES 0x100000             /* the largest list asked for, in bytes */

int port_net_host_hardware(unsigned char *addresses, int room)
{
	unsigned long (PORT_WS_CALL *list_adapters)(void *first, unsigned long *size) = NULL;
	void *library = dlopen("iphlpapi.dll", RTLD_NOW | RTLD_LOCAL), *found, *list = NULL;
	const unsigned char *entry;
	unsigned long size = WS_ADAPTER_INITIAL_BYTES, result = WS_ADAPTER_MORE;
	int count = 0, tries;
	if (!library)
		return 0;
	found = dlsym(library, "GetAdaptersInfo");
	if (found)
		memcpy(&list_adapters, &found, sizeof(found));
	for (tries = 0; list_adapters && result == WS_ADAPTER_MORE &&
		size <= WS_ADAPTER_MAX_BYTES && tries < WS_ADAPTER_MAX_TRIES; tries++)
	{
		free(list);
		list = calloc(1, size);
		if (!list)
			break;
		result = list_adapters(list, &size);
	}
	for (entry = result == 0 ? (const unsigned char *)list : NULL; entry && count < room;)
	{
		const unsigned char *next;
		unsigned int length;
		memcpy(&length, entry + WS_ADAPTER_ADDRESS_LENGTH_OFFSET, 4);
		if (length == 6)
			memcpy(addresses + 6 * count++, entry + WS_ADAPTER_ADDRESS_OFFSET, 6);
		memcpy(&next, entry, sizeof(next));
		entry = next;
	}
	free(list);
	dlclose(library);
	return count;
}

unsigned int port_net_host_process(void)
{
	return (unsigned int)_getpid();
}

void port_net_host_pause(void)
{
	ws_pause(1);
}

/* ---- random bytes ----

   The system's random source, its library loaded at run time and asked
   for the system's own generator. (The older library's call for it has a
   number for a name, which virus scanners know from programs that lock a
   user's files.) */

static pthread_once_t ws_random_once = PTHREAD_ONCE_INIT;
static long (PORT_WS_CALL *ws_random)(void *algorithm, unsigned char *buffer, unsigned long count, unsigned long flags);
#define WS_RANDOM_SYSTEM 2

static void ws_random_start(void)
{
	void *library = dlopen("bcrypt.dll", RTLD_NOW | RTLD_LOCAL), *found = library ? dlsym(library, "BCryptGenRandom") : NULL;
	if (found)
		memcpy(&ws_random, &found, sizeof(found));
	else if (library)
		dlclose(library);
}

int PORT_NET_CALL port_net_random(void *buffer, unsigned int count)
{
	if (!count)
		return 0;
	pthread_once(&ws_random_once, ws_random_start);
	return ws_random && ws_random(NULL, (unsigned char *)buffer, count, WS_RANDOM_SYSTEM) == 0 ? 0 : -1;
}

#else

/* an empty file is not valid C; this host's part is elsewhere, or the
   port stays offline */
typedef int port_online_host_windows_none;

#endif
