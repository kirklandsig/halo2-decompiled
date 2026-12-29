/* port/runtime/windows/pc_check_network.c checks whether this PC can play system link games.
   Start with part_network at the end. It checks the network address, firewall rules,
   game ports and packets sent within this PC.
   The first sections supply functions the Windows socket code needs and simulate
   network failures for the tests. */

#include "pc_check.h"
#include "../../online/online_host.h"
#include "../../online/online_host_system.h"

/* ---- what the game's network code needs here ----

   The check links the port's own socket calls for Windows (online_host_windows.c). They call a few functions of
   online_host.c, which would bring the voice's files along: these stand in their place. */

/* Records the last network error and returns failure. */
int port_net_record(int reason, int detail)
{
	port_net_host_set_last(reason, detail ? detail : port_net_host_invalid());
	return -1;
}

int PORT_NET_CALL port_net_fail(int reason) { return port_net_record(reason, 0); }
int PORT_NET_CALL port_net_bind(int s, const struct port_net_address *address) { return port_net_host_bind(s, address, 0); }

/* Calculates the card's broadcast address as online_host_cards.c does.
   Writes zeros if the card cannot broadcast, the mask is missing or the
   network has room for only one or two addresses. */
void port_net_card_broadcast(struct port_net_card *card, int broadcasts)
{
	int k;
	if (port_net_is_zero(card->mask) || card->mask[3] >= 254)
		broadcasts = 0;
	for (k = 0; k < 4; k++)
		card->broadcast[k] = broadcasts ? (unsigned char)(card->address[k] | ~card->mask[k]) : 0;
}

/* asks Windows for the network cards and gives the best one's address, by the game's own rule
   (port_net_interface_worth): 0, or -1 with no card */
static int best_card_address(unsigned char *address)
{
	struct port_net_card cards[PORT_NET_CARDS_MAX];
	unsigned char way_out[4];
	int i, worth, best = 0, count = port_net_host_cards(cards, PORT_NET_CARDS_MAX);
	int has_way_out = count > 0 && !port_net_host_way_out(way_out);
	for (i = 0; i < count; i++)
	{
		worth = port_net_interface_worth(cards[i].address, !port_net_is_zero(cards[i].broadcast),
			has_way_out && !memcmp(cards[i].address, way_out, 4));
		if (worth > best)
		{
			best = worth;
			memcpy(address, cards[i].address, 4);
		}
	}
	return best ? 0 : -1;
}

/* ---- the test's PCs ----

   The test's setting PORT_PC_CHECK_NETWORK chooses one of four: "none" is on no network and "refused" gets no socket
   (part_network puts the two functions below in place), "two" is on two networks, and the way out of "tunnel" is a
   tunnel (networks makes up the list of cards for these). */

#define LIST_NETWORKS 0x4004747f /* the socket library's question for the PC's networks */

typedef int (__stdcall *control_call)(uintptr_t socket, unsigned long code, void *in, unsigned long in_size, void *out,
	unsigned long out_size, unsigned long *returned, void *later, void *routine);
static control_call real_control;

/* Simulates a PC with no network for the test by giving an empty list of networks. */
static int __stdcall no_networks(uintptr_t socket, unsigned long code, void *in, unsigned long in_size, void *out,
	unsigned long out_size, unsigned long *returned, void *later, void *routine)
{
	if (code == LIST_NETWORKS)
	{
		*returned = 0;
		return 0;
	}
	return real_control(socket, code, in, in_size, out, out_size, returned, later, routine);
}

/* Simulates a PC where every request for a socket fails.
   Returns the Windows value for an invalid socket. */
static uintptr_t __stdcall no_socket(int family, int type, int protocol)
{
	(void)family;
	(void)type;
	(void)protocol;
	return ~(uintptr_t)0;
}

/* ---- the game's ports ---- */

/* The game adds its port base to each of the seven port numbers from
   FIRST_PORT through LAST_PORT (online_host.c). */
#define FIRST_PORT 1000
#define LAST_PORT 1006

/* the address for this PC alone */
static void loopback(struct port_net_address *address, unsigned int port)
{
	memset(address, 0, sizeof(*address));
	address->family = PORT_NET_FAMILY_IPV4;
	address->port[0] = (unsigned char)(port >> 8);
	address->port[1] = (unsigned char)port;
	address->address[0] = 127;
	address->address[3] = 1;
}

/* Counts ports from FIRST through LAST that Windows lists as in use or that
   a test socket cannot bind. The list covers all addresses on this PC and
   reading it opens nothing.
   For an unlisted port, tries to bind on the loopback address because using
   the game's own address would prompt the firewall to ask the user.
   If no test socket can be opened, the unlisted port does not count. */
