/* port/runtime/windows/pc_check_stand_ins.c: what stands in the place of a PC's parts while pc_check_test.py runs
   check-pc.exe. One of these names, defined, says which the file is: PORT_PC_CHECK_GAME the game's program,
   PORT_PC_CHECK_PAD the gamepad library, PORT_PC_CHECK_SITS a part of the test's own check-pc.exe that maps a file into it
   before its entry point runs, PORT_PC_CHECK_STAND_IN the graphics loader and the films' decoder. */

#include "../host_windows.h"
#include "../host_settings.h"
#include "../host_input.h"
#include "../gamepad_windows.h"

#include "../../graphics/vulkan_api.h"

intptr_t __cdecl _get_osfhandle(int file);

/* what the library's calls answer for a place with no gamepad in it */
#define NOT_CONNECTED 1167

/* ends the program at a fault, as a broken driver does */
#define FAULT() (*(volatile int *)4 = 1)

#if defined(PORT_PC_CHECK_GAME)

/* Stands in for the game's program when the check starts it.
   Returns 9 if a required setting is missing or the data check or window
   setting has the wrong value. Normally returns 1 because the test files
   are an incomplete copy of the game. That result means startup worked.
   Like an older version of the port, it creates a folder for the disc
   inside the saves folder.
   PORT_PC_CHECK_PC selects these cases.
     game-fault   The program crashes.
     game-second The program crashes on its second start. The file named
                 by PORT_PC_CHECK_MARK records the first start.
     game-stuck   The program never exits.
     game-map     A map file is too short.
     game-xbe     The executable is not the game's.
     game-shut    The executable cannot be opened.
     game-packs   One map pack has a fault. Everything else passes and
                  the program returns 0.
     game-refused The image of the disc is cut short, so the program
                  returns 6, as with no copy of the game's files
                  (port/docs/trouble.md). */
int __cdecl main(int count, char **words)
{
	const char *how = port_setting("PORT_PC_CHECK_PC"), *look = port_setting("HALO2_PORT_DATA_CHECK"), *window = port_setting("HALO2_PORT_WINDOW");
	const char *mark = port_setting("PORT_PC_CHECK_MARK"), *root = port_setting("HALO2_PORT_ROOT");
	const char *drive = port_setting("HALO2_PORT_DRIVE_D");
	char folder[1200];
	(void)count;
	(void)words;
	if (!look || strcmp(look, "1") || !window || strcmp(window, "0") || !port_setting("HALO2_PORT_WINDOWS_SECONDS") || !root || !drive)
		return 9;
	mkdir(root, 0777);
	snprintf(folder, sizeof(folder), "%s\\d", root);
	mkdir(folder, 0777);
	if (how && strstr(how, "game-stuck"))
		for (;;)
			;
	if (how && strstr(how, "game-second") && mark)
	{
		int file = open(mark, O_WRONLY | O_CREAT | O_EXCL, 0666);
		if (file < 0)
			FAULT();
		close(file);
	}
	if (how && strstr(how, "game-fault"))
		FAULT();
	if (how && strstr(how, "game-map"))
		fprintf(stderr, "port link: game data: the file %s\\maps\\one.map is cut short: 5 of its 9 bytes are "
			"there. Copy it again.\n", drive);
	if (how && strstr(how, "game-xbe"))
		fprintf(stderr, "port link: game data: the game's executable, default.xbe, is not one this program can read. Copy it "
			"again.\n");
	if (how && strstr(how, "game-shut"))
		fprintf(stderr, "port link: game data: the game's executable, default.xbe, cannot be opened. Copy it again.\n");
	if (how && strstr(how, "game-refused"))
	{
		fprintf(stderr, "port link: disc image: looking\nport link: %s cannot be used: it is cut short. Copy it again.\n", drive);
		return 6;
	}
	if (how && strstr(how, "game-packs"))
	{
		fprintf(stderr, "port runtime: map packs: 2 found with 4 maps, 3 of them good.\n"
			"port runtime: map packs: fault: pack 2: the file of one of its maps is missing. Copy the pack again. The folder: "
			"%s\\content\\a pack\n"
			"port runtime: map packs: pack 1: patch.lvl has 185340 bytes; 1 map file. The folder: %s\\content\\one\n",
			drive, drive);
		return 0;
	}
	return 1;
}

#elif defined(PORT_PC_CHECK_PAD)

/* The test's gamepad library: one gamepad in the first place, and Windows's
   list of input devices. Words of PORT_PC_CHECK_PC change them: "pad-none"
   (XInput sees no gamepad), "pad-still" (its motors take no speed), "pad-low"
   (its battery is empty), and the words of listed_pads, each of which puts a pad
   into the list that the library does not know.
   pc_check_test.py gives the functions Windows's names: stand_in_state is
   XInputGetState, stand_in_motors XInputSetState, stand_in_battery
   XInputGetBatteryInformation, stand_in_devices GetRawInputDeviceList and
   stand_in_device GetRawInputDeviceInfoA. */

