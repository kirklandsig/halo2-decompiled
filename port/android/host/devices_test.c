/* Test windows, gamepad slots, drag and tilt aiming and shutdown without Android devices.
   Start at main for the order of the tests and at tilt_test for aiming and for whether the player can look around.
   A stand-in keeps a frame in flight while the app removes the window.
   Check that a failed worker limits how long stop waits and that the game
   cannot restart until stop joins the monitor thread. */
#define _GNU_SOURCE
#include "app_internal.h"
#include "app_calls.h"
#include "../../runtime/runtime.h"
#include "../../runtime/host_input.h"
#include "../../window/window_backend.h"
#include <assert.h>
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <unistd.h>

struct port_session *session;
int port_video_fifty(void) { return 0; }
int port_gamepad_script_start(void) { return 0; }
unsigned port_gamepad_script_ports(void) { return 0; }
void port_set_error(DWORD value) { (void)value; }

static int stalled;

static int game(struct port_session *host, port_init *starts, size_t count)
{
	(void)starts;
	(void)count;
	pthread_mutex_lock(&host->lock);
	session = host;
	host->progress.state = PORT_RUNNING;
	while (!host->stop || stalled)
		pthread_cond_wait(&host->changed, &host->lock);
	pthread_mutex_unlock(&host->lock);
	return 0;
}

port_entry port_load(port_init **starts, size_t *count)
{
	*starts = NULL;
	*count = 0;
	return game;
}
void port_unload(void) {}

/* The steady clock, in nanoseconds, while a test sets it. Zero lets the real one run. */
static atomic_ullong set_clock;

/* Takes the C library's place, so that a busy test machine cannot make a picture too long. */
int clock_gettime(clockid_t clock, struct timespec *at)
{
	uint64_t ns = clock == CLOCK_MONOTONIC ? set_clock : 0;
	if (!ns)
		return syscall(SYS_clock_gettime, clock, at);
	*at = (struct timespec){ns / 1000000000, ns % 1000000000};
	return 0;
}

struct ANativeWindow { int refs, width, height; };
static struct port_window_picture place;
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t entered = PTHREAD_COND_INITIALIZER;
static atomic_int drawing;
static int hold_frame;
static int closes, presents;
static int driver_works = 1, frame_stays;     /* what the driver does with its frames */

void ANativeWindow_acquire(struct ANativeWindow *window) { window->refs++; }
void ANativeWindow_release(struct ANativeWindow *window)
{
	assert(!drawing);
	window->refs--;
}

/* Counts surface closures and checks that drawing has stopped and the driver still responds. */
void port_surface_close(void)
{
	assert(!drawing && driver_works);
	closes++;
}

pthread_mutex_t *port_surface_renderer(void) { return NULL; }
int port_surface_idle(unsigned milliseconds) { return driver_works; }

int port_surface_present(struct ANativeWindow *window, const struct port_frame *frame)
{
	assert(window->refs == 1 && driver_works);
	presents++;
	if (frame_stays)
	{
		driver_works = 0;
		return -1;
	}
	assert(frame->width == 2 && frame->height == 2 && frame->pitch == 8);
	assert(frame->pixels[0] == 1 && frame->pixels[12] == 4);
	unsigned across, down;
	assert(frame->fit(frame, window->width, window->height, &across, &down) == PORT_WINDOW_NEAREST);
	pthread_mutex_lock(&gate);
	drawing = 1;
	pthread_cond_signal(&entered);
	pthread_mutex_unlock(&gate);
	if (hold_frame)
	{
		/* Finish well after detach posts its request but within its second. */
		while (!port_surface_replaced())
			sched_yield();
		usleep(50000);
	}
	drawing = 0;
	return !hold_frame;
}

static int picture(void)
{
	const unsigned frame[4] = {1, 2, 3, 4};
	return port_window_library_backend.show((const unsigned char *)frame, 2, 2, 8, &place);
}

static void *draw(void *unused)
{
	assert(!picture());
	return unused;
}

