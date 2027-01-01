/* port/graphics/host/layer_start.c: what the graphics tests need beside the
   device where they are built for 64 bits (card_tests.py's run_layer_test).
   There they can run under the Vulkan loader's checking layer,
   which reports violations it detects.

   The tests stub out the runtime's fault stack and interrupt calls.

   With PORT_LAYER_WRONG set and a device available, the program asks
   for a device with a structure that is all zero, its type too, and ends.
   The runner skips validation if it sees no message from the layer. */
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

/* exit status when the test cannot reach the deliberately invalid call */
#define LAYER_NO_CARD 3

/* the wrong call, before main */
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
	/* Keep any layer message on stdout visible even if the call fails. */
	setvbuf(stdout, NULL, _IOLBF, 0);
	loader = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
	if (loader == NULL)
		exit(LAYER_NO_CARD);
	*(void **)&make = dlsym(loader, "vkCreateInstance");
	*(void **)&list = dlsym(loader, "vkEnumeratePhysicalDevices");
	*(void **)&open = dlsym(loader, "vkCreateDevice");
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	if (make == NULL || list == NULL || open == NULL || make(&info, NULL, &instance) != VK_SUCCESS ||
		list(instance, &count, &physical) < 0 || count == 0)
		exit(LAYER_NO_CARD);
	memset(&wrong, 0, sizeof(wrong));
	open(physical, &wrong, NULL, &device);
	exit(0);
}
