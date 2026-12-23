/* port: the host side of the port's native networking (see online_host.h):
   the game's socket calls carried out on the host's sockets, with
   the port's header in front of each datagram; the port's network
   settings (the host address, from the environment or the host's
   interfaces, the port base, and where a broadcast goes: the broadcast
   address and the other copies' bases); a worse link than the host's own,
   for tests (PORT_ONLINE_LAG); the host's random source for
   keys; and the headset the voice engine talks and listens through (the
   scripted one: frames with numbers in them; voice_sound.c is the one
   with sound).
   Host code, built for the host's own 32-bit ABI (build_test.py's
   RUNTIME_CC); online_native.cpp is its only caller, but for the headset's
   push to talk and what was heard, which the tests call too.

   The file has two parts. The shared one (the settings, the worse link,
   the headset) is written against C's library and POSIX's threads and
   clock alone, which a Windows build gets from the runtime's host layer
   (port/runtime/windows). The other is the host's own
   (online_host_system.h): here the one for a POSIX host, on its sockets,
   between the two "#ifndef _WIN32" lines; online_host_windows.c is its
   twin for Windows.

   What the game's callers need from it (named in online_native.cpp):
   - a socket that is waiting (a non-blocking read with nothing there, or a
     connection still being made) fails with the reason WOULD_BLOCK; the
     game then tries again later or waits for the connection;
   - no route to the peer is UNREACHABLE; every other failure is OTHER;
   - a connection attempt that failed shows in a wait's error set, and one
     that worked in its write set;
   - writing to a connection the peer has closed fails; it never stops the
     program (the host would otherwise send a signal).

   Built only when PORT_ONLINE_NATIVE is defined; otherwise the object is
   empty and the offline stand-ins answer every call. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>
#endif
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_host.h"
#include "online_host_system.h"
#include "voice_codec.h"
#include "voice_sound.h"
#include "../sound/voice_source.h"

/* ---- the last failure, per thread ---- */

int port_net_record(int reason, int detail)
{
	port_net_host_set_last(reason, detail ? detail : port_net_host_invalid());
	return -1;
}

int PORT_NET_CALL port_net_last_reason(void) { return port_net_host_last_reason(); }
int PORT_NET_CALL port_net_last_detail(void) { return port_net_host_last_detail(); }
int PORT_NET_CALL port_net_fail(int reason) { return port_net_record(reason, 0); }

void PORT_NET_CALL port_net_set_last(int reason, int detail)
{
	port_net_host_set_last(reason, detail);
}

/* a port that could not be bound (online_host.h) */
static unsigned long port_net_bind_failures;

unsigned long PORT_NET_CALL port_net_bind_reports(void) { return port_net_bind_failures; }

void PORT_NET_CALL port_net_report_bind(unsigned game_port, const struct port_net_address *address)
{
	int reason = port_net_host_last_reason(), detail = port_net_host_last_detail();
	port_net_bind_failures++;
	unsigned host_port = address ? ((unsigned)address->port[0] << 8 | address->port[1]) : 0;
	char text[96];
	port_net_host_error_text(detail, text, (int)sizeof(text));
	fprintf(stderr, "port online: ERROR: cannot bind the game's port %u (the host's port %u): %s\n",
		game_port, host_port, text);
	fflush(stderr);
	port_net_host_set_last(reason, detail);
}

#ifndef _WIN32

/* ======== the host's part, for a POSIX host (online_host_system.h) ======== */

static __thread int port_net_reason;
static __thread int port_net_detail;

void port_net_host_set_last(int reason, int detail)
{
	port_net_reason = reason;
	port_net_detail = detail;
}

int port_net_host_last_reason(void) { return port_net_reason; }
int port_net_host_last_detail(void) { return port_net_detail; }
int port_net_host_invalid(void) { return EINVAL; }
int port_net_host_would_wait(void) { return EAGAIN; }

void port_net_host_error_text(int detail, char *text, int size)
{
	snprintf(text, (size_t)size, "%s (error %d)", strerror(detail), detail);
}

/* the reason for the host's error number */
static int port_net_failed(void)
{
	int detail = errno;
	switch (detail)
	{
	case EAGAIN:
#if EWOULDBLOCK != EAGAIN
	case EWOULDBLOCK:
#endif
	case EINPROGRESS:
	case EALREADY:
	case EINTR:
		return port_net_record(PORT_NET_ERROR_WOULD_BLOCK, detail);
	case EHOSTUNREACH:
	case ENETUNREACH:
		return port_net_record(PORT_NET_ERROR_UNREACHABLE, detail);
	default:
		return port_net_record(PORT_NET_ERROR_OTHER, detail);
	}
}

/* ---- addresses ---- */

union port_net_host_address
{
	struct sockaddr any;
	struct sockaddr_in ipv4;
	struct sockaddr_in6 ipv6;
	struct sockaddr_storage storage;
};

/* the host's address for a plain one; 0 for a family it cannot take */
static socklen_t port_net_to_host(const struct port_net_address *address, union port_net_host_address *host)
{
	memset(host, 0, sizeof(*host));
	if (!address)
		return 0;
	if (address->family == PORT_NET_FAMILY_IPV4)
	{
		host->ipv4.sin_family = AF_INET;
		memcpy(&host->ipv4.sin_port, address->port, 2);
		memcpy(&host->ipv4.sin_addr, address->address, 4);
		return sizeof(host->ipv4);
	}
	if (address->family == PORT_NET_FAMILY_IPV6)
	{
		host->ipv6.sin6_family = AF_INET6;
		memcpy(&host->ipv6.sin6_port, address->port, 2);
		memcpy(&host->ipv6.sin6_addr, address->address, 16);
		host->ipv6.sin6_flowinfo = address->flow;
		host->ipv6.sin6_scope_id = address->scope;
		return sizeof(host->ipv6);
	}
	return 0;
}

static int port_net_from_host(const union port_net_host_address *host, struct port_net_address *address)
{
	memset(address, 0, sizeof(*address));
	if (host->any.sa_family == AF_INET)
	{
		address->family = PORT_NET_FAMILY_IPV4;
		memcpy(address->port, &host->ipv4.sin_port, 2);
		memcpy(address->address, &host->ipv4.sin_addr, 4);
		return 0;
	}
	if (host->any.sa_family == AF_INET6)
	{
		address->family = PORT_NET_FAMILY_IPV6;
		memcpy(address->port, &host->ipv6.sin6_port, 2);
		memcpy(address->address, &host->ipv6.sin6_addr, 16);
		address->flow = host->ipv6.sin6_flowinfo;
		address->scope = host->ipv6.sin6_scope_id;
		return 0;
	}
	return -1;
}

/* ---- sockets ---- */

