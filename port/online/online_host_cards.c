/* port: this PC's network cards, as the host said last (online_host_system.h).

   The host can take seconds over its list: while any program of the PC makes or
   changes a network, everybody who asks waits. The game must not stand still
   for that, or its friends' lists drop it. A worker thread asks the host
   at most once a second while the game checks the list. The game keeps
   using the old list while the request is pending. It takes the new list
   on the first call to port_net_newest_cards after the worker answers.

   The game's thread asks for the first list and, if the worker cannot
   start, for each later list too. On a desktop that gives the game an
   address to start with. On Android the game gets an empty list until
   the worker answers. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "../runtime/host_faults.h" /* port_host_fault_stack */
#include "online_host.h"
#include "online_host_system.h"

/* ---- what the cards say ---- */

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

int port_net_best_address(const struct port_net_card_list *list, unsigned char *address)
{
	int i, best = 0;
	for (i = 0; i < list->count; i++)
	{
		const struct port_net_card *card = &list->cards[i];
		int worth = port_net_interface_worth(card->address, !port_net_is_zero(card->broadcast),
			!memcmp(card->address, list->way_out, 4));
		if (worth > best)
		{
			best = worth;
			memcpy(address, card->address, 4);
		}
	}
	return best ? 0 : -1;
}

const struct port_net_card *port_net_card_of(const struct port_net_card_list *list, const unsigned char *address)
{
	int i;
	for (i = 0; i < list->count; i++)
	{
		if (!memcmp(list->cards[i].address, address, 4))
			return &list->cards[i];
	}
	return NULL;
}

/* port_net_hardware_sum's; 0: not known yet. Written once, before the game takes the first list with a card in it */
static unsigned long long port_net_hardware;

/* Return a nonzero sum independent of the order of the cards. Hash all
   six bytes of each hardware address with FNV-1a, including any zeros.
   For a zero sum use a random number, or the process ID and time if
   the random source fails. Replace a final zero with one. */
static unsigned long long port_net_compute_hardware_sum(void)
{
	enum { address_bytes = 6 };
	unsigned long long sum = 0;
	unsigned char addresses[PORT_NET_CARDS_MAX * address_bytes];
	const int count = port_net_host_hardware(addresses, PORT_NET_CARDS_MAX);
	int i, k;
	for (i = 0; i < count; i++)
	{
		unsigned long long hash = 0xcbf29ce484222325ull;
		for (k = 0; k < address_bytes; k++)
			hash = (hash ^ addresses[i * address_bytes + k]) * 0x100000001b3ull;
		sum += hash;
	}
	if (!sum && port_net_random(&sum, sizeof(sum)))
		sum = (unsigned long long)port_net_host_process() << 32 | port_net_milliseconds();
	return sum ? sum : 1;
}

static void port_net_finish_card_list(struct port_net_card_list *list)
{
	if (list->count <= 0 || port_net_host_way_out(list->way_out))
		memset(list->way_out, 0, 4);
	/* (the same system answers this, and can take as long) */
	if (list->count > 0 && !port_net_hardware)
		port_net_hardware = port_net_compute_hardware_sum();
}

void port_net_ask_for_cards(struct port_net_card_list *list)
{
	list->count = port_net_host_cards_on_game_thread(list->cards, PORT_NET_CARDS_MAX);
	port_net_finish_card_list(list);
}

/* the sum that came with the first list with a card in it */
unsigned long long port_net_hardware_sum(void)
{
	return port_net_hardware;
}

/* ---- the thread that asks ---- */

/* Whose turn it is with port_net_cards_coming: the thread's while it asks, else
   the game's. The thread sleeps on the condition until there is something to ask */
enum { PORT_NET_CARDS_REST, PORT_NET_CARDS_ASKED, PORT_NET_CARDS_ANSWERED };
static int port_net_cards_turn = PORT_NET_CARDS_REST;
static struct port_net_card_list port_net_cards_coming;
static pthread_mutex_t port_net_cards_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_net_cards_wanted = PTHREAD_COND_INITIALIZER;

