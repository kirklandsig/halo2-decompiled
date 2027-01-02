/* port: the host side of the port's native networking (online_host.h), the
   part that every host shares: the network's settings, which of the PC's
   addresses and which ports the game uses, the machine's name, where a
   broadcast goes, and what the port says of all this on the standard error.
   The list of the accounts on this machine (port_online_account) is here too.

   Start with port_net_title. On the first call or after port_net_reload,
   port_net_know_settings reads the settings and chooses the ports and
   address. On later calls port_net_look checks whether an automatically
   chosen address still fits. port_net_broadcast builds the list of
   destinations from the address, the cards and the settings.

   What differs between the hosts, their sockets above all, is in
   online_host_posix.c, online_host_android.c and online_host_windows.c.
   See online_host_system.h for what each supplies.
   The list of the PC's network cards is kept by online_host_cards.c.
   The headset is in voice_headset.c, and what only tests ask for in
   online_host_lag.c and online_host_trace.c. This file needs C's library and
   POSIX's clock alone, which a Windows build gets from the runtime's host layer
   (port/runtime/windows). It is host code; the game's side (online_native.h) and
   the tests call it. Without PORT_ONLINE_NATIVE it is empty, and the offline
   stand-ins answer every call. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../runtime/host_settings.h"
#include "online_bytes.h"
#include "online_host.h"
#include "online_host_system.h"

/* ---- the port's network settings, as they were read last ---- */

static int port_net_settings_read;        /* 0: read them at the next call */
static int port_net_address_given;        /* PORT_ONLINE_ADDRESS was set or defaults to "off" */
static int port_net_address_found;
static int port_net_loss_unseen;          /* an address was given up, and the game has not polled the link since */
static unsigned char port_net_address_bytes[4];
static unsigned int port_net_base = PORT_NET_PORT_BASE_DEFAULT;
static int port_net_base_error;           /* not 0: the port chooses its base, and none was free */
static int port_net_base_own_choice;      /* PORT_ONLINE_PORT_BASE was absent or invalid */
static unsigned int port_net_last_check;  /* the number of the last look at the cards (port_net_look) */
static int port_net_address_missed;       /* The wait before giving up the address is in progress. */
static time_t port_net_address_missed_time;   /* The first check that starts this wait, in seconds. */
static int port_net_address_kept;         /* port_net_keep's */
static int port_net_named_count;          /* the addresses of PORT_ONLINE_BROADCAST */
static unsigned char port_net_named[PORT_NET_NAMED_MAX][4];
static unsigned int port_net_link_bases[PORT_NET_LINK_BASES_MAX];
static int port_net_link_base_count;      /* the other copies' bases (PORT_ONLINE_LINK_BASES) */

/* Where a broadcast goes that is to stay on this computer. The Mac's loopback has no
   broadcast address, and what is sent to 127.255.255.255 arrives nowhere there. */
#ifdef __APPLE__
static const unsigned char port_net_loopback_broadcast[4] = { 127, 0, 0, 1 };
#else
static const unsigned char port_net_loopback_broadcast[4] = { 127, 255, 255, 255 };
#endif

/* ---- the last failure ---- */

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

/* A port that could not be bound (online_host.h). The game retries its ports
   about once a second. The probes retry their port when they next need it.
   While the refusal lasts, it is reported again only for another set of ports,
   another reason, or a link-closing refusal after a probe-only one. */
static unsigned long port_net_bind_report_count;
static struct
{
	int said;
	int probe_only;
	unsigned int port;                    /* the host's port that was named */
	unsigned int base;
	int detail;
} port_net_refused;

unsigned long PORT_NET_CALL port_net_bind_reports(void)
{
	return __atomic_load_n(&port_net_bind_report_count, __ATOMIC_RELAXED);
}