int PORT_NET_CALL port_net_socket(int family, int kind)
{
	int host_family, host_type;
	int s;
	if (family == PORT_NET_FAMILY_IPV4)
		host_family = AF_INET;
	else if (family == PORT_NET_FAMILY_IPV6)
		host_family = AF_INET6;
	else
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (kind == PORT_NET_DATAGRAM)
		host_type = SOCK_DGRAM;
	else if (kind == PORT_NET_STREAM)
		host_type = SOCK_STREAM;
	else
		return port_net_fail(PORT_NET_ERROR_OTHER);
#ifdef SOCK_CLOEXEC
	host_type |= SOCK_CLOEXEC;
#endif
	s = socket(host_family, host_type, 0);
	return s < 0 ? port_net_failed() : s;
}

int port_net_host_close(int s)
{
	return close(s) ? port_net_failed() : 0;
}

int PORT_NET_CALL port_net_bind(int s, const struct port_net_address *address)
{
	union port_net_host_address host;
	socklen_t length = port_net_to_host(address, &host);
	if (!length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return bind(s, &host.any, length) ? port_net_failed() : 0;
}

int PORT_NET_CALL port_net_connect(int s, const struct port_net_address *address)
{
	union port_net_host_address host;
	socklen_t length = port_net_to_host(address, &host);
	if (!length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return connect(s, &host.any, length) ? port_net_failed() : 0;
}

int PORT_NET_CALL port_net_send(int s, const void *buffer, int length)
{
	ssize_t sent;
	if (length < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	sent = send(s, buffer, (size_t)length, MSG_NOSIGNAL);
	return sent < 0 ? port_net_failed() : (int)sent;
}

int PORT_NET_CALL port_net_receive(int s, void *buffer, int length)
{
	ssize_t read;
	if (length < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	read = recv(s, buffer, (size_t)length, 0);
	return read < 0 ? port_net_failed() : (int)read;
}

/* a datagram is the header and the game's bytes, gathered and scattered
   in one call each, so neither is copied */
int port_net_host_send_frame(int s, const struct port_net_frame *frame, const void *buffer,
	int length, const struct port_net_address *to)
{
	union port_net_host_address host;
	socklen_t host_length = port_net_to_host(to, &host);
	struct iovec parts[2];
	struct msghdr message;
	ssize_t sent;
	if (!host_length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	parts[0].iov_base = (void *)frame;
	parts[0].iov_len = PORT_NET_FRAME_SIZE;
	parts[1].iov_base = (void *)buffer;
	parts[1].iov_len = (size_t)length;
	memset(&message, 0, sizeof(message));
	message.msg_name = &host.any;
	message.msg_namelen = host_length;
	message.msg_iov = parts;
	message.msg_iovlen = 2;
	sent = sendmsg(s, &message, MSG_NOSIGNAL);
	if (sent < 0)
		return port_net_failed();
	return sent < PORT_NET_FRAME_SIZE ? 0 : (int)(sent - PORT_NET_FRAME_SIZE);
}

int port_net_host_read_frame(int s, struct port_net_frame *frame, void *buffer,
	int length, struct port_net_address *from, int no_wait)
{
	union port_net_host_address host;
	struct iovec parts[2];
	struct msghdr message;
	ssize_t read;
	memset(&host, 0, sizeof(host));
	parts[0].iov_base = frame;
	parts[0].iov_len = PORT_NET_FRAME_SIZE;
	parts[1].iov_base = buffer;
	parts[1].iov_len = (size_t)length;
	memset(&message, 0, sizeof(message));
	message.msg_name = &host.any;
	message.msg_namelen = sizeof(host);
	message.msg_iov = parts;
	message.msg_iovlen = 2;
	read = recvmsg(s, &message, no_wait ? MSG_DONTWAIT : 0);
	if (read < 0)
		return port_net_failed();
	if (from && port_net_from_host(&host, from))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (read < PORT_NET_FRAME_SIZE)
	{
		memset(frame, 0, PORT_NET_FRAME_SIZE);
		return 0;
	}
	read -= PORT_NET_FRAME_SIZE;
	return read > length ? length : (int)read;
}

static int port_net_host_option(int option)
{
	switch (option)
	{
	case PORT_NET_OPTION_REUSE_ADDRESS: return SO_REUSEADDR;
	case PORT_NET_OPTION_BROADCAST: return SO_BROADCAST;
	case PORT_NET_OPTION_SEND_BUFFER: return SO_SNDBUF;
	case PORT_NET_OPTION_RECEIVE_BUFFER: return SO_RCVBUF;
	default: return -1;
	}
}

int PORT_NET_CALL port_net_set_option(int s, int option, int value)
{
	int name = port_net_host_option(option);
	if (name < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return setsockopt(s, SOL_SOCKET, name, &value, sizeof(value)) ? port_net_failed() : 0;
}

int PORT_NET_CALL port_net_get_option(int s, int option, int *value)
{
	int name = port_net_host_option(option);
	socklen_t length = sizeof(*value);
	if (name < 0 || !value)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	*value = 0;
	return getsockopt(s, SOL_SOCKET, name, value, &length) ? port_net_failed() : 0;
}

int PORT_NET_CALL port_net_shutdown(int s)
{
	return shutdown(s, SHUT_RDWR) ? port_net_failed() : 0;
}

int PORT_NET_CALL port_net_set_nonblocking(int s, int on)
{
	int flags = fcntl(s, F_GETFL, 0);
	if (flags < 0)
		return port_net_failed();
	flags = on ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
	return fcntl(s, F_SETFL, flags) ? port_net_failed() : 0;
}

int port_net_host_is_nonblocking(int s)
{
	/* a socket that cannot be asked is not waited on */
	int flags = fcntl(s, F_GETFL, 0);
	return flags < 0 || (flags & O_NONBLOCK) != 0;
}

/* ---- waiting ---- */

/* the most sockets one wait takes: three sets of 64 (xtl_net.h) */
#define PORT_NET_WAIT_MAX (3 * 64)

int port_net_host_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds)
{
	struct pollfd polls[PORT_NET_WAIT_MAX];
	int i, found = 0, result, left = milliseconds;
	unsigned int start;
	if (count < 0 || count > PORT_NET_WAIT_MAX)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	for (i = 0; i < count; i++)
	{
		polls[i].fd = sockets[i];
		polls[i].events = (short)(((wanted[i] & PORT_NET_READ) ? POLLIN : 0) |
			((wanted[i] & PORT_NET_WRITE) ? POLLOUT : 0));
		polls[i].revents = 0;
		ready[i] = 0;
	}
	/* a wait a signal cut short goes on for the time that is left */
	start = port_net_milliseconds();
	while ((result = poll(polls, (nfds_t)count, left)) < 0 && errno == EINTR)
	{
		unsigned int gone = port_net_milliseconds() - start;
		if (milliseconds >= 0)
			left = gone >= (unsigned int)milliseconds ? 0 : milliseconds - (int)gone;
	}
	if (result < 0)
		return port_net_failed();
	for (i = 0; i < count; i++)
	{
		short events = polls[i].revents;
		int pending = 0;
		socklen_t length = sizeof(pending);
		if (events & POLLNVAL)
			return port_net_record(PORT_NET_ERROR_OTHER, EBADF);
		/* a connection attempt that failed: the host reports it as an
		   error (and as writable); the game wants it in the error set only */
		if ((events & POLLERR) || ((wanted[i] & PORT_NET_ERROR) && (events & POLLOUT) &&
			getsockopt(sockets[i], SOL_SOCKET, SO_ERROR, &pending, &length) == 0 && pending))
		{
			if (wanted[i] & PORT_NET_ERROR)
				ready[i] |= PORT_NET_ERROR;
		}
		else if ((wanted[i] & PORT_NET_WRITE) && (events & POLLOUT))
			ready[i] |= PORT_NET_WRITE;
		if ((wanted[i] & PORT_NET_READ) && (events & (POLLIN | POLLHUP)))
			ready[i] |= PORT_NET_READ;
		found += ready[i] != 0;
	}
	return found;
}

int port_net_host_is_datagram(int s)
{
	int type = 0;
	socklen_t length = sizeof(type);
	return getsockopt(s, SOL_SOCKET, SO_TYPE, &type, &length) == 0 && type == SOCK_DGRAM;
}

/* ---- the interfaces ---- */

/* the address the system would send from to a far host: a datagram socket
   pointed at 192.0.2.1 (set aside for documents; pointing it sends
   nothing) is given one. 0, or -1 when there is no way there */
static int port_net_way_out(unsigned char *address)
{
	static const unsigned char far_address[4] = { 192, 0, 2, 1 };
	struct sockaddr_in host;
	socklen_t length = sizeof(host);
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), result = -1;
	if (s < 0)
		return -1;
	memset(&host, 0, sizeof(host));
	host.sin_family = AF_INET;
	host.sin_port = htons(9);
	memcpy(&host.sin_addr, far_address, 4);
	if (!connect(s, (const struct sockaddr *)&host, sizeof(host)) &&
		!getsockname(s, (struct sockaddr *)&host, &length) && host.sin_family == AF_INET)
	{
		memcpy(address, &host.sin_addr, 4);
		result = 0;
	}
	close(s);
	return result;
}

/* an interface's IPv4 address when it is up and running and is not the
   loopback one, or NULL */
static const unsigned char *port_net_interface(const struct ifaddrs *entry)
{
	const unsigned int wanted = IFF_UP | IFF_RUNNING;
	if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
		(entry->ifa_flags & wanted) != wanted || (entry->ifa_flags & IFF_LOOPBACK))
		return NULL;
	return (const unsigned char *)&((const struct sockaddr_in *)entry->ifa_addr)->sin_addr;
}

int port_net_host_scan(unsigned char *address)
{
	struct ifaddrs *list, *entry;
	unsigned char way_out[4];
	int best = 0, has_way_out = !port_net_way_out(way_out);
	if (getifaddrs(&list))
		return -1;
	for (entry = list; entry; entry = entry->ifa_next)
	{
		const unsigned char *own = port_net_interface(entry);
		int worth;
		if (!own)
			continue;
		worth = port_net_interface_worth(own, (entry->ifa_flags & IFF_BROADCAST) != 0,
			has_way_out && !memcmp(own, way_out, 4));
		if (worth > best)
		{
			best = worth;
			memcpy(address, own, 4);
		}
	}
	freeifaddrs(list);
	return best ? 0 : -1;
}

int port_net_host_holds(const unsigned char *address)
{
	struct ifaddrs *list, *entry;
	int holds = 0;
	if (getifaddrs(&list))
		return 0;
	for (entry = list; entry && !holds; entry = entry->ifa_next)
	{
		const unsigned char *own = port_net_interface(entry);
		holds = own && !memcmp(own, address, 4);
	}
	freeifaddrs(list);
	return holds;
}

/* the broadcast address of the interface that holds address, or
   255.255.255.255 when no interface does or it has none */
void port_net_host_broadcast_of(const unsigned char *address, unsigned char *broadcast)
{
	struct ifaddrs *list, *entry;
	memset(broadcast, 0xff, 4);
	if (getifaddrs(&list))
		return;
	for (entry = list; entry; entry = entry->ifa_next)
	{
		if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET)
			continue;
		if (memcmp(&((const struct sockaddr_in *)entry->ifa_addr)->sin_addr, address, 4))
			continue;
		if ((entry->ifa_flags & IFF_BROADCAST) && entry->ifa_broadaddr &&
			entry->ifa_broadaddr->sa_family == AF_INET)
			memcpy(broadcast, &((const struct sockaddr_in *)entry->ifa_broadaddr)->sin_addr, 4);
		break;
	}
	freeifaddrs(list);
}

int port_net_host_ipv4(const char *text, unsigned char *address)
{
	struct in_addr parsed;
	if (inet_pton(AF_INET, text, &parsed) != 1)
		return 0;
	memcpy(address, &parsed, 4);
	return 1;
}

unsigned int port_net_host_process(void)
{
	return (unsigned int)getpid();
}

void port_net_host_pause(void)
{
	poll(NULL, 0, 1);
}

/* ---- random bytes ---- */

int PORT_NET_CALL port_net_random(void *buffer, unsigned int count)
{
	unsigned char *bytes = (unsigned char *)buffer;
	int source;
	if (!count)
		return 0;
	source = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
	if (source < 0)
		return -1;
	while (count)
	{
		ssize_t read_count = read(source, bytes, count);
		if (read_count < 0 && errno == EINTR)
			continue;
		if (read_count <= 0)
		{
			close(source);
			return -1;
		}
		bytes += read_count;
		count -= (unsigned int)read_count;
	}
	close(source);
	return 0;
}

#endif /* not _WIN32: the POSIX host's part */

/* ======== the shared part ======== */

static void port_net_lag_forget(int s);

int PORT_NET_CALL port_net_close(int s)
{
	port_net_lag_forget(s);
	return port_net_host_close(s);
}

int PORT_NET_CALL port_net_send_frame(int s, const struct port_net_frame *frame, const void *buffer,
	int length, const struct port_net_address *to)
{
	int result;
	if (!frame || length < 0 || (length && !buffer))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	result = port_net_host_send_frame(s, frame, buffer, length, to);
	port_net_trace_packet(PORT_NET_TRACE_SEND, s, frame, buffer, length, to, result);
	return result;
}

/* ---- a worse link than the host's own, for tests (PORT_ONLINE_LAG, online_host.h) ----

   Every datagram is taken from the host's socket as soon as the game
   looks, and kept until its time has come: the delay and a random part of
   the jitter, so a datagram can overtake an earlier one. Some are dropped.
   The far end's copy does the same with what this one sends, so the way
   there and back takes twice the delay. With PORT_NET_LAG_ROOM datagrams
   kept, what comes stays in the host's buffer, and is lost when that is
   full, as on a real link. */

#define PORT_NET_LAG_ROOM 4096

struct port_net_lag_item
{
	struct port_net_lag_item *next;   /* the one due after it */
	int s;
	int length;
	unsigned int due;
	struct port_net_frame frame;
	struct port_net_address from;
	unsigned char data[1];
};

static pthread_mutex_t port_net_lag_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_net_lag_item *port_net_lag_first;
static int port_net_lag_kept;                 /* the items in the list */
static unsigned int port_net_lag_delay, port_net_lag_jitter, port_net_lag_loss;
static unsigned int port_net_lag_seed;
static struct port_net_lag port_net_lag_seen;

/* "DELAY,JITTER,LOSS"; a value that does not read whole leaves the link as it is */
static void port_net_read_lag_settings(void)
{
	static const unsigned int most[3] = { 10000, 10000, 1000 };
	const char *text = getenv("PORT_ONLINE_LAG");
	unsigned int value[3] = { 0, 0, 0 };
	int i = 0;
	while (text && *text)
	{
		char *end;
		unsigned long number = strtoul(text, &end, 10);
		if (i == 3 || end == text || number > most[i] || (*end && *end != ',') || (*end == ',' && !end[1]))
		{
			memset(value, 0, sizeof(value));
			break;
		}
		value[i++] = (unsigned int)number;
		text = *end ? end + 1 : end;
	}
	pthread_mutex_lock(&port_net_lag_lock);
	port_net_lag_delay = value[0];
	port_net_lag_jitter = value[1];
	port_net_lag_loss = value[2];
	if (!port_net_lag_seed)
		port_net_lag_seed = (port_net_host_process() * 2654435761u ^ port_net_milliseconds()) | 1;
	pthread_mutex_unlock(&port_net_lag_lock);
}

/* also while something kept under an earlier setting still waits */
static int port_net_lag_on(void)
{
	return port_net_lag_delay || port_net_lag_jitter || port_net_lag_loss || port_net_lag_first;
}

static unsigned int port_net_lag_random(unsigned int range)
{
	port_net_lag_seed ^= port_net_lag_seed << 13;
	port_net_lag_seed ^= port_net_lag_seed >> 17;
	port_net_lag_seed ^= port_net_lag_seed << 5;
	return port_net_lag_seed % range;
}

/* everything the host has for a socket is kept, or dropped */
static void port_net_lag_take(int s, unsigned int now)
{
	static unsigned char data[0x10000];
	struct port_net_frame frame;
	struct port_net_address from;
	for (;;)
	{
		struct port_net_lag_item *item, **at;
		int length;
		if (port_net_lag_kept >= PORT_NET_LAG_ROOM)
		{
			port_net_record(PORT_NET_ERROR_WOULD_BLOCK, port_net_host_would_wait());
			return;
		}
		length = port_net_host_read_frame(s, &frame, data, sizeof(data), &from, 1);
		if (length < 0)
			return;
		port_net_lag_seen.read++;
		if (port_net_lag_loss && port_net_lag_random(1000) < port_net_lag_loss)
		{
			port_net_lag_seen.dropped++;
			continue;
		}
		item = (struct port_net_lag_item *)malloc(sizeof(*item) + (size_t)length);
		if (!item)
		{
			port_net_lag_seen.dropped++;
			continue;
		}
		item->s = s;
		item->length = length;
		item->due = now + port_net_lag_delay + port_net_lag_random(port_net_lag_jitter + 1);
		item->frame = frame;
		item->from = from;
		memcpy(item->data, data, (size_t)length);
		for (at = &port_net_lag_first; *at && (int)((*at)->due - item->due) <= 0; at = &(*at)->next)
			;
		item->next = *at;
		*at = item;
		port_net_lag_kept++;
		for (item = item->next; item && item->s != s; item = item->next)
			;
		if (item)
			port_net_lag_seen.overtaken++;
	}
}

/* the place in the list of a socket's first datagram, if its time has come */
static struct port_net_lag_item **port_net_lag_due(int s, unsigned int now)
{
	struct port_net_lag_item **at;
	for (at = &port_net_lag_first; *at && (int)(now - (*at)->due) >= 0; at = &(*at)->next)
	{
		if ((*at)->s == s)
			return at;
	}
	return NULL;
}

static void port_net_lag_forget(int s)
{
	struct port_net_lag_item **at = &port_net_lag_first;
	pthread_mutex_lock(&port_net_lag_lock);
	while (*at)
	{
		struct port_net_lag_item *item = *at;
		if (item->s == s)
		{
			*at = item->next;
			free(item);
			port_net_lag_kept--;
		}
		else
			at = &item->next;
	}
	pthread_mutex_unlock(&port_net_lag_lock);
}

void PORT_NET_CALL port_net_lag_counts(struct port_net_lag *counts)
{
	pthread_mutex_lock(&port_net_lag_lock);
	*counts = port_net_lag_seen;
	pthread_mutex_unlock(&port_net_lag_lock);
}

int PORT_NET_CALL port_net_receive_frame(int s, struct port_net_frame *frame, void *buffer,
	int length, struct port_net_address *from)
{
	if (!frame || length < 0 || (length && !buffer))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (!port_net_lag_on())
	{
		int read = port_net_host_read_frame(s, frame, buffer, length, from, 0);
		if (read >= 0)
			port_net_trace_packet(PORT_NET_TRACE_RECEIVE, s, frame, buffer, read, from, read);
		return read;
	}
	for (;;)
	{
		struct port_net_lag_item **at, *item = NULL;
		pthread_mutex_lock(&port_net_lag_lock);
		port_net_lag_take(s, port_net_milliseconds());
		at = port_net_lag_due(s, port_net_milliseconds());
		if (at)
		{
			item = *at;
			*at = item->next;
			port_net_lag_kept--;
		}
		pthread_mutex_unlock(&port_net_lag_lock);
		if (item)
		{
			int read = item->length > length ? length : item->length;
			*frame = item->frame;
			if (read)
				memcpy(buffer, item->data, (size_t)read);
			if (from)
				*from = item->from;
			free(item);
			port_net_trace_packet(PORT_NET_TRACE_RECEIVE, s, frame, buffer, read, from, read);
			return read;
		}
		/* what the last look at the host's socket found: nothing more, or
		   the socket's own failure */
		if (port_net_host_last_reason() != PORT_NET_ERROR_WOULD_BLOCK)
			return -1;
		if (port_net_host_is_nonblocking(s))
			return port_net_record(PORT_NET_ERROR_WOULD_BLOCK, port_net_host_would_wait());
		port_net_host_pause();
	}
}

int PORT_NET_CALL port_net_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds)
{
	unsigned int start = port_net_milliseconds();
	if (!port_net_lag_on())
		return port_net_host_wait(count, sockets, wanted, ready, milliseconds);
	/* on the worse link a datagram socket is readable when one of the
	   datagrams kept for it has waited its time */
	for (;;)
	{
		unsigned int now = port_net_milliseconds();
		int i, found = port_net_host_wait(count, sockets, wanted, ready, 0);
		if (found < 0)
			return found;
		for (i = 0, found = 0; i < count; i++)
		{
			if ((wanted[i] & PORT_NET_READ) && port_net_host_is_datagram(sockets[i]))
			{
				pthread_mutex_lock(&port_net_lag_lock);
				port_net_lag_take(sockets[i], now);
				ready[i] &= (unsigned char)~PORT_NET_READ;
				if (port_net_lag_due(sockets[i], now))
					ready[i] |= PORT_NET_READ;
				pthread_mutex_unlock(&port_net_lag_lock);
			}
			found += ready[i] != 0;
		}
		if (found || (milliseconds >= 0 && now - start >= (unsigned int)milliseconds))
			return found;
		port_net_host_pause();
	}
}

/* ---- the port's network settings ---- */

static int port_net_settings_read;        /* 0: read them at the next call */
static int port_net_address_given;        /* PORT_ONLINE_ADDRESS was set */
static int port_net_address_found;
static unsigned char port_net_address_bytes[4];
static unsigned int port_net_base = PORT_NET_PORT_BASE_DEFAULT;
static struct timespec port_net_scanned;
static int port_net_address_missed;       /* no interface held it at the last look */
static time_t port_net_address_missed_time;   /* and at none since this one */
static int port_net_address_kept;         /* port_net_keep's */
static int port_net_broadcast_given;      /* PORT_ONLINE_BROADCAST was set and read */
static unsigned char port_net_broadcast_bytes[4];
static unsigned int port_net_link_bases[PORT_NET_LINK_BASES_MAX];
static int port_net_link_base_count;      /* the other copies' bases (PORT_ONLINE_LINK_BASES) */
static unsigned char port_net_interface_host[4];       /* the host address the next two are for */
static unsigned char port_net_interface_broadcast[4];
static struct timespec port_net_interface_looked;

/* PORT_ONLINE_BROADCAST and PORT_ONLINE_LINK_BASES (online_host.h); a
   value that does not read whole is left out */
static void port_net_read_broadcast_settings(void)
{
	const char *text = getenv("PORT_ONLINE_BROADCAST");
	const char *list = getenv("PORT_ONLINE_LINK_BASES");
	unsigned char parsed[4];
	port_net_broadcast_given = text && *text && port_net_host_ipv4(text, parsed);
	if (port_net_broadcast_given)
		memcpy(port_net_broadcast_bytes, parsed, 4);
	port_net_link_base_count = 0;
	while (list && *list && port_net_link_base_count < PORT_NET_LINK_BASES_MAX)
	{
		char *end;
		unsigned long value = strtoul(list, &end, 10);
		if (end != list && (*end == ',' || !*end) && value <= 0xffff)
			port_net_link_bases[port_net_link_base_count++] = (unsigned int)value;
		while (*end && *end != ',')
			end++;
		list = *end ? end + 1 : end;
	}
	memset(port_net_interface_host, 0, sizeof(port_net_interface_host));
}

/* ---- the headset (online_host.h): the scripted one is here, the one with
   sound is voice_sound.c ---- */

/* the game's talkers 0 to 15, then the ears of the ports' voice mail */
#define PORT_VOICE_TALKERS (PORT_VOICE_MAIL_EAR + PORT_VOICE_PORTS)
/* a scripted frame's first byte: this marker and the port */
#define PORT_VOICE_MARKER 0xa4

static int port_voice_ports[PORT_VOICE_PORTS];        /* the port has a headset */
static int port_voice_sounds;                         /* the headsets are sound ones */
static int port_voice_sound_port;                     /* and this port has the microphone */
static int port_voice_talk_always;                    /* PORT_ONLINE_HEADSET_TALK is "on" */
static int port_voice_talking[PORT_VOICE_PORTS];      /* port_voice_talk's last word */
static int port_voice_running[PORT_VOICE_PORTS];      /* frames are being counted */
static unsigned int port_voice_due[PORT_VOICE_PORTS]; /* when the next frame is due */
static unsigned int port_voice_number[PORT_VOICE_PORTS];
static unsigned int port_voice_given[PORT_VOICE_PORTS];
static struct port_voice_heard port_voice_ears[PORT_VOICE_TALKERS];
static int port_voice_ears_used[PORT_VOICE_TALKERS];
static unsigned int port_voice_ears_time[PORT_VOICE_TALKERS]; /* when the last number came */

static void port_voice_read_settings(void)
{
	const char *list = getenv("PORT_ONLINE_HEADSET");
	const char *talk = getenv("PORT_ONLINE_HEADSET_TALK");
	memset(port_voice_ports, 0, sizeof(port_voice_ports));
	while (list && *list)
	{
		char *end;
		unsigned long value = strtoul(list, &end, 10);
		if (end != list && (*end == ',' || !*end) && value < PORT_VOICE_PORTS)
			port_voice_ports[value] = 1;
		list = strchr(list, ',');
		if (list)
			list++;
	}
	port_voice_talk_always = talk && !strcmp(talk, "on");
	/* one microphone: the first port's that has a headset, the first port
	   of all when the list names none */
	port_voice_sounds = port_voice_sound_settings();
	for (port_voice_sound_port = 0; port_voice_sound_port < PORT_VOICE_PORTS && !port_voice_ports[port_voice_sound_port];)
		port_voice_sound_port++;
	if (port_voice_sounds && port_voice_sound_port == PORT_VOICE_PORTS)
	{
		port_voice_sound_port = 0;
		port_voice_ports[0] = 1;
	}
}

/* the check word of a scripted frame: a mix of its port and number */
static unsigned int port_voice_check(unsigned int port, unsigned int number)
{
	unsigned int value = (number + 1) * 2654435761u ^ (port + 1) * 40503u;
	return value ^ value >> 15;
}

static void port_voice_put(unsigned char *out, unsigned int value)
{
	out[0] = (unsigned char)value;
	out[1] = (unsigned char)(value >> 8);
	out[2] = (unsigned char)(value >> 16);
	out[3] = (unsigned char)(value >> 24);
}

static unsigned int port_voice_get(const unsigned char *in)
{
	return in[0] | (unsigned int)in[1] << 8 | (unsigned int)in[2] << 16 | (unsigned int)in[3] << 24;
}

static void port_net_read_settings(void);

int PORT_NET_CALL port_voice_headset(int port)
{
	if (!port_net_settings_read)
		port_net_read_settings();
	return port >= 0 && port < PORT_VOICE_PORTS && port_voice_ports[port];
}

void PORT_NET_CALL port_voice_talk(int port, int on)
{
	if (port >= 0 && port < PORT_VOICE_PORTS)
		port_voice_talking[port] = on != 0;
}

int PORT_NET_CALL port_voice_capture(int port, unsigned char *frame)
{
	unsigned int now, behind;
	if (!port_voice_headset(port))
		return 0;
	if (port_voice_sounds)
	{
		if (port != port_voice_sound_port ||
			!port_voice_sound_capture(port_voice_talk_always || port_voice_talking[port], frame))
			return 0;
		port_voice_given[port]++;
		return 1;
	}
	if (!port_voice_talk_always && !port_voice_talking[port])
	{
		port_voice_running[port] = 0;
		return 0;
	}
	now = port_net_milliseconds();
	if (!port_voice_running[port])
	{
		/* the talk begins: the first frame is due one interval from now */
		port_voice_running[port] = 1;
		port_voice_due[port] = now + PORT_VOICE_FRAME_MILLISECONDS;
		return 0;
	}
	behind = now - port_voice_due[port];
	if ((int)behind < 0)
		return 0;
	if (behind > PORT_VOICE_BACKLOG * PORT_VOICE_FRAME_MILLISECONDS)
	{
		/* nobody asked in time: the frames too old to matter are gone, as a
		   microphone's buffer would have run over; their numbers are spent */
		unsigned int dropped = behind / PORT_VOICE_FRAME_MILLISECONDS - PORT_VOICE_BACKLOG;
		port_voice_number[port] += dropped;
		port_voice_due[port] += dropped * PORT_VOICE_FRAME_MILLISECONDS;
	}
	/* PORT_VOICE_HEADSET_SIZE bytes: the marker with the port, the number,
	   the check word */
	frame[0] = (unsigned char)(PORT_VOICE_MARKER | port);
	port_voice_put(frame + 1, port_voice_number[port]);
	port_voice_put(frame + 5, port_voice_check((unsigned int)port, port_voice_number[port]));
	port_voice_number[port]++;
	port_voice_given[port]++;
	port_voice_due[port] += PORT_VOICE_FRAME_MILLISECONDS;
	return 1;
}

unsigned int PORT_NET_CALL port_voice_captured(int port)
{
	return port >= 0 && port < PORT_VOICE_PORTS ? port_voice_given[port] : 0;
}

/* a frame heard: counted on the talker's ear */
static void port_voice_hear(unsigned int talker, const unsigned char *frame)
{
	struct port_voice_heard *ear = &port_voice_ears[talker];
	unsigned int port, number;
	if (port_voice_sounds)
	{
		port_voice_sound_play(talker, frame);
		if (frame)
			ear->frames++;
		else
			ear->lost++;
		return;
	}
	if (!frame)
		return;   /* the numbers tell */
	port = frame[0] & 3;
	number = port_voice_get(frame + 1);
	if ((frame[0] & ~3) != PORT_VOICE_MARKER || port_voice_get(frame + 5) != port_voice_check(port, number))
	{
		ear->unknown++;
		return;
	}
	if (!port_voice_ears_used[talker])
	{
		/* a run begins with this frame */
		port_voice_ears_used[talker] = 1;
		ear->first = number;
		ear->last = number;
		port_voice_ears_time[talker] = port_net_milliseconds();
	}
	else if (number > ear->last)
	{
		ear->lost += number - ear->last - 1;
		ear->last = number;
		port_voice_ears_time[talker] = port_net_milliseconds();
	}
	else
	{
		unsigned int late = port_net_milliseconds() - port_voice_ears_time[talker];
		ear->out_of_order++;
		if (ear->last - number > ear->behind)
			ear->behind = ear->last - number;
		if (late > ear->late)
			ear->late = late;
	}
	ear->port = port;
	ear->frames++;
}

/* ---- the speakers (online_host.h) ----
   Each talker's frames that carry speech are decoded with a decoder of
   the talker's own and fed to the sound device's voice source, which
   plays them only while the game has the talker on (port 4's priority; a
   voice mail talker is on from the start). A frame the engine gave up
   (NULL) is filled in by the decoder, as the headset fills it, once the
   talker has spoken. Every frame goes, whether a headset takes it too or
   not: the game decides by the priorities which of them plays. */
static struct port_voice_decoder port_voice_speaker_decoders[PORT_VOICE_TALKERS];
static unsigned char port_voice_speaker_started[PORT_VOICE_TALKERS];
static unsigned int port_voice_speaker_frames[PORT_VOICE_TALKERS];
static unsigned char port_voice_speaker_on[PORT_VOICE_MAIL_EAR];
/* the game's mix bin list (DSMIXBINS in the platform layer's sound
   header, 8 bytes on the port's 32-bit build): a count and a pointer to
   that many pairs of a bin and a volume */
struct port_voice_bin_pair
{
	uint32_t bin;
	int32_t volume;
};
struct port_voice_bin_list
{
	uint32_t count;
	const struct port_voice_bin_pair *pairs;
};
static struct
{
	unsigned int count;
	struct port_voice_bin_pair pairs[PORT_VOICE_SPEAKER_BINS];
} port_voice_speaker_bins[PORT_VOICE_MAIL_EAR];

/* a frame of the scripted headset: its marker and a good check word */
static int port_voice_scripted(const unsigned char *frame)
{
	unsigned int port = frame[0] & 3, number = port_voice_get(frame + 1);
	return (frame[0] & ~3) == PORT_VOICE_MARKER && port_voice_get(frame + 5) == port_voice_check(port, number);
}

static void port_voice_speak(unsigned int talker, const unsigned char *frame)
{
	short samples[PORT_VOICE_CODEC_SAMPLES];
	if (talker >= PORT_VOICE_TALKERS)
		return;
	if (frame ? port_voice_scripted(frame) : !port_voice_speaker_started[talker])
		return;
	if (!port_voice_speaker_started[talker])
	{
		port_voice_speaker_started[talker] = 1;
		port_voice_decoder_start(&port_voice_speaker_decoders[talker]);
	}
	port_voice_decode(&port_voice_speaker_decoders[talker], frame, samples);
	sound_voice_feed(talker, (const int16_t *)samples, PORT_VOICE_CODEC_SAMPLES);
	port_voice_speaker_frames[talker]++;
}

void PORT_NET_CALL port_voice_speakers_route(unsigned int talker, const void *bins)
{
	if (talker < PORT_VOICE_MAIL_EAR)
	{
		const struct port_voice_bin_list *list = (const struct port_voice_bin_list *)bins;
		unsigned int i;
		port_voice_speaker_bins[talker].count = list && list->pairs ? list->count : 0;
		for (i = 0; i < port_voice_speaker_bins[talker].count && i < PORT_VOICE_SPEAKER_BINS; i++)
			port_voice_speaker_bins[talker].pairs[i] = list->pairs[i];
		sound_voice_route(talker, (const struct port_dsmixbins *)bins);
	}
}

void PORT_NET_CALL port_voice_speakers_enable(unsigned int talker, int on)
{
	if (talker < PORT_VOICE_MAIL_EAR)
	{
		port_voice_speaker_on[talker] = on != 0;
		sound_voice_enable(talker, on);
	}
}

unsigned int PORT_NET_CALL port_voice_speakers_fed(unsigned int talker)
{
	return talker < PORT_VOICE_TALKERS ? port_voice_speaker_frames[talker] : 0;
}

int PORT_NET_CALL port_voice_speakers_on(unsigned int talker)
{
	if (talker < PORT_VOICE_MAIL_EAR)
		return port_voice_speaker_on[talker];
	return talker < PORT_VOICE_TALKERS;
}

unsigned int PORT_NET_CALL port_voice_speakers_held(unsigned int talker)
{
	return talker < PORT_VOICE_TALKERS ? sound_voice_held(talker) : 0;
}

unsigned int PORT_NET_CALL port_voice_speakers_bins(unsigned int talker, unsigned int *bins, int *volumes)
{
	unsigned int i, count;
	if (talker >= PORT_VOICE_MAIL_EAR)
		return 0;
	count = port_voice_speaker_bins[talker].count;
	for (i = 0; i < count && i < PORT_VOICE_SPEAKER_BINS; i++)
	{
		if (bins)
			bins[i] = port_voice_speaker_bins[talker].pairs[i].bin;
		if (volumes)
			volumes[i] = port_voice_speaker_bins[talker].pairs[i].volume;
	}
	return count;
}

void PORT_NET_CALL port_voice_play(unsigned int talker, const unsigned char *frame)
{
	if (talker < PORT_VOICE_MAIL_EAR)
	{
		port_voice_hear(talker, frame);
		port_voice_speak(talker, frame);
	}
}

int PORT_NET_CALL port_voice_left(unsigned int talker)
{
	return port_voice_sounds && talker < PORT_VOICE_MAIL_EAR ? port_voice_sound_left(talker) : -1;
}

void PORT_NET_CALL port_voice_play_mail(int port, int speakers, const unsigned char *frame)
{
	if (port < 0 || port >= PORT_VOICE_PORTS)
		return;
	if (speakers)
	{
		port_voice_ears[PORT_VOICE_MAIL_EAR + port].speakers++;
		port_voice_speak((unsigned int)(PORT_VOICE_MAIL_EAR + port), frame);
	}
	port_voice_hear((unsigned int)(PORT_VOICE_MAIL_EAR + port), frame);
}

void PORT_NET_CALL port_voice_heard_anew(unsigned int talker)
{
	if (talker < PORT_VOICE_TALKERS)
		port_voice_ears_used[talker] = 0;
}

int PORT_NET_CALL port_voice_heard_from(unsigned int talker, struct port_voice_heard *heard)
{
	if (talker >= PORT_VOICE_TALKERS)
		return -1;
	*heard = port_voice_ears[talker];
	return 0;
}

static void port_net_read_settings(void)
{
	const char *text = getenv("PORT_ONLINE_ADDRESS");
	const char *base = getenv("PORT_ONLINE_PORT_BASE");
	port_net_base = PORT_NET_PORT_BASE_DEFAULT;
	if (base && *base)
	{
		char *end;
		unsigned long value = strtoul(base, &end, 10);
		if (!*end && value <= 0xffff)
			port_net_base = (unsigned int)value;
	}
	port_net_read_broadcast_settings();
	port_net_read_lag_settings();
	port_voice_read_settings();
	port_net_address_given = text && *text;
	port_net_address_found = 0;
	if (port_net_address_given)
	{
		unsigned char parsed[4];
		if (strcmp(text, "off") && port_net_host_ipv4(text, parsed) && (parsed[0] | parsed[1] | parsed[2] | parsed[3]))
		{
			memcpy(port_net_address_bytes, parsed, 4);
			port_net_address_found = 1;
		}
	}
	else
	{
		port_net_address_found = port_net_host_scan(port_net_address_bytes) == 0;
		clock_gettime(CLOCK_MONOTONIC, &port_net_scanned);
		port_net_address_missed = 0;
	}
	port_net_settings_read = 1;
}

/* the look at the interfaces, once a second (online_host.h): the address
   stays the port's while an interface holds it, and for a while longer,
   counted from the first look that misses it (a game that loads a map does
   not look for many seconds). An address that is given up leaves the port
   without one until the next look, so the game sees the link go down and
   stops its transport before it starts again with another one: the game
   asks for its own address only then (function_07a9b0 0x7a9b0) */
static void port_net_look(time_t now)
{
	unsigned char other[4];
	if (!port_net_address_found)
	{
		port_net_address_found = port_net_host_scan(port_net_address_bytes) == 0;
		port_net_address_missed = 0;
		return;
	}
	if (port_net_host_holds(port_net_address_bytes))
	{
		port_net_address_missed = 0;
		if (port_net_address_kept || port_net_host_scan(other) || !memcmp(other, port_net_address_bytes, 4))
			return;
	}
	else
	{
		if (!port_net_address_missed)
		{
			port_net_address_missed = 1;
			port_net_address_missed_time = now;
		}
		if (now - port_net_address_missed_time < (port_net_address_kept ? PORT_NET_ADDRESS_WAIT_KEPT :
			PORT_NET_ADDRESS_WAIT))
			return;
	}
	port_net_address_found = 0;
}

void PORT_NET_CALL port_net_keep(int on)
{
	port_net_address_kept = on;
}

int PORT_NET_CALL port_net_title(unsigned char *address, unsigned int *base)
{
	if (!port_net_settings_read)
		port_net_read_settings();
	else if (!port_net_address_given)
	{
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (now.tv_sec != port_net_scanned.tv_sec)
		{
			port_net_look(now.tv_sec);
			port_net_scanned = now;
		}
	}
	if (base)
		*base = port_net_base;
	if (address)
		memcpy(address, port_net_address_bytes, 4);
	if (!port_net_address_found)
	{
		if (address)
			memset(address, 0, 4);
		return -1;
	}
	return 0;
}

void PORT_NET_CALL port_net_reload(void)
{
	port_net_settings_read = 0;
}

/* PORT_ONLINE_ACCOUNTS (online_host.h): the index-th gamertag that reads
   whole, among the first PORT_ONLINE_ACCOUNTS_MAX */
int PORT_NET_CALL port_online_account(int index, char *name)
{
	const char *text = getenv("PORT_ONLINE_ACCOUNTS");
	int found = 0;
	if (!text || index < 0)
		return 0;
	while (*text && found < PORT_ONLINE_ACCOUNTS_MAX)
	{
		const char *end = strchr(text, ',');
		size_t length = end ? (size_t)(end - text) : strlen(text);
		size_t i;
		int whole = length >= 1 && length < PORT_ONLINE_GAMERTAG_ROOM;
		for (i = 0; whole && i < length; i++)
		{
			char c = text[i];
			whole = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ';
		}
		if (whole)
		{
			if (found == index)
			{
				if (name)
				{
					memcpy(name, text, length);
					name[length] = 0;
				}
				return 1;
			}
			found++;
		}
		if (!end)
			break;
		text = end + 1;
	}
	return 0;
}

int PORT_NET_CALL port_net_broadcast(unsigned char *address, unsigned int *bases, int room)
{
	unsigned char host[4];
	unsigned int base;
	int count = 0, i, j;
	if (port_net_title(host, &base))
		return -1;
	if (port_net_broadcast_given)
		memcpy(address, port_net_broadcast_bytes, 4);
	else if (host[0] == 127)
	{
		address[0] = 127;
		memset(address + 1, 0xff, 3);
	}
	else
	{
		/* the interfaces are looked at again for a new host address, and
		   at most once a second otherwise, as port_net_title does */
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (memcmp(host, port_net_interface_host, 4) || now.tv_sec != port_net_interface_looked.tv_sec)
		{
			port_net_host_broadcast_of(host, port_net_interface_broadcast);
			memcpy(port_net_interface_host, host, 4);
			port_net_interface_looked = now;
		}
		memcpy(address, port_net_interface_broadcast, 4);
	}
	if (room > 0)
		bases[count++] = base;
	for (i = 0; i < port_net_link_base_count && count < room; i++)
	{
		for (j = 0; j < count && bases[j] != port_net_link_bases[i]; j++)
			;
		if (j == count)
			bases[count++] = port_net_link_bases[i];
	}
	return count;
}

unsigned int PORT_NET_CALL port_net_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned int)now.tv_sec * 1000u + (unsigned int)(now.tv_nsec / 1000000);
}

