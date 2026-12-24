/* port/graphics/host/layer_start.c: what the 64-bit test programs need
   beside the device (test.py's run_layer_test). The tests are the ones of
   this folder; built for 64 bits they can run under the graphics loader's
   checking layer, which comes for 64-bit programs alone, and which reads
   every call the backend makes and reports what the interface's rules
   forbid. No part of the port.

   Two of the runtime's calls are written for the port's 32-bit programs
   alone; here they do nothing.

   With PORT_LAYER_WRONG set the program makes one call wrong on purpose
   (a device asked for with a structure of no kind) and ends: a layer that
   is there says so, and one that is not, or not listened to, says
   nothing. */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../vulkan_api.h"
#include "../../runtime/host_faults.h"

int PORT_HOST_CALL port_host_fault_stack(void)
{
	return 0;
}

void PORT_HOST_CALL port_host_interrupt(void)
{
}

__attribute__((constructor)) static void layer_wrong(void)
{
	PORT_VKAPI VkResult (*make)(VkInstanceCreateInfo const *, void const *, VkInstance *);
	PORT_VKAPI VkResult (*list)(VkInstance, uint32_t *, VkPhysicalDevice *);
	PORT_VKAPI VkResult (*open)(VkPhysicalDevice, VkDeviceCreateInfo const *, void const *, VkDevice *);
	VkInstanceCreateInfo info;
	VkDeviceCreateInfo wrong;
	VkInstance instance = NULL;
	VkPhysicalDevice physical = NULL;
	VkDevice device = NULL;
	uint32_t count = 1;
	void *loader;
	if (getenv("PORT_LAYER_WRONG") == NULL)
		return;
	/* (the layer writes to the standard output) */
	setvbuf(stdout, NULL, _IOLBF, 0);
	loader = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
	if (loader == NULL)
		exit(3);
	*(void **)&make = dlsym(loader, "vkCreateInstance");
	*(void **)&list = dlsym(loader, "vkEnumeratePhysicalDevices");
	*(void **)&open = dlsym(loader, "vkCreateDevice");
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	if (make == NULL || list == NULL || open == NULL || make(&info, NULL, &instance) != VK_SUCCESS ||
		list(instance, &count, &physical) < 0 || count == 0)
		exit(3);
	memset(&wrong, 0, sizeof(wrong));
	open(physical, &wrong, NULL, &device);
	exit(0);
}
