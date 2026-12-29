/* Collect Vulkan device limits and formats for the shared report.
   The launcher asks the driver directly so it can report a failed start
   even after the game process exits. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include "../host/requirements.h"

struct report
{
	char *text;
	size_t left;
};

/* Append to the report. Stop writing if a fragment fails or does not fit. */
static void line(struct report *out, const char *format, ...)
{
	va_list args;
	va_start(args, format);
	int n = vsnprintf(out->text, out->left, format, args);
	va_end(args);
	if (n > 0 && (size_t)n < out->left)
	{
		out->text += n;
		out->left -= n;
	}
	else
		out->left = 0;
}

/* List instance extensions when gpu is NULL. For a device, also query
   the driver and attachment features its Vulkan version and extensions expose. */
static void extensions(struct report *out, VkPhysicalDevice gpu, uint32_t version)
{
	VkExtensionProperties list[512];
	uint32_t n = sizeof(list) / sizeof(list[0]);
	VkResult result = gpu ? vkEnumerateDeviceExtensionProperties(gpu, NULL, &n, list) :
		vkEnumerateInstanceExtensionProperties(NULL, &n, list);
	if (result < 0)
		return;
	int driver = version >= VK_API_VERSION_1_2, ordered = 0;
	for (unsigned i = 0; i < n; i++)
	{
		const char *name = list[i].extensionName;
		line(out, "%s ", name);
		driver |= !strcmp(name, VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME);
		ordered |= !strcmp(name, VK_EXT_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_EXTENSION_NAME);
	}
	line(out, "\n");
	if (!gpu || version < VK_API_VERSION_1_1)
		return;
	if (driver)
	{
		VkPhysicalDeviceDriverProperties id = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
		VkPhysicalDeviceProperties2 p = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &id};
		vkGetPhysicalDeviceProperties2(gpu, &p);
		line(out, "Driver %s %s\n", id.driverName, id.driverInfo);
	}
	if (ordered)
	{
		VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT order = {
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT};
		VkPhysicalDeviceFeatures2 f = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &order};
		vkGetPhysicalDeviceFeatures2(gpu, &f);
		line(out, "Ordered input attachments: color=%u depth=%u\n",
			order.rasterizationOrderColorAttachmentAccess, order.rasterizationOrderDepthAttachmentAccess);
	}
}

static void format(struct report *out, VkPhysicalDevice gpu, const char *name, VkFormat kind, VkFlags usage)
{
	VkFormatProperties bits;
	VkImageFormatProperties image;
	vkGetPhysicalDeviceFormatProperties(gpu, kind, &bits);
	line(out, "%s optimal=%x buffer=%x usage=%x ", name, bits.optimalTilingFeatures, bits.bufferFeatures, usage);
	if (vkGetPhysicalDeviceImageFormatProperties(gpu, kind, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
		usage, 0, &image) != VK_SUCCESS)
		line(out, "unsupported\n");
	else
		line(out, "%ux%u layers=%u levels=%u\n", image.maxExtent.width, image.maxExtent.height,
			image.maxArrayLayers, image.maxMipLevels);
}

