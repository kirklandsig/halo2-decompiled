/* port: System Link on Android. Only with the app's switch on can the
   game open a socket, and then only for IPv4 datagrams. Other players
   must be on local Wi-Fi or the phone's own hotspot. Never ask for the
   default route, which can lead to mobile data. Close every socket at
   the end of the game, even when the app stays open.

   online_host_posix.c handles the socket calls the phone shares with
   Linux and the Mac. See online_host_system.h for the host's part. */

#if defined(PORT_ONLINE_NATIVE) && defined(__ANDROID__)

#define _GNU_SOURCE
#include <errno.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#include "online_host_posix.h"

/* ---- the app's switch ---- */

const char *port_net_host_address_setting(void)
{
	/* Follow the phone from one network to another. A fixed address
	   would bypass port_net_look when the network changes. */
	return port_setting_on("PORT_ONLINE_WIFI") ? NULL : "off";
}

const char *port_net_host_broadcast_setting(void)
{
	/* The desktop's list of explicit peers may point outside this Wi-Fi. */
	return NULL;
}

const unsigned char *port_net_host_broadcast_fallback(void)
{
	/* Without a local network there is nowhere to send a search. */
	return NULL;
}

/* ---- the game's sockets ---- */

/* Track up to PORT_NET_WAIT_MAX open sockets, as many as one wait can take.
   The app's own atexit (port_app_atexit) runs the cleanup after each game.
   Release the socket that reserves the port set (base plus 1003) and
   any sockets left open in a match so the next game can use them. */
static int port_net_open[PORT_NET_WAIT_MAX];
static int port_net_open_count;

static void port_net_close_all(void)
{
	while (port_net_open_count)
		close(port_net_open[--port_net_open_count]);
}

static int port_net_can_open(void)
{
	static int registered;
	if (!registered)
		registered = !atexit(port_net_close_all);
	return registered && port_net_open_count < PORT_NET_WAIT_MAX;
}

int PORT_NET_CALL port_net_socket(int family, int kind)
{
	int s;
	/* System Link uses only IPv4 datagrams. Check before even testing a port. */
	if (!port_setting_on("PORT_ONLINE_WIFI") || family != PORT_NET_FAMILY_IPV4 ||
		kind != PORT_NET_DATAGRAM || !port_net_can_open())
		return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
	s = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (s < 0)
		return port_net_fail_with_errno();
	port_net_open[port_net_open_count++] = s;
	return s;
}

int port_net_host_close(int s)
{
	int i;
	for (i = 0; i < port_net_open_count; i++)
	{
		if (port_net_open[i] == s)
		{
			port_net_open[i] = port_net_open[--port_net_open_count];
			return close(s) ? port_net_fail_with_errno() : 0;
		}
	}
	return port_net_record(PORT_NET_ERROR_OTHER, EBADF);
}

int PORT_NET_CALL port_net_connect(int s, const struct port_net_address *address)
{
	/* No connected sockets. All System Link sends go through the subnet check below. */
	(void)s;
	(void)address;
	return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
}

/* Return 1 if the send error means the source address or its interface
   is unavailable. Wi-Fi can disappear between checks by the worker,
   the thread in online_host_cards.c that lists network interfaces.
   Let port_send_to_peer treat that datagram as lost. */
int port_net_source_lost(int detail)
{
	return detail == EADDRNOTAVAIL || detail == ENODEV || detail == ENETDOWN;
}

/* ---- datagrams ---- */

/* Return the phone's card on the destination's subnet, loopback for
   127.0.0.1, or NULL if neither applies. Check even replies against
   the current cards. A remembered peer and the game's title address
   can still belong to the previous network. */
static const struct port_net_card *port_net_local_source(const unsigned char *destination)
{
	static const struct port_net_card loopback = { .address = { 127, 0, 0, 1 } };
	const struct port_net_card_list *list;
	int i;
	/* The game's two loopback endpoints talk to each other on this
	   phone. Never advertise loopback as a way for other players. */
	if (!memcmp(destination, loopback.address, 4))
		return &loopback;
	list = port_net_newest_cards();
	for (i = 0; i < list->count; i++)
	{
		const struct port_net_card *card = &list->cards[i];
		if (port_net_same_subnet(destination, card->address, card->mask))
			return card;
	}
	return NULL;
}

