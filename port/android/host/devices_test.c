/* Test the app's window and gamepad slots without Android devices.
   A stand-in keeps a frame in flight while the app removes the window.
   Also check that a failed worker limits how long stop waits and that
   the game cannot restart until the old game thread exits. */
#define _GNU_SOURCE
#include "app_internal.h"
#include "app_calls.h"
#include "../../runtime/runtime.h"
#include "../../runtime/host_input.h"
#include "../../window/window_backend.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdlib.h>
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

struct ANativeWindow { int refs, width, height; };
static struct port_window_picture place;
static atomic_int drawing, detaching, removed;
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
	drawing = 1;
	/* Give the other thread time to call port_window(NULL).
	   It must wait for this frame to finish. */
	while (!detaching)
		usleep(1000);
	usleep(50000);
	assert(!removed);
	drawing = 0;
	return 1;
}

static int picture(void)
{
	const unsigned frame[4] = {1, 2, 3, 4};
	return port_window_library_backend.show((const unsigned char *)frame, 2, 2, 8, &place);
}

static void *draw(void *unused)
{
	assert(picture());
	return unused;
}

static void window_test(void)
{
	struct ANativeWindow wide = {0, 6, 4}, tall = {0, 4, 6};
	pthread_t thread;
	assert(!picture());
	port_window(&wide);
	assert(!pthread_create(&thread, NULL, draw, NULL));
	while (!drawing)
		usleep(1000);
	detaching = 1;
	port_window(NULL);
	removed = 1;
	assert(!pthread_join(thread, NULL));
	assert(!wide.refs && closes == 1 && !picture());
	assert(place.x == 1 && place.y == 0 && place.width == 4 && place.height == 4);

	/* Replace the wide window with a tall one while both exist. */
	removed = 0;
	port_window(&wide);
	port_window(&tall);
	assert(!wide.refs && tall.refs && picture());
	assert(place.x == 0 && place.y == 1 && place.width == 4 && place.height == 4);
	port_window(NULL);
	assert(!tall.refs && closes == 3);
	puts("PASS window attach, bars, in-flight removal, replace, rotate and detach");
}

/* A driver that does not answer may not keep the app from giving up its window, and gets no more calls for it. */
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

int main(void)
{
	start_game();
	window_test();
	late_driver_test();

	/* The app supplies four pads and an out-of-range slot.
	   The game sees no pads until the setting allows them. */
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
	assert(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone) && added == 15 && !gone);
	HANDLE device = XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, XDEVICE_NO_SLOT, NULL);
	assert(device);
	XINPUT_STATE got;
	assert(!XInputGetState(device, &got));
	assert(got.Gamepad.sThumbLX == -1234 && got.Gamepad.wButtons == start_mask);
	assert(!got.Gamepad.bAnalogButtons[pressure_x] && got.Gamepad.bAnalogButtons[pressure_y] == 255);
	assert(!got.Gamepad.bAnalogButtons[left_trigger] && got.Gamepad.bAnalogButtons[right_trigger] == 201);
	/* A round stick at its edge reaches a tenth further. A drag on the touch controls does not. */
	struct port_pad_state edge = {.right_x = 29697, .right_y = 13848};
	port_pad(3, &edge);
	assert(!XInputGetState(device, &got) && got.Gamepad.sThumbRX == 32667 && got.Gamepad.sThumbRY == 15233);
	edge.touch = 1;
	port_pad(3, &edge);
	assert(!XInputGetState(device, &got) && got.Gamepad.sThumbRX == 29697 && got.Gamepad.sThumbRY == 13848);
	port_pad(3, &state);
	XINPUT_FEEDBACK send = {.Rumble = {321, 65535}};
	XInputSetState(device, &send);
	assert(port_rumble(3).left == 321 && port_rumble(3).right == 65535 && !port_rumble(4).left);
	port_pad(3, NULL);
	assert(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone) && !added && gone == 8);
	assert(!port_rumble(3).left && XInputGetState(device, &got));
	XInputClose(device);
	/* A film tap lasts until the next state read on slot zero or the film ends. */
	device = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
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
	assert(!port_stop());
	puts("PASS four pads, disable, swap, trigger threshold, sticks, motors and disconnect");

	/* With a failed worker, stop must time out and a new start
	   must fail until the old game thread exits. */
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
	return 0;
}