void PORT_NET_CALL port_net_report_bind(unsigned game_port, const struct port_net_address *address)
{
	int reason = port_net_host_last_reason(), detail = port_net_host_last_detail();
	unsigned host_port = address ? port_read_be16(address->port) : 0;
	const int probe_only = game_port == PORT_NET_PROBE_PORT && !port_net_base_error;
	char text[96];
	if (port_net_refused.said && port_net_refused.base == port_net_base && port_net_refused.detail == detail &&
		(!port_net_refused.probe_only || probe_only))
		return;
	port_net_refused.said = 1;
	port_net_refused.probe_only = probe_only;
	port_net_refused.port = host_port;
	port_net_refused.base = port_net_base;
	port_net_refused.detail = detail;
	__atomic_fetch_add(&port_net_bind_report_count, 1, __ATOMIC_RELAXED);
	port_net_host_error_text(detail, text, (int)sizeof(text));
	fprintf(stderr, "port online: ERROR: cannot bind the game's port %u (the host's port %u): %s. ", game_port, host_port, text);
	if (port_net_base_error)
		fprintf(stderr, "Other copies of the game, or other programs, have all %d sets of ports that one can take on this PC (%u to %u, "
			"and so on up to %u). System Link stays closed until this copy gets one", PORT_NET_PORT_BASES,
			PORT_NET_PORT_BASE_DEFAULT + PORT_NET_PORT_FIRST, PORT_NET_PORT_BASE_DEFAULT + PORT_NET_PORT_LAST,
			PORT_NET_PORT_BASE_DEFAULT + (PORT_NET_PORT_BASES - 1) * PORT_NET_PORT_BASE_STEP + PORT_NET_PORT_LAST);
	else if (probe_only)
		fprintf(stderr, "Probes and hellos have to wait. This copy tries again when it needs the port\n");
	else
		fprintf(stderr, "Another program, or another copy of the game, may have it. System Link stays closed until this copy gets it");
	if (!probe_only)
		fprintf(stderr, "; it tries again every second\n");
	fflush(stderr);
	port_net_host_set_last(reason, detail);
}

/* says that the port that was refused, or a whole set, is this copy's now */
static void port_net_report_free(const char *what, unsigned int first, unsigned int last)
{
	port_net_refused.said = 0;
	fprintf(stderr, "port online: %s came free: this copy takes ", what);
	if (last > first)
		fprintf(stderr, "%u to %u, and System Link is open\n", first, last);
	else
		fprintf(stderr, "%u\n", first);
	fflush(stderr);
}

/* ---- the socket calls that the tests' lag and trace settings touch ---- */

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

int PORT_NET_CALL port_net_receive_frame(int s, struct port_net_frame *frame, void *buffer,
	int length, struct port_net_address *from)
{
	int read;
	if (!frame || length < 0 || (length && !buffer))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	read = port_net_lag_on() ? port_net_lag_read_frame(s, frame, buffer, length, from) :
		port_net_host_read_frame(s, frame, buffer, length, from, 0);
	if (read >= 0)
		port_net_trace_packet(PORT_NET_TRACE_RECEIVE, s, frame, buffer, read, from, read);
	return read;
}

int PORT_NET_CALL port_net_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds)
{
	if (!count && milliseconds < 0)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_lag_on() ? port_net_lag_wait(count, sockets, wanted, ready, milliseconds) :
		port_net_host_wait(count, sockets, wanted, ready, milliseconds);
}

/* ---- the settings for broadcasts ---- */

#define PORT_NET_IPV4_MAX_CHARS 15  /* four groups of three digits and three dots */

void port_net_report_unread(int *said, const char *setting, int parts, const char *wanted)
{
	if (*said || !parts)
		return;
	*said = 1;
	fprintf(stderr, "port online: %s: %d of its parts cannot be used and %s left out: it takes %s, with commas between them\n",
		setting, parts, parts == 1 ? "is" : "are", wanted);
	fflush(stderr);
}

/* Reads the addresses and port bases for broadcasts from PORT_ONLINE_BROADCAST
   and PORT_ONLINE_LINK_BASES (online_host.h). Skips invalid entries and
   warns once per setting. */
