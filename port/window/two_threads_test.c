/* On Windows the window has a thread of its own. It can take a key, a loss of focus or
   the close while the game's thread is in the middle of a call about the same thing.
   Each case puts one such event into the narrowest place and looks at the window afterward.
   clang --target=x86_64-linux-gnu -O2 -w -Iport/platform port/window/two_threads_test.c port/window/window_counts.c \
       port/window/window_draw.c port/window/window_map.c port/window/window_room.c port/window/window_script.c \
       port/window/window_title.c -pthread -ldl -lm -o build/two_threads && build/two_threads */
#define main walk_tests
#include "window_test_walk.c"
#undef main
#include "window_player.c"
#include <sys/wait.h>

enum { KEYBOARD_PORT = 1, ALL_PORTS = 0xf };

/* The moments at which the event comes: a request is on its way to the window's thread, it was
   answered, the runtime is about to get the gamepads back, or the window's thread gives Wine's
   desktop time: the first time in a switch, or once the window is small again. */
enum moment { NEVER, BEFORE, AFTER, PADS_BACK, IN_WAIT, IN_WAIT_SMALL };
static enum moment moment;
static uint32_t at_message;
static void (*event)(void);
static int events;
static unsigned silent_ports;

static void event_comes(void)
{
	moment = NEVER; /* once. The event sends messages too */
	events++;
	event();
}

static void message_goes(uint32_t message, uintptr_t wparam, int answered)
{
	if (message == at_message && moment == (answered ? AFTER : BEFORE) && (wparam || message != PORT_SYSTEM_DO_CAPTURE))
		event_comes();
}

void PORT_HOST_CALL port_gamepad_away(unsigned ports)
{
	if (moment == PADS_BACK && !ports)
		event_comes();
	__atomic_store_n(&silent_ports, ports, __ATOMIC_RELEASE);
}

static int PORT_SYSTEM_CALL peek(struct port_system_message *message, void *window, uint32_t first, uint32_t last,
	uint32_t remove)
{
	if (first == PORT_SYSTEM_NOBODYS && (moment == IN_WAIT ||
		(moment == IN_WAIT_SMALL && !port_system_same(&pc.at, &displays[0].whole))))
		event_comes();
	return my_peek(message, window, first, last, remove);
}

/* ---- the events ---- */

static void another_program(void)
{
	set_focus(0);
}

static void another_program_and_back(void)
{
	set_focus(0);
	set_focus(1);
}

/* as the player's key comes: from the queue, after which that thread looks for a switch */
static void f11_again(void)
{
	my_post(THE_WINDOW, PORT_SYSTEM_KEY_DOWN, F11, key_message_parameter(F11_SCAN, 1));
	my_post(THE_WINDOW, PORT_SYSTEM_KEY_UP, F11, key_message_parameter(F11_SCAN, 0));
	pthread_mutex_lock(&queue.lock);
	while (queue.count || queue.sent || !queue.waiting)
		pthread_cond_wait(&queue.told, &queue.lock);
	pthread_mutex_unlock(&queue.lock);
}

static void the_cross(void)
{
	tell(PORT_SYSTEM_CLOSE, 0, 0);
}

/* the window gets its frame, GNOME forgets that it was maximized, and the player closes it before
   it has asked for that again */
static void frame_and_the_cross(void)
{
	desktop_makes_frame();
	the_cross();
}

/* The program ends on the window's own thread, in the middle of the wait, and the window is hidden at once.
   A request of the game's thread to hide it would be answered in the same place. */
static void the_game_ends(void)
{
	port_window_end();
}

/* ---- what has to hold afterward ---- */

static const char *focus_holds(void)
{
	const unsigned silent = __atomic_load_n(&silent_ports, __ATOMIC_ACQUIRE);
	if (!pointer_rules())
		return "the pointer is not where the focus is";
	if (silent != (pc.focus ? 0 : ALL_PORTS & ~KEYBOARD_PORT))
		return "the gamepads are not where the focus is";
	return NULL;
}

static const char *switched_back(void)
{
	if (port_window.fullscreen || !titled())
		return "the second press was lost";
	press_fullscreen_key();
	run_frames();
	return port_window.fullscreen && !titled() ? NULL : "the next press does nothing";
}

