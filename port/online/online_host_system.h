/* port: the calls the host files make to one another. online_host.c reads
   the settings and chooses addresses and ports. online_host_cards.c keeps
   the latest list of network cards. online_host_lag.c and online_host_trace.c
   serve the tests. The headset is in voice_headset.c.

   online_host_windows.c and online_host_posix.c supply sockets, errors,
   interfaces and random bytes. On Android, online_host_android.c supplies
   the calls that differ from desktop POSIX, including the app's switch
   and the choice of a local network for each datagram.
   The tests online_windows_test.c, online_host_parts_test.c and
   network_cards_test.c also include this header, as does the PC check
   (port/runtime/windows/pc_check_network.c).

   The host's part defines these calls of online_host.h directly:
   open, connect, send and receive on a stream, the options, shutdown,
   blocking or not, random bytes.

   What the game's callers need from a host's part (they are named in
   online_sockets.cpp):
   - a socket that is waiting (a non-blocking read with nothing there, or a
     connection still being made) fails with the reason WOULD_BLOCK; the
     game then tries again later or waits for the connection;
   - an interruption reported to the caller is also WOULD_BLOCK.
     A POSIX wait retries an interrupted poll. On Windows a send for
     which the system has no room at the moment gives WOULD_BLOCK too.
   - no route to the peer is UNREACHABLE. On Windows this also covers
     a network or host that is down. On Android it covers a lost Wi-Fi
     source too. Every other failure is OTHER.
   - a connection attempt that failed shows in a wait's error set, and one
     that worked in its write set;
   - writing to a connection the peer has closed fails; it never stops the
     program (the host would otherwise send a signal). */
#ifndef PORT_ONLINE_HOST_SYSTEM_H
#define PORT_ONLINE_HOST_SYSTEM_H

#ifdef PORT_ONLINE_NATIVE

#include "../runtime/host_settings.h"
#include "online_host.h"
#include <string.h>

/* ---- what the shared part gives the others ---- */

/* Reports how many entries in a setting's list the port cannot use.
   Pass the count in parts and a description of valid entries in wanted.
   Give each setting its own flag, initially zero. The first report sets
   *said to 1. A zero count or a set flag suppresses the report.
   The report leaves out the player's entries to keep them private. */
void port_net_report_unread(int *said, const char *setting, int parts, const char *wanted);

/* records the calling thread's failure and returns -1; a detail of 0
   becomes the host's number for a wrong argument */
int port_net_record(int reason, int detail);

/* sees to it that the settings are read (online_host.c), the headset's among
   them, which voice_headset.c reads */
void port_net_know_settings(void);
void port_voice_read_settings(void);

/* ---- the worse link: a simulated bad connection for tests (online_host_lag.c) ----

   While it is on, port_net_lag_read_frame and port_net_lag_wait stand in for
   port_net_host_read_frame and port_net_host_wait. */

void port_net_lag_read_settings(void);
/* Returns 1 if delay, jitter or loss is on or if any datagram is still
   waiting under an earlier setting. Otherwise returns 0. */
int port_net_lag_on(void);
/* drops what is kept for a socket that is being closed */
void port_net_lag_forget(int s);
int port_net_lag_read_frame(int s, struct port_net_frame *frame, void *buffer, int length, struct port_net_address *from);
int port_net_lag_wait(int count, const int *sockets, const unsigned char *wanted, unsigned char *ready, int milliseconds);

/* ---- what the host's part gives: failures ---- */

/* the calling thread's last failure, kept for each thread */
void port_net_host_set_last(int reason, int detail);
int port_net_host_last_reason(void);
int port_net_host_last_detail(void);

/* the host's error numbers for a wrong argument and for a call that
   would have to wait */
int port_net_host_invalid(void);
int port_net_host_would_wait(void);

/* one of the host's error numbers in words, for a message (at most size
   bytes, the zero included) */
void port_net_host_error_text(int detail, char *text, int size);

/* ---- its sockets ---- */

/* closes the host's socket: 0, or -1 with the failure recorded */
int port_net_host_close(int s);

/* Binds the socket to address. Returns 0 on success or -1 with the
   failure recorded. Set choosing when a fresh socket tests a candidate
   port base. In that case the socket must have the port to itself. */
int port_net_host_bind(int s, const struct port_net_address *address, int choosing);

