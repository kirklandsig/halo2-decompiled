/* port: Tests whether the game keeps running while the system takes its
   time listing this PC's network cards (online_host_cards.c).
   Start at main for the test cases. See frame_has for the network calls
   and checks the test makes in one game frame.

   The test's own call stands in for the system's (a linker's wrap of
   port_net_host_cards): it gives made-up cards, and can keep the thread that
   asks for as long as the test wants. The port's clock is the test's too, and a
   frame moves it by 16 ms, so each check is exact on a busy PC.
   In the full test the route lookup opens a UDP socket but sends nothing. network_cards_test.py
   answers it without a socket on 64-bit Linux. PORT_ONLINE_PORT_BASE has
   to be set so that the port does not reserve game ports.

   With the word "late" the PC has no card at the start. With the word "alone" no
   thread starts (a wrap of pthread_attr_init), and the game asks for itself. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "online_host.h"
#include "online_host_system.h"

#ifdef CARD_TEST_NO_SOCKETS
/* The simulated cards have no route off their own networks. */
int __wrap_port_net_host_way_to(const unsigned char *to, unsigned char *from)
{
	(void)to;
	(void)from;
	return -1;
}

/* Only the full build needs the runtime's fault stack. */
int port_host_fault_stack(void) { return 0; }
/* The card test needs no headset settings. */
void port_voice_read_settings(void) {}
#endif

#define MAX_WAIT_FRAMES 60000
#define FRAME 16                          /* milliseconds */
#define FRAMES_IN(milliseconds) (((milliseconds) + FRAME - 1) / FRAME)

static int checks, passed;

/* counts a check and prints how it went */
static void check(int ok, const char *what)
{
	checks++;
	passed += ok != 0;
	printf("  %s: %s\n", ok ? "ok  " : "FAIL", what);
	fflush(stdout);
}

/* ---- what stands in for the system ---- */

static const struct port_net_card made_up[3] = {
	{ { 203, 0, 113, 5 }, { 255, 255, 255, 192 }, { 203, 0, 113, 63 } },
	{ { 198, 51, 100, 7 }, { 255, 255, 255, 0 }, { 198, 51, 100, 255 } },
	{ { 192, 0, 2, 9 }, { 255, 255, 255, 0 }, { 192, 0, 2, 255 } },
};
static const unsigned char friends_pc[4] = { 203, 0, 113, 6 };

static unsigned long game;                /* the test's own thread, which stands for the game's */
static int cards_there = 1;               /* how many of made_up the PC has */
static int held;                          /* 1: an answer to another thread waits until it is 0 again */
static int asked_by_game, asked_by_thread;
static int hardware_by_game, hardware_by_thread; /* the times each asked for the cards' hardware addresses */
static int waiting;                       /* 1: the thread that asks is kept so now */
static int no_threads;
#define CLOCK_START 5000
static unsigned int clock_now = CLOCK_START; /* the test's clock, in milliseconds */

/* a number of the calling thread's */
static unsigned long this_thread(void)
{
#ifdef _WIN32
	return port_host_thread_id();
#else
	return (unsigned long)pthread_self();
#endif
}

/* a number that both threads read and write */
static int seen(const int *value) { return __atomic_load_n(value, __ATOMIC_ACQUIRE); }
static void put(int *value, int to) { __atomic_store_n(value, to, __ATOMIC_RELEASE); }

/* gives the made-up cards, and keeps another thread than the game's for as long as the test holds the answer back */
int __wrap_port_net_host_cards(struct port_net_card *cards, int room)
{
	int count;
	(void)room;
	if (this_thread() == game)
		asked_by_game++;
	else
	{
		__atomic_add_fetch(&asked_by_thread, 1, __ATOMIC_ACQ_REL);
		if (seen(&held))
			put(&waiting, 1);
		while (seen(&held))
			port_net_host_pause();
		put(&waiting, 0);
	}
	count = seen(&cards_there);
	memcpy(cards, made_up, (size_t)count * sizeof(*cards));
	if (no_threads && count == 3)
		memset(cards[1].broadcast, 0, 4); /* a tunnel */
	return count;
}

/* Give no hardware address and count who asks, except in the
   single-threaded run which knows the six bytes of its card. */
int __wrap_port_net_host_hardware(unsigned char *addresses, int room)
{
	if (no_threads && room)
	{
		for (int i = 0; i < 6; i++)
			addresses[i] = (unsigned char)i;
		return 1;
	}
	if (this_thread() == game)
		hardware_by_game++;
	else
		__atomic_add_fetch(&hardware_by_thread, 1, __ATOMIC_ACQ_REL);
	return 0;
}

unsigned int PORT_NET_CALL __wrap_port_net_milliseconds(void) { return clock_now; }

int __real_pthread_attr_init(pthread_attr_t *attributes);
int __wrap_pthread_attr_init(pthread_attr_t *attributes)
{
	return no_threads ? -1 : __real_pthread_attr_init(attributes);
}