static void describe(struct report *out, VkPhysicalDevice gpu)
{
	VkPhysicalDeviceProperties properties;
	VkPhysicalDeviceFeatures features;
	VkPhysicalDeviceMemoryProperties memory;
	vkGetPhysicalDeviceProperties(gpu, &properties);
	vkGetPhysicalDeviceFeatures(gpu, &features);
	vkGetPhysicalDeviceMemoryProperties(gpu, &memory);

	line(out, "%s %04x:%04x driver=%x Vulkan %u.%u.%u\n",
		properties.deviceName, properties.vendorID, properties.deviceID, properties.driverVersion,
		VK_VERSION_MAJOR(properties.apiVersion), VK_VERSION_MINOR(properties.apiVersion),
		VK_VERSION_PATCH(properties.apiVersion));
	line(out, "robustBufferAccess=%u shaderInt64=%u occlusionQueryPrecise=%u\n",
		features.robustBufferAccess, features.shaderInt64, features.occlusionQueryPrecise);

	VkPhysicalDeviceLimits limits = properties.limits;
#define SHOW(field, op, value) \
	line(out, #field " %.12g " #op " " #value "%s\n", (double)limits.field, \
		limits.field op value ? "" : " MISSING");
	PORT_DRAW_LIMITS(SHOW)
#undef SHOW
	line(out, "maxImageArrayLayers=%u compute X=%u groups=%u invocations=%u push=%u\n",
		limits.maxImageArrayLayers, limits.maxComputeWorkGroupSize[0], limits.maxComputeWorkGroupCount[0],
		limits.maxComputeWorkGroupInvocations, limits.maxPushConstantsSize);

	VkQueueFamilyProperties queues[16];
	uint32_t n = sizeof(queues) / sizeof(queues[0]);
	vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, queues);
	for (unsigned i = 0; i < n; i++)
		line(out, "queue %u flags=%x count=%u\n", i, queues[i].queueFlags, queues[i].queueCount);
	line(out, "Memory flags (hex) 1=local 2=visible 4=coherent 8=cached 10=lazy 20=protected\n");
	for (unsigned i = 0; i < memory.memoryTypeCount; i++)
	{
		VkMemoryType type = memory.memoryTypes[i];
		line(out, "memory %u flags=%x heap=%u bytes=%llu\n", i, type.propertyFlags, type.heapIndex,
			(unsigned long long)memory.memoryHeaps[type.heapIndex].size);
	}
	line(out, "Drawing needs coherent host memory, sampled blendable BGRA and float4 vertices and textures.\n"
		"Presentation needs VK_KHR_swapchain, a BGRA8 blit to RGBA8 or BGRA8 and host-visible memory.\n");

	/* Check each target both with and without input attachment reads. */
	for (int input = 0; input <= 1; input++)
	{
		VkFlags extra = input ? VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT : 0;
		format(out, gpu, "BGRA8", VK_FORMAT_B8G8R8A8_UNORM, PORT_COLOUR_USAGE | extra);
		format(out, gpu, "D24S8", VK_FORMAT_D24_UNORM_S8_UINT, PORT_DEPTH_USAGE | extra);
		format(out, gpu, "D32FS8", VK_FORMAT_D32_SFLOAT_S8_UINT, PORT_DEPTH_USAGE | extra);
	}
	format(out, gpu, "RGBA8", VK_FORMAT_R8G8B8A8_UNORM, PORT_TEXTURE_USAGE);
	format(out, gpu, "float4", VK_FORMAT_R32G32B32A32_SFLOAT, PORT_TEXTURE_USAGE);
	format(out, gpu, "int4", VK_FORMAT_R32G32B32A32_SINT, PORT_TEXTURE_USAGE);
	format(out, gpu, "float", VK_FORMAT_R32_SFLOAT, PORT_TEXTURE_USAGE);

	extensions(out, gpu, properties.apiVersion);
}

/* Write the page size and Vulkan capabilities into text as lines for the report.
   List up to 16 devices, 16 queue families per device and 512 extensions
   per extension list. If Vulkan cannot start or no device is available,
   write a line saying so.
   The text ends with a zero byte. If it needs more than size bytes,
   the report stops where the room ends. */
void driver_report(char *text, size_t size)
{
	struct report out = {text, size};
	line(&out, "Page size %ld\n", sysconf(_SC_PAGESIZE));
	extensions(&out, NULL, 0);
	VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_1};
	VkInstanceCreateInfo info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
	VkInstance instance;
	VkResult result = vkCreateInstance(&info, NULL, &instance);
	if (result != VK_SUCCESS)
	{
		line(&out, "vkCreateInstance failed (%d)\n", result);
		return;
	}
	VkPhysicalDevice devices[16];
	uint32_t n = sizeof(devices) / sizeof(devices[0]);
	if (vkEnumeratePhysicalDevices(instance, &n, devices) < 0 || !n)
		line(&out, "No Vulkan device\n");
	else
		for (unsigned i = 0; i < n; i++)
			describe(&out, devices[i]);
	vkDestroyInstance(instance, NULL);
}
