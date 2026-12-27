/* Simulates a socket and a clock for qos_test.cpp. The real host code
   sends and receives the frame and body in separate buffers.
   Only packets addressed to the bound port come back. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include "../../online/online_host.h"

enum { packet_slots = 128, body_bytes = 1040, probe_port = 1002 };
/* first and end count packets read and queued. Only the array indices wrap. */
static unsigned now, first, end, bound;
static int refuse;
static struct packet
{
	struct sockaddr_in address;
	struct port_net_frame frame;
	unsigned char body[body_bytes];
	size_t length;
} packets[packet_slots];

void refuse_low_port(void) { refuse = 1; }
void port_test_sleep(int milliseconds) { now += milliseconds; }
int port_test_setenv(const char *key, const char *value) { return value ? setenv(key, value, 1) : unsetenv(key); }
int port_test_free_base(unsigned *base)
{
	*base = PORT_NET_PORT_BASE_DEFAULT;
	return 0;
}
unsigned __wrap_port_net_milliseconds(void) { return now; }
int __wrap_port_net_socket(int family, int kind) { return 42; }
int __wrap_port_net_set_nonblocking(int s, int on) { return 0; }
int __wrap_port_net_set_option(int s, int option, int value) { return 0; }
int __wrap_port_net_bind(int s, const struct port_net_address *address)
{
	unsigned port = address->port[0] * 256u + address->port[1];
	if (port == probe_port && refuse)
	{
		port_net_set_last(PORT_NET_ERROR_OTHER, EACCES);
		return -1;
	}
	bound = port;
	printf("bound %u\n", bound);
	return 0;
}
int __wrap_port_net_close(int s)
{
	bound = first = end = 0;
	return 0;
}
int __wrap_port_net_place(const unsigned char *address) { return PORT_NET_PLACE_OWN; }
int __wrap_port_net_random(void *bytes, unsigned count)
{
	static unsigned next;
	memset(bytes, ++next, count);
	return 0;
}

ssize_t __wrap_sendmsg(int s, const struct msghdr *message, int flags)
{
	struct packet *p = &packets[end % packet_slots];
	struct iovec *part = message->msg_iov;
	if (end - first >= packet_slots || message->msg_iovlen != 2 || part[0].iov_len != sizeof(p->frame) ||
		part[1].iov_len > sizeof(p->body) || message->msg_namelen != sizeof(p->address))
		abort();
	memcpy(&p->address, message->msg_name, sizeof(p->address));
	memcpy(&p->frame, part[0].iov_base, sizeof(p->frame));
	p->length = part[1].iov_len;
	memcpy(p->body, part[1].iov_base, p->length);
	if (ntohs(p->address.sin_port) == bound)
		end++;
	return sizeof(p->frame) + p->length;
}

ssize_t __wrap_recvmsg(int s, struct msghdr *message, int flags)
{
	struct packet *p;
	struct iovec *part = message->msg_iov;
	if (first == end)
	{
		errno = EAGAIN;
		return -1;
	}
	p = &packets[first++ % packet_slots];
	if (message->msg_iovlen != 2 || part[0].iov_len != sizeof(p->frame) ||
		part[1].iov_len < p->length || message->msg_namelen < sizeof(p->address))
		abort();
	memcpy(message->msg_name, &p->address, sizeof(p->address));
	memcpy(part[0].iov_base, &p->frame, sizeof(p->frame));
	memcpy(part[1].iov_base, p->body, p->length);
	return sizeof(p->frame) + p->length;
}
