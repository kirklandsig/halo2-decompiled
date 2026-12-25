/* port: the host side of the port's native networking (online_host.h), the
   part that every host shares: the port's network settings (the host
   address, the machine's name, the port base, and where a broadcast goes), a
   worse link than the host's own, for tests (PORT_ONLINE_LAG), what the port
   says on the standard error, and the two traces. It is written against C's
   library and POSIX's threads and clock alone, which a Windows build gets from
   the runtime's host layer (port/runtime/windows).

   What differs between the hosts, their sockets above all, is in
   online_host_posix.c and online_host_windows.c, behind online_host_system.h;
   the headset is in voice_headset.c. Host code, built for the host's own
   32-bit ABI; the game's side (online_native.h; online_offline.cpp for the
   trace) and the tests call it. Built only when PORT_ONLINE_NATIVE is
   defined: otherwise the object is empty and the offline stand-ins answer
   every call. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_bytes.h"
#include "online_host.h"
#include "online_host_system.h"

/* ---- the port's network settings, as they were read last ---- */

static int port_net_settings_read;        /* 0: read them at the next call */
static int port_net_address_given;        /* PORT_ONLINE_ADDRESS was set */
static int port_net_address_found;
static unsigned char port_net_address_bytes[4];
static unsigned int port_net_base = PORT_NET_PORT_BASE_DEFAULT;
static int port_net_base_error;           /* not 0: the port chooses its base, and none was free */
static int port_net_base_own_choice;      /* PORT_ONLINE_PORT_BASE was not set */
static struct timespec port_net_scanned;
static int port_net_address_missed;       /* no interface held it at the last look */
static time_t port_net_address_missed_time;   /* and at none since this one */
static int port_net_address_kept;         /* port_net_keep's */
static int port_net_named_count;          /* the addresses of PORT_ONLINE_BROADCAST */
static unsigned char port_net_named[PORT_NET_NAMED_MAX][4];
static unsigned int port_net_link_bases[PORT_NET_LINK_BASES_MAX];
static int port_net_link_base_count;      /* the other copies' bases (PORT_ONLINE_LINK_BASES) */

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

/* A port that could not be bound (online_host.h). The game tries again about
   once a second for as long as it runs, so what was said is kept, and is said
   again only when it is something else: another set of ports, or another
   reason. One try can be refused two ports of a set, which is one thing. */
static unsigned long port_net_bind_failures;
static struct
{
	int said;
	unsigned int port;                    /* the host's port that was named */
	unsigned int set;                     /* and the base it belongs to */
	int detail;
} port_net_refused;

unsigned long PORT_NET_CALL port_net_bind_reports(void) { return __atomic_load_n(&port_net_bind_failures, __ATOMIC_RELAXED); }

void PORT_NET_CALL port_net_report_bind(unsigned game_port, const struct port_net_address *address)
{
	int reason = port_net_host_last_reason(), detail = port_net_host_last_detail();
	unsigned host_port = address ? port_read_be16(address->port) : 0;
	char text[96];
	if (port_net_refused.said && port_net_refused.set == port_net_base && port_net_refused.detail == detail)
		return;
	port_net_refused.said = 1;
	port_net_refused.port = host_port;
	port_net_refused.set = port_net_base;
	port_net_refused.detail = detail;
	__atomic_fetch_add(&port_net_bind_failures, 1, __ATOMIC_RELAXED);
	port_net_host_error_text(detail, text, (int)sizeof(text));
	fprintf(stderr, "port online: ERROR: cannot bind the game's port %u (the host's port %u): %s. ", game_port, host_port, text);
	if (port_net_base_error)
		fprintf(stderr, "Other copies of the game, or other programs, have all %d sets of ports that one can take on this PC (%u to %u, "
			"and so on up to %u). System Link stays closed until this copy gets one", PORT_NET_PORT_BASES, PORT_NET_PORT_BASE_DEFAULT + 1000,
			PORT_NET_PORT_BASE_DEFAULT + 1006, PORT_NET_PORT_BASE_DEFAULT + (PORT_NET_PORT_BASES - 1) * PORT_NET_PORT_BASE_STEP + 1006);
	else
		fprintf(stderr, "Another program, or another copy of the game, may have it. System Link stays closed until this copy gets it");
	fprintf(stderr, "; it tries again every second\n");
	fflush(stderr);
	port_net_host_set_last(reason, detail);
}

