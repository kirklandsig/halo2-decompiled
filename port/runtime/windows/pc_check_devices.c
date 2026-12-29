/* port/runtime/windows/pc_check_devices.c checks the PC's devices and windows for check-pc.exe.
   Start with the part_ function for the check you want. The parts table in pc_check.c
   lists them in report order. They cover the console window, graphics card, sound,
   music, microphone, gamepads, keyboards and displays. */

#include "pc_check.h"
#include "../host_input.h" /* PORT_MAP_DIGITS */
#include "../gamepad_windows.h"
#include "../host_wave.h"
#include "../../graphics/vulkan_api.h"

/* Items in port/docs/windows_by_hand.md, also printed in the headings in pc_check.c. */
enum { ITEM_GAMEPAD = 9, ITEM_TWO_DISPLAYS = 17, ITEM_REMOTE_DESKTOP = 21, ITEM_OTHER_KEYBOARDS = 22 };

/* ---- the text window ---- */

/* the status Windows gives a program that Ctrl+C ended */
#define ENDED_BY_CTRL_C 0xc000013aul

/* Shows part_break that the program ended through exit. */
static void at_the_end(void) { _write(1, "the end\n", 8); }

/* Stands for a program of the port at Ctrl+C. It is a part of its own, in a
   console without a window. It sends itself the event and must then end
   through exit, which at_the_end shows. If the event does not end it, it ends
   itself with STATUS_LET_GO. */
void part_break_self(void)
{
	void *kernel = dlopen("kernel32.dll", RTLD_NOW);
	int (__stdcall *send)(unsigned long, unsigned long) = NULL;
	if (kernel)
		*(void **)&send = dlsym(kernel, "GenerateConsoleCtrlEvent");
	atexit(at_the_end);
	if (stands_in("abrupt")) /* as with no handler of the port's */
		TerminateProcess(GetCurrentProcess(), ENDED_BY_CTRL_C);
	if (send && !stands_in("deaf"))
		send(0, 0); /* Ctrl+C, to every program of this console */
	pause_ms(6000); /* the event ends the program long before that */
	TerminateProcess(GetCurrentProcess(), STATUS_LET_GO);
}

void part_break(void)
{
	char text[256];
	unsigned long status = 0;
	struct timespec start;
	long took;
	int answer;
	clock_gettime(CLOCK_MONOTONIC, &start);
	answer = run_part("break-self", text, sizeof(text), &status, 10);
	took = milliseconds_since(&start);
	if (answer == 0 && status == ENDED_BY_CTRL_C && strstr(text, "the end"))
		result(PASSED, "Ctrl+C in the text window ends a program of the port, after it has put its things away (%ld ms).", took);
	else
		result(FAILED, "Ctrl+C did not end a program of the port as it should (status %lx%s): close the game by its window.", status,
			answer == 0 && status == ENDED_BY_CTRL_C ? ", its things not put away" : "");
}

/* ---- the graphics card ---- */

/* a virtual graphics card, a kind of device that vulkan_api.h has no name for */
#define VIRTUAL_CARD 3
#define MOST_CARDS 8

static const char *card_kind(unsigned long type)
{
	switch (type)
	{
	case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "a graphics card in the processor's package";
	case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return "a graphics card";
	case VIRTUAL_CARD: return "a virtual machine's graphics card";
	case VK_PHYSICAL_DEVICE_TYPE_CPU: return "a software driver (the processor draws)";
	default: return "a device of another kind";
	}
}