/* the thread: asks the host each time the game wants a list, and gives the turn back with the answer */
static void *port_net_cards_run(void *unused)
{
	(void)unused;
	port_host_fault_stack(); /* allow a stack overflow report here when the host supports it */
	for (;;)
	{
		pthread_mutex_lock(&port_net_cards_lock);
		while (__atomic_load_n(&port_net_cards_turn, __ATOMIC_ACQUIRE) != PORT_NET_CARDS_ASKED)
			pthread_cond_wait(&port_net_cards_wanted, &port_net_cards_lock);
		pthread_mutex_unlock(&port_net_cards_lock);
		port_net_cards_coming.count = port_net_host_cards(port_net_cards_coming.cards, PORT_NET_CARDS_MAX);
		port_net_finish_card_list(&port_net_cards_coming);
		__atomic_store_n(&port_net_cards_turn, PORT_NET_CARDS_ANSWERED, __ATOMIC_RELEASE);
	}
	return NULL;
}

/* whether the thread is there; the first call begins it */
static int port_net_cards_thread(void)
{
	static int state; /* 1: it runs, -1: it did not start */
	pthread_t thread;
	pthread_attr_t attributes;
	if (state)
		return state > 0;
	state = -1;
	if (pthread_attr_init(&attributes) != 0)
		return 0;
	if (pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0 &&
		pthread_attr_setstacksize(&attributes, 262144) == 0 &&
		pthread_create(&thread, &attributes, port_net_cards_run, NULL) == 0)
		state = 1;
	pthread_attr_destroy(&attributes);
	return state > 0;
}

/* ---- the game's list ---- */

#define PORT_NET_CARDS_EVERY 1000   /* milliseconds from one question to the next, at least */
#define PORT_NET_CARDS_LATE 10000   /* and when an answer that does not come is told of */

/* says once that the host does not answer. The game keeps the list it has */
static void port_net_cards_tell_late(void)
{
	static int said;
	if (said)
		return;
	said = 1;
	fprintf(stderr, "port online: the system has not answered for %d seconds which network cards this PC has. The game goes on with "
		"those it knows. It notices a network that comes or goes once the system answers again\n", PORT_NET_CARDS_LATE / 1000);
	fflush(stderr);
}

const struct port_net_card_list *port_net_newest_cards(void)
{
	static struct port_net_card_list newest;
	static unsigned int asked_at, looked_at; /* in milliseconds */
	const unsigned int now = port_net_milliseconds();
	const int turn = __atomic_load_n(&port_net_cards_turn, __ATOMIC_ACQUIRE);
	if (turn == PORT_NET_CARDS_ASKED)
	{
		if (now - asked_at >= PORT_NET_CARDS_LATE)
			port_net_cards_tell_late();
		/* The old list counts as a new look once a second. Without that,
		   port_net_look (online_host.c) would stop timing an address that
		   no card holds until the host answers. */
		if (now - looked_at >= PORT_NET_CARDS_EVERY)
		{
			newest.check_number++;
			looked_at = now;
		}
		return &newest;
	}
	if (turn == PORT_NET_CARDS_ANSWERED)
	{
		port_net_cards_coming.check_number = newest.check_number + 1;
		newest = port_net_cards_coming;
		looked_at = now;
		__atomic_store_n(&port_net_cards_turn, PORT_NET_CARDS_REST, __ATOMIC_RELAXED);
	}
	if (newest.check_number && now - asked_at < PORT_NET_CARDS_EVERY)
		return &newest;
	asked_at = now;
	if (newest.check_number && port_net_cards_thread())
	{
		pthread_mutex_lock(&port_net_cards_lock);
		__atomic_store_n(&port_net_cards_turn, PORT_NET_CARDS_ASKED, __ATOMIC_RELEASE);
		pthread_cond_signal(&port_net_cards_wanted);
		pthread_mutex_unlock(&port_net_cards_lock);
		return &newest;
	}
	port_net_ask_for_cards(&newest);
	newest.check_number++;
	return &newest;
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_host_cards_offline;

#endif