/* the port that was refused, or a whole set, is this copy's now */
static void port_net_bind_again(const char *what, unsigned int first, unsigned int last)
{
	port_net_refused.said = 0;
	fprintf(stderr, "port online: %s came free: this copy takes ", what);
	if (last > first)
		fprintf(stderr, "%u to %u, and System Link is open\n", first, last);
	else
		fprintf(stderr, "%u\n", first);
	fflush(stderr);
}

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
static int port_net_lag_active;

/* A reader on the ordinary link needs no lock and never inspects the queue. */
static void port_net_lag_unlock(void)
{
	int active = port_net_lag_delay || port_net_lag_jitter || port_net_lag_loss || port_net_lag_first;
	__atomic_store_n(&port_net_lag_active, active, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&port_net_lag_lock);
}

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
	port_net_lag_unlock();
}

/* also while something kept under an earlier setting still waits */
static int port_net_lag_on(void)
{
	return __atomic_load_n(&port_net_lag_active, __ATOMIC_ACQUIRE);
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
	port_net_lag_unlock();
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
		port_net_lag_unlock();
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
	unsigned int start;
	if (!port_net_lag_on())
		return port_net_host_wait(count, sockets, wanted, ready, milliseconds);
	start = port_net_milliseconds();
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
				port_net_lag_unlock();
			}
			found += ready[i] != 0;
		}
		if (found || (milliseconds >= 0 && now - start >= (unsigned int)milliseconds))
			return found;
		port_net_host_pause();
	}
}

/* ---- the settings for broadcasts ---- */

/* PORT_ONLINE_BROADCAST and PORT_ONLINE_LINK_BASES (online_host.h); a
   value that does not read whole is left out */
static void port_net_read_broadcast_settings(void)
{
	const char *names = getenv("PORT_ONLINE_BROADCAST");
	const char *list = getenv("PORT_ONLINE_LINK_BASES");
	port_net_named_count = 0;
	while (names && *names && port_net_named_count < PORT_NET_NAMED_MAX)
	{
		/* one entry; its blanks go, and one too long to be an address
		   does not read */
		char text[17];
		size_t length = 0;
		for (; *names && *names != ','; names++)
		{
			if (*names != ' ' && length < sizeof(text) - 1)
				text[length++] = *names;
		}
		text[length] = 0;
		if (length && length < sizeof(text) - 1 && port_net_host_ipv4(text, port_net_named[port_net_named_count]))
			port_net_named_count++;
		if (*names)
			names++;
	}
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
}

/* ---- the machine's cards ---- */

static struct port_net_card port_net_cards[PORT_NET_CARDS_MAX];
static int port_net_card_count = -1;      /* -1: the host did not say, or was not asked yet */
static unsigned char port_net_way_out[4]; /* the card the system sends to far hosts from; zeros: it has no way there */
static struct timespec port_net_cards_looked;

static void port_net_look_at_cards(void)
{
	port_net_card_count = port_net_host_cards(port_net_cards, PORT_NET_CARDS_MAX);
	if (port_net_card_count <= 0 || port_net_host_way_out(port_net_way_out))
		memset(port_net_way_out, 0, 4);
	clock_gettime(CLOCK_MONOTONIC, &port_net_cards_looked);
}

/* what is asked for every datagram looks at the host's cards once a second */
static void port_net_know_cards(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	if (port_net_card_count < 0 || now.tv_sec != port_net_cards_looked.tv_sec)
		port_net_look_at_cards();
}

static int port_net_is_zero(const unsigned char *address)
{
	return !(address[0] | address[1] | address[2] | address[3]);
}

void port_net_card_broadcast(struct port_net_card *card, int broadcasts)
{
	int k;
	for (k = 0; k < 4; k++)
		card->broadcast[k] = broadcasts ? (unsigned char)(card->address[k] | ~card->mask[k]) : 0;
	/* a network of one or two machines has no such address, and without a
	   mask there is nothing to work one out from */
	if (port_net_is_zero(card->mask) || card->mask[3] >= 254)
		memset(card->broadcast, 0, 4);
}

