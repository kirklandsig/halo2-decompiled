/* port/graphics/graphics_vulkan.c: the port's second way to draw, by the host's graphics card
   through Vulkan. It is on with HALO2_PORT_GRAPHICS=vulkan, and on Android where that is not set;
   docs/vulkan.md, "The Vulkan backend", has the rules it draws by.

   For each color target and depth buffer the device works on, the backend keeps an image on the
   card. The game reads and writes its targets' memory itself, so each image notes which of the two
   is newer: the memory's pixels go to the image before the backend works on it, and the image's
   come back before the game gets to the memory. A color image keeps a pixel's four bytes in the
   memory's order. A depth image keeps the depth and stencil apart.

   With HALO2_PORT_GRAPHICS_CHECK the software path draws everything too, into the memory. The image
   then never goes back there; what the game itself writes is found by a comparison with a copy, and
   at each drawn frame's present image and memory are compared.

   When the loader, a card or a later call fails, the log says so once and the software path draws
   on. After a loss the backend tries to open a card again unless retries are disabled
   or the loss limit is reached (vulkan/lost_card.h).

   This file finds the loader, chooses the card and opens it. Start at port_vulkan_on.
   On the first call it checks the settings. If Vulkan is requested, port_vulkan_start
   tries the available cards. Follow port_vulkan_start_one in vulkan/device.h back
   here to port_vulkan_pick. Its call to port_vk_choose ranks the cards
   and checks the name in HALO2_PORT_VULKAN_DEVICE.

   The files in vulkan/ divide the rest of the backend by subject. They form one
   translation unit with this file. Each is included once in the order below and
   uses the declarations that precede it. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <emmintrin.h>   /* a triangle's record from the SSE registers */
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "graphics_shader.h"
#include "graphics_vulkan.h"
#include "graphics_shapes.h"
#include "graphics_visibility.h"
#include "graphics_time.h"
#include "vulkan_api.h"
#include "../runtime/host_memory.h"
#include "../window/window.h"
/* Without window_room.c nothing watches the program's free address space. The enum names the three requests
   that port_vulkan_room answers */
#if __has_include("../window/window_room.c")
#define PORT_VK_ROOM_WATCH 1
#else
enum { PORT_WINDOW_ROOM_FITS, PORT_WINDOW_ROOM_HOLD, PORT_WINDOW_ROOM_LET_GO };
#endif

/* PORT_VULKAN_SIZE stops the build if a structure does not have the size the loader expects.
   The loader was built for the host's own 32-bit rules: on Linux a 64-bit
   member sits on a 4-byte boundary, on Windows on an 8-byte one (so a
   structure with one there may be padded within and at its end). A build
   of this file that lays structures out another way (the alignment switch
   the game's own code is compiled with, say) would hand the loader
   structures it reads wrongly, so such a build stops here. The sizes are
   counted from the specification's member lists, each for its host's
   rule: PORT_VULKAN_SIZE(type, Linux, Windows, 64-bit ARM). (The 64-bit test program
   under the loader's checking layer has the 64-bit loader's own rule,
   every member at its natural place, which its compiler follows: the
   layer reads each structure there.) */
#if defined(__x86_64__)
#define PORT_VULKAN_SIZE(type, bytes, windows_bytes, arm64_bytes)
#elif defined(__aarch64__)
#define PORT_VULKAN_SIZE(type, bytes, windows_bytes, arm64_bytes) \
	typedef char port_vulkan_size_of_##type[sizeof(type) == (arm64_bytes) ? 1 : -1];
#elif defined(_WIN32) || defined(__arm__)
/* (32-bit ARM puts a 64-bit number on 8 bytes, as Windows does) */
#define PORT_VULKAN_SIZE(type, bytes, windows_bytes, arm64_bytes) \
	typedef char port_vulkan_size_of_##type[sizeof(type) == (windows_bytes) ? 1 : -1];
#else
#define PORT_VULKAN_SIZE(type, bytes, windows_bytes, arm64_bytes) \
	typedef char port_vulkan_size_of_##type[sizeof(type) == (bytes) ? 1 : -1];
