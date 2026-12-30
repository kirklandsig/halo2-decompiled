/* port: the network calls Linux, the Mac and Android share. Start with
   port_net_host_send_frame and port_net_host_read_frame for datagrams,
   port_net_host_wait for socket readiness and port_net_posix_cards for
   the list of interfaces.

   The last section has the desktop answers, starting with port_net_socket.
   online_host_android.c gives the phone's answers. online_host_system.h
   describes what the shared code in online_host.c needs on each system. */

#if defined(PORT_ONLINE_NATIVE) && !defined(_WIN32)

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#ifdef __APPLE__
#include <net/if_dl.h> /* a card's hardware address */
#else
#include <netpacket/packet.h>
#endif
#include <poll.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

#include "online_host_posix.h"

/* ---- the last failure, per thread ---- */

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

/* records the reason for the host's error number and returns -1 */
int port_net_fail_with_errno(void)
{
	int detail = errno;
	if (detail == EAGAIN || detail == EWOULDBLOCK || detail == EINPROGRESS || detail == EALREADY || detail == EINTR)
		return port_net_record(PORT_NET_ERROR_WOULD_BLOCK, detail);
	if (detail == EHOSTUNREACH || detail == ENETUNREACH || port_net_source_lost(detail))
		return port_net_record(PORT_NET_ERROR_UNREACHABLE, detail);
	return port_net_record(PORT_NET_ERROR_OTHER, detail);
}

/* ---- addresses ---- */

union port_net_host_address
{
	struct sockaddr any;
	struct sockaddr_in ipv4;
	struct sockaddr_in6 ipv6;
	struct sockaddr_storage storage;
};

/* Converts address to the host's format in host and returns its size
   in bytes. Returns 0 for a null address or an unsupported family. */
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

