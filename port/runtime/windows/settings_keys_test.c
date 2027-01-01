/* Test the names saved and shown by the settings window with two keyboards on 64-bit Linux.
   Use the game's own key map. No Windows library or display is needed.

   clang -std=c99 -O1 -fms-extensions -Wno-ignored-attributes -Iport/platform -Iport/runtime/windows \
       -Dport_host_snprintf=snprintf -ffunction-sections -Wl,--gc-sections \
       port/runtime/windows/settings_keys_test.c port/window/window_map.c -o build/settings_keys_test && build/settings_keys_test
*/

#define _WIN32
#include "settings_keys.c"

/* A label gives the keyboard (A or B) and the scan code in hex, with 0x100
   for the extended bit. B labels only extended keys, including code zero. */
static int extended_only;

enum { VK_CONTROL_KEY = 0x11, A_SCAN = 0x1e, CONTROL_SCAN = 0x1d, PRINT_SCREEN_SCAN = 0x37 };
enum { EXTENDED_PREFIX = 0xe000 }; /* before a scan code from MapVirtualKeyW */
enum { PRESS_TIME = 42 };

int MultiByteToWideChar(unsigned page, unsigned long flags, const char *text, int size, wide *words, int count)
{
	int length = (int)strlen(text) + 1;
	if (page != UTF_8 || flags || size != -1 || length > count)
		return 0;
	for (int i = 0; i < length; i++)
		words[i] = (unsigned char)text[i];
	return length;
}

int GetKeyNameTextW(long place, wide *words, int count)
{
	unsigned scan = (unsigned)place >> SCAN_SHIFT;
	char label[PORT_KEY_ROOM];
	if (extended_only && scan < 0x100)
		return 0;
	snprintf(label, sizeof(label), "%c%03x", extended_only ? 'B' : 'A', scan);
	return MultiByteToWideChar(UTF_8, 0, label, -1, words, count) - 1;
}

static void check_words(const char *name, const char *expected)
{
	wide words[PORT_KEY_ROOM];
	memset(words, 0xff, sizeof(words));
	port_key_words(name, words);
	for (size_t i = 0; i <= strlen(expected); i++)
		if (words[i] != (unsigned char)expected[i])
		{
			printf("FAIL keyboard %c, %s should show %s (character %u was %x)\n",
				extended_only ? 'B' : 'A', name, expected, (unsigned)i, words[i]);
			exit(1);
		}
}

/* Check the words for every key by its name and by its number, and for a few special names.
   The expected labels come from the scan codes: extended ones first, so that a plain one can
   replace them. The lowest code wins in each group. */
static void test_labels(void)
{
	unsigned scans[PORT_WINDOW_KEYS] = {0};
	for (int code = 127; code >= 0; code--)
		scans[port_system_key_of(code, 1)] = 0x100 + code;
	if (!extended_only)
		for (unsigned code = 127; code; code--)
			if (code != ALT_PRINT_SCREEN_SCAN) /* It would hide Print Screen. */
				scans[port_system_key_of(code, 0)] = code;
	for (unsigned key = 0; key < PORT_WINDOW_KEYS; key++)
	{
		struct port_window_input input = {.kind = PORT_WINDOW_KEY, .code = (unsigned short)key};
		char name[PORT_KEY_ROOM], number[PORT_KEY_ROOM], label[PORT_KEY_ROOM];
		port_window_input_name(&input, name, sizeof(name));
		snprintf(number, sizeof(number), "key%u", key);
		snprintf(label, sizeof(label), "%c%03x", extended_only ? 'B' : 'A', scans[key]);
		check_words(name, scans[key] ? label : name);
		check_words(number, scans[key] ? label : number);
	}
	/* Plain code 0x55 is the lowest one without a key, and extended 0x37 is Print Screen. */
	check_words("key0", extended_only ? "B100" : "A055");
	check_words("printscreen", extended_only ? "B137" : "A137");
	check_words("NoNe", "No key");
	check_words("mouseleft", "mouseleft");
	check_words("unknown", "unknown");
	char long_name[PORT_KEY_ROOM + 2], prefix[PORT_KEY_ROOM];
	memset(long_name, 'z', PORT_KEY_ROOM);
	long_name[PORT_KEY_ROOM] = 0;
	memcpy(prefix, long_name, PORT_KEY_ROOM - 1);
	prefix[PORT_KEY_ROOM - 1] = 0;
	check_words(prefix, prefix);
	check_words(long_name, prefix);
	/* A two-byte character straddles the cut. */
	strcpy(long_name + PORT_KEY_ROOM - 2, "\xc3\xa9z");
	prefix[PORT_KEY_ROOM - 2] = 0;
	check_words(long_name, prefix);
}