#endif
PORT_VULKAN_SIZE(VkLayerProperties, 520, 520, 520)
PORT_VULKAN_SIZE(VkMemoryHeap, 12, 16, 16)
PORT_VULKAN_SIZE(VkPhysicalDeviceMemoryProperties, 456, 520, 520)
PORT_VULKAN_SIZE(VkMemoryRequirements, 20, 24, 24)
PORT_VULKAN_SIZE(VkMemoryAllocateInfo, 20, 24, 32)
PORT_VULKAN_SIZE(VkImageCreateInfo, 68, 68, 88)
PORT_VULKAN_SIZE(VkImageViewCreateInfo, 64, 72, 80)
PORT_VULKAN_SIZE(VkBufferCreateInfo, 36, 40, 56)
PORT_VULKAN_SIZE(VkBufferImageCopy, 56, 56, 56)
PORT_VULKAN_SIZE(VkBufferCopy, 24, 24, 24)
PORT_VULKAN_SIZE(VkImageCopy, 68, 68, 68)
PORT_VULKAN_SIZE(VkImageMemoryBarrier, 60, 64, 72)
PORT_VULKAN_SIZE(VkFramebufferCreateInfo, 40, 48, 64)
PORT_VULKAN_SIZE(VkRenderPassBeginInfo, 48, 48, 64)
PORT_VULKAN_SIZE(VkSubmitInfo, 36, 36, 72)
PORT_VULKAN_SIZE(VkShaderModuleCreateInfo, 20, 20, 40)
PORT_VULKAN_SIZE(VkPipelineCacheCreateInfo, 20, 20, 40)
PORT_VULKAN_SIZE(VkPipelineShaderStageCreateInfo, 32, 32, 48)
PORT_VULKAN_SIZE(VkPipelineVertexInputStateCreateInfo, 28, 28, 48)
PORT_VULKAN_SIZE(VkPipelineRasterizationStateCreateInfo, 52, 52, 64)
PORT_VULKAN_SIZE(VkPipelineMultisampleStateCreateInfo, 36, 36, 48)
PORT_VULKAN_SIZE(VkPipelineColorBlendAttachmentState, 32, 32, 32)
PORT_VULKAN_SIZE(VkPipelineColorBlendStateCreateInfo, 44, 44, 56)
PORT_VULKAN_SIZE(VkGraphicsPipelineCreateInfo, 88, 96, 144)
PORT_VULKAN_SIZE(VkPipelineInputAssemblyStateCreateInfo, 20, 20, 32)
PORT_VULKAN_SIZE(VkPipelineViewportStateCreateInfo, 28, 28, 48)
PORT_VULKAN_SIZE(VkPipelineDynamicStateCreateInfo, 20, 20, 32)
PORT_VULKAN_SIZE(VkPipelineLayoutCreateInfo, 28, 28, 48)
PORT_VULKAN_SIZE(VkDescriptorSetLayoutBinding, 20, 20, 24)
PORT_VULKAN_SIZE(VkDescriptorSetLayoutCreateInfo, 20, 20, 32)
PORT_VULKAN_SIZE(VkViewport, 24, 24, 24)
PORT_VULKAN_SIZE(VkSamplerCreateInfo, 72, 72, 80)
PORT_VULKAN_SIZE(VkDescriptorPoolCreateInfo, 24, 24, 40)
PORT_VULKAN_SIZE(VkDescriptorSetAllocateInfo, 24, 24, 40)
PORT_VULKAN_SIZE(VkDescriptorImageInfo, 20, 24, 24)
PORT_VULKAN_SIZE(VkDescriptorBufferInfo, 24, 24, 24)
PORT_VULKAN_SIZE(VkWriteDescriptorSet, 44, 48, 64)
PORT_VULKAN_SIZE(VkPipelineDepthStencilStateCreateInfo, 96, 96, 104)
PORT_VULKAN_SIZE(VkQueryPoolCreateInfo, 24, 24, 32)
PORT_VULKAN_SIZE(VkImageFormatProperties, 32, 32, 32)
PORT_VULKAN_SIZE(VkMappedMemoryRange, 32, 32, 40)
PORT_VULKAN_SIZE(port_vk_physical_device_features2, 228, 228, 240)
PORT_VULKAN_SIZE(port_vk_physical_device_features, 220, 220, 220)
/* the depth buffer's words made by a compute shader */
PORT_VULKAN_SIZE(VkComputePipelineCreateInfo, 64, 72, 96)
PORT_VULKAN_SIZE(VkPushConstantRange, 12, 12, 12)
PORT_VULKAN_SIZE(VkMemoryBarrier, 16, 16, 24)
#undef PORT_VULKAN_SIZE

/* one pointer per call, filled from the loader by name */
#define PORT_VULKAN_POINTER(name, result, arguments) static result (PORT_VKAPI *name) arguments;
PORT_VULKAN_CALLS(PORT_VULKAN_POINTER)
PORT_VULKAN_CALLS_ASKED(PORT_VULKAN_POINTER)
#undef PORT_VULKAN_POINTER

#include "vulkan/state.h"

/* ---- failing ---- */

/* the device was lost and is to be opened again
   (port_vulkan_again); what failed last */
static int port_vk_lost;
static char const *port_vk_why;