static void window_test(void)
{
	struct ANativeWindow wide = {0, 6, 4}, tall = {0, 4, 6};
	pthread_t thread;
	assert(!picture());
	port_window(&wide);
	hold_frame = 1;
	pthread_mutex_lock(&gate);
	assert(!pthread_create(&thread, NULL, draw, NULL));
	while (!drawing)
		pthread_cond_wait(&entered, &gate);
	pthread_mutex_unlock(&gate);
	port_window(NULL);
	assert(!drawing); /* Detach itself must wait, before the join can help. */
	assert(!pthread_join(thread, NULL));
	assert(!wide.refs && closes == 1 && !picture());
	assert(place.x == 1 && place.y == 0 && place.width == 4 && place.height == 4);

	/* Replace the wide window with a tall one while both exist. */
	hold_frame = 0;
	port_window(&wide);
	port_window(&tall);
	assert(!wide.refs && tall.refs && picture());
	assert(place.x == 0 && place.y == 1 && place.width == 4 && place.height == 4);
	port_window(NULL);
	assert(!tall.refs && closes == 3);
	puts("PASS window attach, bars, in-flight removal, replace, rotate and detach");
}

/* Check that the app can detach its window while the driver fails to answer.
   The presenter sends no more frames to that window. It keeps the window
   reference until the driver answers and the surface can close. */
static void late_driver_test(void)
{
	struct ANativeWindow first = {0, 6, 4}, second = {0, 6, 4}, third = {0, 6, 4};
	int closed = closes;

	/* The driver fails to answer the renderer during a pause.
	   Keep the old window until the driver answers. */
	port_window(&first);
	assert(picture());
	presents = 0;
	port_android_driver_answers(0);
	port_window(NULL);
	assert(first.refs == 1 && closes == closed && !picture());
	port_window(&second);
	port_window(&third);
	assert(!second.refs && third.refs == 1 && !picture() && !presents);
	port_android_driver_answers(1);
	assert(picture() && presents == 1);
	assert(!first.refs && closes == closed + 1);

	/* This time the driver times out holding a frame during presentation. */
	frame_stays = 1;
	assert(!picture() && presents == 2);
	frame_stays = 0;
	assert(!picture() && presents == 2);
	port_window(NULL);
	assert(third.refs == 1 && closes == closed + 1);
	driver_works = 1;
	assert(!picture() && !third.refs && closes == closed + 2);
	puts("PASS a driver that does not answer: the window is given up, left alone and replaced later");
}

/* Start the stand-in and wait until its thread has published the session. */
static void start_game(void)
{
	assert(!port_start(NULL, 0));
	while (port_status().state != PORT_RUNNING)
		usleep(1000);
}

/* Digital mask and analog button indices from runtime/host_input.h. */
enum { start_mask = 0x10 };
enum { pressure_a = 0, pressure_x = 2, pressure_y = 3, left_trigger = 6, right_trigger = 7 };

enum { FRAME_MS = 33, SLOW_FRAME_MS = 200, STANDSTILL_MS = 2000, IN_PLAY_MS = 500, LOADING_MS = 600 };
static const uint64_t NS_PER_MS = 1000000;

/* Advance the clock by the given milliseconds and read the first pad for the next picture.
   Return 1 with the turn in radians in right and down, or 0 with both set to zero. */
static int tilt_picture(HANDLE device, unsigned milliseconds, int may_turn, int zoomed, float *right, float *down)
{
	XINPUT_STATE got;
	set_clock += milliseconds * NS_PER_MS;
	assert(!XInputGetState(device, &got));
	return port_gamepad_tilt(0, may_turn, zoomed, right, down);
}

/* Return 1 if the next picture in play gets the expected turn, including a turn of zero.
   Also assert that a second request gets no turn. */
static int tilt_turns(HANDLE device, int zoomed, float right, float down)
{
	float x, y, again_x, again_y;
	int turns = tilt_picture(device, FRAME_MS, 1, zoomed, &x, &y);
	assert(!port_gamepad_tilt(0, 1, zoomed, &again_x, &again_y) && !again_x && !again_y);
	return turns == (right || down) && fabsf(x - right) < 1e-6f && fabsf(y - down) < 1e-6f;
}

/* Starts the pads anew with the player's settings for tilting, in a level. */
static void tilt_settings(HANDLE device, const char *mode, const char *speed, const char *horizontal, const char *vertical)
{
	setenv("HALO2_PORT_TILT_AIM", mode, 1);
	setenv("HALO2_PORT_TILT_AIM_SPEED", speed, 1);
	setenv("HALO2_PORT_TILT_AIM_INVERT_HORIZONTAL", horizontal, 1);
	setenv("HALO2_PORT_TILT_AIM_INVERT_VERTICAL", vertical, 1);
	XInitDevices(0, NULL);
	assert(tilt_turns(device, 0, 0, 0));
}

