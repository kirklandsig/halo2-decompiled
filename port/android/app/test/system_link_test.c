/* Test Android System Link's socket restrictions, packet delivery and
   response to a change or loss of Wi-Fi. Start at main.
   The card worker in online_host_cards.c is the thread that asks Android
   for network interfaces. Run sh port/android/app/test/run.sh on Linux
   to test the host and worker with stand-ins for sockets, interfaces,
   the exit hook and the clock. */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
/* Include the phone's part to test its interface name check directly. */
#include "../../../online/online_host_android.c"

static int opened, closed, lookups, lost_source;
static unsigned sent;
static pthread_t game_thread;
static void (*finish)(void);
static time_t seconds;

int port_host_fault_stack(void) { return 0; }
void port_voice_read_settings(void) {}

int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
	assert(clock == CLOCK_MONOTONIC);
	*now = (struct timespec){.tv_sec = seconds};
	return 0;
}

int __wrap_atexit(void (*call)(void))
{
	assert(!finish);
	finish = call;
	return 0;
}

int __wrap_socket(int family, int kind, int protocol)
{
	opened++;
	assert(family == AF_INET && kind == (SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK) && !protocol);
	return 100 + opened;
}

int __wrap_close(int s)
{
	assert(s > 100 && s <= 100 + opened);
	closed++;
	return 0;
}

int __wrap_bind(int s, const struct sockaddr *address, socklen_t size)
{
	assert(s > 100 && address->sa_family == AF_INET && size == sizeof(struct sockaddr_in));
	return 0;
}

static const unsigned char loopback[] = {127, 0, 0, 1};
static const unsigned char station[] = {192, 0, 2, 68}, hotspot[] = {198, 51, 100, 1};
static const unsigned char station_all[] = {192, 0, 2, 127}, hotspot_all[] = {198, 51, 100, 255};

/* The interface can disappear after getifaddrs returns. */
unsigned __wrap_if_nametoindex(const char *name)
{
	assert(!pthread_equal(pthread_self(), game_thread));
	if (!strcmp(name, "wlan0"))
		return 7;
	if (!strcmp(name, "ap_br_wlan2"))
		return 23;
	return 0;
}

/* With lost_source set, expect the same source and interface on retry. */
ssize_t __wrap_sendmsg(int s, const struct msghdr *message, int flags)
{
	static const struct { const unsigned char *source; int index; } expected[] = {
		{ station, 7 }, { station, 7 }, { loopback, 0 }, { hotspot, 23 },
		{ hotspot, 23 }, { station, 7 }
	};
	const struct cmsghdr *header = CMSG_FIRSTHDR(message);
	assert(s > 100 && (flags & MSG_DONTROUTE) && (flags & MSG_DONTWAIT));
	assert(header && header->cmsg_level == IPPROTO_IP && header->cmsg_type == IP_PKTINFO);
	const struct in_pktinfo *info = (const struct in_pktinfo *)CMSG_DATA(header);
	assert(sent < sizeof(expected) / sizeof(expected[0]));
	assert(!memcmp(&info->ipi_spec_dst, expected[sent].source, 4));
	assert(info->ipi_ifindex == expected[sent].index);
	if (lost_source)
	{
		errno = EADDRNOTAVAIL;
		return -1;
	}
	sent++;
	return PORT_NET_FRAME_SIZE + 1;
}

/* The hotspot is outside the current Wi-Fi. Queue its datagrams first,
   followed by one from a player on Wi-Fi or an empty socket. */
static const unsigned char player[] = {192, 0, 2, 70};
static int outside, player_waiting, reads;

