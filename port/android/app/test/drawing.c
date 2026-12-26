/* Test the drawing requirements with a simulated Vulkan device.
   Start at the required limits. The device accepts D32FS8 but rejects D24S8. */
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#define __ANDROID__ 1
#include "../../../graphics/vulkan_api.h"

static VkPhysicalDevice port_vk_physical;
static void *port_vulkan_library;
static int port_vk_instance_11 = 1, port_vk_queue_computes;
static port_vk_physical_device_properties card;
static VkFlags memory;
static const char *failure;

static int port_vulkan_fail(const char *what)
{
	failure = what;
	return 0;
}

static void vkGetPhysicalDeviceProperties(VkPhysicalDevice gpu, port_vk_physical_device_properties *p)
{
	*p = card;
}

static void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice gpu, VkPhysicalDeviceMemoryProperties *p)
{
	p->memoryTypeCount = 1;
	p->memoryTypes[0].propertyFlags = memory;
}

static void vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice gpu, uint32_t format, VkFormatProperties *p)
{
	p->bufferFeatures = VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT;
	p->optimalTilingFeatures = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
		VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT;
}

static VkResult vkCreateImage(VkDevice device, const VkImageCreateInfo *info, const void *allocator, VkImage *out)
{
	assert(info->format != VK_FORMAT_D24_UNORM_S8_UINT);
	return VK_SUCCESS;
}

#include "../../host/drawing.h"

/* drawing.h looks up this function by name. The test exports it with -rdynamic. */
VkResult vkGetPhysicalDeviceImageFormatProperties(VkPhysicalDevice gpu, uint32_t format, uint32_t type,
	uint32_t tiling, VkFlags usage, VkFlags flags, struct image_limits *limits)
{
	if (format == VK_FORMAT_D24_UNORM_S8_UINT)
		return VK_ERROR_FORMAT_NOT_SUPPORTED;
	*limits = (struct image_limits){{2048, 2048, 1}, 1, 1, 1, 0};
	return VK_SUCCESS;
}

int main(void)
{
#define MINIMUM(field, op, value) card.rest.limits.field = value;
	PORT_DRAW_LIMITS(MINIMUM)
#undef MINIMUM
	assert(!android_drawing() && strstr(failure, "coherent"));
	memory = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	assert(android_drawing() && ordered_attachments(1) == -1);
	VkImageCreateInfo info = {.format = VK_FORMAT_D24_UNORM_S8_UINT, .usage = PORT_DEPTH_USAGE,
		.extent = {640, 480, 1}, .mipLevels = 1, .arrayLayers = 1};
	assert(port_vk_create_image(NULL, &info, NULL, NULL) == VK_ERROR_FORMAT_NOT_SUPPORTED);
	info.format = VK_FORMAT_D32_SFLOAT_S8_UINT;
	assert(port_vk_create_image(NULL, &info, NULL, NULL) == VK_SUCCESS);
	info.extent.width = 4096;
	assert(port_vk_create_image(NULL, &info, NULL, NULL) == VK_ERROR_FORMAT_NOT_SUPPORTED);

	/* Lower two limits. The viewport check comes first when both fail. */
	card.rest.limits.maxPerStageDescriptorInputAttachments = 1;
	assert(!android_drawing() && strstr(failure, "InputAttachments"));
	card.rest.limits.maxViewportDimensions[1] = 2048;
	assert(!android_drawing() && strstr(failure, "Viewport"));
	puts("PASS Vulkan limits, coherent memory, input attachments, D24 refusal, D32 and oversized images");
}
