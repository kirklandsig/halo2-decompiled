/* port/window/host/vulkan_devices.c: lists the graphics devices that a 32-bit
   program gets on this PC. For a Linux run with Vulkan, demo.py
   builds it if needed and asks which device the game will try first
   (docs/demo.md, "Which graphics card draws"). The game is a 32-bit program,
   and many 64-bit desktops lack the 32-bit form of their card's driver.
   It draws nothing, opens no window and is no part of the game.

   usage: vulkan_devices [the loader's library]

   It lists up to 16 devices in the loader's order, the same limit the game
   uses. Each line has four fields separated by tabs:

       device  PLACE  TYPE  NAME

   PLACE is the device's position in the list, starting at zero.

   TYPE is the specification's number: 1 a card in the processor's package, 2 a
   card of its own, 3 a virtual machine's, 4 the processor, 0 another kind. With
   no device it prints one line, "none" and why. */

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "../../graphics/vulkan_api.h"

#define MOST_DEVICES 16 /* the most the graphics device looks at (port/graphics/graphics_vulkan.c) */

/* the line for no device, and the program's exit status then */
static int none(const char *why)
{
	printf("none\t%s\n", why);
	return 0;
}

/* why there is no instance: no driver, or one that is there and does not start. The second
   has the graphics device's words (port_vk_refused in port/graphics/graphics_vulkan.c) for
   each error that a call without extensions, as this one is, can get */
static int none_started(VkResult result)
{
	char text[240];
	const char *why = "could not start Vulkan: the driver refused";
	if (result == -9) /* VK_ERROR_INCOMPATIBLE_DRIVER */
		why = "found no driver a 32-bit program can load";
	else if (result == -6) /* VK_ERROR_LAYER_NOT_PRESENT */
		why = "could not start Vulkan: a layer that another program adds to every Vulkan program is not there; "
			"install that program again or take it out";
	else if (result == -3) /* VK_ERROR_INITIALIZATION_FAILED */
		why = "could not start Vulkan: the driver could not start; if it comes again after a restart of the PC, "
			"install it anew";
	else if (result == -1 || result == -2) /* VK_ERROR_OUT_OF_HOST_MEMORY, VK_ERROR_OUT_OF_DEVICE_MEMORY */
		why = "could not start Vulkan: no memory for it; end other programs";
	snprintf(text, sizeof(text), "the Vulkan loader %s (its error %ld)", why, (long)result);
	return none(text);
}

int main(int count, char **words)
{
	const char *name = count > 1 ? words[1] : "libvulkan.so.1";
	void *library = dlopen(name, RTLD_NOW | RTLD_LOCAL);
	VkResult (PORT_VKAPI *create)(const VkInstanceCreateInfo *, const void *, VkInstance *);
	VkResult (PORT_VKAPI *list)(VkInstance, uint32_t *, VkPhysicalDevice *);
	void (PORT_VKAPI *properties_of)(VkPhysicalDevice, port_vk_physical_device_properties *);
	static port_vk_physical_device_properties properties;
	VkPhysicalDevice devices[MOST_DEVICES];
	VkApplicationInfo application;
	VkInstanceCreateInfo info;
	VkInstance instance = NULL;
	uint32_t devices_count = 0, i;
	size_t at;
	VkResult result;

	/* the loader, as the graphics device takes it */
	if (!library)
		return none("the host has no Vulkan loader a 32-bit program can load");
	*(void **)&create = dlsym(library, "vkCreateInstance");
	*(void **)&list = dlsym(library, "vkEnumeratePhysicalDevices");
	*(void **)&properties_of = dlsym(library, "vkGetPhysicalDeviceProperties");
	if (!create || !list || !properties_of)
		return none("the Vulkan loader lacks a call the game needs");

	/* an instance, which needs a driver */
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = VK_API_VERSION_1_0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	info.pApplicationInfo = &application;
	result = create(&info, NULL, &instance);
	if (result != VK_SUCCESS)
		return none_started(result);

	/* its devices. With more than MOST_DEVICES the second call has a warning, a
	   number above 0, and the first of them: no error, in the graphics device too */
	if (list(instance, &devices_count, NULL) != VK_SUCCESS || devices_count == 0)
		return none("the Vulkan drivers a 32-bit program can load give no device");
	if (devices_count > MOST_DEVICES)
		devices_count = MOST_DEVICES;
	if (list(instance, &devices_count, devices) < 0 || devices_count == 0)
		return none("the Vulkan devices could not be listed");

	/* a line for each; a tab or a line's end within a name would break it */
	for (i = 0; i < devices_count; i++)
	{
		memset(&properties, 0, sizeof(properties));
		properties_of(devices[i], &properties);
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		for (at = 0; properties.deviceName[at]; at++)
			if ((unsigned char)properties.deviceName[at] < ' ')
				properties.deviceName[at] = ' ';
		printf("device\t%lu\t%lu\t%s\n", (unsigned long)i, (unsigned long)properties.deviceType, properties.deviceName);
	}
	/* the instance goes with the program: a driver that faults as it is taken
	   down would spoil the exit status of a list that is right */
	return 0;
}