int port_net_send_message(int s, struct msghdr *message, const struct port_net_address *to)
{
	/* Keep the wildcard bind for incoming broadcasts. The source address
	   alone need not select Wi-Fi when mobile data is the default. */
	union
	{
		struct cmsghdr align;
		unsigned char bytes[CMSG_SPACE(sizeof(struct in_pktinfo))];
	} control = {.bytes = {0}};
	const struct port_net_card *source = port_net_local_source(to->address);
	if (!source || to->family != PORT_NET_FAMILY_IPV4)
		return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
	message->msg_control = control.bytes;
	message->msg_controllen = sizeof(control.bytes);
	struct cmsghdr *header = CMSG_FIRSTHDR(message);
	header->cmsg_level = IPPROTO_IP;
	header->cmsg_type = IP_PKTINFO;
	header->cmsg_len = CMSG_LEN(sizeof(struct in_pktinfo));
	struct in_pktinfo *info = (struct in_pktinfo *)CMSG_DATA(header);
	info->ipi_ifindex = source->interface_index;
	memcpy(&info->ipi_spec_dst, source->address, 4);
	return port_net_send_payload(s, message, MSG_DONTWAIT | MSG_DONTROUTE);
}

int port_net_accept_sender(const struct sockaddr *sender)
{
	const struct sockaddr_in *ipv4 = (const struct sockaddr_in *)sender;
	return sender->sa_family == AF_INET && port_net_local_source((const unsigned char *)&ipv4->sin_addr);
}

/* ---- the phone's networks ---- */

int port_net_host_way_to(const unsigned char *to, unsigned char *from)
{
	/* The default route can be mobile data, especially on a hotspot.
	   Never probe that route or count a tunnel as another local network. */
	(void)to;
	(void)from;
	return -1;
}

/* Return 1 for a Wi-Fi or hotspot name in the list below, alone or
   followed only by digits. Include bridged hotspots as in SystemLink.usable.
   port_net_take_interface checks the assigned address. */
static int port_net_wifi_interface(const char *name)
{
	static const char *const names[] = { "wlan", "swlan", "wifi", "ap", "softap", "br_ap" };
	static const char bridge[] = "ap_br_";
	size_t i;
	if (!name)
		return 0;
	if (!strncmp(name, bridge, strlen(bridge)))
		name += strlen(bridge);
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		size_t length = strlen(names[i]);
		if (!strncmp(name, names[i], length))
		{
			const char *number = name + length;
			return number[strspn(number, "0123456789")] == 0;
		}
	}
	return 0;
}

int port_net_take_interface(const struct ifaddrs *entry, const unsigned char *own, struct port_net_card *card)
{
	enum { loopback_network = 127, first_multicast_byte = 224 };
	if (!port_net_wifi_interface(entry->ifa_name) || (entry->ifa_flags & IFF_POINTOPOINT) ||
		!own[0] || own[0] == loopback_network || own[0] >= first_multicast_byte)
		return 0;
	port_net_copy_card(entry, own, card);
	if (port_net_is_zero(card->broadcast))
		return 0;
	card->interface_index = if_nametoindex(entry->ifa_name);
	return card->interface_index != 0;
}

int port_net_host_cards_on_game_thread(struct port_net_card *cards, int room)
{
	/* Only the worker may wait for Android, even on the first check
	   or if the worker could not start. */
	(void)cards;
	(void)room;
	return 0;
}

int port_net_host_cards(struct port_net_card *cards, int room)
{
	if (!port_setting_on("PORT_ONLINE_WIFI"))
		return 0;
	return port_net_posix_cards(cards, room);
}

int port_net_host_hardware(unsigned char *addresses, int room)
{
	/* Android 11 and later hide hardware addresses. Let the shared
	   code choose one random machine name for the life of this game. */
	(void)addresses;
	(void)room;
	return 0;
}

int PORT_NET_CALL port_net_random(void *buffer, unsigned int count)
{
	arc4random_buf(buffer, count);
	return 0;
}

#else

typedef int port_online_host_not_android;

#endif
