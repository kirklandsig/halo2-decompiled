/* port/runtime/windows/pc_check_devices.c: the parts of check-pc.exe on what is connected to the PC and on its windows: the
   text window, the graphics card, sound, music and microphone, gamepads, keyboards and displays. */

#include "pc_check.h"
#include "../host_input.h" /* PORT_MAP_DIGITS */
#include "../gamepad_windows.h"
#include "../host_wave.h"
#include "../../graphics/vulkan_api.h"
#include "new_process.h"

/* ---- the text window ---- */

/* the port's program at Ctrl+C, in a console of its own that has no
   window: it sends itself one, and its end must come through exit */
static void at_the_end(void) { _write(1, "the end\n", 8); }

void part_break_self(void)
{
	void *kernel = dlopen("kernel32.dll", RTLD_NOW);
	int (__stdcall *send)(unsigned long, unsigned long) = NULL;
	if (kernel)
		*(void **)&send = dlsym(kernel, "GenerateConsoleCtrlEvent");
	atexit(at_the_end);
	if (stands_in("abrupt")) /* as with no handler of the port's */
		TerminateProcess(GetCurrentProcess(), 0xc000013aul);
	if (send && !stands_in("deaf"))
		send(0, 0);
	pause_ms(6000);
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
	if (answer == 0 && status == 0xc000013aul && strstr(text, "the end"))
		result(PASSED, "Ctrl+C in the text window ends a program of the port, after it has put its things away (%ld ms).", took);
	else
		result(FAILED, "Ctrl+C did not end a program of the port as it should (status %lx%s): close the game by its window.", status,
			answer == 0 && status == 0xc000013aul ? ", its things not put away" : "");
}

static const char *card_kind(unsigned long type)
{
	switch (type)
	{
	case 1: return "a graphics card in the processor's package";
	case 2: return "a graphics card";
	case 3: return "a virtual machine's graphics card";
	case 4: return "a software driver (the processor draws)";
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
	VkPhysicalDevice devices[8];
	VkApplicationInfo application;
	VkInstanceCreateInfo info;
	VkInstance instance = NULL;
	uint32_t count = 8, i;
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
	for (i = 0; i < count && i < 8; i++)
	{
		memset(&properties, 0, sizeof(properties));
		properties_of(devices[i], &properties);
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		cards += properties.deviceType >= 1 && properties.deviceType <= 3;
		result(TO_KNOW, "Vulkan offers %s: %s.", card_kind((unsigned long)properties.deviceType),
			outside_words(plain, sizeof(plain), properties.deviceName));
	}
	if (cards)
		result(PASSED, "A graphics card can draw the game.");
	else
		result(FAILED, "No graphics card draws for a 32-bit program, only the processor, many times slower. Install the card's "
			"current driver, from the card's maker.");
}

#define SOUND_BLOCKS 10
#define SOUND_BLOCK_BYTES 9600 /* 50 ms: 48,000 a second, two channels, 16 bits */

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
	if (answer == 2 || answer == 6)
	{
		result(FAILED, "This PC has no sound device now. The game runs without sound. "
			"Plug in or switch on a speaker or a headset, and it sounds within about two seconds.");
		return;
	}
	if (answer == 4)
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
	while (!answer && done < SOUND_BLOCKS && milliseconds_since(&start) < 5000)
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
	else if (took < 300)
		result(TO_KNOW, "The sound device took half a second of silence in %ld ms: it does not play at a real device's pace.",
			took);
	else
		result(PASSED, "The sound device opened in %ld ms and played half a second of silence in %ld ms.", opened, took);
	if (opened > 1000)
		result(TO_KNOW, "The sound device was slow to open (%ld ms): the game may be silent for its first seconds.", opened);
	calls->out_reset(device);
	for (i = 0; i < SOUND_BLOCKS; i++)
		if (blocks[i].flags & PORT_WAVE_PREPARED)
			calls->out_unprepare(device, &blocks[i], sizeof(blocks[i]));
	calls->out_close(device);
}

/* windows/pc_check_music.c */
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