static void port_net_read_broadcast_settings(void)
{
	static int names_said, list_said;
	const char *names = port_net_host_broadcast_setting();
	const char *list = port_setting("PORT_ONLINE_LINK_BASES");
	int unread = 0;
	port_net_named_count = 0;
	while (names && *names && port_net_named_count < PORT_NET_NAMED_MAX)
	{
		/* Allow one excess character to detect overlong entries, then the terminating zero. */
		char text[PORT_NET_IPV4_MAX_CHARS + 1 + 1];
		size_t length = 0;
		for (; *names && *names != ','; names++)
		{
			if (*names != ' ' && *names != '\t' && length < sizeof(text) - 1)
				text[length++] = *names;
		}
		text[length] = 0;
		if (length && length <= PORT_NET_IPV4_MAX_CHARS && port_net_host_ipv4(text, port_net_named[port_net_named_count]))
			port_net_named_count++;
		else if (length)
			unread++;
		if (*names)
			names++;
	}
	port_net_report_unread(&names_said, "PORT_ONLINE_BROADCAST", unread, "addresses such as 192.0.2.7");
	unread = 0;
	port_net_link_base_count = 0;
	while (list && *list && port_net_link_base_count < PORT_NET_LINK_BASES_MAX)
	{
		char *end;
		unsigned long value = strtoul(list, &end, 10);
		if (end != list && (*end == ',' || !*end) && value <= 0xffff)
			port_net_link_bases[port_net_link_base_count++] = (unsigned int)value;
		else if (*list != ',')
			unread++;
		while (*end && *end != ',')
			end++;
		list = *end ? end + 1 : end;
	}
	port_net_report_unread(&list_said, "PORT_ONLINE_LINK_BASES", unread, "numbers from 0 to 65535");
}

/* ---- the machine's name and its other addresses ---- */

static unsigned char port_net_name[PORT_NET_NAME];
static unsigned char port_net_others[PORT_NET_OTHERS * 4];

/* the addresses of the other cards, at most PORT_NET_OTHERS; those that
   cannot broadcast come last: a private network's tunnel */
static void port_net_other_addresses(const struct port_net_card_list *list, unsigned char *others)
{
	int i, broadcasts, count = 0;
	memset(others, 0, PORT_NET_OTHERS * 4);
	for (broadcasts = 1; broadcasts >= 0; broadcasts--)
	{
		for (i = 0; i < list->count && count < PORT_NET_OTHERS; i++)
		{
			const struct port_net_card *card = &list->cards[i];
			if (port_net_is_zero(card->broadcast) != broadcasts && memcmp(card->address, port_net_address_bytes, 4))
				memcpy(others + 4 * count++, card->address, 4);
		}
	}
}

/* Returns 1 if an address in the current list of up to PORT_NET_OTHERS
   alternatives is missing from the list this machine gives its peers.
   A VPN that starts after the game can add one. An address that disappears
   does not by itself count as a change. */
static int port_net_card_came(const struct port_net_card_list *list)
{
	unsigned char now[PORT_NET_OTHERS * 4];
	int i, k;
	port_net_other_addresses(list, now);
	for (i = 0; i < PORT_NET_OTHERS && !port_net_is_zero(now + 4 * i); i++)
	{
		for (k = 0; k < PORT_NET_OTHERS && memcmp(now + 4 * i, port_net_others + 4 * k, 4); k++)
			;
		if (k == PORT_NET_OTHERS)
			return 1;
	}
	return 0;
}

/* Builds the machine's name and list of other addresses for the chosen
   address. Clears both when the machine has no address. */
static void port_net_take_address(void)
{
	int i;
	memset(port_net_name, 0, sizeof(port_net_name));
	memset(port_net_others, 0, sizeof(port_net_others));
	if (!port_net_address_found)
		return;
	if (port_net_address_given)
	{
		memcpy(port_net_name, port_net_address_bytes, 4);
		port_write_be16(port_net_name + 4, port_net_base);
		return;
	}
	{
		const unsigned long long fnv_prime = 0x100000001b3ull;
		unsigned long long hash = (port_net_hardware_sum() ^ port_net_base) * fnv_prime;
		hash ^= hash >> 32;
		for (i = 0; i < PORT_NET_NAME; i++)
			port_net_name[i] = (unsigned char)(hash >> (8 * i));
		/* The game keeps the name as this machine's hardware address
		   (abEnet), so mark it as locally administered
		   by setting bit 1 and as an individual address by clearing bit 0. */
		port_net_name[0] = (unsigned char)((port_net_name[0] & 0xfc) | 2);
	}
	port_net_other_addresses(port_net_newest_cards(), port_net_others);
}

