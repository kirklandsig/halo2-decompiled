/* port/runtime/windows/settings_keys.c: port_key_of finds the game's name for a key the player presses.
   port_key_words finds Windows's label for that name (settings_keys.h). */

#ifdef _WIN32

#include "../host_windows.h"
#include "../../window/window_parts.h"
#include "../../window/window_system_keys.h"
#include "settings_keys.h"

#define CALL(answer) __declspec(dllimport) answer __stdcall
CALL(int) GetKeyNameTextW(long place, wide *words, int count);
CALL(unsigned) MapVirtualKeyW(unsigned key, unsigned how);
CALL(int) PeekMessageW(struct window_message *message, void *window, unsigned first, unsigned last, unsigned how);
#undef CALL

/* Keyboard messages from KEY_DOWN through KEYS_LAST. */
enum { KEY_DOWN = 0x100, KEY_UP = 0x101, ALT_KEY_DOWN = 0x104, KEYS_LAST = 0x108 };
/* Virtual keys in wparam. VK_TEXT carries a character in place of a key. */
enum { VK_ALT = 0x12, VK_PAUSE = 0x13, VK_ESCAPE = 0x1b, VK_PRINT_SCREEN = 0x2c, VK_TEXT = 0xe7 };
enum { SCAN_OF_KEY = 4 }; /* Ask MapVirtualKeyW for the scan code with its prefix. */
/* Flags in lparam alongside the scan code. */
enum { EXTENDED = 1 << 24, WITH_ALT = 1 << 29, WAS_DOWN = 1 << 30 };
/* Two scan codes, then three USB key numbers from window_system_keys.h. */
enum { PAUSE_SCAN = 0x45, ALT_PRINT_SCREEN_SCAN = 0x54, LEFT_CONTROL = 224, LEFT_WINDOWS = 227, RIGHT_WINDOWS = 231 };

/* Stand-ins for window.c so window_map.c can link. Reading a map needs settings and logging.
   Converting between keys and names uses neither. */
const char *port_window_setting(const char *name)
{
	(void)name;
	return NULL;
}

void port_window_note(const char *text)
{
	(void)text;
}

/* Returns 1 for the left Control that Windows inserts before right Alt on some keyboards.
   The next keyboard message is then right Alt with the same timestamp (as in window_system_input.c). */
static int is_made_up_control(const struct window_message *message)
{
	struct window_message next;
	return PeekMessageW(&next, NULL, KEY_DOWN, KEYS_LAST, 0) && next.wparam == VK_ALT && (next.lparam & EXTENDED) &&
		next.time == message->time;
}

enum port_key port_key_of(const struct window_message *message, char name[PORT_KEY_ROOM])
{
	const int down = message->message == KEY_DOWN || message->message == ALT_KEY_DOWN;
	struct port_window_input input = {.kind = PORT_WINDOW_KEY};
	unsigned scan = (unsigned)(message->lparam >> 16) & 0xff, key;
	int extended = (message->lparam & EXTENDED) != 0;
	if (message->message < KEY_DOWN || message->message > KEYS_LAST)
		return PORT_KEY_OTHER;
	/* Print Screen can send only a release. Count it as a press. */
	if ((!down && !(message->message == KEY_UP && message->wparam == VK_PRINT_SCREEN)) || message->wparam == VK_TEXT)
		return PORT_KEY_IGNORED;
	if (down && (message->lparam & WAS_DOWN))
		return PORT_KEY_IGNORED;
	if (message->wparam == VK_ESCAPE)
		return PORT_KEY_ESCAPE;
	if (message->message == ALT_KEY_DOWN && (message->lparam & WITH_ALT))
		return PORT_KEY_ALT;
	if (!scan) /* a keyboard on the screen, or a tool */
	{
		/* Windows gives the scan code in the low byte. A prefix of 0xe0 marks an extended key. */
		const unsigned full = MapVirtualKeyW((unsigned)message->wparam, SCAN_OF_KEY);
		scan = message->wparam == VK_PAUSE ? PAUSE_SCAN : full & 0xff;
		extended = message->wparam != VK_PAUSE && full >> 8 == 0xe0;
	}
	key = port_system_key_of(scan, extended);
	if (!key || key == LEFT_WINDOWS || key == RIGHT_WINDOWS || (key == LEFT_CONTROL && is_made_up_control(message)))
		return PORT_KEY_IGNORED;
	input.code = (unsigned short)key;
	port_window_input_name(&input, name, PORT_KEY_ROOM);
	return PORT_KEY_TAKEN;
}

void port_key_words(const char *name, wide words[PORT_KEY_ROOM])
{
	struct port_window_input input;
	unsigned scan;
	if (port_window_named(name, strlen(name), "none"))
		name = "No key";
	else if (port_window_input_named(name, strlen(name), &input) && input.kind == PORT_WINDOW_KEY)
	{
		/* Windows labels keys by scan code. Try plain codes first, then extended ones.
		   Skip the code for Alt+Print Screen so Print Screen gets its own label. */
		for (scan = 1; scan < 0x100; scan++)
		{
			const unsigned code = scan % 0x80;
			const int extended = scan >= 0x80;
			if (code != ALT_PRINT_SCREEN_SCAN && port_system_key_of(code, extended) == input.code &&
				GetKeyNameTextW((long)(code << 16 | (extended ? EXTENDED : 0)), words, PORT_KEY_ROOM) > 0)
				return;
		}
	}
	if (!MultiByteToWideChar(UTF_8, 0, name, -1, words, PORT_KEY_ROOM))
		words[PORT_KEY_ROOM - 1] = 0; /* (cut short) */
}

#endif
