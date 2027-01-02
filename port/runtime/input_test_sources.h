/* Real input paths for InputSearch.java. Run by input_test_search.py.
   Replay on one thread. A step ends after its event or poll, with no
   driver call still in flight. */
#define _GNU_SOURCE
#include <assert.h>
#include <math.h>
#include "io_github_kirklandsig_halo2port_InputSearch.h"
#include "runtime.h"
#undef PORT_EXPORT
#define PORT_EXPORT(name, symbol) __typeof__(name) port_##name
#include <dlfcn.h>
#include "monotonic.h"
static uint64_t search_time;
#define port_monotonic_ns() search_time
#define port_monotonic_ms() ((long long)(search_time / 1000000))
#include "input.c"
#define PORT_ANDROID_TEST
#include "../window/window_player.c"
/* Keep the device logs only while a test reads them. */
static FILE *pad_log;
#define fprintf(stream, ...) (pad_log ? fprintf(pad_log, __VA_ARGS__) : 0)
#include "../window/window_map.c"
#include "../android/host/pads.c"
#undef PORT_ANDROID_TEST

#include "gamepad_evdev.c"
#include "gamepad_evdev_layout.c"
#include "gamepad_evdev_binds.c"
#include "gamepad_evdev_halves.c"
#include "gamepad_evdev_twice.c"

#define _WIN32
#define PORT_HOST_WINDOWS_H
#include "windows_pads.h"
#define port_host_dlsym dlsym
#define port_host_dlopen dlopen
static int write_error;
#define port_host_last_error() write_error
#include "windows_maps.c"
#include "gamepad_windows.c"
#include "gamepad_reports.c"
#include "gamepad_reports_halves.c"
#include "gamepad_reports_twice.c"
#include "gamepad_reports_send.c"
#include "gamepad_playstation.c"
#include "gamepad_nintendo.c"
#undef _WIN32
#undef fprintf

/* Handles here are just the objects passed to port_handle_new. */
void *port_handle_object(HANDLE handle, enum port_handle_kind kind) { return handle; }
HANDLE port_handle_new(enum port_handle_kind kind, void *object, void (*close)(void *)) { return object; }
BOOL port_handle_close_kind(HANDLE handle, enum port_handle_kind kind) { return TRUE; }
static HANDLE handles[4];
void port_set_error(DWORD error) { abort(); }
int port_video_fifty(void) { return 0; }
unsigned port_gamepad_script_ports(void) { return 0; }
int port_gamepad_script_port(void) { return -1; }
void port_android_tilt_read(void) {}
struct port_session *session = &(struct port_session){.input = PTHREAD_MUTEX_INITIALIZER};

void port_window_note(const char *note) {}
void port_window_script_read(void) {}
double port_window_clock(void) { return search_time / 1e9; }
int port_window_level_ticks(unsigned *ticks) { return 0; }
static int capture(int on) { return on; }
const struct port_window_backend *port_window_backend_used(void)
{
	static const struct port_window_backend backend = {.capture = capture};
	return &backend;
}
void port_window_before_read(int port) { port_window_player_read(); }

#define JNI(name) Java_io_github_kirklandsig_halo2port_InputSearch_##name
#define ARGS JNIEnv *env, jclass test
static int sharing;
const char *port_window_setting(const char *name)
{
	return sharing && !strcmp(name, "HALO2_PORT_WINDOW_PLAYER") ? "first" : NULL;
}

static int pressed, absent;
int port_host_report_pad(unsigned long model) { return 0; }
static unsigned long library_read(unsigned long number, struct port_winpad_state *s)
{
	s->buttons = pressed ? PORT_WINPAD_START : 0;
	s->right_trigger = pressed ? 255 : 0;
	return absent;
}

static unsigned joystick_read(unsigned number, struct port_joy_state *s)
{
	s->buttons = pressed ? 3 : 0;
	return absent;
}

static void windows_sample(int number, int joining)
{
	struct port_winpad *pad = &port_winpads[number];
	if (joining)
	{
		struct port_winpad_state state = {0};
		if (number < PORT_WINPAD_COUNT)
			library_read(number, &state);
		else
		{
			const char *start = "b0", *trigger = "b1";
			pad->joypad.binds = 0;
			port_joy_bind(&pad->joypad, "start", 5, start, start + 2);
			port_joy_bind(&pad->joypad, "righttrigger", 12, trigger, trigger + 2);
			port_joypad_read(&pad->joypad, &state);
		}
		port_winpad_found(number, &state);
	}
	else
		port_winpad_read(number);
}