/* a datagram with the port's header in front (online_host.h's
   port_net_send_frame and port_net_receive_frame, the arguments already
   checked but for the address). With no_wait the read never waits,
   whatever the socket's own way: nothing there is a failure with the
   reason WOULD_BLOCK. */
int port_net_host_send_frame(int s, const struct port_net_frame *frame, const void *buffer,
	int length, const struct port_net_address *to);
int port_net_host_read_frame(int s, struct port_net_frame *frame, void *buffer,
	int length, struct port_net_address *from, int no_wait);

/* One wait combines the game's read, write and error sets of 64 sockets each (xtl_net.h). */
#define PORT_NET_WAIT_MAX (3 * 64)

/* online_host.h's port_net_wait on the host's sockets alone */
int port_net_host_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds);

/* 1 for a datagram socket, 0 for any other; 1 for a socket that does not
   wait or is unknown, 0 for one that waits */
int port_net_host_is_datagram(int s);
int port_net_host_is_nonblocking(int s);

/* Returns the number of this process. It goes into the seed of the worse
   link's random numbers. With the clock it also replaces the random number
   for the machine's name when the random source fails. */
unsigned int port_net_host_process(void);
/* a pause of about a millisecond */
void port_net_host_pause(void);

/* ---- the machine's network cards ---- */

/* A card with an IPv4 address that is up (on a POSIX host: and running) and
   is not the loopback one. The broadcast address is worked out from the mask,
   and is zeros for one that cannot broadcast or whose network has no room for
   one */
struct port_net_card
{
	unsigned char address[4];
	unsigned char mask[4];
	unsigned char broadcast[4];
#ifdef __ANDROID__
	unsigned int interface_index;
#endif
};
#define PORT_NET_CARDS_MAX 32

/* whether an address is 0.0.0.0, which stands for none */
static __inline int port_net_is_zero(const unsigned char *address)
{
	return !(address[0] | address[1] | address[2] | address[3]);
}

/* Compare only the bits selected by the mask. A zero mask matches every address. */
static __inline int port_net_same_subnet(const unsigned char *a, const unsigned char *b, const unsigned char *mask)
{
	int i;
	for (i = 0; i < 4; i++)
		if ((a[i] ^ b[i]) & mask[i])
			return 0;
	return 1;
}

/* online_host_cards.c's: fills in a card's broadcast address from its other two
   and whether it can broadcast */
void port_net_card_broadcast(struct port_net_card *card, int broadcasts);

/* The worker asks for at most room cards. Returns their count, or -1
   when the host does not say. The game's thread uses the separate call
   below, both at first and if the worker cannot start. */
int port_net_host_cards(struct port_net_card *cards, int room);

/* ---- the first list and the address settings ---- */

/* The desktops share these answers. On Android the game starts with
   no cards, and only the app's switch can enable address selection.
   A null setting means automatic selection. A null fallback means no
   broadcast when none of the cards has a broadcast address. */
#ifdef __ANDROID__
int port_net_host_cards_on_game_thread(struct port_net_card *cards, int room);
const char *port_net_host_address_setting(void);
const char *port_net_host_broadcast_setting(void);
const unsigned char *port_net_host_broadcast_fallback(void);
#else
static __inline int port_net_host_cards_on_game_thread(struct port_net_card *cards, int room)
{
	return port_net_host_cards(cards, room);
}

static __inline const char *port_net_host_address_setting(void)
{
	return port_setting("PORT_ONLINE_ADDRESS");
}

static __inline const char *port_net_host_broadcast_setting(void)
{
	return port_setting("PORT_ONLINE_BROADCAST");
}

static __inline const unsigned char *port_net_host_broadcast_fallback(void)
{
	static const unsigned char everywhere[4] = { 255, 255, 255, 255 };
	return everywhere;
}
#endif

/* ---- the machine's name and routes ---- */

/* the hardware addresses of the cards that have an IPv4 address (on Windows:
   of every card that may have one), 6 bytes each, at most room of them: how
   many (0 when the host does not say) */
int port_net_host_hardware(unsigned char *addresses, int room);
/* Finds the local IPv4 address the system uses to reach the address in to.
   Returns 0 with the address in from, or -1 if the lookup fails.
   A missing route is one possible cause. */
int port_net_host_way_to(const unsigned char *to, unsigned char *from);
/* the same for far hosts: 192.0.2.1 stands for them, an address set aside
   for documents that no network of a player's has */