static void port_vk_shapes_no_more(void);
/* (a test's build has a clock of its own that it can move on) */
#if defined(PORT_VK_CLOCK)
int PORT_VK_CLOCK(clockid_t which, struct timespec *out);
#else
#define PORT_VK_CLOCK clock_gettime
#endif
static int port_vk_trying;               /* a start on one card of several: not said yet */
#ifdef __ANDROID__
static void port_vk_report_failure(const char *what)
{
	fprintf(stderr, "graphics: drawing in software: %s\n", what);
}
#else
static void port_vk_report_failure(const char *what)
{
	fprintf(stderr, "graphics: Vulkan backend off, the processor draws from here on, which is slow: %s. %s\n", what,
		strstr(what, "HALO2_PORT_VULKAN_DEVICE") ? "Take that setting out, and the game chooses a card" :
		"Install the graphics card's current driver (on Linux its 32-bit part too); check-pc, beside the program, says "
		"what is missing");
}
#endif

/* Turns off the Vulkan backend, saves the reason and returns 0.
   The software path takes over. The images stay as they are and
   nothing reads them again. Report the failure once, unless startup
   is trying a card or the device loss is already reported.
   port_vulkan_again uses the saved reason after a loss. */
static int port_vulkan_fail(char const *what)
{
	port_vk_shapes_no_more();
	if (!port_vk_lost && !port_vk_trying)
		port_vk_report_failure(what);
	port_vk_why = what;
	port_vulkan_state = -1;
	return 0;
}

/* the same for a call that says why it failed: after a loss, shortage
   of memory or hang the backend may try again (vulkan/lost_card.h) */
static int port_vk_broke(VkResult result, char const *what);

/* the same where the card still works and only something could not be made (no room for an image,
   for the corners, for a pipeline): what the images have and the memory lacks goes to the memory
   first, for the software path to go on from */
static int port_vk_save_images_and_disable(char const *what);
static int port_vk_carry_access(DWORD physical, DWORD bytes);

/* ---- starting ---- */

/* the loader's file: the name the Vulkan loader has on each host (on
   Windows the loader's own library, found where the system looks for one) */
#if defined(_WIN32)
#define PORT_VULKAN_LOADER "vulkan-1.dll"
#elif defined(__ANDROID__)
#define PORT_VULKAN_LOADER "libvulkan.so"
#else
#define PORT_VULKAN_LOADER "libvulkan.so.1"
#endif