void part_graphics(void)
{
	const char *set = port_setting("PORT_PC_CHECK_GRAPHICS");
	void *library = dlopen(set && *set ? set : "vulkan-1.dll", RTLD_NOW);
	VkResult (PORT_VKAPI *create)(const VkInstanceCreateInfo *, const void *, VkInstance *);
	VkResult (PORT_VKAPI *list)(VkInstance, uint32_t *, VkPhysicalDevice *);
	void (PORT_VKAPI *properties_of)(VkPhysicalDevice, port_vk_physical_device_properties *);
	static port_vk_physical_device_properties properties;
	VkPhysicalDevice devices[MOST_CARDS];
	VkApplicationInfo application;
	VkInstanceCreateInfo info;
	VkInstance instance = NULL;
	uint32_t count = MOST_CARDS, i;
	int cards = 0;
	char plain[80];
	if (!library)
	{
		result(FAILED, "This PC has no Vulkan loader for 32-bit programs, so no graphics card can draw the game: the processor "
			"will, many times slower. "
			"Install the card's current driver, from the card's maker: it brings it.");
		return;
	}
	*(void **)&create = dlsym(library, "vkCreateInstance");
	*(void **)&list = dlsym(library, "vkEnumeratePhysicalDevices");
	*(void **)&properties_of = dlsym(library, "vkGetPhysicalDeviceProperties");
	if (!create || !list || !properties_of)
	{
		result(FAILED, "The Vulkan loader lacks a call the game needs. Install the card's current driver, from the card's maker.");
		return;
	}
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = VK_API_VERSION_1_0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	info.pApplicationInfo = &application;
	if (create(&info, NULL, &instance) != VK_SUCCESS || list(instance, &count, devices) < 0 || !count)
	{
		result(FAILED, "Vulkan is here, but no driver a 32-bit program can use, so the processor will draw the game, many times "
			"slower. Install the card's current driver, from the card's maker.");
		return;
	}
	for (i = 0; i < count && i < MOST_CARDS; i++)
	{
		memset(&properties, 0, sizeof(properties));
		properties_of(devices[i], &properties);
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		cards += properties.deviceType >= VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU && properties.deviceType <= VIRTUAL_CARD;
		result(TO_KNOW, "Vulkan offers %s: %s.", card_kind((unsigned long)properties.deviceType),
			outside_words(plain, sizeof(plain), properties.deviceName));
	}
	if (cards)
		result(PASSED, "A graphics card can draw the game.");
	else
		result(FAILED, "No graphics card draws for a 32-bit program, only the processor, many times slower. Install the card's "
			"current driver, from the card's maker.");
}

/* ---- sound, music and the microphone ---- */

#define SOUND_BLOCKS 10
#define SOUND_BLOCK_BYTES 9600 /* 50 ms: 48,000 a second, two channels, 16 bits */
#define SOUND_PATIENCE_MS 5000 /* the blocks together last 500 */
#define SOUND_TOO_QUICK_MS 300
#define SOUND_SLOW_OPEN_MS 1000

/* the sound library's errors that have an advice of their own */
#define WAVE_NO_SUCH_DEVICE 2
#define WAVE_DEVICE_TAKEN 4
#define WAVE_NO_DRIVER 6

/* Opens the default device in stereo, plays half a second of silence and takes the time of both.
   The game can try six channels first and pauses the device before it queues sound. */
