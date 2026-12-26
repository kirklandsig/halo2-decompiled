/* port/window/host/vulkan_devices.c: a small program of demo.py's that
   lists the graphics devices the host's Vulkan loader gives a 32-bit
   program, so a player hears before the build what will draw the game
   (docs/demo.md, "Which graphics card draws").

   The game is a 32-bit x86 program: it gets its Vulkan drivers in their
   32-bit form, which many 64-bit desktops lack for their graphics card,
   and then a software driver, or none, is what is left. Only a program of
   the same kind can ask, so demo.py builds this one with the port's clang
   command for the 32-bit Linux host and runs it in the run's own
   environment. It loads the loader's library as the graphics device does
   (port/graphics/graphics_vulkan.c), makes an instance, and prints a line
   for each device in the loader's order: "device", its place, its type's
   number (the specification's: 1 a card in the processor's package, 2 a
   card of its own, 3 a virtual machine's, 4 the processor, 0 another
   kind) and its name, with tabs between them. Without a device it prints
   one line, "none" and why. It draws nothing, opens no window and makes
   no device. The link leaves it out of the game (a folder of its own).

   usage: vulkan_devices [the loader's library] */

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "../../graphics/vulkan_api.h"

#define MOST_DEVICES 16         /* the most the graphics device looks at */

static int none(const char *why)
{
	printf("none\t%s\n", why);
	return 0;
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
	char text[160];
	VkResult result;

	if (!library)
		return none("the host has no Vulkan loader a 32-bit program can load");
	*(void **)&create = dlsym(library, "vkCreateInstance");
	*(void **)&list = dlsym(library, "vkEnumeratePhysicalDevices");
	*(void **)&properties_of = dlsym(library, "vkGetPhysicalDeviceProperties");
	if (!create || !list || !properties_of)
		return none("the Vulkan loader lacks a call the game needs");
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = VK_API_VERSION_1_0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	info.pApplicationInfo = &application;
	result = create(&info, NULL, &instance);
	if (result != VK_SUCCESS)
	{
		snprintf(text, sizeof(text), "the Vulkan loader found no driver a 32-bit program can load (its error %ld)",
			(long)result);
		return none(text);
	}
	if (list(instance, &devices_count, NULL) != VK_SUCCESS || devices_count == 0)
		return none("the Vulkan drivers a 32-bit program can load give no device");
	if (devices_count > MOST_DEVICES)
		devices_count = MOST_DEVICES;
	/* a list cut short is not an error, as in the graphics device */
	if (list(instance, &devices_count, devices) < 0 || devices_count == 0)
		return none("the Vulkan devices could not be listed");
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
	/* the instance is left to the program's end: a driver's own fault in
	   taking it down would lose nothing but this list's exit status */
	return 0;
}
