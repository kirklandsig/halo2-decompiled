/* Test how the settings window and the PC check list the graphics cards, with one made-up Vulkan loader on 64-bit Linux.
   Check the names the window reads from the pipe, and the devices and verdict the PC check reports.

   clang -std=c99 -O1 -fms-extensions -fshort-wchar -Wno-ignored-attributes -Iport/platform \
       -ffunction-sections -fdata-sections -Wl,--gc-sections port/runtime/windows/settings_cards_test.c \
       -o build/settings_cards_test && build/settings_cards_test
*/

#define _WIN32
#define port_host_snprintf snprintf
#define _vsnprintf vsnprintf
#define getenv test_setting
#include "settings_cards.c"
#include "pc_check_devices.c"
enum { PC_CHECK_MOST_CARDS = MOST_CARDS };
#undef MOST_CARDS /* Use the window's limit again. */
#include "pc_check_base.c"

#define CHECK(condition) do { if (!(condition)) { \
	printf("FAIL %s, line %d: %s\n", trial, __LINE__, #condition); exit(1); } } while (0)

static const char *trial, *loader;
static enum fault { WORKS, NO_LOADER, MISSING_CALL, CREATE_FAILS, LIST_FAILS } fault;
static unsigned available, limit;
static struct VkInstance_T { int unused; } instance;
static char library_handle;

struct VkPhysicalDevice_T { unsigned type; const char *name; };
#define GPU(name) { VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, name }
static struct VkPhysicalDevice_T devices[] = {
	GPU("A"), {VK_PHYSICAL_DEVICE_TYPE_CPU, "Software"}, GPU(""), GPU("B"), GPU("C"), GPU("D"), GPU("E"), GPU("F"),
	GPU("G"), GPU("H"), GPU("I"), GPU("J"), GPU("K"), GPU("L"), GPU("M"), GPU("N"), GPU("O")
};
static VkPhysicalDevice first;

static VkResult create(const VkInstanceCreateInfo *info, const void *allocator, VkInstance *out)
{
	CHECK(info->sType == VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO && !allocator);
	CHECK(info->pApplicationInfo->apiVersion == VK_API_VERSION_1_0);
	*out = &instance;
	return fault == CREATE_FAILS ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}

/* The loader returns as many handles as fit, in driver order. */
static VkResult list(VkInstance in, uint32_t *count, VkPhysicalDevice *out)
{
	CHECK(fault != CREATE_FAILS && in == &instance && *count == limit);
	if (fault == LIST_FAILS)
		return VK_ERROR_DEVICE_LOST;
	if (available < *count)
		*count = available;
	for (unsigned i = 0; i < *count; i++)
		out[i] = first + i;
	return available > *count ? VK_INCOMPLETE : VK_SUCCESS;
}

static void properties(VkPhysicalDevice device, port_vk_physical_device_properties *out)
{
	out->deviceType = device->type;
	strcpy(out->deviceName, device->name);
}

void *port_host_dlopen(const char *name, int flags)
{
	CHECK(!strcmp(name, loader) && flags == RTLD_NOW);
	return fault == NO_LOADER ? NULL : &library_handle;
}

void *port_host_dlsym(void *library, const char *name)
{
	CHECK(library == &library_handle);
	if (!strcmp(name, "vkCreateInstance"))
		return create;
	if (!strcmp(name, "vkEnumeratePhysicalDevices"))
		return list;
	if (!strcmp(name, "vkGetPhysicalDeviceProperties") && fault != MISSING_CALL)
		return properties;
	return NULL;
}

/* The PC check can name another loader. Give it no personal names to remove from the report. */
char *test_setting(const char *name)
{
	return !strcmp(name, "PORT_PC_CHECK_GRAPHICS") ? "other.dll" : NULL;
}

int GetComputerNameW(port_wide *name, unsigned long *size) { return 0; }

static unsigned reported;
static char verdict;

/* Each call to result writes one line. Expect the devices in order, then one verdict. */
int _write(int file, const void *data, unsigned size)
{
	const char *line = data;
	const size_t mark = strlen(RESULT_MARK);
	CHECK(file == 1 && size > mark && !memcmp(line, RESULT_MARK, mark) && !verdict);
	if (line[mark] == TO_KNOW)
	{
		char ending[128];
		CHECK(reported < available && reported < limit);
		VkPhysicalDevice card = first + reported++;
		size_t length = (size_t)snprintf(ending, sizeof(ending), "%s: %s.\n", card_kind(card->type),
			*card->name ? card->name : "(no name)");
		CHECK(length < sizeof(ending) && size >= length && !memcmp(line + size - length, ending, length));
	}
	else
		verdict = line[mark];
	return (int)size;
}

static void test(const char *what, enum fault failure, VkPhysicalDevice start, unsigned count,
	enum port_cards_result expected, const char *lines, char outcome)
{
	struct card_names cards = {0};
	trial = what;
	fault = failure;
	first = start;
	available = count;

	loader = "vulkan-1.dll";
	limit = MOST_CARDS;
	CHECK(port_cards_list(NULL, MOST_CARDS, add_name, &cards) == expected);
	CHECK(cards.used == strlen(lines) && !strcmp(cards.lines, lines));
	if (count > limit) /* Asking for every device must still stop at the size of the array. */
	{
		struct card_names all = {0};
		CHECK(port_cards_list("", count, add_name, &all) == expected);
		CHECK(!strcmp(all.lines, lines));
	}

	loader = "other.dll";
	limit = PC_CHECK_MOST_CARDS;
	reported = 0;
	verdict = 0;
	part_graphics();
	CHECK(reported == (failure ? 0 : (count < limit ? count : limit)));
	CHECK(verdict == outcome);
}

/* The child has finished. A read may still give less than PeekNamedPipe saw. */
static const char *pending;
static unsigned remaining, first_read;

intptr_t _get_osfhandle(int file) { return file; }

int PeekNamedPipe(void *pipe, void *data, unsigned long size, unsigned long *got, unsigned long *there, unsigned long *left)
{
	*there = remaining;
	return remaining != 0; /* The last writer closed its end. */
}

int _read(int file, void *data, unsigned size)
{
	CHECK(size && size <= remaining);
	if (first_read && first_read < size)
		size = first_read;
	first_read = 0;
	memcpy(data, pending, size);
	pending += size;
	remaining -= size;
	return (int)size;
}

int port_host_io_failed(int flush) { return -1; }

static void read_names(const char *what, const char *bytes, unsigned length, unsigned split)
{
	trial = what;
	memset(names, 0, sizeof(names)); /* Each window starts with an empty list. */
	pending = bytes;
	remaining = length;
	first_read = split;
	names_read();
}

static void test_pipe(void)
{
	const char two[] = "First card\nSecond card\n";
	char full[NAMES_ROOM + 1];
	read_names("short first read", two, sizeof(two) - 1, 3);
	CHECK(!strcmp(port_cards_name(0), "First card"));
	CHECK(!strcmp(port_cards_name(1), "Second card"));
	CHECK(!*port_cards_name(2));

	/* The reader keeps even an unfinished last name. Its two spare zeros
	   end that name and the list. Leave any excess in the pipe. */
	memcpy(full, "A\n", 2);
	memset(full + 2, 'B', sizeof(full) - 2);
	for (unsigned extra = 0; extra <= 1; extra++)
	{
		read_names(extra ? "one byte over" : "exact fit", full, NAMES_ROOM + extra, 0);
		CHECK(remaining == extra);
		CHECK(!strcmp(port_cards_name(0), "A"));
		CHECK(!memcmp(port_cards_name(1), full + 2, NAMES_ROOM - 2));
		CHECK(!names[NAMES_ROOM] && !names[NAMES_ROOM + 1]);
		CHECK(!*port_cards_name(2));
	}

	read_names("pipe ends in a name", two, sizeof("First card\nSec") - 1, 0);
	CHECK(!strcmp(port_cards_name(0), "First card"));
	CHECK(!strcmp(port_cards_name(1), "Sec"));
	CHECK(!*port_cards_name(2));
}

int main(void)
{
	test("no loader", NO_LOADER, devices, 1, PORT_CARDS_NO_LOADER, "", FAILED);
	test("missing properties", MISSING_CALL, devices, 1, PORT_CARDS_MISSING_CALL, "", FAILED);
	test("creation fails", CREATE_FAILS, devices, 1, PORT_CARDS_NO_DRIVER, "", FAILED);
	test("enumeration fails", LIST_FAILS, devices, 1, PORT_CARDS_NO_DRIVER, "", FAILED);
	test("no cards", WORKS, devices, 0, PORT_CARDS_NO_DRIVER, "", FAILED);
	test("one card", WORKS, devices, 1, PORT_CARDS_LISTED, "A\n", PASSED);
	test("software alone", WORKS, devices + 1, 1, PORT_CARDS_LISTED, "", FAILED);
	test("unnamed card", WORKS, devices + 2, 1, PORT_CARDS_LISTED, "", PASSED);
	test("partial lists", WORKS, devices, sizeof(devices) / sizeof(devices[0]), PORT_CARDS_LISTED,
		"A\nB\nC\nD\nE\nF\nG\nH\nI\nJ\nK\nL\nM\nN\n", PASSED);
	test_pipe();
	return 0;
}