static const char *stays_hidden(void)
{
	return interrupts == 1 && !(pc.style & PORT_SYSTEM_VISIBLE) ? NULL : "the closed window is seen again";
}

static const struct
{
	const char *name;
	enum moment moment;
	uint32_t message;
	void (*event)(void);
	const char *(*holds)(void);
	int opening; /* at the first frame. Otherwise F11 is pressed once the window is open */
	int maximized, full; /* how the window is as F11 is pressed */
	int wine;             /* under Wine, on GNOME */
} cases[] = {
	{"opens behind another program", NEVER, 0, NULL, focus_holds, .opening = 2},
	{"another program as the focus was asked for", AFTER, PORT_SYSTEM_DO_FOCUS, another_program, focus_holds, .opening = 1},
	{"another program as the pointer is taken", BEFORE, PORT_SYSTEM_DO_CAPTURE, another_program, focus_holds, .opening = 1},
	{"another program as the gamepads come back", PADS_BACK, 0, another_program, focus_holds, .opening = 1},
	{"there and back as the focus was asked for", AFTER, PORT_SYSTEM_DO_FOCUS, another_program_and_back, focus_holds, .opening = 1},
	{"there and back as the pointer is taken", BEFORE, PORT_SYSTEM_DO_CAPTURE, another_program_and_back, focus_holds, .opening = 1},
	{"there and back as the gamepads come back", PADS_BACK, 0, another_program_and_back, focus_holds, .opening = 1},
	{"F11 twice", AFTER, PORT_SYSTEM_DO_FULL, f11_again, switched_back, .opening = 0},
	{"closed as full screen begins", BEFORE, PORT_SYSTEM_DO_FULL, the_cross, stays_hidden, .opening = 0},
	{"closed as full screen begins, maximized", BEFORE, PORT_SYSTEM_DO_FULL, the_cross, stays_hidden, .maximized = 1},
	{"closed as full screen ends", BEFORE, PORT_SYSTEM_DO_FULL, the_cross, stays_hidden, .full = 1},
	{"closed as full screen ends, maximized", BEFORE, PORT_SYSTEM_DO_FULL, the_cross, stays_hidden, .maximized = 1, .full = 1},
	{"Wine: closed as the desktop forgets that it was maximized", AFTER, PORT_SYSTEM_DO_FULL, frame_and_the_cross,
		stays_hidden, .maximized = 1, .full = 1, .wine = 1},
	{"Wine: the game ends as full screen begins", IN_WAIT, 0, the_game_ends, stays_hidden, .wine = 1},
	{"Wine: the game ends as full screen ends", IN_WAIT, 0, the_game_ends, stays_hidden, .full = 1, .wine = 1},
	{"Wine: the game ends as the window is small again", IN_WAIT_SMALL, 0, the_game_ends, stays_hidden, .full = 1, .wine = 1}};

/* A process of its own for each case: the window opens once in one. */
static int run_case(int number)
{
	const char *wrong;
	int i;
	pc.room = desktop();
	at_send = message_goes;
	leaves_as_it_opens = cases[number].opening == 2;
	wine.on = cases[number].wine;
	if (!cases[number].opening)
	{
		run_frames();
		if (cases[number].maximized)
			maximize();
		if (cases[number].full)
		{
			press_fullscreen_key();
			run_frames();
		}
	}
	port_system.peek = peek;
	event = cases[number].event;
	at_message = cases[number].message;
	moment = cases[number].moment;
	if (!cases[number].opening)
		press_fullscreen_key();
	for (i = 0; i < 2; i++)
		run_frames();
	wrong = events == (event != NULL) ? cases[number].holds() : "the event did not come";
	printf("%s %s%s%s\n", wrong ? "FAIL" : "PASS", cases[number].name, wrong ? ": " : "", wrong ? wrong : "");
	fflush(stdout);
	return wrong != NULL;
}

int main(void)
{
	int i, failed = 0;
	setenv("HALO2_PORT_WINDOW", "1", 1);
	for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
	{
		int status = 1;
		pid_t child;
		fflush(stdout);
		child = fork();
		if (!child)
		{
			alarm(60);
			_exit(run_case(i));
		}
		if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status))
			printf("FAIL %s: the program broke off (status %d)\n", cases[i].name, status);
		failed |= status != 0;
	}
	return failed;
}