int port_net_best_address(unsigned char *address)
{
	int i, best = 0;
	port_net_look_at_cards();
	for (i = 0; i < port_net_card_count; i++)
	{
		const struct port_net_card *card = &port_net_cards[i];
		int worth = port_net_interface_worth(card->address, !port_net_is_zero(card->broadcast),
			!memcmp(card->address, port_net_way_out, 4));
		if (worth > best)
		{
			best = worth;
			memcpy(address, card->address, 4);
		}
	}
	return best ? 0 : -1;
}

/* the card that holds address, as they were at the last look, or NULL */
static const struct port_net_card *port_net_card_of(const unsigned char *address)
{
	int i;
	for (i = 0; i < port_net_card_count; i++)
	{
		if (!memcmp(port_net_cards[i].address, address, 4))
			return &port_net_cards[i];
	}
	return NULL;
}

int port_net_holds_address(const unsigned char *address)
{
	port_net_look_at_cards();
	return port_net_card_of(address) != NULL;
}

/* ---- the machine's name and its other addresses ---- */

static unsigned char port_net_name[PORT_NET_NAME];
static unsigned char port_net_others[PORT_NET_OTHERS * 4];

/* the PC's own part of the name, the same for the whole run: the sum of
   a hash of each card's hardware address, so that their order does not
   count */
static unsigned long long port_net_hardware_sum(void)
{
	static unsigned long long sum;
	unsigned char addresses[PORT_NET_CARDS_MAX * 6];
	int i, k, count;
	if (sum)
		return sum;
	count = port_net_host_hardware(addresses, PORT_NET_CARDS_MAX);
	for (i = 0; i < count; i++)
	{
		unsigned long long hash = 0xcbf29ce484222325ull;
		for (k = 0; k < 6; k++)
			hash = (hash ^ addresses[i * 6 + k]) * 0x100000001b3ull;
		sum += hash;
	}
	if (!sum && port_net_random(&sum, sizeof(sum)))
		sum = (unsigned long long)port_net_host_process() << 32 | port_net_milliseconds();
	return sum ? sum : (sum = 1);
}

/* the addresses of the other cards, at most PORT_NET_OTHERS; those that
   cannot broadcast come last: a private network's tunnel */
static void port_net_other_addresses(unsigned char *others)
{
	int i, broadcasts, count = 0;
	memset(others, 0, PORT_NET_OTHERS * 4);
	for (broadcasts = 1; broadcasts >= 0; broadcasts--)
	{
		for (i = 0; i < port_net_card_count && count < PORT_NET_OTHERS; i++)
		{
			if (port_net_is_zero(port_net_cards[i].broadcast) != broadcasts && memcmp(port_net_cards[i].address, port_net_address_bytes, 4))
				memcpy(others + 4 * count++, port_net_cards[i].address, 4);
		}
	}
}

/* whether a card has come with an address that the machine's does not name:
   a VPN that was started after the game. One that went is no matter */
static int port_net_card_came(void)
{
	unsigned char now[PORT_NET_OTHERS * 4];
	int i, k;
	port_net_other_addresses(now);
	for (i = 0; i < PORT_NET_OTHERS && !port_net_is_zero(now + 4 * i); i++)
	{
		for (k = 0; k < PORT_NET_OTHERS && memcmp(now + 4 * i, port_net_others + 4 * k, 4); k++)
			;
		if (k == PORT_NET_OTHERS)
			return 1;
	}
	return 0;
}

/* an address was taken: the name and the others that go with it */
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
		unsigned long long hash = (port_net_hardware_sum() ^ port_net_base) * 0x100000001b3ull;
		hash ^= hash >> 32;
		for (i = 0; i < PORT_NET_NAME; i++)
			port_net_name[i] = (unsigned char)(hash >> (8 * i));
		/* as a hardware address that was made up says of itself */
		port_net_name[0] = (unsigned char)((port_net_name[0] & 0xfc) | 2);
	}
	port_net_other_addresses(port_net_others);
}

/* ---- the port base ---- */

/* With every base taken, a bind of the default one's ports fails as the
   default base did, without trying a port its owner may still be on the
   way to. */