ssize_t __wrap_recvmsg(int s, struct msghdr *message, int flags)
{
	struct sockaddr_in *from = message->msg_name;
	assert(s > 100 && (flags & MSG_DONTWAIT));
	assert(message->msg_namelen >= sizeof(*from));
	reads++;
	if (!outside && !player_waiting)
	{
		errno = EAGAIN;
		return -1;
	}
	from->sin_family = AF_INET;
	message->msg_namelen = sizeof(*from);
	memcpy(&from->sin_addr, outside ? hotspot : player, 4);
	*(char *)message->msg_iov[1].iov_base = outside ? 'x' : 'p';
	if (outside)
		outside--;
	else
		player_waiting = 0;
	return PORT_NET_FRAME_SIZE + 1;
}

/* Check that one read can deliver a packet after 63 refusals.
   After 64 refusals it must leave the next datagram for a later read. */
static void check_receive(int socket)
{
	struct port_net_address from;
	struct port_net_frame frame;
	char byte;
	outside = 63;
	player_waiting = 1;
	assert(port_net_host_read_frame(socket, &frame, &byte, 1, &from, 1) == 1);
	assert(reads == 64 && byte == 'p' && !memcmp(from.address, player, 4));
	puts("PASS a Wi-Fi datagram reaches the game after 63 refused datagrams");

	reads = 0;
	outside = 64;
	player_waiting = 1;
	assert(port_net_host_read_frame(socket, &frame, &byte, 1, &from, 1) < 0);
	assert(reads == 64 && port_net_last_reason() == PORT_NET_ERROR_WOULD_BLOCK && port_net_last_detail() == EAGAIN);
	assert(port_net_host_read_frame(socket, &frame, &byte, 1, &from, 1) == 1);
	assert(reads == 65 && byte == 'p' && !memcmp(from.address, player, 4));
	puts("PASS a flood stops the read after 64 refusals and leaves the next datagram queued");

	reads = 0;
	outside = 1;
	assert(port_net_host_read_frame(socket, &frame, &byte, 1, &from, 1) < 0);
	assert(reads == 2 && port_net_last_reason() == PORT_NET_ERROR_WOULD_BLOCK);
}

/* The game changes these only between answers from the card worker. */
static struct ifaddrs *interfaces;
static struct ifaddrs entries[16];
static struct sockaddr_in addresses[16], masks[16];
static int used;

static void add_interface(char *name, const unsigned char *ip, unsigned prefix, unsigned flags)
{
	int i = used++;
	assert(i < 16);
	addresses[i].sin_family = masks[i].sin_family = AF_INET;
	memcpy(&addresses[i].sin_addr, ip, 4);
	masks[i].sin_addr.s_addr = htonl(~0u << (32 - prefix));
	entries[i] = (struct ifaddrs){.ifa_name = name, .ifa_next = interfaces, .ifa_flags = flags,
		.ifa_addr = (struct sockaddr *)&addresses[i], .ifa_netmask = (struct sockaddr *)&masks[i]};
	interfaces = &entries[i];
}

int __wrap_getifaddrs(struct ifaddrs **list)
{
	lookups++;
	*list = interfaces;
	return 0;
}

/* how often the card worker was done with the interfaces */
static int lists_read, hold_answer;

void __wrap_freeifaddrs(struct ifaddrs *list)
{
	assert(list == interfaces);
	__atomic_add_fetch(&lists_read, 1, __ATOMIC_RELEASE);
	while (__atomic_load_n(&hold_answer, __ATOMIC_ACQUIRE))
		usleep(100);
}

/* Advance the clock, let the real worker read the interfaces and take its
   answer with this many cards. A higher check number alone does not show an
   answer: the old list counts as a new look while the worker is busy. */