/* ---- the game ---- */

/* Advances the test clock by one frame and makes the game's network calls.
   Returns true if the game has the first card's address, sees the friend's
   PC as nearby and gets exactly networks broadcast destinations. */
static int frame_has(int networks)
{
	struct port_net_way ways[PORT_NET_WAYS_MAX];
	unsigned char address[4];
	unsigned int base;
	int there;
	clock_now += FRAME;
	port_net_link();
	there = !port_net_title(address, &base) && !memcmp(address, made_up[0].address, 4);
	return port_net_broadcast(ways, PORT_NET_WAYS_MAX) == networks && port_net_place(friends_pc) == PORT_NET_PLACE_NEAR && there;
}

/* Runs the requested number of frames and returns how many have the
   expected address and broadcast count and see the friend's PC as nearby. */
static int frames_have(int networks, int frames)
{
	int i, good = 0;
	for (i = 0; i < frames; i++)
		good += frame_has(networks);
	return good;
}

/* Count unsuccessful frames before the expected cards appear, up to MAX_WAIT_FRAMES. */
static int frames_until_ready(int networks)
{
	int frames;
	for (frames = 0; frames < MAX_WAIT_FRAMES && !frame_has(networks); frames++)
		port_net_host_pause();
	return frames;
}

/* Runs frames until the background thread asks for the list and has to wait.
   Returns true if the thread reaches that point and every frame passes.
   Each frame advances the test clock and pauses briefly in real time.
   Stop after MAX_WAIT_FRAMES or if the game asks for the list again itself. */
static int plays_until_asked(int networks)
{
	int i, good = 1;
	for (i = 0; i < MAX_WAIT_FRAMES && !seen(&waiting) && asked_by_game == 1; i++)
	{
		good = frame_has(networks) && good;
		port_net_host_pause();
	}
	return good && seen(&waiting);
}

/* ---- the checks ---- */

/* the game's first call has to have its list at once */
static void first_list(void)
{
	struct port_net_way way;
	unsigned base;
	check(frame_has(1) && asked_by_game == 1 && !seen(&asked_by_thread),
		"the first list is there when the game asks for it: the game's own thread has asked, once");
	check(!port_net_title(NULL, &base) && base == 30000 && port_net_broadcast(&way, 1) == 1 &&
		way.base == base && !memcmp(way.address, made_up[0].broadcast, 4),
		"our address and the first broadcast use the configured port base");
	/* Asking again with settings already known must leave the last error alone. */
	port_net_set_last(PORT_NET_ERROR_OTHER, 42);
	port_net_know_settings();
	check(port_net_last_reason() == PORT_NET_ERROR_OTHER && port_net_last_detail() == 42 && asked_by_game == 1,
		"the cached settings leave the last network error and the first card list alone");
	/* as in a session, in which a card that comes does not change the address */
	port_net_keep(1);
}

/* the system takes three seconds over a list, in which a card has come */
static void slow_answer(void)
{
	const int frames_in_three_seconds = FRAMES_IN(3000);
	int asked;
	put(&held, 1);
	asked = plays_until_asked(1);
	check(asked && frames_have(1, frames_in_three_seconds) == frames_in_three_seconds && seen(&waiting),
		"the asking takes three seconds, and the game's frames go on with the cards it knows");
	check(asked_by_game == 1 && seen(&asked_by_thread) == 1, "none of them asks for itself, and nobody asks twice meanwhile");
	put(&cards_there, 2);
	put(&held, 0);
	check(frames_until_ready(2) < MAX_WAIT_FRAMES && asked_by_game == 1, "a card that came is in the list that the game takes after the answer");
}

/* in the menus, with no session on, a card that came has the port give its
   address up for a moment, so that the game's transport starts anew and tells the
   others of it. That moment must not last until a slow system answers. */
static void card_in_the_menus(void)
{
	int i, down = 0;
	port_net_keep(0);
	for (i = 0; i < MAX_WAIT_FRAMES && frame_has(2); i++)
		port_net_host_pause();
	put(&held, 1);
	for (; down <= FRAMES_IN(2000) && port_net_link(); down++)
		clock_now += FRAME;
	check(i < MAX_WAIT_FRAMES && down > 0 && down <= FRAMES_IN(1000), "in the menus the address is back a second later, whatever the system does");
	port_net_keep(1);
	put(&held, 0);
}

/* With the test clock stopped, wait for exactly CARDS cards and a check_number different from BEFORE.
   Return the current check_number even on timeout after MAX_WAIT_FRAMES pauses. */
static unsigned int list_after(unsigned int before, int cards)
{
	const struct port_net_card_list *list = port_net_newest_cards();
	int i;
	for (i = 0; i < MAX_WAIT_FRAMES && (list->check_number == before || list->count != cards); i++)
	{
		port_net_host_pause();
		list = port_net_newest_cards();
	}
	return list->check_number;
}