static void kernel_sample(struct port_evdev_pad *pad)
{
	struct input_event e = {.type = EV_KEY, .code = BTN_START, .value = pressed};
	port_evdev_event(pad, &e);
	e.code = BTN_TR2;
	port_evdev_event(pad, &e);
	e = (struct input_event){.type = EV_SYN, .code = SYN_REPORT};
	port_evdev_event(pad, &e);
}

static void report_sample(struct port_report_pad *pad)
{
	struct port_report_state state;
	unsigned char bytes[78] = {0x31, 0, 128, 128, 128, 128, 0, pressed ? 255 : 0, 0, 8, pressed ? 32 : 0};
	if (pad->kind->half)
	{
		bytes[0] = 0x30;
		bytes[3] = pressed ? 128 : 0;
		bytes[4] = pressed ? 2 : 0;
		bytes[5] = 0;
		pad->begun.step = PORT_SWITCH_OVER;
	}
	assert(pad->kind->read(pad, bytes, sizeof(bytes), &state) == PORT_REPORT_READ);
	port_report_heard(pad, bytes[0]);
	port_report_is_silent(pad, port_monotonic_ms());
	pad->spoke = 1;
	port_report_take(pad, &state);
}

/* The event and HID port searches use two whole pads and two halves
   that play as one. Names survive unplugging. Only the event search
   offers a cable step for device 1. */
static struct port_report_pad *port_report_place_by_id(int id)
{
	for (int i = 0; i < 4; i++)
		if (port_report_pads[i].name[0] == 'A' + id)
			return &port_report_pads[i];
	return NULL;
}

static int driver, number[4];

static void device(int id, int plug, int wired)
{
	struct port_evdev_pad *pad = &port_evdev_pads[id];
	pressed = 0;
	if (driver == 'E')
	{
		if (!plug)
		{
			port_gamepad_disconnect(pad->port);
			pad->fd = -1;
			port_evdev_part(pad);
			return;
		}
		*pad = (struct port_evdev_pad){.fd = 100 + id, .port = -1, .described = 1, .settled = 1};
		pad->who.id = (struct input_id){wired ? BUS_USB : BUS_BLUETOOTH, 1, 2, 3};
		pad->who.number[0] = 'A' + id;
		if (id >= 2)
		{
			pad->half = id == 2 ? PORT_EVDEV_LEFT_HALF : PORT_EVDEV_RIGHT_HALF;
			port_evdev_join(pad);
		}
		else
		{
			pad->port = port_evdev_choose_port(0, &pad->who);
			port_gamepad_device(pad->port);
			kernel_sample(pad);
		}
	}
	else if (driver == 'H')
	{
		struct port_host_pad found = {.model = id < 2 ? PORT_PSPAD_PS5 :
			id == 2 ? PORT_HOST_JOY_CON_LEFT : PORT_HOST_JOY_CON_RIGHT, .name = {'A' + id}};
		if (plug)
		{
			struct port_report_pad *p = port_report_place_by_id(id);
			if (!p || !p->open)
				p = port_report_new(&found, id < 2 ? &port_playstation_kind : &port_joy_con_kind, 0);
			assert(p);
			p->open = 1;
			p->opened = port_monotonic_ms();
			report_sample(p);
		}
		else
			port_report_out(port_report_place_by_id(id), 1);
	}
	else
	{
		absent = !plug;
		if (driver == 'J' && plug)
		{
			struct port_joypad joy = {.id = id, .model = id + 1};
			number[id] = port_winpad_place(&joy);
			assert(number[id] >= 0);
			struct port_winpad *slot = &port_winpads[number[id]];
			if (slot->joypad.model != joy.model)
				slot->last_port = -1;
			slot->joypad = joy;
		}
		windows_sample(number[id], plug);
		absent = 0;
	}
}

JNIEXPORT jint JNICALL JNI(port)(ARGS, jint id)
{
	if (driver == 'E')
		return port_evdev_pads[id].fd < 0 ? -1 : port_evdev_pads[id].port;
	if (driver == 'H')
	{
		struct port_report_pad *p = port_report_place_by_id(id);
		return p && p->open ? port_report_port(port_report_front(p)) : -1;
	}
	return number[id] < 0 ? -1 : port_winpads[number[id]].port;
}

JNIEXPORT void JNICALL JNI(plug)(ARGS, jint id, jboolean on, jboolean wired)
{
	device(id, on, wired);
}

