/* port: a worse link than the host's own, for tests (PORT_ONLINE_LAG,
   online_host.h). Host code, shared by every host (online_host.c).

   Start with port_net_lag_read_frame for a read and port_net_lag_wait
   for a wait. Both use port_net_lag_take to put incoming datagrams in
   one list for all sockets, in order of delivery time.

   Every datagram is taken from the host's socket as soon as the game
   looks, and kept until its time has come: the delay and a random part of
   the jitter, so a datagram can overtake an earlier one. Some are dropped.
   With the same setting the far end's copy does the same with what this
   one sends, so the round trip adds twice the fixed delay plus the jitter
   from each end. With PORT_NET_LAG_ROOM datagrams
   kept, what comes stays in the host's buffer, and is lost when that is
   full, as on a real link. */

#ifdef PORT_ONLINE_NATIVE

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/host_settings.h"
#include "online_host.h"
#include "online_host_system.h"

#define PORT_NET_LAG_ROOM 4096
#define PORT_NET_LAG_MAX_MS 10000     /* applies separately to delay and jitter */
#define PORT_NET_LAG_DATAGRAM_BYTES 0x10000  /* read a whole datagram before applying the caller's limit */
#define PORT_NET_LAG_LOSS_SCALE 1000   /* loss is measured in parts per thousand */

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

/* gives the lock back, and notes for port_net_lag_on whether the link is a
   worse one, or something still waits in the list: a reader on the ordinary
   link takes no lock */
static void port_net_lag_unlock(void)
{
	int active = port_net_lag_delay || port_net_lag_jitter || port_net_lag_loss || port_net_lag_first;
	__atomic_store_n(&port_net_lag_active, active, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&port_net_lag_lock);
}

/* Reads the delay, jitter and loss for incoming datagrams from PORT_ONLINE_LAG.
   A malformed or out-of-range value turns all three off. */
void port_net_lag_read_settings(void)
{
	static const unsigned int most[3] = { PORT_NET_LAG_MAX_MS, PORT_NET_LAG_MAX_MS, PORT_NET_LAG_LOSS_SCALE };
	const char *text = port_setting("PORT_ONLINE_LAG");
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

/* Returns 1 if delay, jitter or loss is on or if any datagram is still
   waiting under an earlier setting. Otherwise returns 0. */
int port_net_lag_on(void)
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

/* Takes every datagram the host has for a socket. Some are dropped. The rest go
   into the list, each with the time it is due. It ends when the host has no
   more, when the list is full or when the socket fails. The calling thread's
   last failure tells why: WOULD_BLOCK for the first two, the socket's own
   reason for the third. The caller holds the lock. */
static void port_net_lag_take(int s, unsigned int now)
{
	static unsigned char data[PORT_NET_LAG_DATAGRAM_BYTES];
	struct port_net_frame frame;
	struct port_net_address from;
	for (;;)
	{
		struct port_net_lag_item *item, *later, **at;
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
		if (port_net_lag_loss && port_net_lag_random(PORT_NET_LAG_LOSS_SCALE) < port_net_lag_loss)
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
		/* What stands behind it in the list came before it. If one of those is
		   for the same socket, the new datagram overtakes it. */
		for (later = item->next; later && later->s != s; later = later->next)
			;
		if (later)
			port_net_lag_seen.overtaking++;
	}
}

/* the place in the list of a socket's first datagram, or NULL when its time
   has not come */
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

void port_net_lag_forget(int s)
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

int port_net_lag_read_frame(int s, struct port_net_frame *frame, void *buffer, int length, struct port_net_address *from)
{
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
			return read;
		}
		/* nothing more, no room in the list, or the socket's own failure */
		if (port_net_host_last_reason() != PORT_NET_ERROR_WOULD_BLOCK)
			return -1;
		if (port_net_host_is_nonblocking(s))
			return port_net_record(PORT_NET_ERROR_WOULD_BLOCK, port_net_host_would_wait());
		port_net_host_pause();
	}
}

/* Waits for the requested sockets and returns the number ready, 0 on
   timeout or -1 on failure. Each check takes the host's results but
   replaces the read result for each datagram socket. That socket is
   readable only when a queued datagram is due. The checks repeat because
   a datagram can become due without any new activity on the socket. */
int port_net_lag_wait(int count, const int *sockets, const unsigned char *wanted, unsigned char *ready, int milliseconds)
{
	unsigned int start = port_net_milliseconds();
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

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_host_lag_offline;

#endif