static __inline int port_net_host_way_out(unsigned char *from)
{
	static const unsigned char far_host[4] = { 192, 0, 2, 1 };
	return port_net_host_way_to(far_host, from);
}

/* Rates a card as the first of the machine's addresses, from 1 to 8. The
   card with the highest rating is taken, the first of them if several share
   it. No card rates 0, so a caller can start from 0 for "none found".
   broadcasts and way_out are 0 or 1. What counts, the weightiest first:
   - whether it can broadcast: a private network's tunnel cannot, and comes
     last though the system may send everything through it;
   - whether it is the way out, the one the system sends to far hosts from: a
     virtual machine's network is not;
   - whether its address was given to it: one of 169.254.x.y a card gave
     itself.
   By default a search for games goes out on the cards that can broadcast,
   and up to PORT_NET_OTHERS other addresses are told beside this one. */
static __inline int port_net_interface_worth(const unsigned char *own, int broadcasts, int way_out)
{
	return 1 + !(own[0] == 169 && own[1] == 254) + 2 * way_out + 4 * broadcasts;
}

/* the cards as the host gave them at one time */
struct port_net_card_list
{
	unsigned int check_number;            /* When this number changes, the game checks its address again.
	                                       Starts at 1. Each new list adds one. While a request is pending,
	                                       a check also adds one if at least a second has passed since the
	                                       last such increase or the last result from the worker. */
	int count;                            /* how many cards; -1: the host did not say */
	struct port_net_card cards[PORT_NET_CARDS_MAX];
	unsigned char way_out[4];             /* the card the system sends to far hosts from; zeros: none was found */
};

/* Returns the latest list of network cards for the game to use.
   Only the game's own thread may call port_net_newest_cards.
   The list stays unchanged until the next call. Once the first list
   and a worker thread are available, the game never waits for the host.
   On Android even the first list comes from the worker.
   See the start of online_host_cards.c for when the worker asks again.

   port_net_ask_for_cards makes the game's own request. It sets the
   count and way_out and fills the cards counted, leaving check_number
   to the caller. */
const struct port_net_card_list *port_net_newest_cards(void);
void port_net_ask_for_cards(struct port_net_card_list *list);
/* Returns the PC's part of the machine's name. It is 0 until the first
   list with a card arrives and stays the same for the rest of the run.
   The thread that gets the list also gets the hardware addresses so the
   game need not wait for them separately. If their hashes add up to 0,
   the port uses a random number or, if that fails, the process ID and
   the clock. */
unsigned long long port_net_hardware_sum(void);
/* the address of the best card, 0 with it (4 bytes, network order), -1 with
   none; and the card that holds an address, or NULL */
int port_net_best_address(const struct port_net_card_list *list, unsigned char *address);
const struct port_net_card *port_net_card_of(const struct port_net_card_list *list, const unsigned char *address);

/* Reads an IPv4 address in dotted form. Returns 1 with the 4 bytes (network
   order) in address when the text is four numbers from 0 to 255 with dots
   between them and nothing else. A number with an extra zero in front is
   refused. Returns 0 for any other text and leaves address alone. Here, and not in
   online_host.c, for the PC check (port/runtime/windows/pc_check_network.c),
   which links the Windows part without the shared one */
static __inline int port_net_host_ipv4(const char *text, unsigned char *address)
{
	unsigned char bytes[4];
	int part;
	for (part = 0; part < 4; part++)
	{
		unsigned int value = 0;
		int digits = 0;
		while (*text >= '0' && *text <= '9')
		{
			if (digits && !value)
				return 0;
			value = value * 10 + (unsigned int)(*text++ - '0');
			if (++digits > 3 || value > 255)
				return 0;
		}
		if (!digits || *text != (part < 3 ? '.' : 0))
			return 0;
		if (part < 3)
			text++;
		bytes[part] = (unsigned char)value;
	}
	memcpy(address, bytes, 4);
	return 1;
}

#ifdef _WIN32
/* Replaces a socket library function with call for subsequent calls
   from this host code. online_windows_test.c and the PC check
   (port/runtime/windows/pc_check_network.c) use it to simulate failures.
   name is the library's own name for the function, such as "WSAIoctl".
   If was is nonnull, it receives the previous
   function pointer. Returns 1 on replacement or 0 if the library is
   unavailable or this host code has no function by that name. */
int port_net_host_stand_in(const char *name, void *call, void *was);
#endif

#endif /* PORT_ONLINE_NATIVE */

#endif
