/* port/window/window_test_vulkan.c: a stand-in for the host's Vulkan
   loader, for test.py's checks of demo.py's word on what will draw the
   game (docs/demo.md, "Which graphics card draws"). A shared library with the
   calls host/vulkan_devices.c makes, whose devices are made up by the
   environment, so the checks read the same on any host:

     PORT_WINDOW_TEST_DEVICES="2:Made-up card;4:Made-up processor"
         a device for each part: its type's number and its name
         (empty, or not set: a loader with drivers that give no device)
     PORT_WINDOW_TEST_LOADER=refuse   no instance (no driver to load)
     PORT_WINDOW_TEST_LOADER=fault    a driver that faults as it is asked
     PORT_WINDOW_TEST_LOADER=wait     a driver that never answers

   Its name keeps it out of the link and out of the window's sources. */

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../graphics/vulkan_api.h"

#define MOST 32

static struct { uint32_t type; char name[256]; } made_up[MOST];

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
	if (mode && !strcmp(mode, "fault"))
		raise(SIGSEGV);
	while (mode && !strcmp(mode, "wait"))
		sleep(1);
	*instance = (VkInstance)made_up;
	return VK_SUCCESS;
}

VkResult PORT_VKAPI vkEnumeratePhysicalDevices(VkInstance instance, uint32_t *count, VkPhysicalDevice *devices)
{
	uint32_t there = read_devices(), i;
	if (!devices)
	{
		*count = there;
		return VK_SUCCESS;
	}
	for (i = 0; i < there && i < *count; i++)
		devices[i] = (VkPhysicalDevice)&made_up[i];
	if (*count < there)
		return 5;       /* the specification's word for a list cut short */
	*count = there;
	return VK_SUCCESS;
}

void PORT_VKAPI vkGetPhysicalDeviceProperties(VkPhysicalDevice device, port_vk_physical_device_properties *properties)
{
	uint32_t at = (uint32_t)(((char *)device - (char *)made_up) / (long)sizeof(made_up[0]));
	properties->deviceType = made_up[at].type;
	memcpy(properties->deviceName, made_up[at].name, sizeof(made_up[at].name));
}