int PORT_NET_CALL port_net_bind(int s, const struct port_net_address *address)
{
	unsigned int port = address && address->family == PORT_NET_FAMILY_IPV4 ? port_read_be16(address->port) : 0;
	if (port_net_base_error && port >= PORT_NET_PORT_BASE_DEFAULT + 1000 && port <= PORT_NET_PORT_BASE_DEFAULT + 1006)
		return port_net_record(PORT_NET_ERROR_OTHER, port_net_base_error);
	if (port_net_host_bind(s, address, 0))
		return -1;
	if (port_net_refused.said && port && port == port_net_refused.port)
		port_net_bind_again("the port", port, port);
	return 0;
}

/* Neither the game nor the probes use 1003. Take it first, before
   trying any port another copy might be about to bind. Give it up last
   on failure, and on success let the system close it when the copy ends. */
static int port_net_claim_base(unsigned int base)
{
	static const unsigned int ports[] = { 1003, 1000, 1001, 1002, 1004, 1005, 1006 };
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

/* takes the base the setting names: 0, or -1 without one that can be taken */
static int port_net_take_given_base(void)
{
	static int said;
	const char *text = getenv("PORT_ONLINE_PORT_BASE");
	char *end;
	unsigned long value;
	if (!text || !*text)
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
		port_net_bind_again("a set of ports", port_net_base + 1000, port_net_base + 1006);
	}
	if (port_net_base != PORT_NET_PORT_BASE_DEFAULT && port_net_base != told)
	{
		told = port_net_base;
		fprintf(stderr, "port online: another program on this PC has the ports %u to %u; this copy takes %u to %u\n",
			PORT_NET_PORT_BASE_DEFAULT + 1000, PORT_NET_PORT_BASE_DEFAULT + 1006, port_net_base + 1000, port_net_base + 1006);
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
	port_write_be16(first.port, PORT_NET_PORT_BASE_DEFAULT + 1000);
	port_net_host_set_last(PORT_NET_ERROR_OTHER, port_net_base_error);
	port_net_report_bind(1000, &first);
	port_net_host_set_last(reason, detail);
	return 1;
}

/* PORT_ONLINE_ADDRESS; on a phone the network is off unless it is asked for */
static const char *port_net_address_setting(void)
{
	const char *text = getenv("PORT_ONLINE_ADDRESS");
#ifdef __ANDROID__
	if (!text)
		return "off";
#endif
	return text;
}

/* takes the address the setting names. A wrong one is no reason to take
   another behind the player's back: it is said, once and without the address,
   which is the player's own, and the game tells of a network that is not
   there */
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
	else if (!said && parsed[0] != 127 && !port_net_holds_address(parsed))
		fputs("port online: this PC does not have the address that PORT_ONLINE_ADDRESS names now, so the others are not "
			"found. Write its present one there, or take the setting out: then the game chooses\n", stderr);
	said = 1;
}

/* reads the settings at the first call, and at the first one after each
   start of the network (port_net_reload) */
void port_net_know_settings(void)
{
	const char *text = port_net_address_setting();
	int reason = port_net_host_last_reason(), detail = port_net_host_last_detail();
	if (port_net_settings_read)
		return;
	/* a copy without a network takes no ports from another */
	if (!text || strcmp(text, "off"))
		port_net_choose_base();
	port_net_host_set_last(reason, detail);
	port_net_read_broadcast_settings();
	port_net_read_lag_settings();
	port_voice_read_settings();
	port_net_address_given = text && *text;
	port_net_address_found = 0;
	if (port_net_address_given)
		port_net_take_given(text);
	else
	{
		port_net_address_found = port_net_best_address(port_net_address_bytes) == 0;
		clock_gettime(CLOCK_MONOTONIC, &port_net_scanned);
		port_net_address_missed = 0;
	}
	port_net_take_address();
	port_net_settings_read = 1;
}

/* the look at the interfaces, once a second (online_host.h): the address
   stays the port's while an interface holds it, with a session on while
   any is up, and for a while longer, counted from the first look that misses
   it (a game that loads a map does not look for many seconds). With no
   session on it is given up for a better one, or when a card came that the
   others are to know of. That leaves the port without an address until the
   next look, so the game sees the link go down and stops its transport
   before it starts again: the game asks for its own address only then
   (transport_title_address_update 0x7a9b0) */