/* A press normally carries its own scan code. Windows supplies missing codes
   by virtual key and can send a left Control just before right Alt. */
static unsigned mapped;
static struct window_message next_key;

unsigned MapVirtualKeyW(unsigned key, unsigned how) { return how == SCAN_OF_KEY ? mapped : 0; }

int PeekMessageW(struct window_message *message, void *window, unsigned first, unsigned last, unsigned how)
{
	*message = next_key;
	return next_key.message != 0;
}

static void press(unsigned message, unsigned key, long place, enum port_key expected, const char *saved)
{
	struct window_message event = {.message = message, .wparam = key, .lparam = place, .time = PRESS_TIME};
	char name[PORT_KEY_ROOM] = "";
	enum port_key got = port_key_of(&event, name);
	if (got != expected || strcmp(name, saved))
	{
		printf("FAIL message %x, key %x, flags %lx: got %d '%s', expected %d '%s'\n",
			message, key, place, got, name, expected, saved);
		exit(1);
	}
}

static void test_presses(void)
{
	/* Check the ordinary rows independently of the map used for the full sweep below. */
	static const struct { unsigned scan; const char *names; } rows[] = {
		{0x02, "1234567890"}, {0x10, "qwertyuiop"}, {A_SCAN, "asdfghjkl"}, {0x2c, "zxcvbnm"}};
	for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
		for (unsigned j = 0; rows[i].names[j]; j++)
		{
			char name[] = {rows[i].names[j], 0};
			press(KEY_DOWN, 'A', (rows[i].scan + j) << SCAN_SHIFT, PORT_KEY_TAKEN, name);
		}
	/* Try each code in the message and again with Windows supplying it for the same virtual key. */
	for (unsigned scan = 1; scan < 256; scan++)
		for (int extended = 0; extended <= 1; extended++)
		{
			unsigned key = port_system_key_of(scan, extended);
			struct port_window_input input = {.kind = PORT_WINDOW_KEY, .code = (unsigned short)key};
			char name[PORT_KEY_ROOM] = "";
			int take = key && key != LEFT_WINDOWS && key != RIGHT_WINDOWS;
			if (take)
				port_window_input_name(&input, name, sizeof(name));
			press(KEY_DOWN, 'A', (scan << SCAN_SHIFT) | (extended ? EXTENDED : 0), take ? PORT_KEY_TAKEN : PORT_KEY_IGNORED, name);
			mapped = scan | (extended ? EXTENDED_PREFIX : 0);
			press(KEY_DOWN, 'A', 0, take ? PORT_KEY_TAKEN : PORT_KEY_IGNORED, name);
		}
	press(WM_CLOSE, 0, 0, PORT_KEY_OTHER, "");
	press(KEY_DOWN, VK_ESCAPE, 0, PORT_KEY_ESCAPE, "");
	press(KEY_DOWN, VK_TEXT, A_SCAN << SCAN_SHIFT, PORT_KEY_IGNORED, "");
	press(KEY_UP, 'A', A_SCAN << SCAN_SHIFT, PORT_KEY_IGNORED, "");
	press(KEY_DOWN, 'A', (A_SCAN << SCAN_SHIFT) | WAS_DOWN, PORT_KEY_IGNORED, "");
	press(ALT_KEY_DOWN, 'A', (A_SCAN << SCAN_SHIFT) | WITH_ALT, PORT_KEY_ALT, "");
	press(KEY_UP, VK_PRINT_SCREEN, (PRINT_SCREEN_SCAN << SCAN_SHIFT) | EXTENDED, PORT_KEY_TAKEN, "printscreen");
	mapped = EXTENDED_PREFIX | CONTROL_SCAN;
	press(KEY_DOWN, VK_CONTROL_KEY, 0, PORT_KEY_TAKEN, "rctrl");
	press(KEY_DOWN, VK_PAUSE, 0, PORT_KEY_TAKEN, "pause");
	next_key = (struct window_message){.message = KEY_DOWN, .wparam = VK_ALT, .lparam = EXTENDED, .time = PRESS_TIME};
	press(KEY_DOWN, VK_CONTROL_KEY, CONTROL_SCAN << SCAN_SHIFT, PORT_KEY_IGNORED, "");
	next_key.time++;
	press(KEY_DOWN, VK_CONTROL_KEY, CONTROL_SCAN << SCAN_SHIFT, PORT_KEY_TAKEN, "lctrl");
}

int main(void)
{
	test_labels();
	extended_only = 1;
	test_labels();
	test_presses();
	return 0;
}