/* Check how tilt mode, speed and axis inversion affect the turn.
   Check that several sensor events add up to one turn and that invalid settings use the defaults. */
static void tilt_settings_test(HANDLE device)
{
	float x, y;
	assert(!tilt_picture(device, FRAME_MS, 1, 1, &x, &y) && !port_tilt(1, 1));
	tilt_settings(device, "off", "3", "1", "1");
	assert(!port_tilt(1, 1) && tilt_turns(device, 1, 0, 0) && !port_tilt(0, 0));
	tilt_settings(device, "always", "", "0", "0");
	for (int i = 0; i < 3; i++)
		assert(port_tilt(.01f, -.02f));
	assert(tilt_turns(device, 0, .03f, -.06f) && tilt_turns(device, 0, 0, 0));
	assert(port_tilt(.01f, 0) && tilt_turns(device, 1, .01f, 0));
	tilt_settings(device, "always", "2.5", "1", "0");
	assert(port_tilt(.02f, .04f) && tilt_turns(device, 0, -.05f, .1f));
	tilt_settings(device, "always", "0.5", "0", "1");
	assert(port_tilt(.02f, .04f) && tilt_turns(device, 0, .01f, -.02f));
	tilt_settings(device, "zoomed", "1", "0", "0");
	assert(port_tilt(.02f, .04f) && tilt_turns(device, 0, 0, 0) && port_tilt(.02f, .04f));
	assert(tilt_turns(device, 1, .02f, .04f));
	tilt_settings(device, "sometimes", "1", "0", "0");
	assert(!port_tilt(.02f, .04f));
	static const char *const speeds[] = {"fast", "0", "11", "nan", "-1"};
	for (size_t i = 0; i < sizeof(speeds) / sizeof(speeds[0]); i++)
	{
		tilt_settings(device, "always", speeds[i], "0", "0");
		assert(port_tilt(.02f, .04f) && tilt_turns(device, 0, .02f, .04f));
	}
	puts("PASS tilting off, always and zoomed, its speed, each direction swapped, and settings that are none");
}

/* A turn moves the view in play alone, and what came in a pause, a menu, a film or a stop is gone. */
static void tilt_play_test(HANDLE device)
{
	float x, y;
	tilt_settings(device, "always", "1", "0", "0");
	assert(port_tilt(.5f, .5f) && !tilt_picture(device, FRAME_MS, 0, 0, &x, &y) && tilt_turns(device, 0, 0, 0));
	assert(port_tilt(.5f, .5f));
	assert(!XInputGetState(device, &(XINPUT_STATE){0}) && tilt_turns(device, 0, 0, 0));
	/* In a menu the game reads the pad and tells the app that the player cannot turn.
	   Step past the last full frame within app.c's IN_PLAY_NS. */
	for (int i = 0; i < IN_PLAY_MS / FRAME_MS; i++)
		assert(port_tilt(.5f, .5f) && !tilt_picture(device, FRAME_MS, 0, 0, &x, &y));
	assert(!tilt_picture(device, FRAME_MS, 0, 0, &x, &y) && !port_tilt(.5f, .5f));
	assert(tilt_turns(device, 0, 0, 0) && port_tilt(0, 0));
	/* Loading lets the same limit expire without any pad reads. */
	set_clock += LOADING_MS * NS_PER_MS;
	assert(!port_tilt(.5f, .5f) && tilt_turns(device, 0, 0, 0));
	/* A slow picture has the whole turn. A game that stood still has none. */
	assert(port_tilt(.1f, 0) && tilt_picture(device, SLOW_FRAME_MS, 1, 0, &x, &y) && fabsf(x - .1f) < 1e-6f);
	assert(port_tilt(.1f, 0) && !tilt_picture(device, STANDSTILL_MS, 1, 0, &x, &y) && tilt_turns(device, 0, 0, 0));
	assert(port_tilt(.5f, .5f));
	port_gamepad_film(1);
	assert(!port_tilt(.5f, .5f));
	port_gamepad_film(0);
	assert(tilt_turns(device, 0, 0, 0));
	assert(port_tilt(NAN, .5f) && port_tilt(.5f, INFINITY) && tilt_turns(device, 0, 0, 0));
	/* It adds to what the first pad's sticks do, and is no other player's. */
	struct port_pad_state touch = {.right_x = 12000, .touch = 1};
	XINPUT_STATE got;
	port_pad(0, &touch);
	assert(port_tilt(.02f, 0) && !XInputGetState(device, &got) && got.Gamepad.sThumbRX == 12000);
	assert(!port_gamepad_tilt(1, 1, 0, &x, &y) && !x && port_gamepad_tilt(0, 1, 0, &x, &y) && fabsf(x - .02f) < 1e-6f);
	puts("PASS tilting in play alone: no jump after a pause, a menu, a film or a stop, beside touch, for player one");
}