static int ports_held(unsigned int first, unsigned int last)
{
	static unsigned long table[16384]; /* how many, then an address and a port for each */
	void *library = dlopen("iphlpapi.dll", RTLD_NOW);
	unsigned long (__stdcall *table_of)(void *, unsigned long *, int) = NULL, size = sizeof(table), i;
	unsigned int port;
	int held = 0;
	if (library)
		*(void **)&table_of = dlsym(library, "GetUdpTable");
	if (!table_of || table_of(table, &size, 0) != 0)
		table[0] = 0;
	for (port = first; port <= last; port++)
	{
		struct port_net_address address;
		int s, taken = 0;
		for (i = 0; i < table[0] && !taken; i++)
		{
			unsigned long listed = table[2 + i * 2]; /* the port's high byte comes first */
			taken = ((listed & 0xff) << 8 | (listed >> 8 & 0xff)) == port;
		}
		loopback(&address, port);
		if (!taken && (s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM)) >= 0)
		{
			taken = port_net_bind(s, &address) != 0;
			port_net_host_close(s);
		}
		held += taken;
	}
	return held;
}

/* ---- the networks this PC is on ---- */

/* a network of this PC, as the system lists them */
struct port_adapter
{
	struct port_adapter *next;
	unsigned long unused;
	char name[260], words[132]; /* the words are the card's name for people */
	unsigned long key_size;
	unsigned char key[8];
	unsigned long index, kind, automatic;
	void *now;
	void *more_addresses;
	char address[16], mask[16];
	unsigned long context;
	unsigned char rest[640 - 468]; /* gateways and leases: the system's record has 640 bytes */
};

/* the kinds of network that a tunnel may be listed as */
enum { NETWORK_DIALLED = 23, NETWORK_VIRTUAL = 53, NETWORK_TUNNEL = 131 };

/* Counts network cards whose first address is present and differs from 0.0.0.0.
   Checks whether the card whose first address matches this one looks like a tunnel
   (a provider's or an office's private way through the net). */
static int networks(const unsigned char *own, int *tunnel)
{
	static struct port_adapter list[32];
	static const char *const tunnels[] = {"TAP-", "VPN", "WireGuard", "Wintun", "Tunnel"};
	const char *fault = port_setting("PORT_PC_CHECK_NETWORK");
	void *library = dlopen("iphlpapi.dll", RTLD_NOW);
	unsigned long (__stdcall *list_of)(struct port_adapter *, unsigned long *) = NULL, size = sizeof(list);
	struct port_adapter *at;
	char text[16];
	int count = 0;
	size_t i;
	*tunnel = 0;
	snprintf(text, sizeof(text), "%u.%u.%u.%u", own[0], own[1], own[2], own[3]);
	if (fault && (!strcmp(fault, "two") || !strcmp(fault, "tunnel")))
	{
		/* the test's PC */
		memset(list, 0, sizeof(list));
		list[0].next = &list[1];
		snprintf(list[0].address, 16, "%s", text);
		snprintf(list[0].words, sizeof(list[0].words), !strcmp(fault, "two") ? "A network card" : "Somebody's VPN card");
		snprintf(list[1].address, 16, "203.0.113.56");
	}
	else
	{
		if (library)
			*(void **)&list_of = dlsym(library, "GetAdaptersInfo");
		if (!list_of || list_of(list, &size) != 0)
			return 0;
	}
	for (at = list; at; at = at->next)
	{
		if (!at->address[0] || !strcmp(at->address, "0.0.0.0"))
			continue;
		count++;
		if (strcmp(at->address, text))
			continue;
		*tunnel = at->kind == NETWORK_TUNNEL || at->kind == NETWORK_DIALLED || at->kind == NETWORK_VIRTUAL;
		for (i = 0; i < sizeof(tunnels) / sizeof(tunnels[0]); i++)
			*tunnel |= holds(at->words, tunnels[i]);
	}
	return count;
}

/* ---- the firewall ---- */

#define MOST_RULES 20000 /* a PC has some hundreds */

/* whether a rule counts on private networks: it names them, or no kind of network at all */
static int is_for_private(const char *rule)
{
	return strstr(rule, "|Profile=Private|") || !strstr(rule, "|Profile=");
}

/* Reports whether Windows's firewall lets other PCs reach the game's program,
   by its rules for what comes in to that program. After a "no" to the
   firewall's question there is one that refuses, and it does not ask again.
   A "yes" for private networks alone leaves two: one that allows there, and
   one that refuses on public networks, which is as it should be */