void part_sound(void)
{
	static char silence[SOUND_BLOCKS][SOUND_BLOCK_BYTES];
	static struct port_wave_block blocks[SOUND_BLOCKS];
	static const struct port_wave_format format = {PORT_WAVE_PLAIN, 2, 48000, 192000, 4, 16, 0};
	const struct port_wave_calls *calls = port_host_wave_calls(port_setting("HALO2_PORT_SOUND_WINDOWS_LIBRARY"));
	void *device = NULL;
	struct timespec start;
	unsigned int answer, i, done = 0;
	long opened, took;
	if (!calls || !calls->output)
	{
		result(FAILED, "Windows's sound library cannot be used. The game plays without sound. "
			"Install Windows's updates and restart the PC.");
		return;
	}
	clock_gettime(CLOCK_MONOTONIC, &start);
	answer = calls->out_open(&device, PORT_WAVE_DEFAULT_DEVICE, &format, 0, 0, 0);
	opened = milliseconds_since(&start);
	if (answer == WAVE_NO_SUCH_DEVICE || answer == WAVE_NO_DRIVER)
	{
		result(FAILED, "This PC has no sound device now. The game runs without sound. "
			"Plug in or switch on a speaker or a headset, and it sounds within about two seconds.");
		return;
	}
	if (answer == WAVE_DEVICE_TAKEN)
	{
		result(FAILED, "Another program has the sound device to itself. The game stays silent until that "
			"program lets go: end it.");
		return;
	}
	if (answer || !device)
	{
		result(FAILED, "The sound device does not open for the game's sound (error %u). "
			"Choose another device in Windows's sound settings, or install this one's current driver.", answer);
		return;
	}
	clock_gettime(CLOCK_MONOTONIC, &start);
	for (i = 0; i < SOUND_BLOCKS; i++)
	{
		blocks[i].data = silence[i];
		blocks[i].length = SOUND_BLOCK_BYTES;
		answer = calls->out_prepare(device, &blocks[i], sizeof(blocks[i]));
		if (!answer)
			answer = calls->out_write(device, &blocks[i], sizeof(blocks[i]));
		if (answer)
			break;
	}
	while (!answer && done < SOUND_BLOCKS && milliseconds_since(&start) < SOUND_PATIENCE_MS)
	{
		pause_ms(2);
		for (done = 0; done < SOUND_BLOCKS && (((volatile struct port_wave_block *)&blocks[done])->flags & PORT_WAVE_DONE);)
			done++;
	}
	took = milliseconds_since(&start);
	if (answer)
		result(FAILED, "The sound device opened and then refused the sound (error %u): it may just have been switched off. "
			"Switch it on and try again.",
			answer);
	else if (done < SOUND_BLOCKS)
		result(FAILED, "The sound device took half a second of silence and had not played it after 5 s. Choose another device in "
			"Windows's sound settings.");
	else if (took < SOUND_TOO_QUICK_MS)
		result(TO_KNOW, "The sound device took half a second of silence in %ld ms: it does not play at a real device's pace.",
			took);
	else
		result(PASSED, "The sound device opened in %ld ms and played half a second of silence in %ld ms.", opened, took);
	if (opened > SOUND_SLOW_OPEN_MS)
		result(TO_KNOW, "The sound device was slow to open (%ld ms): the game may be silent for its first seconds.", opened);
	calls->out_reset(device);
	for (i = 0; i < SOUND_BLOCKS; i++)
		if (blocks[i].flags & PORT_WAVE_PREPARED)
			calls->out_unprepare(device, &blocks[i], sizeof(blocks[i]));
	calls->out_close(device);
}

/* NULL when Windows's decoder for the music is here and starts, else what is missing (windows/pc_check_music.c) */
const char *port_pc_check_music(void);

void part_music(void)
{
	if (port_pc_check_music())
		result(FAILED, "The game's music will be silent: this Windows has no decoder for it, or the decoder does not start. On an "
			"edition with an N in its name, install the Media Feature Pack from the optional features in Windows's settings, on "
			"another one Windows's updates. Then restart the PC.");
	else
		result(PASSED, "Windows has its decoder for the game's music, and it starts.");
}

#define MICROPHONE_KEY "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone"

/* Windows's switches for the microphone: for all of the PC, for the user, and for the user's programs that did not come
   from its store */
static void look_at_microphone_switches(void)
{
	static const struct { int of_pc; const char *key; } switches[] = {{1, MICROPHONE_KEY},
		{0, MICROPHONE_KEY}, {0, MICROPHONE_KEY "\\NonPackaged"}};
	char text[64];
	int known = 0, off = 0;
	size_t i;
	for (i = 0; i < sizeof(switches) / sizeof(switches[0]); i++)
		if (setting_at(switches[i].of_pc, switches[i].key, "Value", 0, text, sizeof(text)))
		{
			known++;
			off += !strcmp(text, "Deny");
		}
	if (off)
		result(FAILED, "The microphone is switched off for programs in Windows's privacy settings: the others in a network game "
			"would not hear you. Switch on \"let desktop apps access your microphone\" there. You hear them all the same.");
	else if (known)
		result(PASSED, "Windows's privacy settings let the game use a microphone.");
}