/* ---- the port base ---- */

/* Binds a socket to a host address. With every base taken, it returns the
   default base's error for its ports without trying them, since the copy
   that claimed them may not have bound them all yet. */
int PORT_NET_CALL port_net_bind(int s, const struct port_net_address *address)
{
	unsigned int port = address && address->family == PORT_NET_FAMILY_IPV4 ? port_read_be16(address->port) : 0;
	if (port_net_base_error && port >= PORT_NET_PORT_BASE_DEFAULT + PORT_NET_PORT_FIRST &&
		port <= PORT_NET_PORT_BASE_DEFAULT + PORT_NET_PORT_LAST)
		return port_net_record(PORT_NET_ERROR_OTHER, port_net_base_error);
	if (port_net_host_bind(s, address, 0))
		return -1;
	if (port_net_refused.said && port && port == port_net_refused.port)
		port_net_report_free("the port", port, port);
	return 0;
}

/* Claims a port base and returns the socket that holds port 1003 plus
   that base. Returns -1 if any socket cannot be opened or bound.

   Neither the game nor the probes use port 1003. Copies that choose
   their own bases reserve it first so they cannot test the same set
   at the same time. The port tests each remaining socket and closes it
   immediately. It releases the reservation last if a test fails.
   The system closes the reservation socket when the copy ends. */
static int port_net_claim_base(unsigned int base)
{
	static const unsigned int ports[] = { 1003, 1000, 1001, PORT_NET_PROBE_PORT, 1004, 1005, 1006 };
	int claim = -1;
	unsigned int i;
	for (i = 0; i < sizeof(ports) / sizeof(ports[0]); i++)
	{
		struct port_net_address address;
		int s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
		memset(&address, 0, sizeof(address));
		address.family = PORT_NET_FAMILY_IPV4;
		port_write_be16(address.port, base + ports[i]);
		if (s < 0 || port_net_host_bind(s, &address, 1))
		{
			if (s >= 0)
				port_net_host_close(s);
			if (claim >= 0)
				port_net_host_close(claim);
			return -1;
		}
		if (!i)
			claim = s;
		else
			port_net_host_close(s);
	}
	return claim;
}

static int port_net_claim = -1;           /* the socket that holds the chosen base */

static void port_net_give_up_claim(void)
{
	if (port_net_claim >= 0)
		port_net_host_close(port_net_claim);
	port_net_claim = -1;
}

/* Sets the port base from PORT_ONLINE_PORT_BASE and returns 0 if the
   setting is valid. It releases any previous claim and does not test
   whether the new ports are free. Returns -1 for a missing or invalid
   setting and leaves the claim alone. */
static int port_net_take_given_base(void)
{
	static int said;
	const char *text = port_setting("PORT_ONLINE_PORT_BASE");
	char *end;
	unsigned long value;
	if (!text)
		return -1;
	value = strtoul(text, &end, 10);
	if (*end || value > PORT_NET_PORT_BASE_MOST)
	{
		if (!said)
			fprintf(stderr, "port online: PORT_ONLINE_PORT_BASE is no number from 0 to %d, so this copy chooses its ports itself\n",
				PORT_NET_PORT_BASE_MOST);
		said = 1;
		return -1;
	}
	port_net_give_up_claim();
	port_net_base_error = 0;
	port_net_base = (unsigned int)value;
	port_net_base_own_choice = 0;
	return 0;
}

/* The base: the setting's, or the first whose ports are free, so that a
   second copy on one PC plays beside the first. */