static void advance(int elapsed, int cards)
{
	enum { poll_us = 1000, wait_limit_us = 2 * 1000000 };
	const int before = __atomic_load_n(&lists_read, __ATOMIC_ACQUIRE);
	unsigned int busy = 0;
	__atomic_store_n(&hold_answer, 1, __ATOMIC_RELEASE);
	seconds += elapsed;
	port_net_newest_cards();
	for (int tries = 0; tries < wait_limit_us / poll_us; tries++)
	{
		if (__atomic_load_n(&lists_read, __ATOMIC_ACQUIRE) != before)
		{
			/* Take the old look while publication is impossible. With the
			   clock stopped, only the answer can advance the number again. */
			const struct port_net_card_list *list = port_net_newest_cards();
			if (__atomic_load_n(&hold_answer, __ATOMIC_RELAXED))
			{
				busy = list->check_number;
				__atomic_store_n(&hold_answer, 0, __ATOMIC_RELEASE);
			}
			else if (list->check_number != busy && list->count == cards)
				return;
		}
		usleep(poll_us);
	}
	assert(0 && "card worker did not answer");
}

/* Check that this value of PORT_ONLINE_WIFI allows no socket opens
   or interface lookups. NULL leaves the setting unset. */
static void offline(const char *setting)
{
	unsigned char own[4];
	struct port_net_way way;
	if (setting)
		setenv("PORT_ONLINE_WIFI", setting, 1);
	else
		unsetenv("PORT_ONLINE_WIFI");
	port_net_reload();
	assert(port_net_link() < 0 && port_net_title(own, NULL) < 0 && port_net_broadcast(&way, 1) < 0);
	assert(port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM) < 0);
	assert(port_net_socket(PORT_NET_FAMILY_IPV6, PORT_NET_STREAM) < 0);
	assert(port_net_host_way_out(own) < 0 && port_net_host_cards(NULL, 0) == 0);
	assert(!opened && !lookups && !finish);
}

static int send_one(int socket, const unsigned char *ip)
{
	struct port_net_address to = {.family = PORT_NET_FAMILY_IPV4};
	struct port_net_frame frame = {0};
	memcpy(to.address, ip, 4);
	return port_net_send_frame(socket, &frame, "x", 1, &to);
}

/* Play both roles on one thread, worker first. The answer must depend
   on who asks, even if the game has never asked before. */
static void check_card_requests(void)
{
	struct port_net_card_list list;
	static const struct { const char *name; int usable; } cases[] = {
		{ "wifi", 1 }, { "softap12", 1 }, { "br_ap0", 1 },
		{ "wlan0a", 0 }, { "apn0", 0 }, { "ap_br_", 0 }, { "ap_br_tun0", 0 },
		{ "ap_br_wlan2-p2p", 0 }, { "ap_br_ap_br_wlan1", 0 }
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
		assert(port_net_wifi_interface(cases[i].name) == cases[i].usable);
	assert(port_net_host_cards(list.cards, PORT_NET_CARDS_MAX) == 0 && lookups == 1);
	port_net_ask_for_cards(&list);
	assert(list.count == 0 && lookups == 1);
	lookups = 0;
	puts("PASS only the worker asks Android for interfaces, even when it asks first");
}

static int check_socket_restrictions(void)
{
	setenv("PORT_ONLINE_ADDRESS", "203.0.113.7", 1);
	setenv("PORT_ONLINE_BROADCAST", "203.0.113.8", 1);
	unsetenv("PORT_ONLINE_PORT_BASE");
	unsetenv("PORT_ONLINE_LINK_BASES");
	offline(NULL);
	offline("0");
	offline("yes");
	puts("PASS no sockets or interface queries without an explicit System Link opt-in");

	setenv("PORT_ONLINE_WIFI", "1", 1);
	check_card_requests();
	port_net_reload();
	/* The remaining socket reserves the game's ports by holding the base plus 1003. */
	assert(port_net_link() < 0 && !lookups && opened == closed + 1);
	int socket = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	assert(socket >= 0 && port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_STREAM) < 0);
	assert(port_net_socket(PORT_NET_FAMILY_IPV6, PORT_NET_DATAGRAM) < 0);
	assert(port_net_connect(socket, NULL) < 0 && port_net_last_reason() == PORT_NET_ERROR_UNREACHABLE);
	return socket;
}

static const unsigned up = IFF_UP | IFF_RUNNING | IFF_BROADCAST;