void part_microphone(void)
{
	const char *set = port_setting("HALO2_PORT_SOUND_WINDOWS_LIBRARY");
	void *library = dlopen(set && *set ? set : "winmm.dll", RTLD_NOW);
	unsigned int (__stdcall *count_of)(void) = NULL;
	if (library)
		*(void **)&count_of = dlsym(library, "waveInGetNumDevs");
	if (count_of)
		result(TO_KNOW, "Microphones: %u (counted, not opened).", count_of());
	look_at_microphone_switches();
}

/* ---- the gamepads ---- */

/* The end of the advice for a gamepad that neither the library nor the game knows: the player can give the game a line
   that says which button is which (gamepad_windows_maps.c, "Maps"). PORT_MAP_DIGITS_OF gives the values for the
   digits in it. */
#define MAP_LINE "a line for it in settings.txt, HALO2_PORT_GAMEPAD_MAP: the one for Windows in SDL's list of game controllers with " \
	PORT_MAP_DIGITS " in its first word."

#define LIBRARY_PADS 4 /* the library has four places */

/* a battery as the library tells it: its kind and how full it is */
enum { BATTERY_KIND, BATTERY_LEVEL, BATTERY_BYTES };
enum { PLAIN_CELLS = 2, RECHARGED_CELLS = 3 }; /* the kinds that have a level */
enum { BATTERY_LOW = 1 };                      /* 0 is empty, 3 full */

typedef unsigned long (__stdcall *pad_state_call)(unsigned long port, struct port_winpad_state *state);

/* Count the pads known to the library and check their batteries and motors.
   Request zero speed so the motors stay still. */
static unsigned long look_at_library_pads(void *library, pad_state_call state_of)
{
	unsigned long (__stdcall *motors_of)(unsigned long, void *) = NULL;
	unsigned long (__stdcall *battery_of)(unsigned long, unsigned char, void *) = NULL;
	struct port_winpad_state state;
	unsigned long port, found = 0, no_motors = 0, low = 0;
	*(void **)&motors_of = dlsym(library, "XInputSetState");
	*(void **)&battery_of = dlsym(library, "XInputGetBatteryInformation");
	for (port = 0; port < LIBRARY_PADS; port++)
	{
		unsigned short still[2] = {0, 0};
		unsigned char battery[BATTERY_BYTES] = {0, 0};
		if (state_of(port, &state) != 0)
			continue;
		found++;
		no_motors += !motors_of || motors_of(port, still) != 0;
		low += battery_of && battery_of(port, 0, battery) == 0 &&
			(battery[BATTERY_KIND] == PLAIN_CELLS || battery[BATTERY_KIND] == RECHARGED_CELLS) && battery[BATTERY_LEVEL] <= BATTERY_LOW;
	}
	if (found)
	{
		result(PASSED, "Gamepads found: %lu.", found);
		if (no_motors)
			result(FAILED, "%lu of them did not take a speed for the motors: they will not rumble. "
				"Plug them in again, or charge them.", no_motors);
		if (low)
			result(TO_KNOW, "The battery is low in %lu of them.", low);
	}
	return found;
}

/* Count pairs of unmapped Joy-Con halves and report any spare halves or charging grips. */
static int pairs_of_halves(int left, int right, int grips)
{
	const int pairs = left < right ? left : right;
	if (left != right)
		result(TO_KNOW, "Halves of a gamepad without their other half: %d. The left and the right half play as one gamepad, so connect "
			"both.", left + right - 2 * pairs);
	if (grips)
		result(TO_KNOW, "A charging grip for the two halves of a gamepad is plugged in. The game plays with it once both sit in it.");
	return pairs;
}

/* Reports unmapped gamepads whose device reports the game knows how to read.
   The count includes models that a launcher tells the game to ignore.
   known gives the count of each kind. If beside is true, an Xbox pad is
   also present. Warn that Windows may list the same pad twice. Otherwise
   report the count of each kind. */
