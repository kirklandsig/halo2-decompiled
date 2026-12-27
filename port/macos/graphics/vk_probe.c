/* port/macos/graphics/vk_probe.c: prints what a Vulkan library's first device
   has of the things that graphics_vulkan.c needs (build.py asks MoltenVK). No
   surface, no window.
     vk_probe LIBRARY [portability]
   portability: a loader in the place of MoltenVK itself is asked for its
   portability drivers too, which it otherwise keeps back. */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

/* VK_KHR_portability_subset's features, whose record and number the usual
   headers leave out: its members in the specification's order */
#define SUBSET_FEATURES 1000163000
typedef struct
{
	int sType;
	void *pNext;
	VkBool32 constantAlphaColorBlendFactors, events, imageViewFormatReinterpretation, imageViewFormatSwizzle,
		imageView2DOn3DImage, multisampleArrayImage, mutableComparisonSamplers, pointPolygons, samplerMipLodBias,
		separateStencilMaskRef, shaderSampleRateInterpolationFunctions, tessellationIsolines, tessellationPointMode,
		triangleFans, vertexAttributeAccessBeyondStride;
} PortSubset;

typedef struct
{
	PFN_vkCreateInstance vkCreateInstance;
	PFN_vkEnumerateInstanceVersion vkEnumerateInstanceVersion;
	PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices;
	PFN_vkGetPhysicalDeviceProperties2 vkGetPhysicalDeviceProperties2;
	PFN_vkGetPhysicalDeviceFeatures2 vkGetPhysicalDeviceFeatures2;
	PFN_vkEnumerateDeviceExtensionProperties vkEnumerateDeviceExtensionProperties;
	PFN_vkGetPhysicalDeviceFormatProperties vkGetPhysicalDeviceFormatProperties;
	PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties;
	PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties;
} Vulkan;

/* Look up the probe's Vulkan calls in the library named on the command line. */
static void load_vulkan_calls(void *lib, Vulkan *vk)
{
#define LOAD(name) vk->name = (PFN_##name)dlsym(lib, #name)
	LOAD(vkCreateInstance);
	LOAD(vkEnumerateInstanceVersion);
	LOAD(vkEnumeratePhysicalDevices);
	LOAD(vkGetPhysicalDeviceProperties2);
	LOAD(vkGetPhysicalDeviceFeatures2);
	LOAD(vkEnumerateDeviceExtensionProperties);
	LOAD(vkGetPhysicalDeviceFormatProperties);
	LOAD(vkGetPhysicalDeviceQueueFamilyProperties);
	LOAD(vkGetPhysicalDeviceMemoryProperties);
#undef LOAD
}

/* Request a Vulkan 1.1 instance with properties2 and report the library's version and result. */
static VkResult create_instance(const Vulkan *vk, int portability, VkInstance *instance)
{
	uint32_t version = 0;
	vk->vkEnumerateInstanceVersion(&version);
	const char *want[] = { "VK_KHR_portability_enumeration", "VK_KHR_get_physical_device_properties2" };
	VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "probe", 0, 0, 0, VK_API_VERSION_1_1 };
	VkInstanceCreateInfo info = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
	info.pApplicationInfo = &app;
	info.enabledExtensionCount = portability ? 2 : 1;
	info.ppEnabledExtensionNames = portability ? want : want + 1;
	info.flags = portability ? VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR : 0;
	VkResult made = vk->vkCreateInstance(&info, 0, instance);
	printf("instance version %u.%u; vkCreateInstance as main asks%s: %d\n", VK_API_VERSION_MAJOR(version),
		VK_API_VERSION_MINOR(version), portability ? ", plus portability enumeration" : "", made);
	return made;
}

/* Store the first physical device in *device and return 1. If there is none, print a message and return 0. */
static int find_first_device(const Vulkan *vk, VkInstance instance, VkPhysicalDevice *device)
{
	uint32_t count = 8;
	VkPhysicalDevice devices[8];
	vk->vkEnumeratePhysicalDevices(instance, &count, devices);
	if (!count)
	{
		printf("no device\n");
		return 0;
	}
	*device = devices[0];
	return 1;
}

/* Print the selected flags from VK_KHR_portability_subset in report order. */
static void print_portability_features(const PortSubset *subset)
{
#define PRINT(n) printf("portability subset " #n " %u\n", subset->n)
	PRINT(constantAlphaColorBlendFactors);
	PRINT(events);
	PRINT(imageViewFormatReinterpretation);
	PRINT(imageViewFormatSwizzle);
	PRINT(separateStencilMaskRef);
	PRINT(shaderSampleRateInterpolationFunctions);
	PRINT(mutableComparisonSamplers);
	PRINT(pointPolygons);
	PRINT(samplerMipLodBias);
	PRINT(triangleFans);
	PRINT(vertexAttributeAccessBeyondStride);
#undef PRINT
}