void part_microphone(void)
{
	const char *set = port_setting("HALO2_PORT_SOUND_WINDOWS_LIBRARY");
	void *library = dlopen(set && *set ? set : "winmm.dll", RTLD_NOW);
	unsigned int (__stdcall *count_of)(void) = NULL;
	if (library)
		*(void **)&count_of = dlsym(library, "waveInGetNumDevs");
	if (count_of)
		result(TO_KNOW, "Microphones: %u (counted, not opened).", count_of());
	{
		/* Windows's switches for all of the PC, for the user, and for
		   programs that did not come from its store */
#define MICROPHONE "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone"
		char text[64];
		int known = 0, off = 0;
		static const struct { int of_pc; const char *key; } switches[] = {{1, MICROPHONE}, {0, MICROPHONE},
			{0, MICROPHONE "\\NonPackaged"}};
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
}

/* the way out for a gamepad with buttons of its own numbers (gamepad_windows_maps.c, "Maps") */
#define MAP_LINE "a line for it in settings.txt, HALO2_PORT_GAMEPAD_MAP: the one for Windows in SDL's list of game controllers with " \
	PORT_MAP_DIGITS " in its first word."

/* the pads that Windows's gamepad library knows, by its calls in LIBRARY; how
   many. Each is asked for its motors with a speed of nothing: they stay still,
   and the gamepad has answered */
static unsigned long look_at_library_pads(void *library)
{
	unsigned long (__stdcall *state_of)(unsigned long, void *) = NULL;
	unsigned long (__stdcall *motors_of)(unsigned long, void *) = NULL;
	unsigned long (__stdcall *battery_of)(unsigned long, unsigned char, void *) = NULL;
	unsigned long state[8], port, found = 0, no_motors = 0, low = 0;
	*(void **)&state_of = dlsym(library, "XInputGetState");
	*(void **)&motors_of = dlsym(library, "XInputSetState");
	*(void **)&battery_of = dlsym(library, "XInputGetBatteryInformation");
	for (port = 0; port < 4; port++)
	{
		unsigned short still[2] = {0, 0};
		unsigned char battery[2] = {0, 0}; /* its kind and its level */
		if (state_of(port, state) != 0)
			continue;
		found++;
		no_motors += !motors_of || motors_of(port, still) != 0;
		low += battery_of && battery_of(port, 0, battery) == 0 && (battery[0] == 2 || battery[0] == 3) && battery[1] <= 1;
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

/* the gamepads that Nintendo's Joy-Con among these pads make, two halves each,
   and a word about a half that is alone */
static int pairs_of_halves(const struct port_host_pad *pads, int count)
{
	int left = 0, right = 0, grip = 0, pairs, k;
	for (k = 0; k < count; k++)
	{
		left += pads[k].model == PORT_HOST_JOY_CON_LEFT;
		right += pads[k].model == PORT_HOST_JOY_CON_RIGHT;
		grip += pads[k].model == PORT_HOST_JOY_CON_GRIP;
	}
	pairs = left < right ? left : right;
	if (left != right)
		result(TO_KNOW, "Halves of a gamepad without their other half: %d. The left and the right half play as one gamepad, so connect "
			"both.", left + right - 2 * pairs);
	if (grip)
		result(TO_KNOW, "A charging grip for the two halves of a gamepad is plugged in. The game plays with it once both sit in it.");
	return pairs;
}

/* the pads that the game reads by their own reports, KNOWN of each kind.
   BESIDE: there is an Xbox pad too */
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

/* the pads that the library does not know: those that the game reads by their own
   reports, those it has a list of buttons for, and the others. FOUND: how many it knows */
static void look_at_other_pads(void *library, unsigned long found)
{
	struct port_host_pad pads[PORT_HOST_PADS];
	int listed = port_host_other_gamepads(library, pads, PORT_HOST_PADS);
	unsigned long model = 0, mapped = 0; /* the first that nobody knows, and the first with a list of its buttons */
	int others = 0, by_reports = 0, known[PORT_HOST_PAD_KINDS] = {0}, k;
	listed = listed < PORT_HOST_PADS ? listed : PORT_HOST_PADS;
	for (k = 0; k < listed; k++)
	{
		if (port_host_report_pad(pads[k].model))
		{
			known[port_host_report_pad(pads[k].model)]++;
			by_reports++;
		}
		else if (port_joypad_mapped(pads[k].model))
			mapped = mapped ? mapped : pads[k].model;
		else
		{
			model = model ? model : pads[k].model;
			others++;
		}
	}
	known[PORT_HOST_PAD_JOY_CON] = pairs_of_halves(pads, listed);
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
		needless(9);
	}
	else if (!found && !mapped && !by_reports)
	{
		result(NOT_CHECKED, "No gamepad is plugged in or switched on. The keyboard and the mouse play too. To have a gamepad looked "
			"at, plug it in and start this again.");
		needless(9);
	}
}

void part_gamepads(void)
{
	static const char *const names[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
	const char *set = port_setting("HALO2_PORT_GAMEPAD_LIBRARY");
	void *library = NULL;
	size_t i;
	if (set && *set)
		library = dlopen(set, RTLD_NOW);
	else
		for (i = 0; !library && i < sizeof(names) / sizeof(names[0]); i++)
			library = dlopen(names[i], RTLD_NOW);
	if (!library || !dlsym(library, "XInputGetState"))
	{
		result(FAILED, "Windows's gamepad library is not here: gamepads will not work. The keyboard and the "
			"mouse do. Install Windows's updates to get it back.");
		return;
	}
	look_at_other_pads(set && *set ? library : NULL, look_at_library_pads(library));
}

/* ---- the keyboards ---- */

/* whether a keyboard layout has letters behind the right alt key, and
   whether it is one whose text goes through a window of its own */
void part_keyboards(void)
{
	static const port_wide signs[] = L"@{[]}\\~|#\x20ac";
	void *user = dlopen("user32.dll", RTLD_NOW);
	int (__stdcall *list)(int, void **) = NULL;
	short (__stdcall *key_of)(port_wide, void *) = NULL;
	void *layouts[32];
	int count = 0, i, letters = 0, written = 0;
	size_t k;
	if (user)
	{
		*(void **)&list = dlsym(user, "GetKeyboardLayoutList");
		*(void **)&key_of = dlsym(user, "VkKeyScanExW");
	}
	if (list && key_of)
		count = list(32, layouts);
	for (i = 0; i < count && i < 32; i++)
	{
		unsigned int language = (unsigned int)(uintptr_t)layouts[i] & 0x3ff;
		int behind = 0;
		for (k = 0; signs[k]; k++)
		{
			short key = key_of(signs[k], layouts[i]);
			behind |= key != -1 && (key & 0x600) == 0x600; /* with ctrl and alt */
		}
		letters += behind;
		written += language == 0x04 || language == 0x11 || language == 0x12;
	}
	if (stands_in("german"))
		letters = 1;
	if (stands_in("japanese"))
		written = 1;
	if (count <= 0 && !letters && !written)
		return;
	if (letters)
		result(TO_KNOW, "A keyboard layout of this PC has signs behind the right alt key: please try item 22 of the list for you.");
	if (written)
		result(TO_KNOW, "A keyboard layout of this PC writes in a window of its own (Chinese, Japanese or Korean): please try item 22 "
			"of the list for you.");
	if (!letters && !written)
	{
		result(PASSED, "The keyboard layouts have no key that means two things to the game.");
		needless(22);
	}
}

/* ---- the displays ---- */

struct port_display
{
	unsigned long size;
	long edges[4], work[4];
	unsigned long flags;
};
static int (__stdcall *display_information)(void *display, struct port_display *information);
static long (__stdcall *display_scale)(void *display, int kind, unsigned int *across, unsigned int *down);
static unsigned int scales[16];
static unsigned int displays;

static int __stdcall one_display(void *display, void *unused, long *edges, intptr_t word)
{
	struct port_display information;
	unsigned int across = 96, down = 96;
	(void)unused;
	(void)edges;
	(void)word;
	memset(&information, 0, sizeof(information));
	information.size = sizeof(information);
	display_information(display, &information);
	if (display_scale && display_scale(display, 0, &across, &down) != 0)
		across = 96;
	if (displays < 16)
		scales[displays] = across;
	displays++;
	if (displays <= 4)
		result(TO_KNOW, "Display %u: %ld x %ld, scale %u%%.", displays, information.edges[2] - information.edges[0],
			information.edges[3] - information.edges[1], across * 100 / 96);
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
		aware(-4); /* each display's own scale */
	each(NULL, NULL, (void *)one_display, 0);
	if (!displays)
		result(TO_KNOW, "Windows lists no display.");
	for (i = 1; i < displays && i < 16; i++)
		differ |= scales[i] != scales[0];
	if (differ)
		result(TO_KNOW, "The displays have different scales: please try item 17 of the list for you.");
	else if (displays == 1)
		needless(17);
	if (metric(0x1000) || stands_in("remote"))
		result(TO_KNOW, "This is a remote desktop: please try item 21 of the list for you.");
	else
		needless(21);
}