static void look_at_firewall(void)
{
	static const char *const key = "SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\FirewallRules";
	static char rule[SETTING_ROOM * 2];
	char image[PATH_ROOM + 300], word[PATH_ROOM + 310];
	port_wide wide[PATH_ROOM + 300];
	unsigned long i, rules = 0;
	int allowed = 0, allowed_private = 0, refused = 0, refused_private = 0;
	if (find_image(image, sizeof(image)) <= 0 || !MultiByteToWideChar(0, 0, image, -1, wide, PATH_ROOM + 300))
		return;
	/* with its letters as the rules' text has them (value_text) */
	narrow(image, sizeof(image), wide);
	snprintf(word, sizeof(word), "|App=%s|", image);
	for (i = 0; i < MOST_RULES && setting_at(1, key, NULL, i, rule, sizeof(rule)); i++)
	{
		rules++;
		if (!holds(rule, word) || !strstr(rule, "|Active=TRUE|") || !strstr(rule, "|Dir=In|"))
			continue;
		if (strstr(rule, "|Action=Allow|"))
		{
			allowed = 1;
			allowed_private |= is_for_private(rule);
		}
		if (strstr(rule, "|Action=Block|"))
		{
			refused = 1;
			refused_private |= is_for_private(rule);
		}
	}
	if (refused_private || (refused && !allowed_private))
		result(FAILED, "Windows's firewall keeps other PCs and consoles from the game, as after a \"no\" to its question, and does not "
			"ask again. In the firewall's settings, allow the game's program on private networks.");
	else if (refused)
		result(PASSED, "Windows's firewall lets the game's program take part in network games on private networks.");
	else if (allowed)
		result(PASSED, "Windows's firewall lets the game's program take part in network games.");
	else if (rules)
		result(TO_KNOW, "Windows's firewall has no rule for the game's program yet. It asks when you start the game for the first "
			"time: allow private networks there.");
}

/* ---- packets from this PC to itself ---- */

/* The loopback ports that look_at_packets tries. The socket that stays gets the first free one from FIRST_TEST_PORT through
   LAST_STAYS_PORT. The search for the one that leaves continues just past that port, through LAST_LEAVES_PORT. */
enum { FIRST_TEST_PORT = 41000, LAST_STAYS_PORT = 41099, LAST_LEAVES_PORT = 41199 };

/* Try successive loopback ports. Return zero on success and leave address at the last
   port tried even on failure. The next search starts one port later. */
static int bind_loopback_port(int socket, unsigned int *next, unsigned int last, struct port_net_address *address)
{
	int bind_status = -1;
	while (*next <= last && bind_status != 0)
	{
		loopback(address, *next);
		bind_status = port_net_bind(socket, address);
		++*next;
	}
	return bind_status;
}

/* Check that a second copy cannot take the first copy's port, then close its socket. */
static void check_competing_bind(int second, const struct port_net_address *here)
{
	if (port_net_bind(second, here) == 0)
		result(FAILED, "Two programs got the same port, so a second copy of the game would take the first one's packets. "
			"Run one copy of the game at a time.");
	else
		result(PASSED, "A second copy of the game on this PC is told when the port is taken.");
	port_net_host_close(second);
}

enum { PACKET_ROOM = 16 };

/* Read one packet without waiting. Return how many bytes behind its header went into DATA, PACKET_ROOM at most, or 0 for a
   packet shorter than a header. Return a negative number if there is none or the read failed: port_net_host_last_reason gives
   PORT_NET_ERROR_WOULD_BLOCK for the first, and else the reason. Who sent it does not matter to this check. */
static int read_packet(int socket, char data[PACKET_ROOM])
{
	struct port_net_address from;
	struct port_net_frame frame;
	return port_net_host_read_frame(socket, &frame, data, PACKET_ROOM, &from, 1);
}

/* how many packets go to the copy that has left, how long their errors may take to come back, and how often the check looks
   for one */
enum { SENDS_AFTER_CLOSE = 5, ERROR_DELAY_MS = 50, ERROR_READ_LIMIT = 8 };

/* Count errors after sending to the departed copy. An empty receive queue is normal. */
static int errors_after_close(int stays, const struct port_net_frame *frame, const struct port_net_address *there)
{
	char data[PACKET_ROOM];
	int i, bad = 0;
	for (i = 0; i < SENDS_AFTER_CLOSE; i++)
		port_net_host_send_frame(stays, frame, "gone", 4, there);
	pause_ms(ERROR_DELAY_MS);
	for (i = 0; i < ERROR_READ_LIMIT && read_packet(stays, data) < 0; i++)
		bad += port_net_host_last_reason() != PORT_NET_ERROR_WOULD_BLOCK;
	return bad;
}