/* Check that the app learns whether the first player can look around, whatever the settings say of tilting.
   A pause, a menu and a scene that holds the view say no with their first picture. Loading a level has no such picture,
   so the answer becomes no after IN_PLAY_MS. A film says no at once. A picture of the second player does not count. */
static void may_look_test(HANDLE device)
{
	static const char *const modes[] = {"off", "always", "zoomed"};
	float x, y;
	for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++)
	{
		tilt_settings(device, modes[i], "1", "0", "0");
		int tilting = i != 0; /* modes[0] is off. */
		assert(port_status().may_look == 1 && port_tilt(0, 0) == tilting && port_status().may_look == 1);
		assert(!tilt_picture(device, FRAME_MS, 0, 0, &x, &y) && !port_status().may_look);
		assert(tilt_turns(device, 0, 0, 0) && port_status().may_look == 1);
		assert(!tilt_picture(device, FRAME_MS, 2, 0, &x, &y) && port_status().may_look == 2);
		set_clock += LOADING_MS * NS_PER_MS;
		assert(!port_status().may_look);
		assert(!port_gamepad_tilt(1, 1, 0, &x, &y) && !port_status().may_look);
		assert(tilt_turns(device, 0, 0, 0) && port_status().may_look);
		port_gamepad_film(1);
		assert(!port_status().may_look);
		port_gamepad_film(0);
	}
	puts("PASS the app learns when player one can look around: no pause, menu, loading or film, with tilting on or off");
}

/* The app's own pause forgets the turn, although the game's clocks stand still in it. */
static void tilt_app_pause_test(HANDLE device)
{
	assert(port_tilt(.5f, .5f));
	pthread_mutex_lock(&session->lock);
	session->progress.state = PORT_PAUSED;
	pthread_mutex_unlock(&session->lock);
	assert(!port_pause() && !port_tilt(.5f, .5f) && !port_status().may_look);
	pthread_mutex_lock(&session->lock);
	session->progress.state = PORT_RUNNING;
	pthread_mutex_unlock(&session->lock);
	assert(!port_resume() && tilt_turns(device, 0, 0, 0) && port_tilt(.02f, 0) && tilt_turns(device, 0, .02f, 0));
	assert(port_tilt(.5f, .5f));
	puts("PASS tilting after a pause of the app begins anew");
}

/* The game takes a drag before aim assist, then adds the tilt after it. */
static void drag_test(HANDLE device)
{
	struct port_pad_state touch = {.touch = 2, .drag_right = .125f, .drag_down = -.25f};
	XINPUT_STATE got;
	float x, y, right, down;
	tilt_settings(device, "off", "3", "1", "1");
	port_pad(0, &touch);
	port_pad(0, &touch);
	assert(!XInputGetState(device, &got) && !got.Gamepad.sThumbRX && !got.Gamepad.sThumbRY);
	assert(!port_gamepad_drag(1, &x, &y) && port_gamepad_drag(0, &x, &y) && x == .25f && y == -.5f);
	assert(!port_gamepad_drag(0, &x, &y));
	tilt_settings(device, "always", "2", "1", "0");
	port_pad(0, &touch);
	assert(port_tilt(.25f, .5f) && !XInputGetState(device, &got));
	assert(port_gamepad_drag(0, &x, &y) && port_gamepad_tilt(0, 1, 0, &right, &down));
	assert(x + right == -.375f && y + down == .75f);
	port_pad(0, &touch);
	set_clock += STANDSTILL_MS * NS_PER_MS;
	assert(!XInputGetState(device, &got) && !port_gamepad_drag(0, &x, &y));
	port_pad(0, &touch);
	assert(!XInputGetState(device, &got));
	port_gamepad_film(1);
	port_gamepad_film(0);
	assert(!port_gamepad_drag(0, &x, &y) && tilt_turns(device, 0, 0, 0));
	port_pad(0, &touch);
	assert(!XInputGetState(device, &got) && !XInputGetState(device, &got) && !port_gamepad_drag(0, &x, &y));
	port_pad(0, &touch);
	assert(!tilt_picture(device, FRAME_MS, 0, 0, &x, &y));
	port_pad(0, &touch);
	assert(!XInputGetState(device, &got) && !port_gamepad_drag(0, &x, &y));
	assert(tilt_turns(device, 0, 0, 0));
	port_pad(0, &touch);
	assert(!XInputGetState(device, &got));
	port_pad(0, &touch);
	port_pad(0, &(struct port_pad_state){0});
	assert(!port_gamepad_drag(0, &x, &y) && !XInputGetState(device, &got) && !port_gamepad_drag(0, &x, &y));
	puts("PASS one drag plus tilt, no drag after a gap, missed read, menu or gamepad takeover");
}