static void port_net_look(time_t now)
{
	unsigned char other[4];
	if (!port_net_address_found)
	{
		port_net_address_found = port_net_best_address(port_net_address_bytes) == 0;
		port_net_address_missed = 0;
		port_net_take_address();
		return;
	}
	if (port_net_holds_address(port_net_address_bytes) || (port_net_address_kept && port_net_card_count > 0))
	{
		port_net_address_missed = 0;
		if (port_net_address_kept || port_net_best_address(other) ||
			(!memcmp(other, port_net_address_bytes, 4) && !port_net_card_came()))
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
		port_net_know_settings();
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

/* whether the system has a way of its own to an address, and not the one to
   far hosts. A VPN can give each PC an address alone in its network, and a
   way to each other PC's: those are near, though no card's network holds them */
static int port_net_has_own_way(const unsigned char *address)
{
	unsigned char from[4];
	return !port_net_host_way_to(address, from) && port_net_card_of(from) && memcmp(from, port_net_way_out, 4);
}

int PORT_NET_CALL port_net_place(const unsigned char *address)
{
	int i, k;
	port_net_know_cards();
	if (port_net_card_of(address) || (port_net_address_found && !memcmp(address, port_net_address_bytes, 4) && port_net_address_given))
		return PORT_NET_PLACE_OWN;
	for (i = 0; i < port_net_card_count; i++)
	{
		const struct port_net_card *card = &port_net_cards[i];
		if (!memcmp(address, card->broadcast, 4))
			return PORT_NET_PLACE_NOBODY;
		for (k = 0; k < 4 && !((address[k] ^ card->address[k]) & card->mask[k]); k++)
			;
		if (k == 4 && !port_net_is_zero(card->mask))
			return PORT_NET_PLACE_NEAR;
	}
	for (i = 0; i < port_net_named_count; i++)
	{
		if (!memcmp(address, port_net_named[i], 4))
			return PORT_NET_PLACE_NAMED;
	}
	if (address[0] == 127 && port_net_address_bytes[0] != 127)
		return PORT_NET_PLACE_NOBODY;
	return port_net_has_own_way(address) ? PORT_NET_PLACE_NEAR : PORT_NET_PLACE_FAR;
}

/* the lines of one kind that are still to be written */
#define PORT_NET_REPORTS 16

void PORT_NET_CALL port_net_report_heard(const unsigned char *address, unsigned int base)
{
	static int left = PORT_NET_REPORTS;
	if (left <= 0)
		return;
	left--;
	fprintf(stderr, "port online: heard another copy of the game at %u.%u.%u.%u (its ports: %u and on)\n",
		address[0], address[1], address[2], address[3], base + 1000);
	fflush(stderr);
}

void PORT_NET_CALL port_net_report_other_version(const unsigned char *address)
{
	static unsigned char told[4][4];
	static int count;
	int i;
	for (i = 0; i < count; i++)
	{
		if (!memcmp(told[i], address, 4))
			return;
	}
	if (count == 4)
		return;
	memcpy(told[count++], address, 4);
	fprintf(stderr, "port online: ERROR: the copy of the game at %u.%u.%u.%u was built from another state of the port: the two "
		"cannot play together. Everybody needs the same one.\n", address[0], address[1], address[2], address[3]);
	fflush(stderr);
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

/* one more address for port_net_broadcast, with each base */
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

int PORT_NET_CALL port_net_broadcast(struct port_net_way *ways, int room)
{
	static const unsigned char everywhere[4] = { 255, 255, 255, 255 }, this_pc[4] = { 127, 255, 255, 255 };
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
		return port_net_add_ways(ways, 0, room, this_pc, bases, base_count);
	port_net_know_cards();
	for (i = 0; i < port_net_card_count; i++)
	{
		const struct port_net_card *card = &port_net_cards[i];
		if (!port_net_is_zero(card->broadcast) && (!port_net_address_given || !memcmp(card->address, host, 4)))
			count = port_net_add_ways(ways, count, room, card->broadcast, bases, base_count);
	}
	return count ? count : port_net_add_ways(ways, 0, room, everywhere, bases, base_count);
}

unsigned int PORT_NET_CALL port_net_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned int)now.tv_sec * 1000u + (unsigned int)(now.tv_nsec / 1000000);
}

/* ---- the online service trace (PORT_ONLINE_TRACE, online_host.h) ---- */

static pthread_once_t port_net_trace_once = PTHREAD_ONCE_INIT;
static int port_net_trace_state, port_net_packets_state;
static unsigned int port_net_trace_start;

static void port_net_trace_setup(void)
{
	const char *text = getenv("PORT_ONLINE_TRACE");
	port_net_trace_state = text && *text && strcmp(text, "0") != 0;
	text = getenv("PORT_ONLINE_TRACE_PACKETS");
	port_net_packets_state = text && *text && strcmp(text, "0") != 0;
	port_net_trace_start = port_net_milliseconds();
}

#define PORT_NET_TRACE_DEPTH 4
#define PORT_NET_TRACE_SPAN 0x10000u   /* how far above a frame the next one may lie */

void PORT_NET_CALL port_net_trace(const char *name, const void *frame, unsigned long count)
{
	const unsigned char *link = (const unsigned char *)frame;
	char chain[PORT_NET_TRACE_DEPTH * 16 + 1];
	size_t used = 0;
	int depth;
	pthread_once(&port_net_trace_once, port_net_trace_setup);
	if (!port_net_trace_state || (count > 16 && (count & (count - 1)) != 0))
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

/* how many of a datagram's first bytes the trace shows: 16, so a short
   message shows whole (a channel's close, 12 bytes, ends with its reason) */
#define PORT_NET_TRACE_BYTES 16

void PORT_NET_CALL port_net_trace_packet(int what, int s, const struct port_net_frame *frame,
	const void *buffer, int length, const struct port_net_address *peer, int result)
{
	static const char *const kinds[] = { "?", "plain", "secure", "qos-probe", "qos-reply", "hello" };
	static const char *const whats[] = { "send", "recv", "drop (no port header)", "drop (key not registered)",
		"drop (no room for the sender)", "drop (unknown kind)", "drop (nothing after the header)",
		"drop (not from its sender)", "not sent (no such peer)", "drop (for another machine)", "drop (came before)" };
	char kind[16], head[PORT_NET_TRACE_BYTES * 2 + 1], where[32], failed[24];
	const unsigned char *bytes = (const unsigned char *)buffer;
	int i, shown;
	pthread_once(&port_net_trace_once, port_net_trace_setup);
	if (!port_net_packets_state)
		return;
	if (frame && frame->kind >= 1 && frame->kind <= PORT_NET_FRAME_HELLO)
		snprintf(kind, sizeof(kind), "%s", kinds[frame->kind]);
	else
		snprintf(kind, sizeof(kind), "kind %d", frame ? frame->kind : -1);
	shown = length > PORT_NET_TRACE_BYTES ? PORT_NET_TRACE_BYTES : length;
	for (i = 0; i < shown && bytes; i++)
		snprintf(head + i * 2, sizeof(head) - (size_t)i * 2, "%02x", bytes[i]);
	head[bytes && shown > 0 ? shown * 2 : 0] = 0;
	if (peer && peer->family == PORT_NET_FAMILY_IPV4)
		snprintf(where, sizeof(where), "%u.%u.%u.%u:%u", peer->address[0], peer->address[1], peer->address[2],
			peer->address[3], port_read_be16(peer->port));
	else
		snprintf(where, sizeof(where), "%s:%u", peer ? "ipv6" : "?",
			peer ? port_read_be16(peer->port) : 0u);
	failed[0] = 0;
	if (result < 0)
		snprintf(failed, sizeof(failed), " (failed, %d)", port_net_host_last_reason());
	fprintf(stderr, "port online: packet %s s=%d %s %d bytes%s %s %s [%s] at %u ms\n",
		what >= 0 && what <= PORT_NET_TRACE_DROP_AGAIN ? whats[what] : "?", s, kind, length, failed,
		what == PORT_NET_TRACE_SEND || what == PORT_NET_TRACE_NO_PEER ? "to" : "from", where, head,
		port_net_milliseconds() - port_net_trace_start);
	fflush(stderr);
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_host_offline;

#endif