/* Return true if the reply arrives within the read limit. Other packets can arrive first. */
static int wait_for_return_packet(int stays)
{
	enum { ARRIVAL_ATTEMPTS = 200, POLL_INTERVAL_MS = 10 };
	char data[PACKET_ROOM];
	int i;
	for (i = 0; i < ARRIVAL_ATTEMPTS; i++)
	{
		int n = read_packet(stays, data);
		if (n == 4 && !memcmp(data, "back", 4))
			return 1;
		if (n < 0)
			pause_ms(POLL_INTERVAL_MS);
	}
	return 0;
}

/* Checks that two copies of the game cannot take the same port and that one
   copy can still receive packets after another quits.
   Three sockets play the copies on this PC. STAYS keeps playing, SECOND asks
   for the port STAYS holds and LEAVES quits in the middle of the game.
   A new socket then sends a packet to STAYS. */
static void look_at_packets(void)
{
	struct port_net_address here, there;
	struct port_net_frame frame;
	unsigned int port = FIRST_TEST_PORT;
	int stays = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM), leaves, second, sender;
	int bind_status, bad;
	memset(&frame, 0, sizeof(frame));
	memcpy(frame.magic, "port", sizeof(frame.magic));
	frame.kind = PORT_NET_FRAME_PLAIN;
	bind_status = bind_loopback_port(stays, &port, LAST_STAYS_PORT, &here);
	leaves = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	second = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	if (stays < 0 || leaves < 0 || second < 0 || bind_status != 0)
	{
		result(FAILED, "No port for this PC alone could be had (error %d). "
			"Restart the PC and try again: until then system link games cannot be played.", port_net_host_last_detail());
		return;
	}
	check_competing_bind(second, &here);
	/* If no bind succeeds, another program may still hold the last port tried.
	   Send there anyway to check how the remaining socket handles refusals. */
	bind_loopback_port(leaves, &port, LAST_LEAVES_PORT, &there);
	port_net_host_close(leaves);
	bad = errors_after_close(stays, &frame, &there);

	sender = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	loopback(&there, 0);
	port_net_bind(sender, &there);
	port_net_host_send_frame(sender, &frame, "back", 4, &here);
	if (!wait_for_return_packet(stays))
		result(FAILED, "Packets do not arrive even inside this PC (error %d): a firewall may stop them. "
			"Allow the game's program in it.",
			port_net_host_last_detail());
	else if (bad)
		result(FAILED, "The system told the game of packets another copy no longer took (%d times): a network game could end when "
			"one copy does. Run one copy of the game at a time.", bad);
	else
		result(PASSED, "Packets arrive inside this PC, also after another copy has gone.");
	port_net_host_close(stays);
	port_net_host_close(sender);
}

/* Item in port/docs/windows_by_hand.md for a PC with several networks or a tunnel. */
#define ITEM_MULTIPLE_NETWORKS 16

/* ---- the address for system link ---- */

/* Checks the address the game chooses for system link when the player has set none. */
static void look_at_networks(void)
{
	unsigned char own[4];
	int count, tunnel;
	if (best_card_address(own) != 0)
	{
		result(FAILED, "This PC is on no network now, so no system link game can be found. Plug in the cable or switch the wireless "
			"on. The rest of the game does not need it.");
		return;
	}
	if (own[0] == 169 && own[1] == 254) /* an address that the card gave itself */
		result(FAILED, "This PC is on a network that gave it no address: only PCs in the same state are found. Look at the router "
			"or the cable.");
	else if (own[0] == 10 || (own[0] == 172 && (own[1] & 0xf0) == 16) || (own[0] == 192 && own[1] == 168))
		result(PASSED, "This PC is on a home network.");
	else
		result(TO_KNOW, "This PC is on a network that is not a home network's usual kind (a tunnel, or straight on the net): system "
			"link games on your own network may not be found while it is on.");
	count = networks(own, &tunnel);
	if (tunnel)
		result(TO_KNOW, "The way out of this PC is a tunnel (a VPN). The game looks for others on your own network too, but some of "
			"these programs let nothing else through. If no system link game shows, end it, or see item 16 of the list for you.");
	else if (count > 1)
		result(TO_KNOW, "This PC is on %d networks at once (a virtual machine's count too); the game looks for others on all of them. "
			"Item 16 of the list for you says what to do when it finds none.", count);
	else if (count == 1)
		needless(ITEM_MULTIPLE_NETWORKS);
}

