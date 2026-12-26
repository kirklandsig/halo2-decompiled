/* Check whether a Vulkan device meets the phone report's drawing requirements.
   Ask about all uses of an image together. A driver can support each
   use separately and reject the combination. */
#include "requirements.h"

struct image_limits
{
	VkExtent3D extent;
	uint32_t levels, layers, samples;
	VkDeviceSize bytes;
};

static VkResult (*image_properties)(VkPhysicalDevice, uint32_t, uint32_t, uint32_t,
	VkFlags, VkFlags, struct image_limits *);
static port_vk_limits_start draw_limits;

static int image_fits(uint32_t format, VkFlags usage, unsigned width, unsigned height, unsigned levels, unsigned layers)
{
	struct image_limits limits;
	return image_properties(port_vk_physical, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
		usage, 0, &limits) == VK_SUCCESS && width <= limits.extent.width && height <= limits.extent.height &&
		levels <= limits.levels && layers <= limits.layers && (limits.samples & VK_SAMPLE_COUNT_1_BIT);
}

/* Check reads in raster order. Return -1 if colour reads are unavailable,
   0 for colour alone, or 1 if depth reads are also requested and supported. */
static int ordered_attachments(int depth)
{
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT order = {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT
	};
	struct features2
	{
		uint32_t type;
		void *next;
		port_vk_physical_device_features features;
	} query = {.type = 1000059000, .next = &order}; /* VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 */
	void (*get)(VkPhysicalDevice, struct features2 *) = dlsym(port_vulkan_library, "vkGetPhysicalDeviceFeatures2");
	if (!get || !port_vk_instance_11)
		return -1;
	get(port_vk_physical, &query);
	if (!order.rasterizationOrderColorAttachmentAccess ||
		!image_fits(VK_FORMAT_B8G8R8A8_UNORM, PORT_COLOUR_USAGE | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT,
			2048, 2048, 1, 1))
		return -1;
	return depth && order.rasterizationOrderDepthAttachmentAccess;
}

static int android_drawing(void)
{
	port_vk_physical_device_properties properties;
	vkGetPhysicalDeviceProperties(port_vk_physical, &properties);
	draw_limits = properties.rest.limits;
#define REQUIRE(field, op, value) \
	if (!(draw_limits.field op value)) \
		return port_vulkan_fail(#field " needs " #op " " #value);
	PORT_DRAW_LIMITS(REQUIRE)
#undef REQUIRE

	/* Drawing can continue without the compute path. */
	if (draw_limits.maxComputeWorkGroupInvocations < 64 || draw_limits.maxComputeWorkGroupSize[0] < 64 ||
		draw_limits.maxPushConstantsSize < 12)
		port_vk_queue_computes = 0;

	VkPhysicalDeviceMemoryProperties memory;
	vkGetPhysicalDeviceMemoryProperties(port_vk_physical, &memory);
	VkFlags mapped = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	int coherent = 0;
	for (unsigned i = 0; i < memory.memoryTypeCount; i++)
		coherent |= (memory.memoryTypes[i].propertyFlags & mapped) == mapped;
	if (!coherent)
		return port_vulkan_fail("no host-visible coherent memory");

	image_properties = dlsym(port_vulkan_library, "vkGetPhysicalDeviceImageFormatProperties");
	VkFormatProperties format;
	VkFlags required = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
		VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT;
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_B8G8R8A8_UNORM, &format);
	if (!image_properties || (format.optimalTilingFeatures & required) != required ||
		!image_fits(VK_FORMAT_B8G8R8A8_UNORM, PORT_COLOUR_USAGE, 2048, 2048, 1, 1))
		return port_vulkan_fail("no sampled, blendable BGRA target with transfers");
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_R32G32B32A32_SFLOAT, &format);
	if (!(format.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) ||
		!image_fits(VK_FORMAT_R32G32B32A32_SFLOAT, PORT_TEXTURE_USAGE, 1, 1, 1, 1))
		return port_vulkan_fail("no four-float vertex or texture format");
	return 1;
}

/* Check each map's image sizes, mip levels and array layers before creation.
   Return VK_ERROR_FORMAT_NOT_SUPPORTED if they exceed the device limits. */
static VkResult port_vk_create_image(VkDevice device, const VkImageCreateInfo *info, const void *allocator,
	VkImage *out)
{
	if ((info->usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) &&
		(info->extent.width > draw_limits.maxFramebufferWidth ||
		 info->extent.height > draw_limits.maxFramebufferHeight))
		return VK_ERROR_FORMAT_NOT_SUPPORTED;
	if (!image_fits(info->format, info->usage, info->extent.width, info->extent.height,
		info->mipLevels, info->arrayLayers))
		return VK_ERROR_FORMAT_NOT_SUPPORTED;
	return vkCreateImage(device, info, allocator, out);
}
