/* port: writes the two traces for tests to the standard error.
   PORT_ONLINE_TRACE turns on the online service trace: the game's online
   service calls, each with the return addresses that led to it.
   PORT_ONLINE_TRACE_PACKETS turns on the datagram trace. It records sends
   and reads through port_net_send_frame and port_net_receive_frame, plus
   rejections in online_sockets.cpp. Drops in the simulated link do not
   appear. online_host.h has the form of their lines.
   Host code, shared by every host (online_host.c). */

#ifdef PORT_ONLINE_NATIVE

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "../runtime/host_settings.h"
#include "online_bytes.h"
#include "online_host.h"
#include "online_host_system.h"

/* ---- the online service trace ---- */

static pthread_once_t port_net_trace_once = PTHREAD_ONCE_INIT;
static int port_net_calls_traced, port_net_packets_traced;
static unsigned int port_net_trace_start;

static void port_net_trace_setup(void)
{
	port_net_calls_traced = port_setting_on("PORT_ONLINE_TRACE");
	port_net_packets_traced = port_setting_on("PORT_ONLINE_TRACE_PACKETS");
	port_net_trace_start = port_net_milliseconds();
}

#define PORT_NET_TRACE_DEPTH 4
#define PORT_NET_TRACE_ADDRESS_BYTES 16   /* allowance for one return address and its " <- " separator */
#define PORT_NET_TRACE_FIRST_CALLS 16     /* after these, trace only powers of two */
#define PORT_NET_TRACE_SPAN 0x10000u   /* how far above a frame the next one may lie */

void PORT_NET_CALL port_net_trace(const char *name, const void *frame, unsigned long count)
{
	const unsigned char *link = (const unsigned char *)frame;
	char chain[PORT_NET_TRACE_DEPTH * PORT_NET_TRACE_ADDRESS_BYTES + 1];
	size_t used = 0;
	int depth;
	pthread_once(&port_net_trace_once, port_net_trace_setup);
	if (!port_net_calls_traced || (count > PORT_NET_TRACE_FIRST_CALLS && (count & (count - 1)) != 0))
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

/* ---- the datagram trace ---- */

/* how many of a datagram's first bytes the trace shows: 16, so a short
   message shows whole (a channel's close, 12 bytes, ends with its reason) */
#define PORT_NET_TRACE_BYTES 16

void PORT_NET_CALL port_net_trace_packet(int event, int s, const struct port_net_frame *frame,
	const void *buffer, int length, const struct port_net_address *peer, int result)
{
	/* kinds is in the order of PORT_NET_FRAME_*, event_names in the order of
	   PORT_NET_TRACE_* (online_host.h) */
	static const char *const kinds[] = { "?", "plain", "secure", "qos-probe", "qos-reply", "hello", "close" };
	static const char *const event_names[] = { "send", "recv", "drop (no port header)", "drop (key not registered)",
		"drop (no room for the sender)", "drop (unknown kind)", "drop (nothing after the header)",
		"drop (not from its sender)", "not sent (no such peer)", "drop (for another machine)", "drop (came before)" };
	char kind[16], head[PORT_NET_TRACE_BYTES * 2 + 1], where[32], failed[24];
	const unsigned char *bytes = (const unsigned char *)buffer;
	int i, shown;
	pthread_once(&port_net_trace_once, port_net_trace_setup);
	if (!port_net_packets_traced)
		return;
	if (frame && frame->kind >= PORT_NET_FRAME_PLAIN && frame->kind < sizeof(kinds) / sizeof(kinds[0]))
		snprintf(kind, sizeof(kind), "%s", kinds[frame->kind]);
	else
		snprintf(kind, sizeof(kind), "kind %d", frame ? frame->kind : -1);
	shown = length > PORT_NET_TRACE_BYTES ? PORT_NET_TRACE_BYTES : length;
	for (i = 0; i < shown && bytes; i++)
		snprintf(head + i * 2, sizeof(head) - (size_t)i * 2, "%02x", bytes[i]);
	head[i * 2] = 0;
	if (peer && peer->family == PORT_NET_FAMILY_IPV4)
		snprintf(where, sizeof(where), "%u.%u.%u.%u:%u", peer->address[0], peer->address[1], peer->address[2],
			peer->address[3], port_read_be16(peer->port));
	else
		snprintf(where, sizeof(where), "%s:%u", peer ? "ipv6" : "?",
			peer ? port_read_be16(peer->port) : 0u);
	failed[0] = 0;
	if (result < 0)
		snprintf(failed, sizeof(failed), " (failed, %d)", port_net_host_last_reason());
	fprintf(stderr, "port online: packet %s s=%d %s %d bytes%s %s %s [%s] at %u ms seq=%u\n",
		event >= 0 && event <= PORT_NET_TRACE_DROP_AGAIN ? event_names[event] : "?", s, kind, length, failed,
		event == PORT_NET_TRACE_SEND || event == PORT_NET_TRACE_NO_PEER ? "to" : "from", where, head,
		port_net_milliseconds() - port_net_trace_start, frame ? port_read_le16(frame->sequence) : 0u);
	fflush(stderr);
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_host_trace_offline;

#endif