static void port_net_choose_base(void)
{
	static unsigned int told;
	int i, first_error = 0;
	/* Starting the transport reads the settings again. Keep the same
	   ports even while the transport is down. */
	if (!port_net_take_given_base() || port_net_claim >= 0)
		return;
	port_net_base = PORT_NET_PORT_BASE_DEFAULT;
	port_net_base_own_choice = 1;
	for (i = 0; i < PORT_NET_PORT_BASES; i++)
	{
		unsigned int candidate = PORT_NET_PORT_BASE_DEFAULT + i * PORT_NET_PORT_BASE_STEP;
		port_net_claim = port_net_claim_base(candidate);
		if (port_net_claim < 0)
		{
			if (!i)
				first_error = port_net_host_last_detail();
			continue;
		}
		port_net_base = candidate;
		break;
	}
	port_net_base_error = port_net_claim < 0 ? first_error : 0;
	if (port_net_claim >= 0 && port_net_refused.said)
	{
		told = port_net_base;
		port_net_report_free("a set of ports", port_net_base + PORT_NET_PORT_FIRST, port_net_base + PORT_NET_PORT_LAST);
	}
	if (port_net_base != PORT_NET_PORT_BASE_DEFAULT && port_net_base != told)
	{
		told = port_net_base;
		fprintf(stderr, "port online: another program on this PC has the ports %u to %u; this copy takes %u to %u\n",
			PORT_NET_PORT_BASE_DEFAULT + PORT_NET_PORT_FIRST, PORT_NET_PORT_BASE_DEFAULT + PORT_NET_PORT_LAST,
			port_net_base + PORT_NET_PORT_FIRST, port_net_base + PORT_NET_PORT_LAST);
		fflush(stderr);
	}
}

int PORT_NET_CALL port_net_base_chosen(void) { return port_net_base_own_choice; }

void PORT_NET_CALL port_net_base_anew(void)
{
	port_net_give_up_claim();
	port_net_reload();
}

int PORT_NET_CALL port_net_base_refused(void)
{
	struct port_net_address first;
	int reason = port_net_host_last_reason(), detail = port_net_host_last_detail();
	if (!port_net_base_error)
		return 0;
	memset(&first, 0, sizeof(first));
	first.family = PORT_NET_FAMILY_IPV4;
	port_write_be16(first.port, PORT_NET_PORT_BASE_DEFAULT + PORT_NET_PORT_FIRST);
	port_net_host_set_last(PORT_NET_ERROR_OTHER, port_net_base_error);
	port_net_report_bind(PORT_NET_PORT_FIRST, &first);
	port_net_host_set_last(reason, detail);
	return 1;
}

/* Uses the address the player specifies. Never substitutes another address
   without the player's knowledge. "off", an invalid address or 0.0.0.0
   leaves the game without a network. A valid nonzero address stays selected
   even if no card has it.
   On the first setting other than "off", warn if the address is invalid,
   zero or missing from the latest card list. Skip the card check for loopback addresses.
   Leave the player's address out of the warning to keep it private. */
static void port_net_take_given(const char *text)
{
	static int said;
	unsigned char parsed[4] = { 0, 0, 0, 0 };
	if (!strcmp(text, "off"))
		return;
	if (port_net_host_ipv4(text, parsed) && !port_net_is_zero(parsed))
	{
		memcpy(port_net_address_bytes, parsed, 4);
		port_net_address_found = 1;
	}
	if (!said && !port_net_address_found)
		fputs("port online: PORT_ONLINE_ADDRESS is no address (four numbers with points between them), so there is no system "
			"link. Write one of this PC's there, or take the setting out: then the game chooses\n", stderr);
	else if (!said && parsed[0] != 127 && !port_net_card_of(port_net_newest_cards(), parsed))
		fputs("port online: this PC does not have the address that PORT_ONLINE_ADDRESS names now, so the others are not "
			"found. Write its present one there, or take the setting out: then the game chooses\n", stderr);
	said = 1;
}

