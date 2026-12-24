/* The app, its window backend and the real input slots. The stand-ins
   supply a mapped frame and keep a presentation busy during removal. */
#define _GNU_SOURCE
#include "app_internal.h"
#include "../../runtime/runtime.h"
#include "../../runtime/host_input.h"
#include "../../window/window_backend.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct port_session *session;
int port_video_fifty(void) { return 0; }
int port_gamepad_script_start(void) { return 0; }
unsigned port_gamepad_script_ports(void) { return 0; }
void port_set_error(DWORD value) { (void)value; }

static int game(struct port_session *host, port_init *starts, size_t count)
{
	(void)starts;
	(void)count;
	pthread_mutex_lock(&host->lock);
	session = host;
	host->progress.state = PORT_RUNNING;
	while (!host->stop)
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
static unsigned area[24];
static atomic_int drawing, removed;
static int closes;

void ANativeWindow_acquire(struct ANativeWindow *window) { window->refs++; }
void ANativeWindow_release(struct ANativeWindow *window) { assert(!drawing); window->refs--; }
void port_surface_close(void) { assert(!drawing); closes++; }
unsigned char *port_surface_begin(struct ANativeWindow *window, unsigned *width, unsigned *height)
{
	assert(window->refs == 1);
	*width = window->width;
	*height = window->height;
	return (unsigned char *)area;
}
int port_surface_present(void)
{
	drawing = 1;
	usleep(50000);
	assert(!removed);
	drawing = 0;
	return 1;
}

static int picture(void)
{
	const unsigned frame[4] = {1, 2, 3, 4};
	struct port_window_picture place;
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
	port_window(NULL);
	removed = 1;
	assert(!pthread_join(thread, NULL));
	assert(!wide.refs && closes == 1 && !picture());
	assert(area[0] == 0xff000000 && area[1] == 0xff000001 && area[4] == 0xff000002 && area[5] == 0xff000000);
	removed = 0;
	port_window(&wide);
	port_window(&tall);
	assert(!wide.refs && tall.refs && picture());
	assert(area[0] == 0xff000000 && area[4] == 0xff000001 && area[19] == 0xff000004 && area[20] == 0xff000000);
	port_window(NULL);
	assert(!tall.refs && closes == 3);
	puts("PASS window attach, bars, in-flight removal, replace, rotate and detach");
}

int main(void)
{
	assert(!port_start(NULL, 0));
	while (port_status().state != PORT_RUNNING)
		usleep(1000);
	window_test();
	DWORD added, gone;
	setenv("HALO2_PORT_GAMEPADS", "0", 1);
	struct port_pad_state state = {.buttons = 16, .analog = {0, 0, 255, 0, 0, 0, 1, 201}, .left_x = -1234};
	for (unsigned i = 0; i <= 4; i++)
		port_pad(i, &state);
	XInitDevices(0, NULL);
	assert(!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone));
	setenv("HALO2_PORT_GAMEPADS", "1", 1);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
	XInitDevices(0, NULL);
	assert(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone) && added == 15 && !gone);
	HANDLE device = XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, 0, NULL);
	assert(device);
	XINPUT_STATE got;
	assert(!XInputGetState(device, &got));
	assert(got.Gamepad.sThumbLX == -1234 && got.Gamepad.wButtons == 16);
	assert(!got.Gamepad.bAnalogButtons[2] && got.Gamepad.bAnalogButtons[3] == 255);
	assert(!got.Gamepad.bAnalogButtons[6] && got.Gamepad.bAnalogButtons[7] == 201);
	XINPUT_FEEDBACK send = {.Rumble = {321, 65535}};
	XInputSetState(device, &send);
	assert(port_rumble(3).left == 321 && port_rumble(3).right == 65535 && !port_rumble(4).left);
	port_pad(3, NULL);
	assert(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone) && !added && gone == 8);
	assert(!port_rumble(3).left && XInputGetState(device, &got));
	XInputClose(device);
	device = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, 0, NULL);
	assert(device && !port_film(1));
	port_gamepad_film(1);
	assert(port_film(0));
	assert(!XInputGetState(device, &got) && !got.Gamepad.bAnalogButtons[0]);
	assert(port_film(1) && port_film(0));
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &added, &gone);
	assert(!XInputGetState(device, &got) && got.Gamepad.bAnalogButtons[0] == 255);
	assert(!XInputGetState(device, &got) && !got.Gamepad.bAnalogButtons[0]);
	assert(port_film(1));
	port_gamepad_film(0);
	assert(!XInputGetState(device, &got) && !got.Gamepad.bAnalogButtons[0]);
	assert(!port_film(1));
	XInputClose(device);
	puts("PASS a tap presses A once during a film and never carries over");
	assert(!port_stop());
	puts("PASS four pads, disable, swap, trigger threshold, sticks, motors and disconnect");
	return 0;
}