/* Test tilt aiming and when the first player can look around.
   Control the clock so each simulated frame takes the intended time. */
static void tilt_test(void)
{
	HANDLE device = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	struct timespec now;
	assert(device && !clock_gettime(CLOCK_MONOTONIC, &now));
	set_clock = now.tv_sec * 1000000000ull + now.tv_nsec;
	tilt_settings_test(device);
	tilt_play_test(device);
	tilt_app_pause_test(device);
	may_look_test(device);
	drag_test(device);
	set_clock = 0;
	XInputClose(device);
}

/* Check that touch Crouch reduces a full push only on the game's first read.
   An intervening device poll must leave that adjustment for the game.
   A physical gamepad keeps its full push even on the first read. */
static void crouch_test(HANDLE device, unsigned slot)
{
	enum { crouch = 0x40 };
	/* window/crouch.h derives these limits in stick counts per axis. */
	enum { straight_limit = 20883, diagonal_limit = 14941 };
	DWORD added, gone;
	XINPUT_STATE got;
	struct port_pad_state run = {.buttons = crouch, .left_y = 32767, .right_x = 12345, .touch = 1};
	port_pad(slot, &run);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone);
	port_pad(slot, &run);
	assert(!XInputGetState(device, &got) && got.Gamepad.wButtons == crouch &&
		got.Gamepad.sThumbLY == straight_limit && got.Gamepad.sThumbRX == 12345);
	assert(!XInputGetState(device, &got) && got.Gamepad.wButtons == crouch && got.Gamepad.sThumbLY == 32767);
	run.buttons = 0;
	port_pad(slot, &run);
	assert(!XInputGetState(device, &got) && !got.Gamepad.wButtons && got.Gamepad.sThumbLY == 32767);
	run.left_x = -32768;
	run.buttons = crouch;
	port_pad(slot, &run);
	assert(!XInputGetState(device, &got) && got.Gamepad.wButtons == crouch &&
		got.Gamepad.sThumbLX == -diagonal_limit && got.Gamepad.sThumbLY == diagonal_limit);
	assert(!XInputGetState(device, &got) && got.Gamepad.wButtons == crouch &&
		got.Gamepad.sThumbLX == -32768 && got.Gamepad.sThumbLY == 32767);
	run.buttons = 0;
	port_pad(slot, &run);
	assert(!XInputGetState(device, &got) && !got.Gamepad.wButtons);
	run.touch = 0;
	run.buttons = crouch;
	port_pad(slot, &run);
	assert(!XInputGetState(device, &got) && got.Gamepad.wButtons == crouch &&
		got.Gamepad.sThumbLX == -32768 && got.Gamepad.sThumbLY == 32767);
	puts("PASS touch crouch eases a full run for one read, never a gamepad");
}

/* Check pad discovery, button and stick input, rumble and removal.
   The app supplies four pads and an out-of-range slot.
   The game sees no pads until the setting allows them. */
