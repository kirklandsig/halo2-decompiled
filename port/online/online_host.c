/* port: the host side of the port's native networking (see online_host.h):
   the game's socket calls carried out on the host's POSIX sockets, plus the
   host's random source for keys. Host code, built for the host's own 32-bit
   ABI (build_test.py's RUNTIME_CC); online_native.cpp is its only caller.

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

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include "online_host.h"

/* ---- the last failure, per thread ---- */

static __thread int port_net_reason;
static __thread int port_net_detail;

static int port_net_record(int reason, int detail)
{
	port_net_reason = reason;
	port_net_detail = detail ? detail : EINVAL;
	return -1;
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

int PORT_NET_CALL port_net_last_reason(void) { return port_net_reason; }
int PORT_NET_CALL port_net_last_detail(void) { return port_net_detail; }
int PORT_NET_CALL port_net_fail(int reason) { return port_net_record(reason, EINVAL); }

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

int PORT_NET_CALL port_net_close(int s)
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

int PORT_NET_CALL port_net_send_to(int s, const void *buffer, int length, const struct port_net_address *to)
{
	union port_net_host_address host;
	socklen_t host_length = port_net_to_host(to, &host);
	ssize_t sent;
	if (!host_length || length < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	sent = sendto(s, buffer, (size_t)length, MSG_NOSIGNAL, &host.any, host_length);
	return sent < 0 ? port_net_failed() : (int)sent;
}

int PORT_NET_CALL port_net_receive_from(int s, void *buffer, int length, struct port_net_address *from)
{
	union port_net_host_address host;
	socklen_t host_length = sizeof(host);
	ssize_t read;
	if (length < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	memset(&host, 0, sizeof(host));
	read = recvfrom(s, buffer, (size_t)length, 0, &host.any, &host_length);
	if (read < 0)
		return port_net_failed();
	if (from && port_net_from_host(&host, from))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return (int)read;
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

/* ---- waiting ---- */

/* the most sockets one wait takes: three sets of 64 (xtl_net.h) */
#define PORT_NET_WAIT_MAX (3 * 64)

int PORT_NET_CALL port_net_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds)
{
	struct pollfd polls[PORT_NET_WAIT_MAX];
	int i, found = 0, result;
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
	do
		result = poll(polls, (nfds_t)count, milliseconds);
	while (result < 0 && errno == EINTR);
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

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_host_offline;

#endif