/* whether PORT_PC_CHECK_PC has this word in it */
static int pad_has(const char *word)
{
	const char *settings = port_setting("PORT_PC_CHECK_PC");
	return settings && strstr(settings, word);
}

unsigned long __stdcall stand_in_state(unsigned long port, struct port_winpad_state *state)
{
	if (port || pad_has("pad-none"))
		return NOT_CONNECTED;
	memset(state, 0, sizeof(*state));
	return 0;
}

static const struct
{
	const char *word, *name;
	unsigned long maker, model;
} listed_pads[] = {
	/* one that nobody knows, one that the case gives a list of buttons for, and one that the game has a list for */
	{"pad-other", "\\\\?\\HID#VID_1234&PID_5678#1", 0x1234, 0x5678},
	{"pad-mapped", "\\\\?\\HID#VID_1234&PID_5679#2", 0x1234, 0x5679},
	{"pad-listed", "\\\\?\\HID#VID_046D&PID_C216#8", 0x046d, 0xc216},
	/* those that the game reads by their own reports */
	{"pad-playstation", "\\\\?\\HID#VID_054C&PID_0CE6#3", 0x054c, 0x0ce6},
	{"pad-switch", "\\\\?\\HID#VID_057E&PID_2009#4", 0x057e, 0x2009},
	{"pad-left-half", "\\\\?\\HID#VID_057E&PID_2006#5", 0x057e, 0x2006},
	{"pad-right-half", "\\\\?\\HID#VID_057E&PID_2007#6", 0x057e, 0x2007},
	{"pad-grip", "\\\\?\\HID#VID_057E&PID_200E#7", 0x057e, 0x200e}};
#define LISTED_PADS (sizeof(listed_pads) / sizeof(listed_pads[0]))

/* Windows raw input records consumed by port_host_other_gamepads in host_windows.c. */
struct port_input_device
{
	void *device;
	unsigned long kind;
};

struct port_input_device_told
{
	unsigned long size, kind, maker, model, version;
	unsigned short page, use;
	unsigned long rest[2];
};

enum { INPUT_HID = 2, DESKTOP_PAGE = 1, GAMEPAD_USE = 5 };

unsigned int __stdcall stand_in_devices(struct port_input_device *list, unsigned int *count, unsigned int size)
{
	unsigned int have = 0, i;
	for (i = 0; i < LISTED_PADS; i++)
	{
		if (!pad_has(listed_pads[i].word))
			continue;
		if (size != sizeof(*list) || (list && *count <= have))
			return (unsigned int)-1;
		if (list)
		{
			list[have].device = (void *)(i + 1);
			list[have].kind = INPUT_HID;
		}
		have++;
	}
	if (list)
		return have;
	*count = have; /* asked only for how many there are */
	return 0;
}

/* what the list's second call is asked for: a device's name, or the numbers of its maker and model */
#define DEVICE_NAME 0x20000007

unsigned int __stdcall stand_in_device(void *device, unsigned int what, void *data, unsigned int *size)
{
	const unsigned int which = (unsigned int)device - 1;
	struct port_input_device_told told = {
		.size = sizeof(told), .kind = INPUT_HID, .version = 0x100, .page = DESKTOP_PAGE, .use = GAMEPAD_USE};
	unsigned int length = sizeof(told);
	const void *from = &told;
	if (which >= LISTED_PADS)
		return (unsigned int)-1;
	told.maker = listed_pads[which].maker;
	told.model = listed_pads[which].model;
	if (what == DEVICE_NAME)
	{
		from = listed_pads[which].name;
		length = (unsigned int)strlen(from) + 1;
	}
	if (*size < length)
		return (unsigned int)-1;
	memcpy(data, from, length);
	return length;
}

/* Takes a speed of zero for both motors and refuses any other: the check must
   leave the motors still (pc_check_devices.c) */
unsigned long __stdcall stand_in_motors(unsigned long port, void *speeds)
{
	const unsigned short *two = speeds;
	return port || pad_has("pad-still") || two[0] || two[1] ? NOT_CONNECTED : 0;
}

unsigned long __stdcall stand_in_battery(unsigned long port, unsigned char kind, void *answer)
{
	unsigned char *battery = answer;
	battery[0] = 2; /* plain cells */
	battery[1] = pad_has("pad-low") ? 0 : 3; /* empty, or full */
	return port || kind ? NOT_CONNECTED : 0;
}

#elif defined(PORT_PC_CHECK_SITS)
#include "../runtime.h"

/* This plays another program that puts something of its own into this one. It is
   linked into the test's own check-pc.exe, and runs before the program's entry point
   (a thread-local callback): it maps the file that PORT_PC_CHECK_SITS names into
   the graphics memory's second place. It is a file and no library, since Wine
   loads no library above 2 GB. A program that has started itself again is left
   alone, so its new start gets the place. A sign after the name changes that:
     *  no new start helps: the program is told that it has made them all
     +  nothing is mapped, and the program is told that a library of that name
        made it start again */
