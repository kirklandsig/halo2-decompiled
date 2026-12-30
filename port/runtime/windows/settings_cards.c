/* port/runtime/windows/settings_cards.c: the PC's graphics cards by name (settings_cards.h). */

#ifdef _WIN32

#include "../host_windows.h"
#include "../../graphics/vulkan_api.h"
#include "new_process.h"
#include "settings_cards.h"

#define IMPORT __declspec(dllimport)
IMPORT int __stdcall PeekNamedPipe(void *pipe, void *data, unsigned long size, unsigned long *got, unsigned long *there,
	unsigned long *left);
IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, unsigned short *name, unsigned long size);
IMPORT int __stdcall TerminateProcess(void *process, unsigned status);
IMPORT void *__stdcall GetCurrentProcess(void);
IMPORT unsigned __stdcall SetErrorMode(unsigned mode);
IMPORT long __stdcall NtClose(void *handle);
intptr_t __cdecl _get_osfhandle(int file);
int __cdecl _pipe(int *ends, unsigned size, int mode);
int __cdecl _setmode(int file, int mode);

/* MOST_CARDS matches PORT_VK_MAX_DEVICES. Each newline replaces the final zero of a Vulkan deviceName. */
enum { MOST_CARDS = 16, CARD_NAME_ROOM = 256, NAMES_ROOM = MOST_CARDS * CARD_NAME_ROOM + 1 };
enum { PROGRAM_PATH_ROOM = 1024, STILL_RUNS = 259, MOST_SECONDS = 10 };
/* The pipe must hold all the names because the window reads them only after the copy exits. */
enum { PIPE_ROOM = 0x10000 };
enum { NO_ERROR_WINDOWS = 3, NO_BUSY_POINTER = 0x80 /* STARTF_FORCEOFFFEEDBACK */, BINARY = 0x8000 };

/* ---- the copy ---- */

/* Writes one card name per line into LINES and returns the byte count. Skips CPU drivers.
   Returns 0 if Vulkan is missing, enumeration fails or no card has a name. */
static size_t names_of(char *lines, size_t size)
{
	void *library = dlopen("vulkan-1.dll", RTLD_NOW);
	VkResult (PORT_VKAPI *create)(const VkInstanceCreateInfo *, const void *, VkInstance *);
	VkResult (PORT_VKAPI *list)(VkInstance, uint32_t *, VkPhysicalDevice *);
	void (PORT_VKAPI *properties_of)(VkPhysicalDevice, port_vk_physical_device_properties *);
	static port_vk_physical_device_properties properties;
	VkPhysicalDevice devices[MOST_CARDS];
	VkApplicationInfo application;
	VkInstanceCreateInfo info;
	VkInstance instance = NULL;
	uint32_t count = MOST_CARDS, i;
	size_t used = 0;
	if (!library)
		return 0;
	*(void **)&create = dlsym(library, "vkCreateInstance");
	*(void **)&list = dlsym(library, "vkEnumeratePhysicalDevices");
	*(void **)&properties_of = dlsym(library, "vkGetPhysicalDeviceProperties");
	if (!create || !list || !properties_of)
		return 0;
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = VK_API_VERSION_1_0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	info.pApplicationInfo = &application;
	/* (a list cut short is good: its answer is above 0) */
	if (create(&info, NULL, &instance) != VK_SUCCESS || list(instance, &count, devices) < 0)
		return 0;
	for (i = 0; i < count && i < MOST_CARDS; i++)
	{
		memset(&properties, 0, sizeof(properties));
		properties_of(devices[i], &properties);
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		if (properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU && *properties.deviceName)
			used += (size_t)snprintf(lines + used, size - used, "%s\n", properties.deviceName);
	}
	return used;
}

void port_cards_write(void)
{
	static char lines[NAMES_ROOM];
	size_t used;
	SetErrorMode(NO_ERROR_WINDOWS);
	_setmode(1, BINARY); /* (lines as they are) */
	used = names_of(lines, sizeof(lines));
	/* (at once, for a driver can fail at its end too) */
	TerminateProcess(GetCurrentProcess(), write(1, lines, used) != (ssize_t)used);
}

/* ---- the window's side ---- */

static struct port_process copy;
static int pipe_end = -1;
static struct timespec asked_at;
static enum port_cards_state state;
static char names[NAMES_ROOM + 2]; /* each with its end, and "" behind the last */

void port_cards_ask(void)
{
	static const char option[] = "\" " PORT_CARDS_OPTION;
	unsigned short program[PROGRAM_PATH_ROOM], line[PROGRAM_PATH_ROOM + sizeof(option) + 1];
	struct port_start_up start;
	int ends[2];
	size_t i, length = GetModuleFileNameW(NULL, program, PROGRAM_PATH_ROOM);
	if (!length || length >= PROGRAM_PATH_ROOM || _pipe(ends, PIPE_ROOM, BINARY | O_CLOEXEC) != 0)
		return;
	line[0] = '"';
	memcpy(line + 1, program, length * sizeof(*line));
	for (i = 0; i < sizeof(option); i++) /* (with its 0) */
		line[1 + length + i] = (unsigned char)option[i];
	memset(&start, 0, sizeof(start));
	start.size = sizeof(start);
	start.flags = START_USES_HANDLES | NO_BUSY_POINTER;
	start.output = (void *)_get_osfhandle(ends[1]);
	SetHandleInformation(start.output, HANDLE_INHERITABLE, HANDLE_INHERITABLE);
	if (CreateProcessW(program, line, NULL, NULL, 1, 0, NULL, NULL, &start, &copy))
	{
		NtClose(copy.thread);
		clock_gettime(CLOCK_MONOTONIC, &asked_at);
		pipe_end = ends[0];
		state = PORT_CARDS_ASKED;
	}
	else
		close(ends[0]);
	close(ends[1]);
}

/* Read the available bytes into names and split the lines into separate strings.
   A program started by a driver may still hold the write end, so never wait for more. */
static void names_read(void)
{
	unsigned long there = 0;
	size_t used = 0;
	char *at;
	/* (two bytes stay 0, for the last name's end and the "" behind it, whatever a driver has written there too) */
	while (used + 2 < sizeof(names) && PeekNamedPipe((void *)_get_osfhandle(pipe_end), NULL, 0, NULL, &there, NULL) && there)
	{
		const size_t left = sizeof(names) - 2 - used;
		const int got = (int)read(pipe_end, names + used, there < left ? there : left);
		if (got <= 0)
			break;
		used += (size_t)got;
	}
	for (at = names; *at; at++)
		if (*at == '\n')
			*at = 0;
}

static void copy_done(void)
{
	NtClose(copy.process);
	close(pipe_end);
	pipe_end = -1;
}

void port_cards_stop(void)
{
	if (state != PORT_CARDS_ASKED)
		return;
	TerminateProcess(copy.process, 1);
	copy_done();
	state = PORT_CARDS_NONE;
}

enum port_cards_state port_cards_answer(void)
{
	struct timespec now;
	unsigned long status = 1;
	if (state != PORT_CARDS_ASKED)
		return state;
	if (GetExitCodeProcess(copy.process, &status) && status == STILL_RUNS)
	{
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (now.tv_sec - asked_at.tv_sec > MOST_SECONDS)
			port_cards_stop();
		return state;
	}
	if (status == 0)
		names_read();
	copy_done();
	state = *names ? PORT_CARDS_READY : PORT_CARDS_NONE;
	return state;
}

const char *port_cards_name(size_t index)
{
	const char *at = names;
	while (*at && index--)
		at += strlen(at) + 1;
	return at;
}

#endif