int port_net_host_bind(int s, const struct port_net_address *address, int choosing)
{
	union port_net_host_address host;
	socklen_t length = port_net_to_host(address, &host);
	(void)choosing; /* a fresh socket already asks for the port to itself */
	if (!length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return bind(s, &host.any, length) ? port_net_fail_with_errno() : 0;
}

int PORT_NET_CALL port_net_send(int s, const void *buffer, int length)
{
	ssize_t sent;
	if (length < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	sent = send(s, buffer, (size_t)length, MSG_NOSIGNAL);
	return sent < 0 ? port_net_fail_with_errno() : (int)sent;
}

int PORT_NET_CALL port_net_receive(int s, void *buffer, int length)
{
	ssize_t read;
	if (length < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	read = recv(s, buffer, (size_t)length, 0);
	return read < 0 ? port_net_fail_with_errno() : (int)read;
}

/* Describe a datagram without copying its header or payload. Send uses
   the destination's length and receive offers room for any source. */
static void port_net_frame_message(struct msghdr *message, struct iovec parts[2],
	union port_net_host_address *host, socklen_t host_length,
	const struct port_net_frame *frame, const void *buffer, int length)
{
	parts[0].iov_base = (void *)frame;
	parts[0].iov_len = PORT_NET_FRAME_SIZE;
	parts[1].iov_base = (void *)buffer;
	parts[1].iov_len = (size_t)length;
	memset(message, 0, sizeof(*message));
	message->msg_name = &host->any;
	message->msg_namelen = host_length;
	message->msg_iov = parts;
	message->msg_iovlen = 2;
}

int port_net_send_payload(int s, const struct msghdr *message, int flags)
{
	ssize_t sent = sendmsg(s, message, MSG_NOSIGNAL | flags);
	if (sent < 0)
		return port_net_fail_with_errno();
	return sent < PORT_NET_FRAME_SIZE ? 0 : (int)(sent - PORT_NET_FRAME_SIZE);
}

int port_net_host_send_frame(int s, const struct port_net_frame *frame, const void *buffer,
	int length, const struct port_net_address *to)
{
	union port_net_host_address host;
	socklen_t host_length = port_net_to_host(to, &host);
	struct iovec parts[2];
	struct msghdr message;
	if (!host_length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	port_net_frame_message(&message, parts, &host, host_length, frame, buffer, length);
	return port_net_send_message(s, &message, to);
}

/* A flood from outside the phone's Wi-Fi must not hold the game thread.
   Desktops accept every sender, so they still read just once. */
enum { PORT_NET_REFUSALS_PER_READ = 64 };

int port_net_host_read_frame(int s, struct port_net_frame *frame, void *buffer,
	int length, struct port_net_address *from, int no_wait)
{
	union port_net_host_address host;
	struct iovec parts[2];
	struct msghdr message;
	ssize_t read;
	int refused = 0;
	for (;;)
	{
		memset(&host, 0, sizeof(host));
		port_net_frame_message(&message, parts, &host, sizeof(host), frame, buffer, length);
		read = recvmsg(s, &message, no_wait ? MSG_DONTWAIT : 0);
		if (read < 0)
			return port_net_fail_with_errno();
		if (port_net_accept_sender(&host.any))
			break;
		if (++refused == PORT_NET_REFUSALS_PER_READ)
			return port_net_record(PORT_NET_ERROR_WOULD_BLOCK, EAGAIN);
	}
	if (from && port_net_from_host(&host, from))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (read < PORT_NET_FRAME_SIZE)
	{
		memset(frame, 0, PORT_NET_FRAME_SIZE);
		return 0;
	}
	/* Without MSG_TRUNC, recvmsg counts only the bytes that fit in the two buffers. */
	return (int)(read - PORT_NET_FRAME_SIZE);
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
	return setsockopt(s, SOL_SOCKET, name, &value, sizeof(value)) ? port_net_fail_with_errno() : 0;
}

int PORT_NET_CALL port_net_get_option(int s, int option, int *value)
{
	int name = port_net_host_option(option);
	socklen_t length = sizeof(*value);
	if (name < 0 || !value)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	*value = 0;
	return getsockopt(s, SOL_SOCKET, name, value, &length) ? port_net_fail_with_errno() : 0;
}

int PORT_NET_CALL port_net_shutdown(int s)
{
	return shutdown(s, SHUT_RDWR) ? port_net_fail_with_errno() : 0;
}

int PORT_NET_CALL port_net_set_nonblocking(int s, int on)
{
	int flags = fcntl(s, F_GETFL, 0);
	if (flags < 0)
		return port_net_fail_with_errno();
	flags = on ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
	return fcntl(s, F_SETFL, flags) ? port_net_fail_with_errno() : 0;
}

int port_net_host_is_nonblocking(int s)
{
	/* a socket that cannot be asked is not waited on */
	int flags = fcntl(s, F_GETFL, 0);
	return flags < 0 || (flags & O_NONBLOCK) != 0;
}

/* ---- waiting ---- */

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
	start = milliseconds > 0 ? port_net_milliseconds() : 0;
	while ((result = poll(polls, (nfds_t)count, left)) < 0 && errno == EINTR)
	{
		if (milliseconds > 0)
		{
			unsigned int gone = port_net_milliseconds() - start;
			left = gone >= (unsigned int)milliseconds ? 0 : milliseconds - (int)gone;
		}
	}
	if (result < 0)
		return port_net_fail_with_errno();
	for (i = 0; i < count; i++)
	{
		short events = polls[i].revents;
		int pending = 0;
		socklen_t length = sizeof(pending);
		if (events & POLLNVAL)
			return port_net_record(PORT_NET_ERROR_OTHER, EBADF);
		/* Report a failed connection attempt as an error if requested.
		   The host can also mark the socket writable. Suppress that
		   result so the game does not take the failure for success.
		   Check read readiness separately. */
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

unsigned int port_net_host_process(void)
{
	return (unsigned int)getpid();
}

void port_net_host_pause(void)
{
	poll(NULL, 0, 1);
}

/* ---- the interfaces ---- */

/* an interface's IPv4 address when it is up and running and is not the
   loopback one, or NULL */
static const unsigned char *port_net_usable_address(const struct ifaddrs *entry)
{
	const unsigned int wanted = IFF_UP | IFF_RUNNING;
	if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
		(entry->ifa_flags & wanted) != wanted || (entry->ifa_flags & IFF_LOOPBACK))
		return NULL;
	return (const unsigned char *)&((const struct sockaddr_in *)entry->ifa_addr)->sin_addr;
}

/* Copy the four bytes of an interface mask, including any trailing zeros. */
#ifdef __APPLE__
static void port_net_copy_ipv4_mask(const struct sockaddr *mask, unsigned char *bytes)
{
	const struct sockaddr_in *ipv4 = (const struct sockaddr_in *)mask;
	/* macOS cuts a mask off after its last byte that is not 0, and the length says where */
	int mask_bytes = ipv4->sin_len - (int)offsetof(struct sockaddr_in, sin_addr);
	memset(bytes, 0, 4);
	if (mask_bytes > 0)
		memcpy(bytes, &ipv4->sin_addr, mask_bytes < 4 ? (size_t)mask_bytes : 4);
}
#else
static void port_net_copy_ipv4_mask(const struct sockaddr *mask, unsigned char *bytes)
{
	const struct sockaddr_in *ipv4 = (const struct sockaddr_in *)mask;
	memcpy(bytes, &ipv4->sin_addr, 4);
}
#endif

void port_net_copy_card(const struct ifaddrs *entry, const unsigned char *own, struct port_net_card *card)
{
	memset(card, 0, sizeof(*card));
	memcpy(card->address, own, 4);
	if (entry->ifa_netmask && entry->ifa_netmask->sa_family == AF_INET)
		port_net_copy_ipv4_mask(entry->ifa_netmask, card->mask);
	port_net_card_broadcast(card, (entry->ifa_flags & IFF_BROADCAST) != 0);
}

int port_net_posix_cards(struct port_net_card *cards, int room)
{
	struct ifaddrs *list, *entry;
	int count = 0;
	if (getifaddrs(&list))
		return -1;
	for (entry = list; entry && count < room; entry = entry->ifa_next)
	{
		const unsigned char *own = port_net_usable_address(entry);
		if (own && port_net_take_interface(entry, own, &cards[count]))
			count++;
	}
	freeifaddrs(list);
	return count;
}

/* ---- Linux and the Mac ---- */

#ifndef __ANDROID__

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
	s = socket(host_family, host_type | SOCK_CLOEXEC, 0);
	return s < 0 ? port_net_fail_with_errno() : s;
}

int port_net_host_close(int s)
{
	return close(s) ? port_net_fail_with_errno() : 0;
}

int PORT_NET_CALL port_net_connect(int s, const struct port_net_address *address)
{
	union port_net_host_address host;
	socklen_t length = port_net_to_host(address, &host);
	if (!length)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return connect(s, &host.any, length) ? port_net_fail_with_errno() : 0;
}

int port_net_source_lost(int detail)
{
	(void)detail;
	return 0;
}

int port_net_send_message(int s, struct msghdr *message, const struct port_net_address *to)
{
	(void)to;
	return port_net_send_payload(s, message, 0);
}

int port_net_accept_sender(const struct sockaddr *sender)
{
	(void)sender;
	return 1;
}

/* Finds the local IPv4 address the host uses to reach the address in to.
   Returns 0 with that address in from, or -1 on failure. Connecting a
   datagram socket lets the host choose the address without sending
   anything. */
int port_net_host_way_to(const unsigned char *to, unsigned char *from)
{
	struct sockaddr_in host;
	socklen_t length = sizeof(host);
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), result = -1;
	if (s < 0)
		return -1;
	memset(&host, 0, sizeof(host));
	host.sin_family = AF_INET;
	host.sin_port = htons(9);             /* any port does */
	memcpy(&host.sin_addr, to, 4);
	if (!connect(s, (const struct sockaddr *)&host, sizeof(host)) &&
		!getsockname(s, (struct sockaddr *)&host, &length) && host.sin_family == AF_INET)
	{
		memcpy(from, &host.sin_addr, 4);
		result = 0;
	}
	close(s);
	return result;
}

int port_net_take_interface(const struct ifaddrs *entry, const unsigned char *own, struct port_net_card *card)
{
	port_net_copy_card(entry, own, card);
	return 1;
}

int port_net_host_cards(struct port_net_card *cards, int room)
{
	return port_net_posix_cards(cards, room);
}

/* The six bytes of the hardware address in ENTRY, or NULL when it holds none. */
#ifdef __APPLE__
static const unsigned char *port_net_hardware_address(const struct ifaddrs *entry)
{
	const struct sockaddr_dl *hardware = (const struct sockaddr_dl *)entry->ifa_addr;
	if (!hardware || hardware->sdl_family != AF_LINK || hardware->sdl_alen != 6)
		return NULL;
	return (const unsigned char *)LLADDR(hardware);
}
#else
static const unsigned char *port_net_hardware_address(const struct ifaddrs *entry)
{
	const struct sockaddr_ll *hardware = (const struct sockaddr_ll *)entry->ifa_addr;
	if (!hardware || hardware->sll_family != AF_PACKET || hardware->sll_halen != 6)
		return NULL;
	return hardware->sll_addr;
}
#endif

int port_net_host_hardware(unsigned char *addresses, int room)
{
	struct ifaddrs *list, *entry, *other;
	int count = 0;
	if (getifaddrs(&list))
		return 0;
	/* the hardware address is in an entry of its own, with the card's name */
	for (entry = list; entry && count < room; entry = entry->ifa_next)
	{
		const unsigned char *hardware = port_net_hardware_address(entry);
		if (!hardware)
			continue;
		for (other = list; other; other = other->ifa_next)
		{
			if (port_net_usable_address(other) && !strcmp(other->ifa_name, entry->ifa_name))
				break;
		}
		if (other)
			memcpy(addresses + 6 * count++, hardware, 6);
	}
	freeifaddrs(list);
	return count;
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

#endif /* Linux and the Mac */

#else

/* an empty file is not valid C */
typedef int port_online_host_not_posix;

#endif
