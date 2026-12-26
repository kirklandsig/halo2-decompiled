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

int main(int argc, char **argv)
{
	void *lib = dlopen(argv[1], RTLD_NOW);
	int portability = argc > 2;
	if (!lib)
	{
		printf("no library %s\n", argv[1]);
		return 1;
	}
#define F(n) PFN_##n n = (PFN_##n)dlsym(lib, #n)
	F(vkCreateInstance);
	F(vkEnumerateInstanceVersion);
	F(vkEnumeratePhysicalDevices);
	F(vkGetPhysicalDeviceProperties2);
	F(vkGetPhysicalDeviceFeatures2);
	F(vkEnumerateDeviceExtensionProperties);
	F(vkGetPhysicalDeviceFormatProperties);
	F(vkGetPhysicalDeviceQueueFamilyProperties);
	F(vkGetPhysicalDeviceMemoryProperties);

	/* a Vulkan 1.1 instance with the properties2 extension */
	uint32_t version = 0, count = 8, i;
	vkEnumerateInstanceVersion(&version);
	const char *want[] = { "VK_KHR_portability_enumeration", "VK_KHR_get_physical_device_properties2" };
	VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "probe", 0, 0, 0, VK_API_VERSION_1_1 };
	VkInstanceCreateInfo info = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
	info.pApplicationInfo = &app;
	info.enabledExtensionCount = portability ? 2 : 1;
	info.ppEnabledExtensionNames = portability ? want : want + 1;
	info.flags = portability ? VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR : 0;
	VkInstance instance;
	VkResult made = vkCreateInstance(&info, 0, &instance);
	printf("instance version %u.%u; vkCreateInstance as main asks%s: %d\n", VK_API_VERSION_MAJOR(version),
		VK_API_VERSION_MINOR(version), portability ? ", plus portability enumeration" : "", made);
	if (made)
		return 0;

	/* the first device: its properties, and its features with those of two extensions */
	VkPhysicalDevice devices[8];
	vkEnumeratePhysicalDevices(instance, &count, devices);
	if (!count)
	{
		printf("no device\n");
		return 0;
	}
	VkPhysicalDevice d = devices[0];
	VkPhysicalDeviceSubgroupProperties sub = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES };
	VkPhysicalDeviceProperties2 p = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &sub };
	vkGetPhysicalDeviceProperties2(d, &p);
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT order = {
		VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT };
	VkPhysicalDeviceFeatures2 f = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &order };
	PortSubset ps = { SUBSET_FEATURES };
	order.pNext = &ps;
	vkGetPhysicalDeviceFeatures2(d, &f);
#define P(n) printf("portability subset " #n " %u\n", ps.n)
	P(constantAlphaColorBlendFactors);
	P(events);
	P(imageViewFormatReinterpretation);
	P(imageViewFormatSwizzle);
	P(separateStencilMaskRef);
	P(shaderSampleRateInterpolationFunctions);
	P(mutableComparisonSamplers);
	P(pointPolygons);
	P(samplerMipLodBias);
	P(triangleFans);
	P(vertexAttributeAccessBeyondStride);
	printf("independentBlend %u depthClamp %u\n", f.features.independentBlend, f.features.depthClamp);
	VkPhysicalDeviceLimits *l = &p.properties.limits;
	printf("device %s, api %u.%u\n", p.properties.deviceName, VK_API_VERSION_MAJOR(p.properties.apiVersion),
		VK_API_VERSION_MINOR(p.properties.apiVersion));
	printf("occlusionQueryPrecise %u  shaderInt64 %u\n", f.features.occlusionQueryPrecise, f.features.shaderInt64);
	printf("rasterizationOrder colour %u depth %u (features)\n", order.rasterizationOrderColorAttachmentAccess,
		order.rasterizationOrderDepthAttachmentAccess);
	printf("maxVertexOutputComponents %u  maxFragmentInputComponents %u (backend wants 96)\n", l->maxVertexOutputComponents,
		l->maxFragmentInputComponents);
	printf("maxImageDimension2D %u  layers %u  subPixelPrecisionBits %u (wants 8)\n", l->maxImageDimension2D,
		l->maxImageArrayLayers, l->subPixelPrecisionBits);
	printf("nonCoherentAtomSize %llu  storage buffer range %u\n", (unsigned long long)l->nonCoherentAtomSize,
		l->maxStorageBufferRange);
	printf("subgroup size %u stages 0x%x operations 0x%x\n", sub.subgroupSize, sub.supportedStages, sub.supportedOperations);

	/* its extensions: how many, and whether the two are among them */
	uint32_t n = 0;
	vkEnumerateDeviceExtensionProperties(d, 0, &n, 0);
	VkExtensionProperties *e = calloc(n, sizeof(*e));
	vkEnumerateDeviceExtensionProperties(d, 0, &n, e);
	int has_order = 0, has_subset = 0;
	for (i = 0; i < n; i++)
	{
		has_order |= !strcmp(e[i].extensionName, "VK_EXT_rasterization_order_attachment_access");
		has_subset |= !strcmp(e[i].extensionName, "VK_KHR_portability_subset");
	}
	printf("%u device extensions; VK_EXT_rasterization_order_attachment_access %d; VK_KHR_portability_subset %d\n", n,
		has_order, has_subset);

	/* what it does with the formats of the textures and the frame buffers */
	const struct { const char *name; VkFormat format; } formats[] = {
		{ "D24_UNORM_S8_UINT", VK_FORMAT_D24_UNORM_S8_UINT }, { "D32_SFLOAT_S8_UINT", VK_FORMAT_D32_SFLOAT_S8_UINT },
		{ "B8G8R8A8_UNORM", VK_FORMAT_B8G8R8A8_UNORM }, { "R8G8B8A8_UNORM", VK_FORMAT_R8G8B8A8_UNORM },
		{ "R32G32B32A32_SFLOAT", VK_FORMAT_R32G32B32A32_SFLOAT }, { "R32G32B32A32_SINT", VK_FORMAT_R32G32B32A32_SINT },
		{ "R32_SFLOAT", VK_FORMAT_R32_SFLOAT } };
	for (i = 0; i < sizeof(formats) / sizeof(formats[0]); i++)
	{
		VkFormatProperties fp;
		vkGetPhysicalDeviceFormatProperties(d, formats[i].format, &fp);
		VkFormatFeatureFlags o = fp.optimalTilingFeatures;
		printf("format %-22s sampled %d colour %d blend %d depth %d transfer src/dst %d/%d\n", formats[i].name,
			!!(o & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT), !!(o & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT),
			!!(o & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT), !!(o & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT),
			!!(o & VK_FORMAT_FEATURE_TRANSFER_SRC_BIT), !!(o & VK_FORMAT_FEATURE_TRANSFER_DST_BIT));
	}

	/* its queues and its kinds of memory */
	VkQueueFamilyProperties q[16];
	n = 16;
	vkGetPhysicalDeviceQueueFamilyProperties(d, &n, q);
	printf("queue families %u; family 0 graphics %d compute %d\n", n, !!(q[0].queueFlags & VK_QUEUE_GRAPHICS_BIT),
		!!(q[0].queueFlags & VK_QUEUE_COMPUTE_BIT));
	VkPhysicalDeviceMemoryProperties m;
	vkGetPhysicalDeviceMemoryProperties(d, &m);
	for (i = 0; i < m.memoryTypeCount; i++)
		printf("memory type %u: flags 0x%x\n", i, m.memoryTypes[i].propertyFlags);
	return 0;
}