/* Returns 1 if this PC can bind a socket to the given network address.
   Rejects loopback addresses (127.x.x.x) and 0.0.0.0. The game accepts
   loopback addresses in online_host.c. A socket can bind to 0.0.0.0
   without choosing an address. The test uses any free port and sends nothing. */
static int is_ours(const unsigned char *own)
{
	struct port_net_address address;
	int s, held;
	loopback(&address, 0);
	if (own[0] == 127 || port_net_is_zero(own) || (s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM)) < 0)
		return 0;
	memcpy(address.address, own, 4);
	held = port_net_bind(s, &address) == 0;
	port_net_host_close(s);
	return held;
}

/* Checks that this PC has the address for system link that the player chose
   (PORT_ONLINE_ADDRESS). The word "off" there switches system link off. */
static void look_at_address(const char *chosen)
{
	unsigned char own[4];
	if (!strcmp(chosen, "off"))
		result(TO_KNOW, "System link is switched off, by the line PORT_ONLINE_ADDRESS = off in settings.txt. To play it, put a # in "
			"front of that line.");
	else if (!port_net_host_ipv4(chosen, own) || !is_ours(own))
		result(FAILED, "This PC does not have the address that PORT_ONLINE_ADDRESS in settings.txt names, so no system link game can "
			"be found. Write its present one there (ipconfig in a command prompt shows it as IPv4 Address), or put a # in front of "
			"the line, and the game chooses.");
	else
	{
		result(PASSED, "This PC has the address that PORT_ONLINE_ADDRESS in settings.txt names for system link.");
		needless(ITEM_MULTIPLE_NETWORKS);
	}
}

/* Reads PORT_ONLINE_PORT_BASE by the game's rule in port/online/online_host.c.
   Returns 1 and writes the base if the setting gives a number from 0 through
   PORT_NET_PORT_BASE_MOST. This keeps the highest game port within 65535.
   Returns 0 and leaves the base unchanged if the setting is absent or invalid. */
static int port_base_named(unsigned int *base)
{
	const char *set = port_setting("PORT_ONLINE_PORT_BASE");
	char *end;
	unsigned long value;
	if (!set || !*set)
		return 0;
	value = strtoul(set, &end, 10);
	if (*end || value > PORT_NET_PORT_BASE_MOST)
		return 0;
	*base = (unsigned int)value;
	return 1;
}

/* ---- the part ---- */

void part_network(void)
{
	const char *fault = port_setting("PORT_PC_CHECK_NETWORK");
	const char *chosen = port_setting("PORT_ONLINE_ADDRESS");
	unsigned int base = PORT_NET_PORT_BASE_DEFAULT, other, candidate = 0;
	int named = port_base_named(&base);
	int s, held;
	if (fault && !strcmp(fault, "none"))
		port_net_host_stand_in("WSAIoctl", (void *)no_networks, &real_control);
	if (fault && !strcmp(fault, "refused"))
		port_net_host_stand_in("socket", (void *)no_socket, NULL);
	s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	if (s < 0)
	{
		result(FAILED, "Windows gives the game no network (error %d), so system link games cannot be "
			"played. The rest of the game does not need it. Restart the PC to play them.", port_net_host_last_detail());
		return;
	}
	port_net_host_close(s);
	if (chosen)
		look_at_address(chosen);
	else
		look_at_networks();
	look_at_firewall();
	held = ports_held(base + FIRST_PORT, base + LAST_PORT);
	/* with no base named the game takes the first of its sets of ports that
	   is free */
	for (other = 1; held > 0 && !named && other < PORT_NET_PORT_BASES; other++)
	{
		candidate = base + other * PORT_NET_PORT_BASE_STEP;
		if (!ports_held(candidate + FIRST_PORT, candidate + LAST_PORT))
			break;
	}
	if (held > 0 && !named && other < PORT_NET_PORT_BASES)
		result(TO_KNOW, "%d of the 7 ports the game takes first (%u to %u) are held by another program, or by a copy of the game "
			"that is running. The game takes %u to %u instead, so system link works all the same.", held, base + FIRST_PORT,
			base + LAST_PORT, candidate + FIRST_PORT, candidate + LAST_PORT);
	else if (held > 0)
		result(FAILED, "%d of the 7 ports the game uses (%u to %u) are held by another program, or a copy of the game is running. End "
			"it, or system link games stay closed.", held, base + FIRST_PORT, base + LAST_PORT);
	else
		result(PASSED, "The game's ports (%u to %u) are free.", base + FIRST_PORT, base + LAST_PORT);
	look_at_packets();
}
