/* port/window/window_test_library_walk.c tests the common window code
   and its SDL backend with a long sequence of random player actions.
   It uses the simulated library of window_test_library.c.

   Start at main() for the loop. step() chooses an action. After each
   action, input_rules() checks what the game reads against what the
   player holds. library_rules() checks that the window captures the
   mouse only while focused, keeps the player's window size when it
   applies, draws within the window and leaves no events in the queue.

       made_up_library_walk SEED STEPS surface|renderer [v]

   A seed always gives the same steps. The program prints the first
   broken rule and the last 16 steps, including the step that breaks it.
   Use v to print every step as it happens. */
#define main library_checks
#include "window_test_library.c"
#undef main
#include <stdarg.h>
#include <sys/mman.h>

#define TRAIL 16
static unsigned seed;
static int every_step, step_number;
static char trail[TRAIL][120];

static void did(const char *form, ...) __attribute__((format(printf, 1, 2)));
static void did(const char *form, ...)
{
	va_list words;
	va_start(words, form);
	vsnprintf(trail[step_number % TRAIL], sizeof(trail[0]), form, words);
	va_end(words);
	if (every_step)
		printf("%d %s\n", step_number, trail[step_number % TRAIL]);
}

static int pick(int n)
{
	return (int)(rand_r(&seed) % (unsigned)n);
}

enum { WALK_ON, JUMP, SLOW, CROUCH, START, KEYS };
static const struct
{
	unsigned position; /* the library's number for the key */
	const char *name;
} key[KEYS] = {{26, "W"}, {KEY_SPACE, "space"}, {225, "left shift"}, {224, "left control"}, {41, "escape"}};
static int down[KEYS], button;      /* on the keyboard and the mouse */
static int want[KEYS], want_button; /* the game should have it */
static int focus = 1, minimised, full, settle_mouse;
static int wide, high, sized; /* the window as the player made it, once they did */
static unsigned frame_width = 640, frame_height = 480;
static unsigned char *walk_frame;

/* the library's events, by their numbers: one of the window's, with what happened to
   it; and the renderer's pictures or its device gone */
enum { WINDOW_EVENT = 0x200, TARGETS_LOST = 0x2000, DEVICE_LOST = 0x2001 };
enum { EXPOSED = 3, RESIZED = 5, SIZE_CHANGED = 6, MINIMISED = 7, RESTORED = 9 };

static void tell_size(int width, int height)
{
	static const int kinds[2] = {SIZE_CHANGED, RESIZED};
	int i;
	library.width = width;
	library.height = height;
	for (i = 0; i < 2; i++)
	{
		uint32_t *event = event_of(WINDOW_EVENT);
		event[3] = (uint32_t)kinds[i];
		event[4] = (uint32_t)width;
		event[5] = (uint32_t)height;
	}
}

static void walk_fullscreen(int on)
{
	static int old_width, old_height;
	if (on)
	{
		old_width = library.width;
		old_height = library.height;
		tell_size(1920, 1080);
	}
	else
		tell_size(old_width, old_height);
}