static void gamepad_test(void)
{
	enum { all_slots = (1u << 4) - 1, slot = 3, slot_bit = 1u << slot };
	DWORD added, gone;
	setenv("HALO2_PORT_GAMEPADS", "0", 1);
	struct port_pad_state state = {.buttons = start_mask, .left_x = -1234,
		.analog = {[pressure_x] = 255, [left_trigger] = 1, [right_trigger] = 201}};
	for (unsigned i = 0; i <= 4; i++)
		port_pad(i, &state);
	XInitDevices(0, NULL);
	assert(!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone));
	setenv("HALO2_PORT_GAMEPADS", "1", 1);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
	XInitDevices(0, NULL);
	assert(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone) && added == all_slots && !gone);
	HANDLE device = XInputOpen(XDEVICE_TYPE_GAMEPAD, slot, XDEVICE_NO_SLOT, NULL);
	assert(device);
	XINPUT_STATE got;
	assert(!XInputGetState(device, &got));
	assert(got.Gamepad.sThumbLX == -1234 && got.Gamepad.wButtons == start_mask);
	assert(!got.Gamepad.bAnalogButtons[pressure_x] && got.Gamepad.bAnalogButtons[pressure_y] == 255);
	assert(!got.Gamepad.bAnalogButtons[left_trigger] && got.Gamepad.bAnalogButtons[right_trigger] == 201);
	/* Here a round stick gains a tenth at its edge. A drag on the touch controls does not. */
	struct port_pad_state edge = {.right_x = 29697, .right_y = 13848};
	port_pad(slot, &edge);
	assert(!XInputGetState(device, &got) && got.Gamepad.sThumbRX == 32667 && got.Gamepad.sThumbRY == 15233);
	edge.touch = 1;
	port_pad(slot, &edge);
	assert(!XInputGetState(device, &got) && got.Gamepad.sThumbRX == 29697 && got.Gamepad.sThumbRY == 13848);
	crouch_test(device, slot);
	port_pad(slot, &state);
	XINPUT_FEEDBACK send = {.Rumble = {321, 65535}};
	XInputSetState(device, &send);
	assert(port_rumble(slot).left == 321 && port_rumble(slot).right == 65535 && !port_rumble(4).left);
	port_pad(slot, NULL);
	assert(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone) && !added && gone == slot_bit);
	assert(!port_rumble(slot).left && XInputGetState(device, &got));
	XInputClose(device);
	puts("PASS four pads, disable, swap, trigger threshold, sticks, motors and disconnect");
}

/* A film tap lasts until the next state read on slot zero or the film ends. */
static void film_tap_test(void)
{
	DWORD added, gone;
	XINPUT_STATE got;
	HANDLE device = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	assert(device && !port_film(1));
	port_gamepad_film(1);
	assert(port_film(0));
	assert(!XInputGetState(device, &got) && !got.Gamepad.bAnalogButtons[pressure_a]);
	assert(port_film(1) && port_film(0));
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone);
	assert(!XInputGetState(device, &got) && got.Gamepad.bAnalogButtons[pressure_a] == 255);
	assert(!XInputGetState(device, &got) && !got.Gamepad.bAnalogButtons[pressure_a]);
	assert(port_film(1));
	port_gamepad_film(0);
	assert(!XInputGetState(device, &got) && !got.Gamepad.bAnalogButtons[pressure_a]);
	assert(!port_film(1));
	XInputClose(device);
	puts("PASS a tap presses A once during a film and never carries over");
}

/* Check that a close takes back a requested pause, is noted beside the stop request without setting it, and is refused
   before a start and after a stop. The stand-in game does not act on a close. */
static void close_test(void)
{
	assert(port_close() == -1);
	start_game();
	pthread_mutex_lock(&session->lock);
	assert(!session->close);
	session->pause = 1;
	pthread_mutex_unlock(&session->lock);
	assert(!port_close());
	pthread_mutex_lock(&session->lock);
	assert(session->close && !session->pause && !session->stop);
	pthread_mutex_unlock(&session->lock);
	assert(!port_stop() && port_close() == -1);
	puts("PASS a close wakes the game, and is refused before a start and after a stop");
}

/* With a failed worker, stop must time out and a new start
   must fail until a later stop joins the monitor thread. */
static void failed_worker_test(void)
{
	stalled = 1;
	start_game();
	pthread_mutex_lock(&session->lock);
	session->worker_failed = 1;
	pthread_mutex_unlock(&session->lock);
	assert(port_stop() == -1 && port_start(NULL, 0) == -1);
	pthread_mutex_lock(&session->lock);
	stalled = 0;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
	assert(!port_stop());
	puts("PASS failed worker bounds stop and keeps a live image until joined");
}

int main(void)
{
	start_game();
	window_test();
	late_driver_test();
	gamepad_test();
	film_tap_test();
	tilt_test();
	assert(!port_stop() && !port_tilt(0, 0));
	close_test();
	failed_worker_test();
	return 0;
}
