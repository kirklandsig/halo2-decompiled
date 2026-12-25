/* port/runtime/windows/pc_check_stand_ins.c: what stands in the place of a PC's parts while pc_check_test.py runs
   check-pc.exe. One of these names, defined, says which the file is: PORT_PC_CHECK_GAME the game's program,
   PORT_PC_CHECK_PAD the gamepad library, PORT_PC_CHECK_SITS a part of the test's own check-pc.exe that maps a file into it
   before its first instruction, PORT_PC_CHECK_STAND_IN the graphics loader and the films' decoder. */

#include "../host_windows.h"
#include "../host_settings.h"
#include "../host_input.h" /* PORT_MAP_DIGITS */
#include "../gamepad_windows.h"

#include "../../graphics/vulkan_api.h"

intptr_t __cdecl _get_osfhandle(int file);

#if defined(PORT_PC_CHECK_GAME)

/* the test's game: what the check starts in the place of the game's
   program. PORT_PC_CHECK_PC has "game-fault" (it ends at a fault),
   "game-stuck" (it does not end), "game-second" (the second start ends
   at a fault: a file beside it counts them), or "game-map", "game-xbe" and
   "game-shut" (it finds a map cut short, an executable that is not the
   game's, or one it may not open); without the settings the
   check must give it ends with a status of its own. Like an older program of
   the port's it makes a folder for the disc where the saves are */
int __cdecl main(int count, char **words)
{
	const char *how = port_setting("PORT_PC_CHECK_PC"), *look = port_setting("HALO2_PORT_DATA_CHECK"), *window = port_setting("HALO2_PORT_WINDOW");
	const char *mark = port_setting("PORT_PC_CHECK_MARK"), *root = port_setting("HALO2_PORT_ROOT");
	char folder[1200];
	(void)count;
	(void)words;
	if (!look || strcmp(look, "1") || !window || strcmp(window, "0") || !port_setting("HALO2_PORT_WINDOWS_SECONDS") || !root ||
		!port_setting("HALO2_PORT_DRIVE_D"))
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
			*(volatile int *)4 = 1;
		close(file);
	}
	if (how && strstr(how, "game-fault"))
		*(volatile int *)4 = 1;
	if (how && strstr(how, "game-map"))
		fprintf(stderr, "port link: game data: the file %s\\maps\\one.map is cut short: 5 of its 9 bytes are "
			"there. Copy it again.\n", getenv("HALO2_PORT_DRIVE_D"));
	if (how && strstr(how, "game-xbe"))
		fprintf(stderr, "port link: game data: the game's executable, default.xbe, is not one this program can read. Copy it "
			"again.\n");
	if (how && strstr(how, "game-shut"))
		fprintf(stderr, "port link: game data: the game's executable, default.xbe, cannot be opened. Copy it again.\n");
	if (how && (strstr(how, "game-map") || strstr(how, "game-xbe") || strstr(how, "game-shut")))
		return 1;
	return 1; /* something is wrong with the made files, which is no fault of the start's */
}

#elif defined(PORT_PC_CHECK_PAD)

/* the test's gamepad library: one gamepad in the first place.
   PORT_PC_CHECK_PC has "pad-still" (its motors take no speed), "pad-low"
   (its battery is low), "pad-none" (there is none), and words of listed_pads
   (Windows has these pads too, which the library does not present) */
static int pad_has(const char *word) { return port_setting("PORT_PC_CHECK_PC") && strstr(port_setting("PORT_PC_CHECK_PC"), word); }

unsigned long __stdcall stand_in_state(unsigned long port, void *state)
{
	if (port || pad_has("pad-none"))
		return 1167;
	memset(state, 0, 16);
	return 0;
}

/* Windows's own list of input devices */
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

unsigned int __stdcall stand_in_devices(void **list, unsigned int *count, unsigned int size)
{
	unsigned int have = 0, i;
	for (i = 0; i < LISTED_PADS; i++)
	{
		if (!pad_has(listed_pads[i].word))
			continue;
		if (size != 8 || (list && *count <= have))
			return (unsigned int)-1;
		if (list)
		{
			list[2 * have] = (void *)(i + 1);
			list[2 * have + 1] = (void *)2; /* neither a mouse nor a keyboard */
		}
		have++;
	}
	if (list)
		return have;
	*count = have; /* asked only for how many there are */
	return 0;
}

unsigned int __stdcall stand_in_device(void *device, unsigned int what, void *data, unsigned int *size)
{
	const unsigned int which = (unsigned int)device - 1;
	unsigned long told[8] = {sizeof(told), 2, 0, 0, 0x100, 5ul << 16 | 1};
	unsigned int length = sizeof(told);
	const void *from = told;
	if (which >= LISTED_PADS)
		return (unsigned int)-1;
	told[2] = listed_pads[which].maker;
	told[3] = listed_pads[which].model;
	if (what == 0x20000007)
	{
		from = listed_pads[which].name;
		length = (unsigned int)strlen(from) + 1;
	}
	if (*size < length)
		return (unsigned int)-1;
	memcpy(data, from, length);
	return length;
}