/* ---- the online service trace (PORT_ONLINE_TRACE, online_host.h) ---- */

static int port_net_trace_state;          /* 0: not read yet, 1: off, 2: on */
static unsigned int port_net_trace_start;

#define PORT_NET_TRACE_DEPTH 4
#define PORT_NET_TRACE_SPAN 0x10000u   /* how far above a frame the next one may lie */

void PORT_NET_CALL port_net_trace(const char *name, const void *frame, unsigned long count)
{
	const unsigned char *link = (const unsigned char *)frame;
	char chain[PORT_NET_TRACE_DEPTH * 16 + 1];
	size_t used = 0;
	int depth;
	if (port_net_trace_state == 0)
	{
		const char *text = getenv("PORT_ONLINE_TRACE");
		port_net_trace_state = text && *text && strcmp(text, "0") != 0 ? 2 : 1;
		port_net_trace_start = port_net_milliseconds();
	}
	if (port_net_trace_state != 2 || (count > 16 && (count & (count - 1)) != 0))
		return;
	chain[0] = 0;
	/* each frame: the caller's frame pointer, then the return address */
	for (depth = 0; link && depth < PORT_NET_TRACE_DEPTH; depth++)
	{
		const unsigned char *next = *(const unsigned char *const *)link;
		const void *back = *(const void *const *)(link + sizeof(void *));
		used += (size_t)snprintf(chain + used, sizeof(chain) - used, "%s0x%08lx", depth ? " <- " : "",
			(unsigned long)(size_t)back);
		if (used >= sizeof(chain) || next <= link || (size_t)(next - link) >= PORT_NET_TRACE_SPAN)
			break;
		link = next;
	}
	fprintf(stderr, "port online: call %s from %s, call %lu, at %u ms\n", name ? name : "?",
		chain[0] ? chain : "?", count, port_net_milliseconds() - port_net_trace_start);
	fflush(stderr);
}