/* Choose the best available card and update the machine's name and other addresses. */
static void port_net_choose_address(const struct port_net_card_list *list)
{
	port_net_address_found = port_net_best_address(list, port_net_address_bytes) == 0;
	port_net_address_missed = 0;
	port_net_take_address();
}

/* reads the settings at the first call, and at the first one after each
   start of the network (port_net_reload) */
void port_net_know_settings(void)
{
	if (port_net_settings_read)
		return;
	const char *text = port_net_host_address_setting();
	int reason = port_net_host_last_reason(), detail = port_net_host_last_detail();
	/* a copy with the network turned off chooses no ports */
	if (!text || strcmp(text, "off"))
		port_net_choose_base();
	port_net_host_set_last(reason, detail);
	port_net_read_broadcast_settings();
	port_net_lag_read_settings();
	port_voice_read_settings();
	port_net_address_given = text != NULL;
	if (port_net_address_given)
	{
		port_net_address_found = 0;
		port_net_take_given(text);
		port_net_take_address();
	}
	else
	{
		const struct port_net_card_list *list = port_net_newest_cards();
		port_net_last_check = list->check_number;
		port_net_choose_address(list);
	}
	port_net_settings_read = 1;
}

/* Checks whether to keep the automatically chosen address each time the
   card list's check number changes, about once a second (online_host.h).
   While the host's answer is pending, the check uses the previous list.
   With no address, choose the best available one once the game knows of
   any previous loss.
   - With a session key registered, keep the address while the list has
     at least one card. If the list is empty or the host cannot supply it,
     wait PORT_NET_ADDRESS_WAIT_KEPT seconds before giving it up.
   - Without a session key, give up the address if another one ranks first
     or if other machines need to learn of a new address. The first card
     in the list wins a tie. If no card holds
     the current address, wait PORT_NET_ADDRESS_WAIT seconds before giving
     it up.
   Both waits start at the first check that detects the loss. The game
   can go many seconds without checking while it loads a map.
   An address that is given up leaves the port without one. The game sees
   the link go down and restarts its transport. It asks for its own address
   again because shutdown clears the cached result, as does a transport
   reset (transport_title_address_update 0x7a9b0).
   XNetCleanup makes the port look again at the next settings read,
   without waiting for the next card check. Until port_net_link has told the
   game that the link is down, no new address is taken here: any call may give
   the old one up, and after a late answer of the system the next list can be
   there before the game's next poll. */
static void port_net_look(void)
{
	const struct port_net_card_list *list = port_net_newest_cards();
	unsigned char other[4];
	struct timespec now;
	if (list->check_number == port_net_last_check)
		return;
	port_net_last_check = list->check_number;
	clock_gettime(CLOCK_MONOTONIC, &now);
	if (!port_net_address_found)
	{
		if (!port_net_loss_unseen)
			port_net_choose_address(list);
		return;
	}
	if (port_net_card_of(list, port_net_address_bytes) || (port_net_address_kept && list->count > 0))
	{
		port_net_address_missed = 0;
		if (port_net_address_kept || port_net_best_address(list, other) ||
			(!memcmp(other, port_net_address_bytes, 4) && !port_net_card_came(list)))
			return;
	}
	else
	{
		if (!port_net_address_missed)
		{
			port_net_address_missed = 1;
			port_net_address_missed_time = now.tv_sec;
		}
		if (now.tv_sec - port_net_address_missed_time < (port_net_address_kept ? PORT_NET_ADDRESS_WAIT_KEPT :
			PORT_NET_ADDRESS_WAIT))
			return;
	}
	port_net_address_found = 0;
	port_net_loss_unseen = 1;
}

int PORT_NET_CALL port_net_link(void)
{
	const int none = port_net_title(NULL, NULL);
	if (none)
		port_net_loss_unseen = 0;
	return none;
}

void PORT_NET_CALL port_net_keep(int on)
{
	port_net_address_kept = on;
}

