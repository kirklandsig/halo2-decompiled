/* port/window/window_test_vulkan.c: a stand-in for the host's Vulkan
   loader, for demo_test.py's checks of what demo.py says will draw the
   game (docs/demo.md, "Which graphics card draws"). A shared library with the
   calls host/vulkan_devices.c makes, whose devices are made up by the
   environment, so the checks read the same on any host:

     PORT_WINDOW_TEST_DEVICES="2:Made-up card;4:Made-up processor"
         Separate devices with semicolons. Give each device a single type
         digit, a colon and a name. The digit is the specification's number:
         1 a card in the processor's package, 2 a card of its own, 3 a
         virtual machine's, 4 the processor, 0 another kind.
         The loader skips names shorter than 1
         byte or longer than 255 bytes. It takes at most 32 devices.
         An empty or unset variable gives a loader whose drivers report
         no devices.
     PORT_WINDOW_TEST_LOADER=refuse   no instance (no driver to load)
     PORT_WINDOW_TEST_LOADER=layer    no instance (a layer that is not there)
     PORT_WINDOW_TEST_LOADER=start    no instance (a driver that does not start)
     PORT_WINDOW_TEST_LOADER=memory   no instance (no memory for one)
     PORT_WINDOW_TEST_LOADER=fault    a driver that faults as it is asked
     PORT_WINDOW_TEST_LOADER=wait     a driver that never answers

   Its name keeps it out of the link and out of the window's sources. */

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../graphics/vulkan_api.h"

#define MOST 32

struct made_up_device
{
	uint32_t type;
	char name[256];
};
static struct made_up_device made_up[MOST];

static uint32_t read_devices(void)
{
	const char *text = getenv("PORT_WINDOW_TEST_DEVICES");
	uint32_t count = 0;
	while (text && *text && count < MOST)
	{
		const char *end = strchr(text, ';');
		size_t length = end ? (size_t)(end - text) : strlen(text);
		if (length > 2 && length - 2 < sizeof(made_up[0].name))
		{
			made_up[count].type = (uint32_t)(text[0] - '0');
			memcpy(made_up[count].name, text + 2, length - 2);
			made_up[count].name[length - 2] = 0;
			count++;
		}
		text = end ? end + 1 : text + length;
	}
	return count;
}

VkResult PORT_VKAPI vkCreateInstance(const VkInstanceCreateInfo *info, const void *allocator, VkInstance *instance)
{
	const char *mode = getenv("PORT_WINDOW_TEST_LOADER");
	if (mode && !strcmp(mode, "refuse"))
		return -9;      /* the specification's word for no driver that fits */
	if (mode && !strcmp(mode, "layer"))
		return -6;
	if (mode && !strcmp(mode, "start"))
		return -3;
	if (mode && !strcmp(mode, "memory"))
		return -1;
	if (mode && !strcmp(mode, "fault"))
		raise(SIGSEGV);
	while (mode && !strcmp(mode, "wait"))
		sleep(1);
	*instance = (VkInstance)made_up;
	return VK_SUCCESS;
}

/* Lists the made-up devices. Without a buffer *count becomes their number. With one *count is its room at first and then
   how many were written; where that is not all of them the result is VK_INCOMPLETE. */
VkResult PORT_VKAPI vkEnumeratePhysicalDevices(VkInstance instance, uint32_t *count, VkPhysicalDevice *devices)
{
	const uint32_t available_count = read_devices();
	uint32_t i;
	if (!devices)
	{
		*count = available_count;
		return VK_SUCCESS;
	}
	for (i = 0; i < available_count && i < *count; i++)
		devices[i] = (VkPhysicalDevice)&made_up[i];
	if (*count < available_count)
		return VK_INCOMPLETE;
	*count = available_count;
	return VK_SUCCESS;
}

void PORT_VKAPI vkGetPhysicalDeviceProperties(VkPhysicalDevice device, port_vk_physical_device_properties *properties)
{
	const struct made_up_device *record = (const struct made_up_device *)device;
	properties->deviceType = record->type;
	memcpy(properties->deviceName, record->name, sizeof(record->name));
}