static void tell_report_pads(const int known[PORT_HOST_PAD_KINDS], int beside)
{
	static const struct { const char *one, *all; } kinds[PORT_HOST_PAD_KINDS] = {
		[PORT_HOST_PAD_PLAYSTATION] = {"PlayStation gamepad", "PlayStation gamepads"},
		[PORT_HOST_PAD_SWITCH] = {"Switch Pro Controller", "Switch Pro Controllers"},
		[PORT_HOST_PAD_JOY_CON] = {"gamepad in two halves", "Gamepads in two halves"}};
	int k;
	for (k = 1; k < PORT_HOST_PAD_KINDS; k++)
	{
		if (known[k] && beside)
			result(TO_KNOW, "A %s is plugged in too. It may be the same one as the Xbox pad, shown to Windows twice. If it "
				"is another, it plays from the first button that you press on it.", kinds[k].one);
		else if (known[k])
			result(PASSED, "%s found: %d. The game reads them and drives their motors.", kinds[k].all, known[k]);
	}
}

/* Reports the pads that the gamepad library does not know: those the game has a list of buttons for, those it reads by
   their own reports, and the others. LIBRARY is the test's stand-in, or NULL to ask only the system. FOUND is how many
   pads the gamepad library knows. A pad's model is its maker's number << 16 | its model's. */
static void look_at_other_pads(void *library, unsigned long found)
{
	struct port_host_pad pads[PORT_HOST_PADS];
	int left = 0, right = 0, grips = 0;
	int listed = port_host_other_gamepads(library, pads, PORT_HOST_PADS);
	unsigned long model = 0, mapped = 0; /* the first that nobody knows, and the first with a list of its buttons */
	int others = 0, by_reports = 0, known[PORT_HOST_PAD_KINDS] = {0}, k;
	listed = listed < PORT_HOST_PADS ? listed : PORT_HOST_PADS;
	for (k = 0; k < listed; k++)
	{
		int report_kind;
		/* (a line of the player's goes before the pad's own reports, as in the game: gamepad_windows.c) */
		if (port_joypad_mapped(pads[k].model))
		{
			if (!mapped)
				mapped = pads[k].model;
			continue;
		}
		left += pads[k].model == PORT_HOST_JOY_CON_LEFT;
		right += pads[k].model == PORT_HOST_JOY_CON_RIGHT;
		grips += pads[k].model == PORT_HOST_JOY_CON_GRIP;
		report_kind = port_host_report_pad(pads[k].model);
		if (report_kind)
		{
			known[report_kind]++;
			by_reports++;
		}
		else
		{
			if (!model)
				model = pads[k].model;
			others++;
		}
	}
	known[PORT_HOST_PAD_JOY_CON] = pairs_of_halves(left, right, grips);
	tell_report_pads(known, found != 0);
	if (mapped)
		result(PASSED, "Windows%s has a gamepad that its gamepad library does not know (%04lx:%04lx), and the game has a list of its "
			"buttons: it plays, and does not rumble.%s", found ? " also" : "", mapped >> 16, mapped & 0xffff, found ? " If a program "
			"shows the same pad to Windows as an Xbox pad, the game takes only one of the two." : "");
	if (others && (found || mapped || by_reports))
		result(TO_KNOW, "Windows also has %d gamepad%s or joystick%s that neither its gamepad library nor the game knows (%04lx:%04lx). The "
			"game cannot use %s as it is, unless a program already shows it to Windows as an Xbox pad, or you give the game " MAP_LINE,
			others, others > 1 ? "s" : "", others > 1 ? "s" : "", model >> 16, model & 0xffff, others > 1 ? "one" : "it",
			PORT_MAP_DIGITS_OF(model >> 16, model & 0xffff));
	else if (others)
	{
		result(FAILED, "A gamepad or joystick is plugged in (%04lx:%04lx) that neither Windows's gamepad library nor the game knows: the game "
			"cannot use it as it is. Play with the keyboard and the mouse or with an Xbox pad, or start a program that shows this pad "
			"to Windows as an Xbox pad, or give the game " MAP_LINE, model >> 16, model & 0xffff,
			PORT_MAP_DIGITS_OF(model >> 16, model & 0xffff));
		needless(ITEM_GAMEPAD);
	}
	else if (!found && !mapped && !by_reports)
	{
		result(NOT_CHECKED, "No gamepad is plugged in or switched on. The keyboard and the mouse play too. To have a gamepad looked "
			"at, plug it in and start this again.");
		needless(ITEM_GAMEPAD);
	}
}