/* Query the device and its two feature extensions and print the features and limits. */
static void print_features_and_limits(const Vulkan *vk, VkPhysicalDevice device)
{
	VkPhysicalDeviceSubgroupProperties sub = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES };
	VkPhysicalDeviceProperties2 p = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &sub };
	vk->vkGetPhysicalDeviceProperties2(device, &p);
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT order = {
		VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT };
	VkPhysicalDeviceFeatures2 f = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &order };
	PortSubset subset = { SUBSET_FEATURES };
	order.pNext = &subset;
	vk->vkGetPhysicalDeviceFeatures2(device, &f);

	print_portability_features(&subset);
	printf("independentBlend %u depthClamp %u\n", f.features.independentBlend, f.features.depthClamp);
	const VkPhysicalDeviceLimits *limits = &p.properties.limits;
	printf("device %s, api %u.%u\n", p.properties.deviceName, VK_API_VERSION_MAJOR(p.properties.apiVersion),
		VK_API_VERSION_MINOR(p.properties.apiVersion));
	printf("occlusionQueryPrecise %u  shaderInt64 %u\n", f.features.occlusionQueryPrecise, f.features.shaderInt64);
	printf("rasterizationOrder colour %u depth %u (features)\n", order.rasterizationOrderColorAttachmentAccess,
		order.rasterizationOrderDepthAttachmentAccess);
	printf("maxVertexOutputComponents %u  maxFragmentInputComponents %u (backend wants 96)\n",
		limits->maxVertexOutputComponents, limits->maxFragmentInputComponents);
	printf("maxImageDimension2D %u  layers %u  subPixelPrecisionBits %u (wants 8)\n", limits->maxImageDimension2D,
		limits->maxImageArrayLayers, limits->subPixelPrecisionBits);
	printf("nonCoherentAtomSize %llu  storage buffer range %u\n", (unsigned long long)limits->nonCoherentAtomSize,
		limits->maxStorageBufferRange);
	printf("subgroup size %u stages 0x%x operations 0x%x\n", sub.subgroupSize, sub.supportedStages,
		sub.supportedOperations);
}

/* Report whether the device lists the rasterization order and portability subset extensions. */
static void print_extensions(const Vulkan *vk, VkPhysicalDevice device)
{
	uint32_t n = 0;
	vk->vkEnumerateDeviceExtensionProperties(device, 0, &n, 0);
	VkExtensionProperties *extensions = calloc(n, sizeof(*extensions));
	vk->vkEnumerateDeviceExtensionProperties(device, 0, &n, extensions);
	int has_order = 0, has_subset = 0;
	for (uint32_t i = 0; i < n; i++)
	{
		has_order |= !strcmp(extensions[i].extensionName, "VK_EXT_rasterization_order_attachment_access");
		has_subset |= !strcmp(extensions[i].extensionName, "VK_KHR_portability_subset");
	}
	printf("%u device extensions; VK_EXT_rasterization_order_attachment_access %d; VK_KHR_portability_subset %d\n", n,
		has_order, has_subset);
}

/* Print the operations supported with optimal tiling for each texture and frame buffer format. */
static void print_formats(const Vulkan *vk, VkPhysicalDevice device)
{
	const struct { const char *name; VkFormat format; } formats[] = {
		{ "D24_UNORM_S8_UINT", VK_FORMAT_D24_UNORM_S8_UINT }, { "D32_SFLOAT_S8_UINT", VK_FORMAT_D32_SFLOAT_S8_UINT },
		{ "B8G8R8A8_UNORM", VK_FORMAT_B8G8R8A8_UNORM }, { "R8G8B8A8_UNORM", VK_FORMAT_R8G8B8A8_UNORM },
		{ "R32G32B32A32_SFLOAT", VK_FORMAT_R32G32B32A32_SFLOAT }, { "R32G32B32A32_SINT", VK_FORMAT_R32G32B32A32_SINT },
		{ "R32_SFLOAT", VK_FORMAT_R32_SFLOAT } };
	for (uint32_t i = 0; i < sizeof(formats) / sizeof(formats[0]); i++)
	{
		VkFormatProperties fp;
		vk->vkGetPhysicalDeviceFormatProperties(device, formats[i].format, &fp);
		VkFormatFeatureFlags flags = fp.optimalTilingFeatures;
		printf("format %-22s sampled %d colour %d blend %d depth %d transfer src/dst %d/%d\n", formats[i].name,
			!!(flags & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT), !!(flags & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT),
			!!(flags & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT), !!(flags & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT),
			!!(flags & VK_FORMAT_FEATURE_TRANSFER_SRC_BIT), !!(flags & VK_FORMAT_FEATURE_TRANSFER_DST_BIT));
	}
}

/* Count queue families and report graphics and compute support in the first one. */
static void print_queue_families(const Vulkan *vk, VkPhysicalDevice device)
{
	VkQueueFamilyProperties families[16];
	uint32_t n = 16;
	vk->vkGetPhysicalDeviceQueueFamilyProperties(device, &n, families);
	printf("queue families %u; family 0 graphics %d compute %d\n", n, !!(families[0].queueFlags & VK_QUEUE_GRAPHICS_BIT),
		!!(families[0].queueFlags & VK_QUEUE_COMPUTE_BIT));
}

/* Print the property flags of each memory type. */
static void print_memory_types(const Vulkan *vk, VkPhysicalDevice device)
{
	VkPhysicalDeviceMemoryProperties memory;
	vk->vkGetPhysicalDeviceMemoryProperties(device, &memory);
	for (uint32_t i = 0; i < memory.memoryTypeCount; i++)
		printf("memory type %u: flags 0x%x\n", i, memory.memoryTypes[i].propertyFlags);
}

/* Report the first Vulkan device's capabilities without opening a window. */
int main(int argc, char **argv)
{
	void *lib = dlopen(argv[1], RTLD_NOW);
	int portability = argc > 2;
	if (!lib)
	{
		printf("no library %s\n", argv[1]);
		return 1;
	}

	Vulkan vk;
	load_vulkan_calls(lib, &vk);
	VkInstance instance;
	if (create_instance(&vk, portability, &instance) != VK_SUCCESS)
		return 0;
	VkPhysicalDevice device;
	if (!find_first_device(&vk, instance, &device))
		return 0;

	print_features_and_limits(&vk, device);
	print_extensions(&vk, device);
	print_formats(&vk, device);
	print_queue_families(&vk, device);
	print_memory_types(&vk, device);
	return 0;
}