/* the window's surface with a page nobody may touch right behind it */
static struct surface *walk_surface(void)
{
	static struct format format = {XRGB32, NULL, 32, 4};
	static struct surface surface;
	static unsigned char *room;
	const size_t most = 4096u * 2048u * 4u, need = (size_t)library.width * 4 * (size_t)library.height;
	if (!room)
	{
		room = mmap(NULL, most + 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (room == MAP_FAILED || mprotect(room + most, 4096, PROT_NONE) != 0)
			exit(3);
	}
	if (need > most)
		exit(4);
	surface.format = &format;
	surface.width = library.width;
	surface.height = library.height;
	surface.pitch = library.width * 4;
	surface.pixels = room + most - need;
	return &surface;
}

static void frames_now(int n)
{
	while (n-- > 0)
	{
		pass(1.0 / 60);
		port_window_present(walk_frame, frame_width, frame_height, frame_width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
		read_pad();
	}
}

/* ---- the rules ---- */

static int broken(const char *rule)
{
	int i;
	printf("step %d: %s\n  focus %d minimised %d full screen %d window %d x %d, the player's %d x %d; the mouse taken %d "
		"frame %u x %u\n", step_number, rule, focus, minimised, full, library.width, library.height, wide, high,
		library.captured, frame_width, frame_height);
	for (i = step_number >= TRAIL ? step_number - TRAIL + 1 : 0; i <= step_number; i++)
		printf("  %d %s\n", i, trail[i % TRAIL]);
	return 0;
}

static int input_rules(void)
{
	if ((pad.left_y > 0) != want[WALK_ON])
		return broken(want[WALK_ON] ? "W is held and the game does not walk" : "W is up and the game walks on");
	if (want[WALK_ON] && (pad.left_y < 32000) != want[SLOW])
		return broken("the walk key and the stick differ");
	if ((pad.analog[0] == 255) != want[JUMP])
		return broken("space and the game's A differ");
	if (((pad.buttons & 0x40) != 0) != want[CROUCH])
		return broken("control and the left stick's press differ");
	if (((pad.buttons & 0x10) != 0) != want[START])
		return broken("escape and the game's start differ");
	if ((pad.analog[7] == 255) != want_button)
		return broken(want_button ? "the left button is held and nothing shoots" : "the left button is up and the game shoots on");
	if (pad.right_x || pad.right_y)
		return broken("the mouse rests and the view turns on");
	return 1;
}

static int library_rules(void)
{
	if (library.first != library.next_event)
		return broken("events are left in the library's list");
	if (library.captured != focus)
		return broken(focus ? "the mouse is not the window's with the focus" : "the mouse is held without the focus");
	if (sized && !full && !minimised && (library.width != wide || library.height != high))
		return broken("the window has not the size the player gave it");
	if (!minimised && !library.no_renderer && (library.drawn.x < 0 || library.drawn.y < 0 ||
		library.drawn.x + library.drawn.width > library.width || library.drawn.y + library.drawn.height > library.height))
		return broken("the picture reaches out of the window");
	return 1;
}

/* ---- the steps ---- */

/* Change the focus and track which keys the game should see.
   One version of the library releases keys on losing focus and reports
   those still held on return. The other sends no key events. */
static void set_focus(int on, int tells)
{
	int i;
	if (focus == on)
		return;
	for (i = 0; i < KEYS && !on; i++)
	{
		if (tells && want[i])
			push_key(key[i].position, 0);
		want[i] = 0;
	}
	if (!on)
		want_button = button = 0;
	focus = on;
	push_focus(on);
	for (i = 0; i < KEYS && on && tells; i++)
		if (down[i])
		{
			push_key(key[i].position, 1);
			want[i] = 1;
		}
}

/* Send both focus changes before the next frame, without any key events. */
static void switch_away_and_back(void)
{
	did("away and back at once");
	if (minimised || !focus)
		return;
	set_focus(0, 0);
	set_focus(1, 0);
}

/* Give up the focus before telling the window it was minimised. */
static void minimise_window(void)
{
	did("minimised");
	if (minimised)
		return;
	set_focus(0, 1);
	minimised = 1;
	push_window(MINIMISED);
}

/* Restore and expose a minimised window before giving it the focus. */
static void restore_window(void)
{
	did("shown again");
	if (!minimised)
		return;
	minimised = 0;
	push_window(RESTORED);
	push_window(EXPOSED);
	set_focus(1, 1);
}

/* Press and release F11 if the window has the focus. */
static void toggle_fullscreen(void)
{
	did("the full-screen key");
	if (!focus)
		return;
	push_key(KEY_F11, 1);
	push_key(KEY_F11, 0);
	full = !full;
}

/* Choose a new window size when the player can drag the border. */
static void resize_by_border(void)
{
	if (full || minimised)
	{
		did("no sizing");
		return;
	}
	wide = 100 + pick(1900);
	high = 60 + pick(1400);
	sized = 1;
	did("sized by its border to %d x %d", wide, high);
	tell_size(wide, high);
}

/* Move the mouse and allow time for the view to stop turning. */
static void move_mouse(void)
{
	int i = pick(3);
	did("the mouse moves by %d", 1 + i * 40);
	if (focus)
		push_motion(1 + i * 40, -i * 10);
	settle_mouse = 1;
}

/* Press or release the left button while the window can take the click. */
static void toggle_left_button(void)
{
	if (!focus || minimised)
	{
		did("no click");
		return;
	}
	pass(0.2); /* the clock advances, but these events carry no timestamp */
	button = want_button = !button;
	did("the left button %s", button ? "down" : "up");
	push_button(1, button);
}

/* Turn the wheel and allow time for the mouse to settle. */
static void turn_wheel(void)
{
	did("the wheel");
	if (focus)
		push_wheel(pick(5) - 2);
	settle_mouse = 1;
}

/* One time in four, present three frames at a randomly chosen size. */
static void try_another_frame_size(void)
{
	if (pick(4))
	{
		did("nothing");
		return;
	}
	did("the game's frames have another size for a while");
	frame_width = 320u << pick(3);
	frame_height = frame_width * 3 / 4;
	frames_now(3);
	frame_width = 640;
	frame_height = 480;
}

/* Change a key on the keyboard and tell the game only while the window has the focus. */
static void toggle_key(void)
{
	int i = pick(KEYS);
	down[i] = !down[i];
	did("%s %s", key[i].name, down[i] ? "down" : "up");
	if (!focus)
		return;
	push_key(key[i].position, down[i]);
	want[i] = down[i];
}

/* Pick one action, keeping the repeated cases that give each action its odds. */
static void step(void)
{
	switch (pick(22))
	{
	case 0:
		did("away to another program");
		set_focus(0, pick(2));
		break;
	case 1:
	case 2:
		did("back to the window");
		if (!minimised)
			set_focus(1, pick(2));
		break;
	case 3:
		switch_away_and_back();
		break;
	case 4:
		minimise_window();
		break;
	case 5:
	case 6:
		restore_window();
		break;
	case 7:
	case 8:
		toggle_fullscreen();
		break;
	case 9:
		resize_by_border();
		break;
	case 10:
		did("the display under full screen has another size");
		if (full)
			tell_size(800 + pick(1700), 600 + pick(800));
		break;
	case 11:
		did("the renderer's targets lost");
		event_of(TARGETS_LOST);
		break;
	case 12:
		did("the renderer's device lost");
		event_of(DEVICE_LOST);
		break;
	case 13:
		move_mouse();
		break;
	case 14:
		toggle_left_button();
		break;
	case 15:
		did("an hour passes");
		pass(3600);
		break;
	case 16:
		turn_wheel();
		break;
	case 17:
		try_another_frame_size();
		break;
	default:
		toggle_key();
		break;
	}
}

int main(int count, char **words)
{
	int steps, kept;
	if (count < 4)
		return 2;
	seed = (unsigned)atoi(words[1]);
	steps = atoi(words[2]);
	library.no_renderer = strcmp(words[3], "surface") == 0;
	every_step = count > 4;
	other_surface = walk_surface;
	other_fullscreen = walk_fullscreen;
	setenv("HALO2_PORT_WINDOW", "1", 1);
	walk_frame = calloc(1, 1280 * 960 * 4);
	did("the window opens");
	frames_now(3);
	wide = library.width;
	high = library.height;
	kept = walk_frame && input_rules() && library_rules();
	while (kept && step_number < steps)
	{
		step_number++;
		step();
		frames_now(2);
		if (settle_mouse) /* the view turns while the mouse does; then it must stand */
		{
			pass(1);
			frames_now(3);
			settle_mouse = 0;
		}
		kept = input_rules() && library_rules();
	}
	printf("%s walk seed %s, %s: %d steps, %s\n", kept ? "PASS" : "FAIL", words[1], words[3], step_number,
		kept ? "no rule broken" : "a rule broken");
	printf("done %d\n", !kept);
	return !kept;
}