PORT_IMPORT void *__stdcall LoadLibraryExA(const char *name, void *file, unsigned long flags);

/* Looks for the gamepad library where the game does (port_winpad_load in ../gamepad_windows.c), and for gamepads in it. */
void part_gamepads(void)
{
	static const char *const names[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
	const char *set = port_setting("HALO2_PORT_GAMEPAD_LIBRARY");
	void *library = NULL;
	pad_state_call state_of = NULL;
	size_t i;
	if (set && *set)
		library = dlopen(set, RTLD_NOW);
	else
		for (i = 0; !library && i < sizeof(names) / sizeof(names[0]); i++)
			library = LoadLibraryExA(names[i], NULL, PORT_LOAD_FROM_SYSTEM_FOLDER);
	if (library)
		*(void **)&state_of = dlsym(library, "XInputGetState");
	if (!state_of)
	{
		result(FAILED, "Windows's gamepad library is not here: gamepads will not work. The keyboard and the "
			"mouse do. Install Windows's updates to get it back.");
		return;
	}
	look_at_other_pads(set && *set ? library : NULL, look_at_library_pads(library, state_of));
}

/* ---- the keyboards ---- */

/* a layout's language: the low bits of its handle */
#define LANGUAGE_BITS 0x3ff
enum { CHINESE = 0x04, JAPANESE = 0x11, KOREAN = 0x12 };
/* how a sign is typed, in the answer's high byte: with ctrl and alt, which is what the right alt key stands for */
#define WITH_CTRL_AND_ALT 0x600
#define MOST_LAYOUTS 32

/* Checks whether a layout uses Ctrl and Alt for any of the signs below
   and whether its language is Chinese, Japanese or Korean. These languages
   may use a separate window for entering text. */
void part_keyboards(void)
{
	static const port_wide signs[] = L"@{[]}\\~|#\x20ac";
	void *user = dlopen("user32.dll", RTLD_NOW);
	int (__stdcall *list)(int, void **) = NULL;
	short (__stdcall *key_of)(port_wide, void *) = NULL;
	void *layouts[MOST_LAYOUTS];
	int count = 0, i, layouts_with_signs = 0, layouts_with_input_window = 0;
	size_t k;
	if (user)
	{
		*(void **)&list = dlsym(user, "GetKeyboardLayoutList");
		*(void **)&key_of = dlsym(user, "VkKeyScanExW");
	}
	if (list && key_of)
		count = list(MOST_LAYOUTS, layouts);
	for (i = 0; i < count && i < MOST_LAYOUTS; i++)
	{
		unsigned int language = (unsigned int)(uintptr_t)layouts[i] & LANGUAGE_BITS;
		int uses_altgr = 0;
		for (k = 0; signs[k]; k++)
		{
			short key = key_of(signs[k], layouts[i]);
			uses_altgr |= key != -1 && (key & WITH_CTRL_AND_ALT) == WITH_CTRL_AND_ALT;
		}
		layouts_with_signs += uses_altgr;
		layouts_with_input_window += language == CHINESE || language == JAPANESE || language == KOREAN;
	}
	if (stands_in("german"))
		layouts_with_signs = 1;
	if (stands_in("japanese"))
		layouts_with_input_window = 1;
	if (count <= 0 && !layouts_with_signs && !layouts_with_input_window)
		return;
	if (layouts_with_signs)
		result(TO_KNOW, "One keyboard layout uses Right Alt to type some characters. Please try item 22 on the checklist.");
	if (layouts_with_input_window)
		result(TO_KNOW, "A keyboard layout of this PC writes in a window of its own (Chinese, Japanese or Korean): please try item 22 "
			"of the list for you.");
	if (!layouts_with_signs && !layouts_with_input_window)
	{
		result(PASSED, "The keyboard layouts have no key that means two things to the game.");
		needless(ITEM_OTHER_KEYBOARDS);
	}
}

/* ---- the displays ---- */

#define MOST_SCALES 16
#define SHOWN_DISPLAYS 4    /* the text names no more */
#define MDT_EFFECTIVE_DPI 0 /* dots per inch with the user's display scaling applied */
#define DOTS_AT_100 96      /* dots an inch at a scale of 100% */
#define EACH_ITS_SCALE (-4) /* a program that is told each display's own scale */
#define REMOTE_DESKTOP 0x1000

struct port_display
{
	unsigned long size;
	long edges[4], work[4]; /* left, top, right, bottom */
	unsigned long flags;
};
static int (__stdcall *display_information)(void *display, struct port_display *information);
static long (__stdcall *display_scale)(void *display, int kind, unsigned int *across, unsigned int *down);
static unsigned int scales[MOST_SCALES];
static unsigned int displays; /* how many there are */

/* Counts each display Windows lists. Records the scale of the first MOST_SCALES displays
   and reports the size and scale of the first SHOWN_DISPLAYS.
   Uses 100% when Windows does not supply the scale.
   Returns 1 so Windows continues to the next display. */
static int __stdcall one_display(void *display, void *unused, long *edges, intptr_t word)
{
	struct port_display information;
	unsigned int across = DOTS_AT_100, down = DOTS_AT_100;
	(void)unused;
	(void)edges;
	(void)word;
	memset(&information, 0, sizeof(information));
	information.size = sizeof(information);
	display_information(display, &information);
	if (display_scale && display_scale(display, MDT_EFFECTIVE_DPI, &across, &down) != 0)
		across = DOTS_AT_100;
	if (displays < MOST_SCALES)
		scales[displays] = across;
	displays++;
	if (displays <= SHOWN_DISPLAYS)
		result(TO_KNOW, "Display %u: %ld x %ld, scale %u%%.", displays, information.edges[2] - information.edges[0],
			information.edges[3] - information.edges[1], across * 100 / DOTS_AT_100);
	return 1;
}

void part_displays(void)
{
	void *user = dlopen("user32.dll", RTLD_NOW), *core = dlopen("shcore.dll", RTLD_NOW);
	int (__stdcall *aware)(intptr_t) = NULL, (__stdcall *metric)(int) = NULL;
	int (__stdcall *each)(void *, void *, void *, intptr_t) = NULL;
	unsigned int i, differ = 0;
	if (user)
	{
		*(void **)&aware = dlsym(user, "SetProcessDpiAwarenessContext");
		*(void **)&metric = dlsym(user, "GetSystemMetrics");
		*(void **)&each = dlsym(user, "EnumDisplayMonitors");
		*(void **)&display_information = dlsym(user, "GetMonitorInfoW");
	}
	if (core)
		*(void **)&display_scale = dlsym(core, "GetDpiForMonitor");
	if (!metric || !each || !display_information)
	{
		result(NOT_CHECKED, "The displays could not be listed.");
		return;
	}
	if (aware)
		aware(EACH_ITS_SCALE);
	each(NULL, NULL, (void *)one_display, 0);
	if (!displays)
		result(TO_KNOW, "Windows lists no display.");
	for (i = 1; i < displays && i < MOST_SCALES; i++)
		differ |= scales[i] != scales[0];
	if (differ)
		result(TO_KNOW, "The displays have different scales: please try item 17 of the list for you.");
	else if (displays == 1)
		needless(ITEM_TWO_DISPLAYS);
	if (metric(REMOTE_DESKTOP) || stands_in("remote"))
		result(TO_KNOW, "This is a remote desktop: please try item 21 of the list for you.");
	else
		needless(ITEM_REMOTE_DESKTOP);
}