int PORT_NET_CALL port_net_title(unsigned char *address, unsigned int *base)
{
	if (!port_net_settings_read)
		port_net_know_settings();
	else if (!port_net_address_given)
		port_net_look();
	if (base)
		*base = port_net_base;
	if (address)
	{
		if (port_net_address_found)
			memcpy(address, port_net_address_bytes, 4);
		else
			memset(address, 0, 4);
	}
	return port_net_address_found ? 0 : -1;
}

void PORT_NET_CALL port_net_reload(void)
{
	port_net_settings_read = 0;
}

int PORT_NET_CALL port_net_own(unsigned char *name, unsigned char *others)
{
	int found = port_net_title(NULL, NULL) == 0;
	memset(name, 0, PORT_NET_NAME);
	memset(others, 0, PORT_NET_OTHERS * 4);
	if (!found)
		return -1;
	memcpy(name, port_net_name, PORT_NET_NAME);
	memcpy(others, port_net_others, PORT_NET_OTHERS * 4);
	return 0;
}

/* ---- where an address is ---- */

/* Returns true if the system chooses a source address in the card list
   that differs from the recorded source address for distant hosts.
   The recorded address is 0.0.0.0 if that lookup fails.
   A VPN can give each PC a network of its own and routes to the other PCs.
   Those PCs count as near even though they share no subnet with this one. */
static int port_net_has_own_way(const struct port_net_card_list *list, const unsigned char *address)
{
	unsigned char from[4];
	return !port_net_host_way_to(address, from) && port_net_card_of(list, from) && memcmp(from, list->way_out, 4);
}

int PORT_NET_CALL port_net_place(const unsigned char *address)
{
	const struct port_net_card_list *list = port_net_newest_cards();
	int i;
	if (port_net_card_of(list, address) || (port_net_address_found && !memcmp(address, port_net_address_bytes, 4) && port_net_address_given))
		return PORT_NET_PLACE_OWN;
	for (i = 0; i < list->count; i++)
	{
		const struct port_net_card *card = &list->cards[i];
		if (!memcmp(address, card->broadcast, 4))
			return PORT_NET_PLACE_NOBODY;
		if (!port_net_is_zero(card->mask) && port_net_same_subnet(address, card->address, card->mask))
			return PORT_NET_PLACE_NEAR;
	}
	for (i = 0; i < port_net_named_count; i++)
	{
		if (!memcmp(address, port_net_named[i], 4))
			return PORT_NET_PLACE_NAMED;
	}
	if (address[0] == 127 && port_net_address_bytes[0] != 127)
		return PORT_NET_PLACE_NOBODY;
	return port_net_has_own_way(list, address) ? PORT_NET_PLACE_NEAR : PORT_NET_PLACE_FAR;
}

/* ---- what the port says of other copies ---- */

/* Limit the log to the first copies heard and the first distinct addresses with another version. */
#define PORT_NET_REPORTS 16
#define PORT_NET_OTHER_VERSION_REPORTS 4

void PORT_NET_CALL port_net_report_heard(const unsigned char *address, unsigned int base)
{
	static int left = PORT_NET_REPORTS;
	if (left <= 0)
		return;
	left--;
	fprintf(stderr, "port online: heard another copy of the game at %u.%u.%u.%u (its ports: %u and on)\n",
		address[0], address[1], address[2], address[3], base + PORT_NET_PORT_FIRST);
	fflush(stderr);
}

void PORT_NET_CALL port_net_report_other_version(const unsigned char *address)
{
	static unsigned char told[PORT_NET_OTHER_VERSION_REPORTS][4];
	static int count;
	int i;
	for (i = 0; i < count; i++)
	{
		if (!memcmp(told[i], address, 4))
			return;
	}
	if (count == PORT_NET_OTHER_VERSION_REPORTS)
		return;
	memcpy(told[count++], address, 4);
	fprintf(stderr, "port online: ERROR: the copy of the game at %u.%u.%u.%u was built from another state of the port: the two "
		"cannot play together. Everybody needs the same one.\n", address[0], address[1], address[2], address[3]);
	fflush(stderr);
}

/* ---- the accounts on this machine ---- */