/* ---- the datagram trace (PORT_ONLINE_TRACE_PACKETS, online_host.h) ---- */

static int port_net_packets_state;        /* 0: not read yet, 1: off, 2: on */

/* how many of a datagram's first bytes the trace shows: 16, so a short
   message shows whole (a channel's close, 12 bytes, ends with its reason) */
#define PORT_NET_TRACE_BYTES 16

void PORT_NET_CALL port_net_trace_packet(int what, int s, const struct port_net_frame *frame,
	const void *buffer, int length, const struct port_net_address *peer, int result)
{
	static const char *const kinds[] = { "?", "plain", "secure", "qos-probe", "qos-reply" };
	static const char *const whats[] = { "send", "recv", "drop (no port header)", "drop (key not registered)",
		"drop (no room for the sender)", "drop (unknown kind)", "drop (nothing after the header)",
		"drop (not from its sender)", "not sent (no such peer)" };
	char kind[16], head[PORT_NET_TRACE_BYTES * 2 + 1], where[32], failed[24];
	const unsigned char *bytes = (const unsigned char *)buffer;
	int i, shown;
	if (port_net_packets_state == 0)
	{
		const char *text = getenv("PORT_ONLINE_TRACE_PACKETS");
		port_net_packets_state = text && *text && strcmp(text, "0") != 0 ? 2 : 1;
		if (port_net_trace_start == 0)
			port_net_trace_start = port_net_milliseconds();
	}
	if (port_net_packets_state != 2)
		return;
	if (frame && frame->kind >= 1 && frame->kind <= 4)
		snprintf(kind, sizeof(kind), "%s", kinds[frame->kind]);
	else
		snprintf(kind, sizeof(kind), "kind %d", frame ? frame->kind : -1);
	shown = length > PORT_NET_TRACE_BYTES ? PORT_NET_TRACE_BYTES : length;
	for (i = 0; i < shown && bytes; i++)
		snprintf(head + i * 2, sizeof(head) - (size_t)i * 2, "%02x", bytes[i]);
	head[bytes && shown > 0 ? shown * 2 : 0] = 0;
	if (peer && peer->family == PORT_NET_FAMILY_IPV4)
		snprintf(where, sizeof(where), "%u.%u.%u.%u:%u", peer->address[0], peer->address[1], peer->address[2],
			peer->address[3], (unsigned)peer->port[0] << 8 | peer->port[1]);
	else
		snprintf(where, sizeof(where), "%s:%u", peer ? "ipv6" : "?",
			peer ? ((unsigned)peer->port[0] << 8 | peer->port[1]) : 0u);
	failed[0] = 0;
	if (result < 0)
		snprintf(failed, sizeof(failed), " (failed, %d)", port_net_host_last_reason());
	fprintf(stderr, "port online: packet %s s=%d %s %d bytes%s %s %s [%s] at %u ms\n",
		what >= 0 && what <= PORT_NET_TRACE_NO_PEER ? whats[what] : "?", s, kind, length, failed,
		what == PORT_NET_TRACE_SEND || what == PORT_NET_TRACE_NO_PEER ? "to" : "from", where, head,
		port_net_milliseconds() - port_net_trace_start);
	fflush(stderr);
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_host_offline;

#endif
