/* port/window/window_test_library_walk.c tests the common window code
   and its SDL backend with a long sequence of random player actions.
   It uses the simulated library of window_test_library.c.

   Start at main() for the loop. step() chooses an action. After each
   action, input_rules() checks what the game reads against the input
   the game should see. library_rules() checks that the window captures the
   mouse only while focused, keeps the player's window size when it
   applies and leaves no events in the queue. With the renderer, it
   also checks that drawing stays within the window unless minimized.

       made_up_library_walk SEED STEPS surface|renderer [v]

   Repeat a seed with the same build and C library to replay the steps.
   A failure prints the broken rule and up to 16 steps ending there.
   Use v to print every step as it happens. */
#define main library_checks
#include "window_test_library.c"
#undef main
#include <sys/mman.h>

#include "window_test_walk_steps.h"

enum { WALK_ON, JUMP, SLOW, CROUCH, START, KEYS };
static const struct
{
	unsigned position; /* the library's number for the key */
	const char *name;
} key[KEYS] = {
	{KEY_W, "W"}, {KEY_SPACE, "space"}, {KEY_LSHIFT, "left shift"}, {KEY_LCTRL, "left control"}, {KEY_ESCAPE, "escape"}
};
static int down[KEYS]; /* keys held even while another window has focus */
static int want[KEYS]; /* keys the game should see */
static int left_is_pressed;
static int focus = 1, minimized, full, settle_mouse;
static int wide, high, sized; /* the window as the player made it, once they did */
static unsigned frame_width = 640, frame_height = 480;
static unsigned char *walk_frame;

static void tell_size(int width, int height)
{
	static const int kinds[2] = {SIZE_CHANGED, RESIZED};
	int i;
	library.width = width;
	library.height = height;
	for (i = 0; i < 2; i++)
	{
		uint32_t *event = push_window(kinds[i]);
		event[WINDOW_WIDTH] = (uint32_t)width;
		event[WINDOW_HEIGHT] = (uint32_t)height;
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

/* Return a 32-bit surface the size of the simulated window. An inaccessible
   page immediately after the pixels makes a write past the end fail. */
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
		advance_test_clock(1.0 / 60);
		port_window_present(walk_frame, frame_width, frame_height, frame_width * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
		read_pad();
	}
}

/* ---- the rules ---- */

static int broken(const char *rule)
{
	printf("step %d: %s\n  focus %d minimized %d full screen %d window %d x %d, the player's %d x %d; the mouse taken %d "
		"frame %u x %u\n", step_number, rule, focus, minimized, full, library.width, library.height, wide, high,
		library.captured, frame_width, frame_height);
	print_trail();
	return 0;
}

#include "window_test_walk_pad.h"

/* Return 1 if the controls match and the view has stopped turning
   after any mouse movement. */
static int input_rules(void)
{
	if (!check_walk_pad(want, left_is_pressed, "the walk key and the stick differ"))
		return 0;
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
	if (sized && !full && !minimized && (library.width != wide || library.height != high))
		return broken("the window has not the size the player gave it");
	if (!minimized && !library.no_renderer && (library.drawn.x < 0 || library.drawn.y < 0 ||
		library.drawn.x + library.drawn.width > library.width || library.drawn.y + library.drawn.height > library.height))
		return broken("the picture reaches out of the window");
	return 1;
}

/* ---- the steps ---- */

/* Change the focus and track which keys the game should see.
   Versions of the library differ. If tells is set, act as the one that
   releases keys on losing focus and reports those still held on return.
   Otherwise act as the one that sends no key events. */
static void set_focus(int on, int tells)
{
	int i;
	if (focus == on)
		return;
	if (!on)
	{
		for (i = 0; i < KEYS; i++)
		{
			if (tells && want[i])
				push_key(key[i].position, 0);
			want[i] = 0;
		}
		left_is_pressed = 0;
	}
	focus = on;
	push_focus(on);
	if (on && tells)
	{
		for (i = 0; i < KEYS; i++)
			if (down[i])
			{
				push_key(key[i].position, 1);
				want[i] = 1;
			}
	}
}

/* Send both focus changes before the next frame, without any key events. */
static void switch_away_and_back(void)
{
	did("away and back at once");
	if (minimized || !focus)
		return;
	set_focus(0, 0);
	set_focus(1, 0);
}

/* Give up the focus before telling the window it was minimized. */
static void minimize_window(void)
{
	did("minimized");
	if (minimized)
		return;
	set_focus(0, 1);
	minimized = 1;
	push_window(MINIMIZED);
}

/* Restore and expose a minimized window before giving it the focus. */
static void restore_window(void)
{
	did("shown again");
	if (!minimized)
		return;
	minimized = 0;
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
	tap(KEY_F11);
	full = !full;
}

/* Choose a new window size when the player can drag the border. */
static void resize_by_border(void)
{
	if (full || minimized)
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
	if (!focus || minimized)
	{
		did("no click");
		return;
	}
	/* Advance past the 150 ms delay so the next turn can check the
	   position after full screen. The click itself has no timestamp. */
	advance_test_clock(0.2);
	left_is_pressed = !left_is_pressed;
	did("the left button %s", left_is_pressed ? "down" : "up");
	push_button(1, left_is_pressed);
}

/* If focused, send between -2 and 2 notches. Let the mouse settle. */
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

/* Pick one action and do it. An action with several cases comes more often. */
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
		if (!minimized)
			set_focus(1, pick(2));
		break;
	case 3:
		switch_away_and_back();
		break;
	case 4:
		minimize_window();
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
		queue_event(TARGETS_LOST);
		break;
	case 12:
		did("the renderer's device lost");
		queue_event(DEVICE_LOST);
		break;
	case 13:
		move_mouse();
		break;
	case 14:
		toggle_left_button();
		break;
	case 15:
		did("an hour passes");
		advance_test_clock(3600);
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
	walk_frame = calloc(1, 1280 * 960 * 4); /* the largest size that try_another_frame_size chooses */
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
			advance_test_clock(1);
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