/* Checks that the game sees the link down even when the next list is there before its next poll. A card comes in the
   menus, and the system's late answer arrives in a frame after the game's poll of the link, when the game sends
   something. The address goes. The clock is two seconds on by then, so the next question goes out at once, and the
   system answers it before the next poll. The game still has to see the link down. Once it knows its own address,
   it keeps that address until the transport shuts down or resets. */
static void late_answer_within_a_frame(void)
{
	unsigned int check_number;
	int up, given_up;
	port_net_keep(0);
	put(&held, 1);
	plays_until_asked(2);
	put(&cards_there, 3);
	clock_now += 2000;
	up = !port_net_link();
	put(&held, 0);
	check_number = list_after(0, 3);
	given_up = port_net_title(NULL, NULL) != 0;
	list_after(check_number, 3);
	port_net_title(NULL, NULL);
	check(up && given_up && port_net_link() != 0, "an address given up between two polls: the next poll says so, though the next list is there");
	check(frames_until_ready(3) < MAX_WAIT_FRAMES, "and then the address is back");
	port_net_keep(1);
}

/* the system does not answer any more. (The log has to say so once: build_test.py counts the lines) */
static void no_answer(void)
{
	const int long_wait = FRAMES_IN(15000);
	int asked, before;
	put(&held, 1);
	asked = plays_until_asked(3);
	before = seen(&asked_by_thread);
	check(asked && frames_have(3, long_wait) == long_wait && asked_by_game == 1 && seen(&asked_by_thread) == before,
		"an answer that never comes: the game keeps the list it has");
	check((unsigned int)before <= (clock_now - CLOCK_START) / 1000, "the system was asked once a second at most");
}

/* Checks that the background thread finds the first card on a PC that
   starts without one. The game thread asks only for the initial list.
   The background thread asks once for the hardware address the game uses
   to identify itself. The stand-in supplies no hardware address. */
static void card_comes_late(void)
{
	int frames;
	put(&cards_there, 0);
	clock_now += FRAME;
	check(port_net_link() < 0 && port_net_title(NULL, NULL) < 0 && asked_by_game == 1 && !hardware_by_game,
		"a PC without a card has no address, and is asked for no hardware address");
	put(&cards_there, 1);
	frames = frames_until_ready(1);
	check(frames > 0 && frames < MAX_WAIT_FRAMES, "the first card comes later: the game has its address");
	check(asked_by_game == 1 && !hardware_by_game && seen(&hardware_by_thread) == 1,
		"the thread has asked for its hardware address, once, and the game for nothing");
}

/* Checks that when no background thread starts, the game asks for the
   cards once a second and gets the new list in the same frame. */
static void without_a_thread(void)
{
	const int second = FRAMES_IN(1000);
	put(&cards_there, 2);
	check(frames_have(1, second - 1) == second - 1 && asked_by_game == 1, "with no thread the game asks for itself, not before a second has gone");
	check(frame_has(2) && asked_by_game == 2, "and has the new list in the same frame");
	check(frames_have(2, 5 * second) == 5 * second && asked_by_game == 7 && !seen(&asked_by_thread), "once a second, no more and no less");
}

/* Exactly a second later a tunnel and a broadcast card are both
   present. Advertise the card before the tunnel, keeping the same name. */
static void other_cards(void)
{
	unsigned char name[PORT_NET_NAME], others[4 * PORT_NET_OTHERS];
	const unsigned char loopback[] = { 127, 0, 0, 1 };
	struct port_net_card pair = made_up[0];
	pair.mask[3] = 254;
	port_net_card_broadcast(&pair, 1);
	check(port_net_is_zero(pair.broadcast), "a two-address network has no broadcast");
	check(port_net_place(made_up[0].address) == PORT_NET_PLACE_OWN &&
		port_net_place(made_up[0].broadcast) == PORT_NET_PLACE_NOBODY &&
		port_net_place(loopback) == PORT_NET_PLACE_NOBODY, "own, broadcast and loopback are not peers");
	put(&cards_there, 3);
	clock_now += 1000;
	port_net_reload();
	check(!port_net_own(name, others) && !memcmp(others, made_up[2].address, 4) &&
		!memcmp(others + 4, made_up[1].address, 4), "a new broadcast card comes before a tunnel");
	check(port_net_hardware_sum() == 0xa54ac5bf0ea60ddeull, "all six hardware bytes count even when one is zero");
}

int main(int argc, char **argv)
{
	game = this_thread();
	no_threads = argc > 1 && !strcmp(argv[1], "alone");
	if (argc > 1 && !strcmp(argv[1], "late"))
		card_comes_late();
	else if (no_threads)
	{
		first_list();
		without_a_thread();
		other_cards();
	}
	else
	{
		first_list();
		slow_answer();
		card_in_the_menus();
		late_answer_within_a_frame();
		no_answer();
	}
	/* The default run ends while the background thread still waits for
	   the card list. A player can quit while that thread is waiting. */
	printf("%d of %d checks pass\n", passed, checks);
	fflush(stdout);
	return passed != checks;
}