static void check_wifi(int socket, unsigned char name[PORT_NET_NAME])
{
	struct port_net_way ways[4];
	unsigned char own[4], others[PORT_NET_OTHERS * 4];
	add_interface("wlan0", station, 26, up);
	add_interface("rmnet_data0", hotspot, 24, up);
	add_interface("tun0", hotspot, 24, up);
	add_interface("apn0", hotspot, 24, up);
	add_interface("wlan1", hotspot, 24, IFF_BROADCAST);
	add_interface("wlan2", hotspot, 24, up | IFF_LOOPBACK);
	add_interface("wlan3", hotspot, 24, up | IFF_POINTOPOINT);
	add_interface("ap0", hotspot, 31, up);
	add_interface("swlan0", hotspot, 32, up);
	advance(1, 1);
	assert(!port_net_title(own, NULL) && !memcmp(own, station, 4));
	assert(!port_net_own(name, others) && port_net_is_zero(others));
	assert(port_net_broadcast(ways, 4) == 1 && !memcmp(ways[0].address, station_all, 4));
	check_receive(socket);
	assert(send_one(socket, player) == 1);
	/* A network can go away after the last card check but before sendmsg. */
	lost_source = 1;
	assert(send_one(socket, station_all) < 0 && port_net_last_reason() == PORT_NET_ERROR_UNREACHABLE);
	lost_source = 0;
	assert(send_one(socket, station_all) == 1 && send_one(socket, hotspot) < 0 && sent == 2);
	puts("PASS only Wi-Fi, with the system's /26 broadcast and no distant peers");
}

static void check_hotspot_switch(int socket, const unsigned char name[PORT_NET_NAME])
{
	struct port_net_way ways[4];
	unsigned char own[4], again[PORT_NET_NAME], others[PORT_NET_OTHERS * 4];
	port_net_keep(1);
	interfaces = NULL;
	add_interface("wlan4", station, 26, up);
	advance(1, 0);
	assert(!port_net_link() && !port_net_broadcast(ways, 4));
	assert(send_one(socket, station_all) < 0);
	assert(send_one(socket, loopback) == 1);
	add_interface("ap_br_wlan2", hotspot, 24, up);
	advance(3, 1);
	assert(!port_net_title(own, NULL) && !memcmp(own, station, 4));
	assert(port_net_broadcast(ways, 4) == 1 && !memcmp(ways[0].address, hotspot_all, 4));
	assert(send_one(socket, station_all) < 0 && send_one(socket, hotspot_all) == 1 && sent == 4);
	assert(!port_net_own(again, others) && !memcmp(name, again, sizeof(again)));
	port_net_keep(0);
	advance(1, 1);
	assert(!port_net_link());
	advance(PORT_NET_ADDRESS_WAIT, 1);
	assert(port_net_link() < 0);
	port_net_reload();
	assert(!port_net_title(own, NULL) && !memcmp(own, hotspot, 4));
	puts("PASS the match keeps its name across a short loss and the menu takes the hotspot address");

	add_interface("wlan0", station, 26, up);
	advance(1, 2);
	assert(send_one(socket, hotspot_all) == 1 && send_one(socket, player) == 1);
	puts("PASS with Wi-Fi and the hotspot both up, each send selects its own interface");
}

static void check_long_loss_and_shutdown(void)
{
	port_net_keep(1);
	interfaces = NULL;
	advance(1, 0);
	assert(!port_net_link());
	advance(PORT_NET_ADDRESS_WAIT_KEPT, 0);
	assert(port_net_link() < 0);
	assert(opened == closed + 2);
	finish();
	assert(opened == closed);
	puts("PASS a long loss drops the link and game exit releases all ports");
}

int main(void)
{
	unsigned char name[PORT_NET_NAME];
	game_thread = pthread_self();
	int socket = check_socket_restrictions();
	check_wifi(socket, name);
	check_hotspot_switch(socket, name);
	check_long_loss_and_shutdown();
	return 0;
}