static int port_vulkan_load(void)
{
	/* (once: a card is asked for on a thread of its own, port_vk_ask_main) */
	static int loaded;
	if (loaded)
		return 1;
	/* (its drivers read their settings when it loads them) */
	if (!port_vulkan_library)
		port_code_folder();
	if (!port_vulkan_library)
		port_vulkan_library = dlopen(PORT_VULKAN_LOADER, RTLD_NOW | RTLD_LOCAL);
	if (!port_vulkan_library)
		return port_vulkan_fail("the host has no Vulkan loader (" PORT_VULKAN_LOADER ")");
#define PORT_VULKAN_LOOKUP(name, result, arguments) \
	name = (result (PORT_VKAPI *) arguments)dlsym(port_vulkan_library, #name); \
	if (!name) \
		return port_vulkan_fail("the Vulkan loader lacks " #name);
	PORT_VULKAN_CALLS(PORT_VULKAN_LOOKUP)
#undef PORT_VULKAN_LOOKUP
#define PORT_VULKAN_LOOKUP(name, result, arguments) name = (result (PORT_VKAPI *) arguments)dlsym(port_vulkan_library, #name);
	PORT_VULKAN_CALLS_ASKED(PORT_VULKAN_LOOKUP)
#undef PORT_VULKAN_LOOKUP
	loaded = 1;
	return 1;
}

/* Returns a startup error message with the loader's result number and
   an explanation for the player. The usual reason for "no Vulkan
   instance" is a driver the loader cannot use. The driver may be
   missing or too old for Vulkan. On Linux only the 64-bit driver
   may be installed, which a 32-bit program cannot load. */
static char const *port_vk_refused(char const *what, VkResult result)
{
	static char line[320];
	enum
	{
		VK_ERROR_INITIALIZATION_FAILED = -3,
		VK_ERROR_LAYER_NOT_PRESENT = -6,
		VK_ERROR_EXTENSION_NOT_PRESENT = -7,
		VK_ERROR_FEATURE_NOT_PRESENT = -8,
		VK_ERROR_INCOMPATIBLE_DRIVER = -9,
		VK_ERROR_TOO_MANY_OBJECTS = -10
	};
	char const *means;
	switch (result)
	{
	case VK_ERROR_INCOMPATIBLE_DRIVER:
		means = "the loader found no driver it can use: the graphics card's driver is missing, too old for "
			"Vulkan, or has no part for 32-bit programs";
		break;
	case VK_ERROR_INITIALIZATION_FAILED:
		means = "the driver could not start; if it comes again after a restart of the PC, install it anew";
		break;
	case VK_ERROR_OUT_OF_HOST_MEMORY:
	case VK_ERROR_OUT_OF_DEVICE_MEMORY:
		means = "no memory for it; end other programs";
		break;
	case VK_ERROR_DEVICE_LOST:
		means = "the graphics card was lost";
		break;
	case VK_ERROR_LAYER_NOT_PRESENT:
		means = "a layer that another program adds to every Vulkan program is not there; install that program "
			"again or take it out";
		break;
	case VK_ERROR_EXTENSION_NOT_PRESENT:
		means = "the driver lacks an extension it named itself";
		break;
	case VK_ERROR_FEATURE_NOT_PRESENT:
		means = "the driver lacks a feature it named itself";
		break;
	case VK_ERROR_TOO_MANY_OBJECTS:
		means = "the driver has too many devices open; end other programs that draw";
		break;
	default:
		means = "the driver refused";
		break;
	}
	snprintf(line, sizeof(line), "%s: %s (the loader's result %d)", what, means, (int)result);
	return line;
}

/* a host device, as far as the backend tells one from another */
struct port_vk_card
{
	uint32_t vendor, device, type;
	char name[sizeof(port_vulkan_name)];
};
static struct port_vk_card port_vk_card_open;    /* the one that draws, or drew last */
static struct port_vk_card port_vk_card_first;   /* the one the game began with, once it was lost */

/* Returns 1 if the devices have the same type and either the same
   name or matching vendor and device IDs with a nonzero vendor ID.
   The IDs allow a match when a replacement driver changes the name. */
static int port_vk_card_same(struct port_vk_card const *a, struct port_vk_card const *b)
{
	return a->type == b->type && ((a->vendor && a->vendor == b->vendor && a->device == b->device) || !strcmp(a->name, b->name));
}

/* what the log calls it: a software driver is no graphics card */
static char const *port_vk_card_called(struct port_vk_card const *card)
{
	return card->type == VK_PHYSICAL_DEVICE_TYPE_CPU ? "the processor's own graphics driver" : "the graphics card";
}

/* the log says once, at the start, which devices there are, which is taken and what chooses another: on a PC with two
   (a laptop's own card and the one in its processor), or where none has the name asked for, so that the player need
   not guess the names. PLACE: the one taken, or -1 */
static void port_vk_devices_say(struct port_vk_card const *all, uint32_t count, int place, char const *wanted)
{
	static int told;
	char list[1024];
	size_t used = 0;
	uint32_t i;
	if (told || (count < 2 && !(wanted && place < 0)))
		return;
	told = 1;
	list[0] = 0;
	for (i = 0; i < count && used < sizeof(list) - 1; i++)
		used += (size_t)snprintf(list + used, sizeof(list) - used, "%s%s (%s)", i ? ", " : "", all[i].name,
			all[i].type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? "a card of its own" :
			all[i].type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "a card in the processor" :
			all[i].type == VK_PHYSICAL_DEVICE_TYPE_CPU ? "the processor's own driver, no card" : "of another kind");
	if (place < 0)
		fprintf(stderr, "graphics: %u Vulkan device%s: %s; none has the name HALO2_PORT_VULKAN_DEVICE asks for (%s): "
			"write a part of one of these names there, or take the setting out\n",
			(unsigned)count, count == 1 ? "" : "s", list, wanted);
	else
		fprintf(stderr, "graphics: %u Vulkan devices: %s; taken: %s%s\n", (unsigned)count, list, all[place].name,
			wanted ? ", the first that HALO2_PORT_VULKAN_DEVICE names" :
			" (HALO2_PORT_VULKAN_DEVICE with a part of a name takes another)");
}

/* a card as the backend tells it from another */
static struct port_vk_card port_vk_card_of(VkPhysicalDevice device)
{
	port_vk_physical_device_properties properties;
	struct port_vk_card card;
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceProperties(device, &properties);
	properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
	memset(&card, 0, sizeof(card));
	card.vendor = properties.vendorID;
	card.device = properties.deviceID;
	card.type = properties.deviceType;
	snprintf(card.name, sizeof(card.name), "%s", properties.deviceName);
	return card;
}

/* the card to open, of those an instance has. HALO2_PORT_VULKAN_DEVICE names it by a part of its
   name. Without that, at the start (ANY), it is the first card of its own, else the first that
   shares the processor's memory, else the first that is not a software device, else the first.
   After a loss FIRST is the card the game began with and no other, and OTHER the best of the other
   cards, never a software device: the software path draws meanwhile and is no slower. PASSED are
   those that could not be used, a bit each. Returns the place of the one taken, or -1 and why; LEFT
   is how many graphics cards are to be tried after it */
#define PORT_VK_MAX_DEVICES 16
enum { PORT_VK_TAKE_ANY, PORT_VK_TAKE_OTHER, PORT_VK_TAKE_FIRST };
static int port_vk_choose(VkInstance instance, int take, struct port_vk_card const *first, unsigned passed,
	VkPhysicalDevice *out, struct port_vk_card *card, int *left, char const **why)
{
	VkPhysicalDevice devices[PORT_VK_MAX_DEVICES];
	struct port_vk_card all[PORT_VK_MAX_DEVICES];
	uint32_t count = 0, i;
	int best = -1, place = -1, others = 0, software = 0;
	char const *wanted = getenv("HALO2_PORT_VULKAN_DEVICE");
	if (wanted && !*wanted)
		wanted = NULL;
	*left = 0;
	*why = "the host has no Vulkan device";
	if (vkEnumeratePhysicalDevices(instance, &count, NULL) != VK_SUCCESS || count == 0)
		return -1;
	if (count > PORT_VK_MAX_DEVICES)
		count = PORT_VK_MAX_DEVICES;
	/* a short list is not an error: the first 16 are enough to choose from */
	*why = "the host's Vulkan devices could not be listed";
	if (vkEnumeratePhysicalDevices(instance, &count, devices) < 0 || count == 0)
		return -1;
	for (i = 0; i < count; i++)
	{
		struct port_vk_card const one = all[i] = port_vk_card_of(devices[i]);
		int rank;
		if (wanted && !strstr(one.name, wanted))
			continue;
		/* a card of its own before one that shares the processor's memory, before any other kind, and the
		   processor's own driver last (port/window/demo_cards.py has the same order) */
		rank = one.type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : one.type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 :
			one.type == VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 1;
		if (take != PORT_VK_TAKE_ANY)
		{
			int const same = port_vk_card_same(&one, first);
			others += !same && rank;
			software += !same && !rank;
			if (take == PORT_VK_TAKE_FIRST ? !same : same || !rank)
				continue;
		}
		if (passed & 1u << i)
			continue;
		*left += rank > 0 && !wanted;
		if (wanted)
			rank = 4;    /* (the first with that name) */
		if (rank > best)             /* (of two alike the first) */
		{
			best = rank;
			place = (int)i;
			*out = devices[i];
			*card = one;
		}
	}
	*why = others ? "only another graphics device is there" : software ? "only the processor's own graphics driver is there" :
		wanted ? "no Vulkan device has the name HALO2_PORT_VULKAN_DEVICE asks for" : "the host has no Vulkan device";
	*left -= best > 0 && *left > 0;
	if (take == PORT_VK_TAKE_ANY)
		port_vk_devices_say(all, count, place, wanted);
	return place;
}

/* what the card says of its subgroups: how many pixels a shader works on at
   once, and what those may do together. Through the properties' second call,
   looked up by name; 0 from a loader or a driver older than Vulkan 1.1 */
static int port_vk_subgroups_of(VkPhysicalDeviceSubgroupProperties *subgroups)
{
	void (PORT_VKAPI *properties2_of)(VkPhysicalDevice, port_vk_physical_device_properties2 *) =
		(void (PORT_VKAPI *)(VkPhysicalDevice, port_vk_physical_device_properties2 *))dlsym(port_vulkan_library,
			"vkGetPhysicalDeviceProperties2");
	static port_vk_physical_device_properties2 properties;
	memset(subgroups, 0, sizeof(*subgroups));
	vkGetPhysicalDeviceProperties(port_vk_physical, &properties.properties);
	if (!properties2_of || !port_vk_instance_11 || properties.properties.apiVersion < VK_API_VERSION_1_1)
		return 0;
	memset(&properties, 0, sizeof(properties));
	properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
	properties.pNext = subgroups;
	subgroups->sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
	properties2_of(port_vk_physical, &properties);
	return 1;
}

/* port_vulkan_pick chooses the card and its queue family, and notes what the shaders must know of
   the card. It returns 1, or 0 through port_vulkan_fail if there is no card or no queue that draws.
   The family is the first that draws and computes, or the first that draws.
   The choice of the card: */
static int port_vk_take;                         /* which: PORT_VK_TAKE_ANY until a card is lost */
static unsigned port_vk_passed;                  /* those that could not be used */
static int port_vk_place, port_vk_left;          /* the one chosen last, and how many graphics cards after it */
static int port_vk_few_parts;                    /* The vertex output or fragment input limit is below the 96 components the full record needs. */
static int port_vulkan_pick(void)
{
	VkQueueFamilyProperties families[16];
	uint32_t const family_room = sizeof(families) / sizeof(families[0]);
	uint32_t i, family_count;
	char const *why;
	port_vk_place = port_vk_choose(port_vk_instance, port_vk_take, &port_vk_card_first, port_vk_passed, &port_vk_physical,
		&port_vk_card_open, &port_vk_left, &why);
	if (port_vk_place < 0)
		return port_vulkan_fail(why);
	memcpy(port_vulkan_name, port_vk_card_open.name, sizeof(port_vulkan_name));
	port_vk_processor = port_vk_card_open.type == VK_PHYSICAL_DEVICE_TYPE_CPU;
	{
		static port_vk_physical_device_properties properties;
		char const *lane = getenv("HALO2_PORT_VULKAN_FIRST_LANE");
		memset(&properties, 0, sizeof(properties));
		vkGetPhysicalDeviceProperties(port_vk_physical, &properties);
		/* the vertex shader passes all but the place on to the
		   fragment shader: 23 vectors of four parts. The specification
		   promises 64 parts (the place counts too): with fewer than the
		   shaders' 96 they pass the index of the triangle's first record
		   vector in place of its flat rows (graphics_shader_vertex.c) */
		port_vk_few_parts = properties.rest.limits.maxVertexOutputComponents < 4 * PORT_VULKAN_CORNER_VECTORS ||
			properties.rest.limits.maxFragmentInputComponents < 4 * PORT_VULKAN_CORNER_VECTORS;
		port_shader_set_few_outputs(port_vk_few_parts);
		/* make sure that the name ends */
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		/* llvmpipe divides by the processor's own instruction. At Vulkan 1.1 its shaders can also
		   read a triangle's flat numbers from their subgroup's first lane (vulkan/state.h) */
		port_vk_divides = port_vk_processor && strstr(properties.deviceName, "llvmpipe") != NULL;
		port_vk_first_lane = !(lane && !strcmp(lane, "0")) && !port_vk_few_parts && port_vk_instance_11 && properties.apiVersion >= VK_API_VERSION_1_1 &&
			strstr(properties.deviceName, "llvmpipe") != NULL;
		/* and only where the device's subgroups have the reads
		   the shaders use in the fragment stage (the basic operations, and
		   the ballot operations, the first lane's broadcast among them), as
		   Vulkan 1.1 asks before a shader uses them */
		if (port_vk_first_lane)
		{
			VkFlags wanted_operations = VK_SUBGROUP_FEATURE_BASIC_BIT | VK_SUBGROUP_FEATURE_BALLOT_BIT;
			VkPhysicalDeviceSubgroupProperties subgroups;
			port_vk_first_lane = port_vk_subgroups_of(&subgroups) && (subgroups.supportedStages & VK_SHADER_STAGE_FRAGMENT_BIT) &&
				(subgroups.supportedOperations & wanted_operations) == wanted_operations;
			port_vk_subgroup_size = subgroups.subgroupSize;
		}
	}
	family_count = 0;
	vkGetPhysicalDeviceQueueFamilyProperties(port_vk_physical, &family_count, NULL);
	if (family_count > family_room)
		family_count = family_room;
	vkGetPhysicalDeviceQueueFamilyProperties(port_vk_physical, &family_count, families);
	/* one whose queue runs compute shaders too, where there is one (the
	   specification promises one on one device of the host, not on each):
	   without it the depth buffer's words are made through the memory */
	for (port_vk_queue_computes = 1; port_vk_queue_computes >= 0; port_vk_queue_computes--)
		for (i = 0; i < family_count; i++)
			if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[i].queueCount &&
				(!port_vk_queue_computes || (families[i].queueFlags & VK_QUEUE_COMPUTE_BIT)))
			{
				port_vk_queue_family = i;
				return 1;
			}
	port_vk_queue_computes = 0;
	return port_vulkan_fail("the Vulkan device has no queue that draws");
}

static void port_vulkan_stop(void);

/* the backend's end. The program calls it before any exit-time function runs:
   the game's exit does (port/link/time_limit.c, port/runtime/windows/start.c),
   and a test's main before it returns (test.h's test_end). No exit-time
   function does it: a driver, a checking layer or an overlay makes a part of
   its data when that is first used, and registers then what destroys it. That
   is later than anything registered here could be, and what is registered
   later runs earlier: the backend would give its device back to a library
   whose data is gone (a crash there now and then, or no end at all). So where
   this was not called the device is left as it is, and the system takes it
   back with the process. It is done once: a driver that hangs is not waited
   for a second time */
void port_vulkan_end(void)
{
	static int begun;
	if (!__atomic_exchange_n(&begun, 1, __ATOMIC_ACQ_REL))
		port_vulkan_stop();
}

static void port_vk_code_open(void);
static void PORT_HOST_CALL port_vk_memory_handed_on(void *address, size_t length, unsigned long protection);

/* set when the host device was opened with its rasterization order
   attachment access extension: the color passes have their color
   attachment as an input attachment too, read in the order the pixels
   are drawn, and the pixel stage's shaders that blend do the blend
   themselves in the software path's steps (graphics_shader_combine.c); else the
   host device's blend unit does it (HALO2_PORT_VULKAN_HOST_BLEND set asks
   for that) */
static int port_vk_blend_reads;
/* set when the host device was opened with the same extension's depth read in order as
   well (and port_vk_blend_reads). A pass with both color and depth images has the depth
   image as its second input attachment. In that pass, shaders that work out their own
   depth test it early when the depth and stencil settings allow it
   (vulkan/shaders.h's port_vk_depth_read_of, graphics_shader_fragment.c's
   port_shader_early_depth_test, struct port_shader_key's depth_read).
   HALO2_PORT_VULKAN_DEPTH_READ=0 leaves it off */
static int port_vk_depth_reads;
/* set where the card shades the lighter way (docs/shaders.md): port_vk_light_choose */
static int port_vk_light;
/* set where the lighter way writes a vertex once and an index buffer names it for each of its triangles. Clear: each
   triangle has three corners of its own, and the card gets no index buffer (port_vk_share_choose) */
static int port_vk_shares_corners;
/* Byte offset of this part in the corner buffer. In the lighter way, each
   part stores its index buffer immediately after the space for corners. */
static size_t port_vk_corners_at(size_t part)
{
	return part * (PORT_VULKAN_VERTEX_BYTES + (port_vk_light ? PORT_VULKAN_INDEX_BYTES : 0));
}
/* where the index buffer of a part starts, in bytes. The lighter way alone has one, of PORT_VULKAN_INDEX_BYTES */
static size_t port_vk_index_buffer_at(size_t part)
{
	return port_vk_corners_at(part) + PORT_VULKAN_VERTEX_BYTES;
}
/* set in the lighter way alone: where the card's samplers take several reads along
   a slant, and where it holds a depth past the range's end at that end */
static int port_vk_slants, port_vk_clamps;

/* whether the host names an extension: the instance's (physical NULL) or
   a device's */
static int port_vk_extension_named(VkPhysicalDevice physical, char const *name)
{
	VkExtensionProperties *list;
	uint32_t count = 0, i;
	int named = 0;
	if ((physical ? vkEnumerateDeviceExtensionProperties(physical, NULL, &count, NULL) :
		vkEnumerateInstanceExtensionProperties(NULL, &count, NULL)) != VK_SUCCESS || !count)
		return 0;
	list = (VkExtensionProperties *)calloc(count, sizeof(*list));
	if (!list)
		return 0;
	if ((physical ? vkEnumerateDeviceExtensionProperties(physical, NULL, &count, list) :
		vkEnumerateInstanceExtensionProperties(NULL, &count, list)) == VK_SUCCESS)
		for (i = 0; i < count && !named; i++)
			named = strcmp(list[i].extensionName, name) == 0;
	free(list);
	return named;
}


static int port_vulkan_start_one(void);
static void port_vk_release(void);
int PORT_WINDOW_CALL port_vulkan_room(int what, unsigned megabytes);

/* Starts the backend on the best card that can be used. Returns 1, or 0 through
   port_vulkan_fail if none can. A card that cannot be opened, cannot draw on the
   game's color images or has no queue that draws gives its place to the next
   unless a card was asked for by name */
static int port_vulkan_start(void)
{
	port_vk_passed = 0;
	for (;;)
	{
		int opened;
		port_vk_place = -1;
		port_vk_left = 0;
		port_vk_trying = 1;
		opened = port_vulkan_start_one();
		port_vk_trying = 0;
		if (opened)
			return 1;
		if (port_vk_place < 0 || !port_vk_left)
			return port_vulkan_fail(port_vk_why);
		fprintf(stderr, "graphics: %s cannot be used (%s): the next graphics card is tried\n", port_vulkan_name, port_vk_why);
		port_vk_passed |= 1u << port_vk_place;
		port_vk_release();
	}
}

#include "vulkan/device.h"

/* Leave room for several triangles even when a test limits each part of the vertex buffer. */
#define PORT_VK_MIN_VERTEX_PART_BYTES 8192u

int port_vulkan_on(void)
{
	int state = port_vulkan_state;
	if (state)
		return state > 0;
	pthread_mutex_lock(&port_vulkan_lock);
	if (!port_vulkan_state)
	{
		char const *wanted = getenv("HALO2_PORT_GRAPHICS");
#ifdef __ANDROID__
		if (!wanted)
			wanted = "vulkan";
#endif
		char const *check = getenv("HALO2_PORT_GRAPHICS_CHECK");
		/* After the game changes the protection of reassigned pages, the callback
		   finishes queued software draws and clears on those pages even with Vulkan off.
		   With Vulkan on, it also discards images that cover them (port_vulkan_handed_on). */
		port_host_physical_protect_call(port_vk_memory_handed_on);
		if (!wanted || strcmp(wanted, "vulkan") != 0)
			port_vulkan_state = -1;
		else if (port_vulkan_start())
		{
			port_vulkan_check = check && *check && strcmp(check, "0") != 0;
			{
				char const *parts = getenv("HALO2_PORT_VULKAN_RING_PARTS");
				port_vk_parts = parts && *parts ? strcmp(parts, "0") != 0 : !port_vk_processor;
				parts = getenv("HALO2_PORT_VULKAN_RING_ROOM");
				if (parts && *parts)
				{
					unsigned long room = strtoul(parts, NULL, 0);
					port_vk_vertex_room = room < PORT_VK_MIN_VERTEX_PART_BYTES ? PORT_VK_MIN_VERTEX_PART_BYTES : room;
				}
			}
			/* the check keeps the software path's close calls (graphics_raster.h) */
			if (port_vulkan_check && !port_close_map)
				port_close_map = calloc(PORT_CLOSE_SIDE, PORT_CLOSE_SIDE);
			port_vulkan_state = 1;
			fprintf(stderr, "graphics: Vulkan backend on (%s), depth buffer: %s%s\n", port_vulkan_name,
				port_vulkan_depth_format_name(),
				port_vulkan_check ? ", every frame checked against the device's memory" : "");
		}
		else
			port_vulkan_state = -1;
	}
	state = port_vulkan_state;
	pthread_mutex_unlock(&port_vulkan_lock);
	return state > 0;
}

/* 1 when the backend is on and first-lane reads are enabled for exact pixel shaders
   (port_vk_first_lane). Lighter shading ignores this setting. */
int port_vulkan_first_lane(void)
{
	return port_vulkan_on() && port_vk_first_lane;
}

/* The device's subgroup size when port_vulkan_first_lane returns 1,
   else 0. This applies even when lighter shading is selected. */
unsigned long port_vulkan_subgroup_lanes(void)
{
	return port_vulkan_on() && port_vk_first_lane ? (unsigned long)port_vk_subgroup_size : 0;
}

int port_vulkan_checking(void)
{
	return port_vulkan_on() && port_vulkan_check;
}

char const *port_vulkan_device_name(void)
{
	return port_vulkan_name;
}

#include "vulkan/carried_ranges.h"
#include "vulkan/commands.h"
#include "vulkan/queries.h"
#include "vulkan/corner_pieces.h"
#include "vulkan/submissions.h"
#include "vulkan/memory.h"
#include "vulkan/target_images.h"
#include "vulkan/check.h"
#include "vulkan/shared_memory.h"
#include "vulkan/clears.h"
#include "vulkan/flat_shaders.h"
#include "vulkan/driver_code.h"
#include "vulkan/make_pipeline.h"
#include "vulkan/shaders.h"
#include "vulkan/channel_clear.h"
#include "vulkan/draw_rings.h"
#include "vulkan/texture_memory.h"
#include "vulkan/card_words.h"
#include "vulkan/target_copies.h"
#include "vulkan/pixel_order.h"
#include "vulkan/target_textures.h"
#include "vulkan/texel_formats.h"
#include "vulkan/compared_pages.h"
#include "vulkan/textures.h"
#include "vulkan/draw_states.h"
#include "vulkan/shapes_ahead.h"
#include "vulkan/pipelines.h"
#include "vulkan/light_reads.h"
#include "vulkan/draw_sets.h"
#include "vulkan/stencil_bytes.h"
#include "vulkan/corners.h"
#include "vulkan/corners_wide.h"
#include "vulkan/light_corners.h"
#include "vulkan/like_draws.h"
#include "vulkan/level_shapes.h"
#include "vulkan/pixel_draw.h"
#include "vulkan/memory_access.h"
#include "vulkan/window_frames.h"
#include "vulkan/reads.h"
#include "vulkan/handed_on.h"
#include "vulkan/counts.h"
#include "vulkan/lost_card.h"