#define PROGRAM_STARTS 1             /* the callback's reason */
#define PAGES_READ_ONLY 2
#define VIEW_TO_READ 4
#define GRAPHICS_SECOND_PLACE 0xf3800000u /* inside it (host_memory.h) */

/* Simulates another program occupying part of the game's graphics memory at startup. */
static void __stdcall stand_in_sits(void *image, unsigned long reason, void *unused)
{
	const char *set = port_setting("PORT_PC_CHECK_SITS"), *name;
	void *(__stdcall *make)(void *, void *, unsigned long, unsigned long, unsigned long, const char *) = NULL;
	void *(__stdcall *view)(void *, unsigned long, unsigned long, unsigned long, size_t, void *) = NULL;
	void *kernel = dlopen("kernel32.dll", RTLD_NOW), *mapping = NULL;
	char path[1200], told[1300];
	size_t length = set ? strlen(set) : 0;
	int file, suffix;
	(void)image;
	(void)unused;
	if (reason != PROGRAM_STARTS || !length || length >= sizeof(path) || port_setting(PORT_AGAIN_SETTING))
		return;
	suffix = set[length - 1];
	snprintf(path, sizeof(path), "%.*s", (int)(length - (suffix == '*' || suffix == '+')), set);
	name = strrchr(path, '\\');
	name = name ? name + 1 : path;
	if (suffix == '+')
	{
		snprintf(told, sizeof(told), PORT_AGAIN_SETTING "=1 the library %s sits there", name);
		_putenv(told);
		return;
	}
	*(void **)&make = dlsym(kernel, "CreateFileMappingA");
	*(void **)&view = dlsym(kernel, "MapViewOfFileEx");
	file = open(path, O_RDONLY);
	if (file >= 0 && make && view)
		mapping = make((void *)_get_osfhandle(file), NULL, PAGES_READ_ONLY, 0, 0, NULL);
	if (mapping)
		view(mapping, VIEW_TO_READ, 0, 0, 0, (void *)GRAPHICS_SECOND_PLACE);
	if (suffix == '*')
	{
		snprintf(told, sizeof(told), PORT_AGAIN_SETTING "=%d other memory of the program sits there", PORT_AGAIN_MOST);
		_putenv(told);
	}
}
#pragma section(".CRT$XLC", read)
__declspec(allocate(".CRT$XLC")) __attribute__((used)) void (__stdcall *const stand_in_sits_first)(void *, unsigned long, void *) =
	stand_in_sits;

#else /* PORT_PC_CHECK_STAND_IN */

/* the test's graphics loader: PORT_PC_CHECK_CARD is "crash" or "hang" (in
   the first call), "software" (the processor alone), or a graphics card's
   name to give; or several of these two with | between them. pc_check_test.py gives the functions Vulkan's names:
   stand_in_create is vkCreateInstance, stand_in_list
   vkEnumeratePhysicalDevices and stand_in_properties
   vkGetPhysicalDeviceProperties. The handles they give, 8 and 16 with
   those after it, are made up */
PORT_VKAPI VkResult stand_in_create(const VkInstanceCreateInfo *info, const void *unused, VkInstance *instance)
{
	const char *card = port_setting("PORT_PC_CHECK_CARD");
	(void)info;
	(void)unused;
	if (card && !strcmp(card, "crash"))
		FAULT();
	while (card && !strcmp(card, "hang"))
		;
	*instance = (VkInstance)8;
	return VK_SUCCESS;
}

PORT_VKAPI VkResult stand_in_list(VkInstance instance, uint32_t *count, VkPhysicalDevice *devices)
{
	const char *card = port_setting("PORT_PC_CHECK_CARD");
	uint32_t cards = 1, i;
	(void)instance;
	for (; card && *card; card++)
		cards += *card == '|';
	for (i = 0; devices && i < cards && i < *count; i++)
		devices[i] = (VkPhysicalDevice)(uintptr_t)(16 + i);
	*count = devices ? i : cards;
	return VK_SUCCESS;
}

PORT_VKAPI void stand_in_properties(VkPhysicalDevice device, port_vk_physical_device_properties *properties)
{
	const char *card = port_setting("PORT_PC_CHECK_CARD");
	size_t i;
	uintptr_t before = (uintptr_t)device - 16;
	for (; card && *card && before; card++)
		before -= *card == '|';
	properties->deviceType = card && !strncmp(card, "software", 8) ? VK_PHYSICAL_DEVICE_TYPE_CPU : VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
	for (i = 0; card && card[i] && card[i] != '|' && i + 1 < sizeof(properties->deviceName); i++)
		properties->deviceName[i] = card[i];
	properties->deviceName[i] = 0;
}

/* The test's decoder of the films, for both of its files. This is its
   avcodec_find_decoder_by_name, which knows every name that begins with bink */
const void *__cdecl stand_in_decoder(const char *name) { return strncmp(name, "bink", 4) == 0 ? name : NULL; }

#endif