unsigned long __stdcall stand_in_motors(unsigned long port, void *speeds)
{
	const unsigned short *two = speeds;
	return port || pad_has("pad-still") || two[0] || two[1] ? 1167 : 0;
}

unsigned long __stdcall stand_in_battery(unsigned long port, unsigned char kind, void *answer)
{
	unsigned char *battery = answer;
	battery[0] = 2;
	battery[1] = pad_has("pad-low") ? 0 : 3;
	return port || kind ? 1167 : 0;
}

#elif defined(PORT_PC_CHECK_SITS)

/* linked into the test's own check-pc.exe beside the rest: what another
   program does that puts something of its own into this one. Before the
   program's first instruction (a thread-local callback) it maps the file
   PORT_PC_CHECK_SITS names in the graphics memory's second place, or as
   far as that is free. (Wine loads a library nowhere above 2 GB, so it is
   the file and not a library.) With a "*" after the name no new start
   helps: the program is told that it has made them all. With a "+" nothing
   is mapped, and the program is told that a library of that name made it
   start again */
static void __stdcall stand_in_sits(void *image, unsigned long reason, void *unused)
{
	const char *set = port_setting("PORT_PC_CHECK_SITS"), *name;
	void *(__stdcall *make)(void *, void *, unsigned long, unsigned long, unsigned long, const char *) = NULL;
	void *(__stdcall *view)(void *, unsigned long, unsigned long, unsigned long, size_t, void *) = NULL;
	void *kernel = dlopen("kernel32.dll", RTLD_NOW), *mapping = NULL;
	char path[1200], told[1300];
	size_t length = set ? strlen(set) : 0;
	int file, kind;
	(void)image;
	(void)unused;
	if (reason != 1 || !length || length >= sizeof(path) || port_setting("HALO2_PORT_START_AGAIN"))
		return;
	kind = set[length - 1];
	snprintf(path, sizeof(path), "%.*s", (int)(length - (kind == '*' || kind == '+')), set);
	name = strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path;
	if (kind == '+')
	{
		snprintf(told, sizeof(told), "HALO2_PORT_START_AGAIN=1 the library %s sits there", name);
		_putenv(told);
		return;
	}
	*(void **)&make = dlsym(kernel, "CreateFileMappingA");
	*(void **)&view = dlsym(kernel, "MapViewOfFileEx");
	file = open(path, O_RDONLY);
	if (file >= 0 && make && view)
		mapping = make((void *)_get_osfhandle(file), NULL, 2, 0, 0, NULL);
	if (mapping)
		view(mapping, 4, 0, 0, 0, (void *)0xf3800000u);
	if (kind == '*')
		_putenv("HALO2_PORT_START_AGAIN=20 other memory of the program sits there");
}
#pragma section(".CRT$XLC", read)
__declspec(allocate(".CRT$XLC")) __attribute__((used)) void (__stdcall *const stand_in_sits_first)(void *, unsigned long, void *) =
	stand_in_sits;

#else /* PORT_PC_CHECK_STAND_IN */

/* the test's graphics loader: PORT_PC_CHECK_CARD is "crash" or "hang" (in
   the first call), "software" (the processor alone), or a graphics card's
   name to give */
PORT_VKAPI VkResult stand_in_create(const VkInstanceCreateInfo *info, const void *unused, VkInstance *instance)
{
	const char *card = port_setting("PORT_PC_CHECK_CARD");
	(void)info;
	(void)unused;
	if (card && !strcmp(card, "crash"))
		*(volatile int *)4 = 1;
	while (card && !strcmp(card, "hang"))
		;
	*instance = (VkInstance)8;
	return VK_SUCCESS;
}

PORT_VKAPI VkResult stand_in_list(VkInstance instance, uint32_t *count, VkPhysicalDevice *devices)
{
	(void)instance;
	if (devices)
		devices[0] = (VkPhysicalDevice)16;
	*count = 1;
	return VK_SUCCESS;
}

/* the test's decoder of the films, both of its files */
const void *__cdecl stand_in_decoder(const char *name) { return strncmp(name, "bink", 4) == 0 ? name : NULL; }

PORT_VKAPI void stand_in_properties(VkPhysicalDevice device, port_vk_physical_device_properties *properties)
{
	const char *card = port_setting("PORT_PC_CHECK_CARD");
	size_t i;
	(void)device;
	properties->deviceType = card && !strcmp(card, "software") ? 4 : 2;
	for (i = 0; card && card[i] && i + 1 < sizeof(properties->deviceName); i++)
		properties->deviceName[i] = card[i];
	properties->deviceName[i] = 0;
}

#endif