JNIEXPORT void JNICALL JNI(reset)(ARGS, jint source, jboolean window, jboolean shared)
{
	static const __typeof__(port_window_player) initial = {.port = -1, .script_port = -1,
		.screen = PORT_WINDOW_PLAY, .zoomed_controller = -1, .look_key = PORT_WINDOW_KEYS};
	search_time = 10000000000ull;
	driver = source;
	sharing = shared;
	pressed = absent = 0;
	memset(handles, 0, sizeof(handles));
	memset(port_input_given, 0, sizeof(port_input_given));
	memset(port_gamepads, 0, sizeof(port_gamepads));
	memset(port_gamepad_keyboard, 0, sizeof(port_gamepad_keyboard));
	memset(port_gamepad_changes, 0, sizeof(port_gamepad_changes));
	memset(port_gamepad_read_change, 0, sizeof(port_gamepad_read_change));
	memset(port_gamepad_port_before_read, 0, sizeof(port_gamepad_port_before_read));
	port_gamepad_away_ports = port_gamepad_insertions = port_gamepad_removals = 0;
	port_gamepad_lent = port_gamepad_let_in = -1;
	port_gamepad_backend_calls(NULL, NULL);
	port_input_seated = 0;
	for (int i = 0; i < 4; i++)
		port_input_seats[i] = i;
	if (source == 'E')
	{
		memset(port_evdev_last, 0, sizeof(port_evdev_last));
		port_evdev_couple_count = 0;
		for (int i = 0; i < PORT_EVDEV_MAX; i++)
			port_evdev_pads[i].fd = -1;
	}
	if (source == 'H')
	{
		memset(port_report_pads, 0, sizeof(port_report_pads));
		memset(port_report_players, 0, sizeof(port_report_players));
	}
	if (source == 'X' || source == 'J')
	{
		memset(port_winpads, 0, sizeof(port_winpads));
		for (int i = 0; i < PORT_WINPAD_ALL; i++)
			port_winpads[i].port = port_winpads[i].last_port = -1;
		port_winpad_get = library_read;
		port_joy_state_of = joystick_read;
		for (int i = 0; i < 4; i++)
			number[i] = source == 'J' ? -1 : i;
	}
	if (source == 'T')
	{
		session->pads[0] = (struct port_pad_slot){.connected = 1};
		enabled = 1;
		present = 0;
		port_gamepad_backend_calls(read_pad, motors);
		update_pad(0, 0);
	}
	if (window)
	{
		port_window_player = initial;
		static struct port_window_map map, menu;
		if (!map.count)
			port_window_map_read(&map, &menu, port_window_player.fullscreen_key);
		port_window_player.map = map;
		port_window_player.menu = menu;
		port_window_plug_in();
		port_window_player.sampled_at = port_window_clock();
		port_window_on_focus(1);
	}
}

JNIEXPORT void JNICALL JNI(sample)(ARGS, jint id, jboolean down)
{
	pressed = down;
	if (driver == 'E')
		kernel_sample(&port_evdev_pads[id]);
	else if (driver == 'H')
		report_sample(port_report_place_by_id(id));
	else
		windows_sample(number[id], 0);
}

/* A steady radio report stops coming. The reader keeps checking. */
JNIEXPORT void JNICALL JNI(silent)(ARGS)
{
	port_report_is_silent(port_report_pads, port_monotonic_ms());
	for (int i = 0; i < 9; i++)
	{
		search_time += 250000000;
		port_report_is_silent(port_report_pads, port_monotonic_ms());
	}
}

JNIEXPORT void JNICALL JNI(touch)(ARGS, jintArray words)
{
	jint data[14];
	(*env)->GetIntArrayRegion(env, words, 0, 14, data);
	struct port_pad_state *pad = &session->pads[0].state;
	pad->buttons = data[0];
	for (int i = 0; i < 8; i++)
		pad->analog[i] = data[1 + i];
	pad->touch = data[13];
}

JNIEXPORT void JNICALL JNI(key)(ARGS, jint code, jboolean down)
{
	if (code == 1)
		port_window_on_button(code, down);
	else
		port_window_on_key(code, down);
}

JNIEXPORT void JNICALL JNI(frame)(ARGS, jint ms, jboolean window)
{
	search_time += (uint64_t)ms * 1000000;
	if (window)
		port_window_player_taken(PORT_WINDOW_AT_FRAME, port_window_clock());
}

JNIEXPORT void JNICALL JNI(focus)(ARGS, jboolean on, jboolean window)
{
	if (window)
		port_window_on_focus(on);
	else
		port_gamepad_away(on ? 0 : 15);
}

JNIEXPORT void JNICALL JNI(rumble)(ARGS, jboolean on)
{
	XINPUT_FEEDBACK f = {0};
	f.Rumble.wLeftMotorSpeed = f.Rumble.wRightMotorSpeed = 65535;
	if (on)
		port_XInputSetState(handles[0], &f);
	else
		port_gamepad_stop_rumble();
}