/* Returns 1 if index selects one of the first PORT_ONLINE_ACCOUNTS_MAX
   valid gamertags in PORT_ONLINE_ACCOUNTS, or 0 otherwise. The first
   valid name has index 0. On success, if name is not NULL, it receives
   the gamertag and its final zero. It needs PORT_ONLINE_GAMERTAG_ROOM
   bytes. See online_host.h for the rules for a valid name. */
int PORT_NET_CALL port_online_account(int index, char *name)
{
	const char *text = port_setting("PORT_ONLINE_ACCOUNTS");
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

/* ---- where a broadcast goes ---- */

/* Adds one destination for each base that fits in ways and returns the
   updated count. If the address is already present, returns count unchanged. */
static int port_net_add_ways(struct port_net_way *ways, int count, int room, const unsigned char *address,
	const unsigned int *bases, int base_count)
{
	int i;
	for (i = 0; i < count; i++)
	{
		if (!memcmp(ways[i].address, address, 4))
			return count;                 /* two cards on one network */
	}
	for (i = 0; i < base_count && count < room; i++, count++)
	{
		memcpy(ways[count].address, address, 4);
		ways[count].base = bases[i];
	}
	return count;
}

static int port_net_broadcast_list(struct port_net_way *ways, int room)
{
	const struct port_net_card_list *list;
	unsigned char host[4];
	unsigned int bases[PORT_NET_LINK_BASES_MAX + 2], base;
	int count = 0, base_count = 0, i, j;
	if (port_net_title(host, &base))
		return -1;
	bases[base_count++] = base;
	if (port_net_base_own_choice && base != PORT_NET_PORT_BASE_DEFAULT)
		bases[base_count++] = PORT_NET_PORT_BASE_DEFAULT;
	for (i = 0; i < port_net_link_base_count; i++)
	{
		for (j = 0; j < base_count && bases[j] != port_net_link_bases[i]; j++)
			;
		if (j == base_count)
			bases[base_count++] = port_net_link_bases[i];
	}
	if (port_net_named_count)
	{
		for (i = 0; i < port_net_named_count; i++)
			count = port_net_add_ways(ways, count, room, port_net_named[i], bases, base_count);
		return count;
	}
	if (host[0] == 127)
		return port_net_add_ways(ways, 0, room, port_net_loopback_broadcast, bases, base_count);
	list = port_net_newest_cards();
	for (i = 0; i < list->count; i++)
	{
		const struct port_net_card *card = &list->cards[i];
		if (!port_net_is_zero(card->broadcast) && (!port_net_address_given || !memcmp(card->address, host, 4)))
			count = port_net_add_ways(ways, count, room, card->broadcast, bases, base_count);
	}
	if (!count)
	{
		const unsigned char *fallback = port_net_host_broadcast_fallback();
		if (fallback)
			return port_net_add_ways(ways, 0, room, fallback, bases, base_count);
	}
	return count;
}

/* A copy that passed over several bases can introduce itself to each
   earlier copy. Leave the configured destinations in place even when
   the list fills up. Each address already has our base exactly once. */
int PORT_NET_CALL port_net_broadcast(struct port_net_way *ways, int room)
{
	int listed = port_net_broadcast_list(ways, room), count = listed;
	if (listed <= 0 || !port_net_base_own_choice)
		return listed;
	for (unsigned int other = PORT_NET_PORT_BASE_DEFAULT + PORT_NET_PORT_BASE_STEP;
		other < port_net_base && count < room; other += PORT_NET_PORT_BASE_STEP)
	{
		int i;
		for (i = 0; i < port_net_link_base_count && port_net_link_bases[i] != other; i++)
			;
		if (i < port_net_link_base_count)
			continue;
		for (i = 0; i < listed && count < room; i++)
		{
			if (ways[i].base != port_net_base)
				continue;
			ways[count] = ways[i];
			ways[count++].base = other;
		}
	}
	return count;
}

/* ---- the clock ---- */

unsigned int PORT_NET_CALL port_net_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned int)now.tv_sec * 1000u + (unsigned int)(now.tv_nsec / 1000000);
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_host_offline;

#endif