JNIEXPORT jint JNICALL JNI(speed)(ARGS)
{
	WORD left, right;
	port_gamepad_rumble(0, &left, &right);
	return left + right;
}

JNIEXPORT jint JNICALL JNI(read)(ARGS, jint seat)
{
	DWORD in, out;
	XINPUT_STATE state = {0};
	if (driver == 'T')
		port_android_changes();
	port_XGetDeviceChanges(&port_xdevice_gamepad, &in, &out);
	for (int i = 0; i < 4; i++)
	{
		if ((out & (1u << i)) && handles[i])
		{
			port_XInputClose(handles[i]);
			handles[i] = NULL;
		}
		if (in & (1u << i))
			handles[i] = port_XInputOpen(&port_xdevice_gamepad, i, -1, NULL);
	}
	if (!handles[seat] || port_XInputGetState(handles[seat], &state))
		return -1;
	struct port_input_gamepad pad = state.Gamepad;
	return (pad.wButtons & PORT_PAD_START ? 1 : 0) | (pad.bAnalogButtons[7] ? 2 : 0) |
		(pad.sThumbLY > 9000 ? 4 : 0) | (pad.bAnalogButtons[0] ? 8 : 0);
}

/* Only Start, fire and W can change here. No second copy or scripted
   input participates. Driver counters for duplicate detection, packet
   numbers and the diagnostic history cannot affect the next step. */
JNIEXPORT jbyteArray JNICALL JNI(memory)(ARGS, jboolean window, jboolean ports)
{
	unsigned char key[512], *out = key;
#define SAVE(value) do { memcpy(out, &(value), sizeof(value)); out += sizeof(value); } while (0)
	struct port_gamepad *pad = port_gamepads;
	if (ports)
	{
		if (driver == 'E')
			SAVE(port_evdev_couple_count);
		for (int i = 0; i < 4; i++)
		{
			if (driver == 'E')
			{
				SAVE(port_evdev_last[i].who.number[0]);
				SAVE(port_evdev_last[i].who.id.bustype);
			}
			else if (driver == 'H')
			{
				SAVE(port_report_pads[i].name[0]);
				const int port = port_report_pads[i].player ? port_report_pads[i].player->port : -1;
				SAVE(port);
				*out++ = port_report_pads[i].last_half != NULL;
			}
			else
			{
				struct port_winpad *slot = &port_winpads[i + (driver == 'J' ? PORT_WINPAD_COUNT : 0)];
				SAVE(slot->joypad.model);
				SAVE(slot->last_port);
			}
		}
	}
	*out++ = handles[0] != NULL;
	SAVE(pad->connected);
	SAVE(pad->state.Gamepad);
	SAVE(port_gamepad_keyboard[0].there);
	SAVE(port_gamepad_keyboard[0].state);
	struct port_input_presses *from[] = {&pad->presses, &port_gamepad_keyboard[0].presses};
	for (int i = 0; i < 2; i++)
	{
		SAVE(from[i]->button[PORT_INPUT_START]);
		SAVE(from[i]->button[PORT_ANALOG_RIGHT_TRIGGER]);
		uint64_t age = from[i]->last_read_ns ? search_time - from[i]->last_read_ns : UINT64_MAX;
		SAVE(age);
		age = from[i]->last_look_ns ? search_time - from[i]->last_look_ns : UINT64_MAX;
		SAVE(age);
	}
	SAVE(port_gamepad_insertions);
	SAVE(port_gamepad_removals);
	SAVE(port_input_seated);
	if (window)
	{
		*out++ = port_gamepad_port_before_read[0] != NULL;
		*out++ = port_gamepad_state_read(0);
		*out++ = port_window_player.given_to_read;
		double age = port_window_clock() - port_window_player.port_read_at;
		SAVE(age);
		age = port_window_clock() - port_window_player.game_read_at;
		SAVE(age);
		/* Level time stands still. No update can extend a tap. */
		int keys[] = {41, 26, PORT_WINDOW_KEYS + 1};
		for (int i = 0; i < 3; i++)
		{
			const struct port_window_press *p = &port_window_player.presses[keys[i]];
			SAVE(p->held);
			SAVE(p->blocked);
			SAVE(p->waiting);
			SAVE(p->given);
			SAVE(p->shown);
			SAVE(p->consumes_waiting_press);
		}
	}
#undef SAVE
	assert(out <= key + sizeof(key));
	jbyteArray result = (*env)->NewByteArray(env, out - key);
	(*env)->SetByteArrayRegion(env, result, 0, out - key, (jbyte *)key);
	return result;
}
