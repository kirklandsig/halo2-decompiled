/* Stands in for the host's Vulkan loader and a graphics card that takes no
   time and draws nothing. Start at vkGetPhysicalDeviceProperties for the
   card the game sees. MAKES and DROPS handle objects that need only a
   number. The function answer writes the visibility results that the game
   reads back.

   Without a graphics card the Vulkan path is drawn by a driver that works on
   the processor. It takes the processors, the caches and the memory from the
   game, so what the game's own thread needs for a frame cannot be measured
   beside it. Here every call comes back at once: a submission is finished as
   it is given, a pipeline is made as it is asked for, a copy moves nothing.
   What is left on the game's thread is the port's own work.

   The card says that it is a discrete one with memory of its own, some of which
   the processor can write, beside the computer's; and that every format can do
   everything. As on most players' cards a pass cannot read its own colors in the
   order the pixels are drawn, so the port has the card blend. The memory the program maps is plain memory: what a
   real card's bus adds to a write is not in the measure.

   The settings:
     QUIET_PIXELS   the pixel count for each occlusion query (1000), so that
                    what the game draws only when a test saw something is drawn
     QUIET_ORDER    set to anything: a card with those ordered reads, of depths too
     QUIET_LOG      a file with counts for the calls in PORT_VULKAN_CALLS
                    and the bytes that copies from buffers to images and between
                    buffers would move. Every 256 calls to vkQueueSubmit rewrite the file.
                    A normal exit writes it once more. The game ends by _exit
                    (port/link/start.cpp), which does not run its
                    libraries' final functions, so its log ends with
                    the last rewrite.

   run.py --graphics quiet builds this file into the run's folder, which it puts
   first in the program's library path; small_pc.py does the same for Windows.
   It is no part of the port. */
#define _GNU_SOURCE
#include <stddef.h>
#ifndef _WIN32
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#else
/* Declares the Windows C library functions this file uses.
   port/speed/measure/builds.py gives their names to the linker.
   The Windows build defaults to __stdcall for Vulkan calls.
   The C library functions need __cdecl instead. */
typedef struct port_file FILE;
void *__cdecl calloc(size_t count, size_t size);
void __cdecl free(void *memory);
void *__cdecl memset(void *to, int value, size_t size);
void *__cdecl memcpy(void *to, const void *from, size_t size);
int __cdecl _snprintf(char *to, size_t size, const char *format, ...);
char *__cdecl getenv(const char *name);
unsigned long __cdecl strtoul(const char *text, char **end, int base);
FILE *__cdecl fopen(const char *path, const char *mode);
int __cdecl fprintf(FILE *file, const char *format, ...);
int __cdecl fclose(FILE *file);
void *VirtualAlloc(void *at, size_t size, unsigned long type, unsigned long protection);
int VirtualFree(void *at, size_t size, unsigned long type);
/* (the system's own names and numbers for these) */
#define MEM_COMMIT_AND_RESERVE 0x3000
#define MEM_RELEASE 0x8000
#define PAGE_READWRITE 4
#define DLL_PROCESS_DETACH 0
#define DLL_PROCESS_ATTACH 1
#define snprintf _snprintf
#define strtoull strtoul
#define PROT_READ 0
#define PROT_WRITE 0
#define MAP_PRIVATE 0
#define MAP_ANONYMOUS 0
#define MAP_FAILED ((void *)-1)
static void *mmap(void *at, size_t size, int protection, int flags, int file, long offset)
{
	void *got = VirtualAlloc(at, size, MEM_COMMIT_AND_RESERVE, PAGE_READWRITE);
	(void)protection, (void)flags, (void)file, (void)offset;
	return got ? got : MAP_FAILED;
}
static int munmap(void *at, size_t size)
{
	(void)size;
	return VirtualFree(at, 0, MEM_RELEASE) ? 0 : -1;
}
#endif
#include "../../graphics/vulkan_api.h"

/* ---- how often each call was made ---- */

enum
{
#define X(name, result, arguments) AT_##name,
	PORT_VULKAN_CALLS(X)
#undef X
	CALLS
};
static char const *const names[] = {
#define X(name, result, arguments) #name,
	PORT_VULKAN_CALLS(X)
#undef X
};
/* (two threads in one call at once may lose a count: they are for a reader, who
   needs none to the last one) */
static unsigned long long made[CALLS];
static unsigned long long image_bytes, buffer_bytes;     /* what the copies would have moved */
#define COUNT(name) (made[AT_##name]++)

static uint64_t pixels_seen = 1000;
static int ordered;

#ifndef _WIN32
__attribute__((constructor))
#endif
static void start(void)
{
	char const *v = getenv("QUIET_PIXELS");
	if (v && *v)
		pixels_seen = strtoull(v, NULL, 10);
	ordered = getenv("QUIET_ORDER") != NULL;
}

#ifndef _WIN32
__attribute__((destructor))
#endif
static void write_log(void)
{
	char const *path = getenv("QUIET_LOG");
	FILE *f = path && *path ? fopen(path, "w") : NULL;
	int i;
	if (!f)
		return;
	for (i = 0; i < CALLS; i++)
		if (made[i])
			fprintf(f, "%s\t%llu\n", names[i], made[i]);
	fprintf(f, "bytes copied to images\t%llu\nbytes copied between buffers\t%llu\n", image_bytes, buffer_bytes);
	fclose(f);
}

#ifdef _WIN32
/* the library's start and end in the Windows program */
int DllMain(void *library, unsigned long why, void *reserved)
{
	(void)library, (void)reserved;
	if (why == DLL_PROCESS_ATTACH)
		start();
	else if (why == DLL_PROCESS_DETACH)
		write_log();
	return 1;
}
#endif

/* ---- handles: each a number of its own, or a small block ---- */

enum { HANDLE_BASE = 0x1000, HANDLE_STEP = 16, COMMAND_BUFFER_BYTES = 16 };
static uint64_t next_handle = HANDLE_BASE;
static uint64_t handle(void)
{
	return __sync_add_and_fetch(&next_handle, HANDLE_STEP);
}

struct memory { size_t size; void *at; };
struct buffer { uint64_t size; struct memory *memory; uint64_t offset; };
struct image { uint64_t size; uint32_t texel; };         /* its bytes, and those of one texel: 4 for every format that vkCreateImage does not name */

static int instance_place, physical_place, device_place, queue_place;

/* ---- the instance and the device ---- */

VkResult vkCreateInstance(const VkInstanceCreateInfo *info, const void *a, VkInstance *out)
{
	(void)info; (void)a;
	COUNT(vkCreateInstance);
	*out = (VkInstance)(void *)&instance_place;
	return VK_SUCCESS;
}
void vkDestroyInstance(VkInstance i, const void *a) { (void)i; (void)a; COUNT(vkDestroyInstance); }

VkResult vkEnumeratePhysicalDevices(VkInstance i, uint32_t *count, VkPhysicalDevice *out)
{
	(void)i;
	COUNT(vkEnumeratePhysicalDevices);
	if (out && *count)
		out[0] = (VkPhysicalDevice)(void *)&physical_place;
	*count = 1;
	return VK_SUCCESS;
}

static VkResult one_extension(char const *name, uint32_t *count, VkExtensionProperties *out)
{
	if (out && *count)
	{
		memset(out, 0, sizeof(*out));
		snprintf(out->extensionName, sizeof(out->extensionName), "%s", name);
		out->specVersion = 1;
	}
	*count = 1;
	return VK_SUCCESS;
}
VkResult vkEnumerateInstanceExtensionProperties(const char *layer, uint32_t *count, VkExtensionProperties *out)
{
	(void)layer;
	COUNT(vkEnumerateInstanceExtensionProperties);
	return one_extension("VK_KHR_get_physical_device_properties2", count, out);
}
VkResult vkEnumerateDeviceExtensionProperties(VkPhysicalDevice p, const char *layer, uint32_t *count, VkExtensionProperties *out)
{
	(void)p; (void)layer;
	COUNT(vkEnumerateDeviceExtensionProperties);
	if (!ordered)
	{
		*count = 0;
		return VK_SUCCESS;
	}
	return one_extension("VK_EXT_rasterization_order_attachment_access", count, out);
}

void vkGetPhysicalDeviceProperties(VkPhysicalDevice p, port_vk_physical_device_properties *out)
{
	port_vk_limits_start *l = &out->rest.limits;
	(void)p;
	COUNT(vkGetPhysicalDeviceProperties);
	/* (the real structure ends before the room the declaration leaves) */
	memset(out, 0, offsetof(port_vk_physical_device_properties, rest) + sizeof(*l));
	out->apiVersion = VK_API_VERSION_1_1;
	out->vendorID = 0x7175;
	out->deviceID = 1;
	out->deviceType = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
	snprintf(out->deviceName, sizeof(out->deviceName), "quiet card (draws nothing)");
	l->maxImageDimension1D = l->maxImageDimension2D = l->maxImageDimensionCube = 16384;
	l->maxImageDimension3D = l->maxImageArrayLayers = 2048;
	l->maxTexelBufferElements = l->maxUniformBufferRange = 65536;
	l->maxStorageBufferRange = 0x40000000;
	l->maxPushConstantsSize = 256;
	l->maxMemoryAllocationCount = l->maxSamplerAllocationCount = 65536;
	l->bufferImageGranularity = 1;
	l->maxBoundDescriptorSets = 8;
	l->maxPerStageDescriptorSamplers = l->maxPerStageDescriptorUniformBuffers = l->maxPerStageDescriptorStorageBuffers =
		l->maxPerStageDescriptorSampledImages = l->maxPerStageDescriptorInputAttachments = l->maxPerStageResources = 128;
	l->maxVertexInputAttributes = 32;
	l->maxVertexOutputComponents = l->maxFragmentInputComponents = 128;
}
void vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice p, uint32_t *count, VkQueueFamilyProperties *out)
{
	(void)p;
	COUNT(vkGetPhysicalDeviceQueueFamilyProperties);
	if (out && *count)
	{
		memset(out, 0, sizeof(*out));
		out->queueFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
		out->queueCount = 1;
	}
	*count = 1;
}

enum
{
	DEVICE_ONLY, HOST_VISIBLE, HOST_CACHED, DEVICE_VISIBLE_TO_HOST, MEMORY_TYPE_COUNT,
	ALL_MEMORY_TYPES = (1u << MEMORY_TYPE_COUNT) - 1,
	DEVICE_ONLY_MASK = 1u << DEVICE_ONLY
};

void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice p, VkPhysicalDeviceMemoryProperties *out)
{
	VkFlags const visible = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	(void)p;
	COUNT(vkGetPhysicalDeviceMemoryProperties);
	memset(out, 0, sizeof(*out));
	out->memoryTypeCount = MEMORY_TYPE_COUNT;
	out->memoryTypes[DEVICE_ONLY].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	out->memoryTypes[HOST_VISIBLE].propertyFlags = visible;
	out->memoryTypes[HOST_VISIBLE].heapIndex = 1;
	out->memoryTypes[HOST_CACHED].propertyFlags = visible | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
	out->memoryTypes[HOST_CACHED].heapIndex = 1;
	out->memoryTypes[DEVICE_VISIBLE_TO_HOST].propertyFlags = visible | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	out->memoryHeapCount = 2;
	out->memoryHeaps[0].size = (VkDeviceSize)8 << 30;
	out->memoryHeaps[0].flags = 1;          /* the card's own */
	out->memoryHeaps[1].size = (VkDeviceSize)16 << 30;
}
void vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice p, uint32_t format, VkFormatProperties *out)
{
	(void)p; (void)format;
	COUNT(vkGetPhysicalDeviceFormatProperties);
	out->linearTilingFeatures = out->optimalTilingFeatures = out->bufferFeatures = 0x0001ffff;   /* every one of them */
}
void vkGetPhysicalDeviceFeatures(VkPhysicalDevice p, port_vk_physical_device_features *out)
{
	unsigned i;
	(void)p;
	COUNT(vkGetPhysicalDeviceFeatures);
	for (i = 0; i < sizeof(out->words) / sizeof(out->words[0]); i++)
		out->words[i] = 1;
}

/* The backend looks these two up by name, as a loader may lack them
   (port/graphics/vulkan_api.h), and asks a card for ordered reads only where it
   finds both (port_vk_ordered_ask in port/graphics/vulkan/device.h). */
VkResult vkEnumerateInstanceVersion(uint32_t *version)
{
	*version = VK_API_VERSION_1_1;
	return VK_SUCCESS;
}
void vkGetPhysicalDeviceFeatures2(VkPhysicalDevice p, port_vk_physical_device_features2 *out)
{
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT *reads = out->pNext;
	vkGetPhysicalDeviceFeatures(p, &out->features);
	/* (all that the backend chains to it) */
	if (reads && reads->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT)
		reads->rasterizationOrderColorAttachmentAccess = reads->rasterizationOrderDepthAttachmentAccess =
			reads->rasterizationOrderStencilAttachmentAccess = ordered;
}

VkResult vkCreateDevice(VkPhysicalDevice p, const VkDeviceCreateInfo *info, const void *a, VkDevice *out)
{
	(void)p; (void)info; (void)a;
	COUNT(vkCreateDevice);
	*out = (VkDevice)(void *)&device_place;
	return VK_SUCCESS;
}
void vkDestroyDevice(VkDevice d, const void *a) { (void)d; (void)a; COUNT(vkDestroyDevice); }
void vkGetDeviceQueue(VkDevice d, uint32_t family, uint32_t index, VkQueue *out)
{
	(void)d; (void)family; (void)index;
	COUNT(vkGetDeviceQueue);
	*out = (VkQueue)(void *)&queue_place;
}
VkResult vkDeviceWaitIdle(VkDevice d) { (void)d; COUNT(vkDeviceWaitIdle); return VK_SUCCESS; }

/* ---- objects that are a number alone ---- */

#define MAKES(name, info_type, handle_type) \
	VkResult name(VkDevice d, const info_type *info, const void *a, handle_type *out) \
	{ (void)d; (void)info; (void)a; COUNT(name); *out = handle(); return VK_SUCCESS; }
#define DROPS(name, handle_type) \
	void name(VkDevice d, handle_type h, const void *a) { (void)d; (void)h; (void)a; COUNT(name); }
MAKES(vkCreateCommandPool, VkCommandPoolCreateInfo, VkCommandPool)
DROPS(vkDestroyCommandPool, VkCommandPool)
MAKES(vkCreateFence, VkFenceCreateInfo, VkFence)
DROPS(vkDestroyFence, VkFence)
MAKES(vkCreateImageView, VkImageViewCreateInfo, VkImageView)
DROPS(vkDestroyImageView, VkImageView)
MAKES(vkCreateRenderPass, VkRenderPassCreateInfo, VkRenderPass)
DROPS(vkDestroyRenderPass, VkRenderPass)
MAKES(vkCreateFramebuffer, VkFramebufferCreateInfo, VkFramebuffer)
DROPS(vkDestroyFramebuffer, VkFramebuffer)
MAKES(vkCreateShaderModule, VkShaderModuleCreateInfo, VkShaderModule)
DROPS(vkDestroyShaderModule, VkShaderModule)
MAKES(vkCreatePipelineLayout, VkPipelineLayoutCreateInfo, VkPipelineLayout)
DROPS(vkDestroyPipelineLayout, VkPipelineLayout)
MAKES(vkCreateDescriptorSetLayout, VkDescriptorSetLayoutCreateInfo, VkDescriptorSetLayout)
DROPS(vkDestroyDescriptorSetLayout, VkDescriptorSetLayout)
DROPS(vkDestroyPipeline, VkPipeline)
MAKES(vkCreatePipelineCache, VkPipelineCacheCreateInfo, VkPipelineCache)
DROPS(vkDestroyPipelineCache, VkPipelineCache)
MAKES(vkCreateSampler, VkSamplerCreateInfo, VkSampler)
DROPS(vkDestroySampler, VkSampler)
MAKES(vkCreateDescriptorPool, VkDescriptorPoolCreateInfo, VkDescriptorPool)
DROPS(vkDestroyDescriptorPool, VkDescriptorPool)
MAKES(vkCreateQueryPool, VkQueryPoolCreateInfo, VkQueryPool)
DROPS(vkDestroyQueryPool, VkQueryPool)

/* Give each pipeline or descriptor set its own handle, in the order requested. */
static inline __attribute__((always_inline)) void make_handles(uint32_t count, uint64_t *out)
{
	while (count--)
		*out++ = handle();
}

VkResult vkCreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t count, const VkGraphicsPipelineCreateInfo *info,
	const void *a, VkPipeline *out)
{
	(void)d; (void)c; (void)info; (void)a;
	COUNT(vkCreateGraphicsPipelines);
	make_handles(count, out);
	return VK_SUCCESS;
}
VkResult vkCreateComputePipelines(VkDevice d, VkPipelineCache c, uint32_t count, const VkComputePipelineCreateInfo *info,
	const void *a, VkPipeline *out)
{
	(void)d; (void)c; (void)info; (void)a;
	COUNT(vkCreateComputePipelines);
	make_handles(count, out);
	return VK_SUCCESS;
}
VkResult vkGetPipelineCacheData(VkDevice d, VkPipelineCache c, size_t *size, void *out)
{
	(void)d; (void)c; (void)out;
	COUNT(vkGetPipelineCacheData);
	*size = 0;
	return VK_SUCCESS;
}
VkResult vkResetDescriptorPool(VkDevice d, VkDescriptorPool p, VkFlags f)
{
	(void)d; (void)p; (void)f;
	COUNT(vkResetDescriptorPool);
	return VK_SUCCESS;
}
VkResult vkAllocateDescriptorSets(VkDevice d, const VkDescriptorSetAllocateInfo *info, VkDescriptorSet *out)
{
	(void)d;
	COUNT(vkAllocateDescriptorSets);
	make_handles(info->descriptorSetCount, out);
	return VK_SUCCESS;
}
void vkUpdateDescriptorSets(VkDevice d, uint32_t writes, const VkWriteDescriptorSet *w, uint32_t copies, const void *c)
{
	(void)d; (void)writes; (void)w; (void)copies; (void)c;
	COUNT(vkUpdateDescriptorSets);
}

/* ---- memory, buffers and images ----

   A buffer knows its memory: a card writes the visibility tests' answers there.
   An image has no texels, only their sizes. */

VkResult vkAllocateMemory(VkDevice d, const VkMemoryAllocateInfo *info, const void *a, VkDeviceMemory *out)
{
	struct memory *m = calloc(1, sizeof(*m));
	(void)d; (void)a;
	COUNT(vkAllocateMemory);
	if (!m)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	m->size = (size_t)info->allocationSize;
	/* the card's memory hidden from the processor takes no addresses of the program */
	if (info->memoryTypeIndex != DEVICE_ONLY)
	{
		m->at = mmap(NULL, m->size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (m->at == MAP_FAILED)
		{
			free(m);
			return VK_ERROR_OUT_OF_DEVICE_MEMORY;
		}
	}
	*out = (VkDeviceMemory)(uintptr_t)m;
	return VK_SUCCESS;
}
void vkFreeMemory(VkDevice d, VkDeviceMemory memory, const void *a)
{
	struct memory *m = (struct memory *)(uintptr_t)memory;
	(void)d; (void)a;
	COUNT(vkFreeMemory);
	if (!m)
		return;
	if (m->at)
		munmap(m->at, m->size);
	free(m);
}
VkResult vkMapMemory(VkDevice d, VkDeviceMemory memory, VkDeviceSize offset, VkDeviceSize size, VkFlags f, void **out)
{
	struct memory *m = (struct memory *)(uintptr_t)memory;
	(void)d; (void)size; (void)f;
	COUNT(vkMapMemory);
	if (!m->at)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	*out = (char *)m->at + offset;
	return VK_SUCCESS;
}
void vkUnmapMemory(VkDevice d, VkDeviceMemory m) { (void)d; (void)m; COUNT(vkUnmapMemory); }

VkResult vkCreateBuffer(VkDevice d, const VkBufferCreateInfo *info, const void *a, VkBuffer *out)
{
	struct buffer *b = calloc(1, sizeof(*b));
	(void)d; (void)a;
	COUNT(vkCreateBuffer);
	if (!b)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	b->size = info->size;
	*out = (VkBuffer)(uintptr_t)b;
	return VK_SUCCESS;
}
void vkDestroyBuffer(VkDevice d, VkBuffer b, const void *a)
{
	(void)d; (void)a;
	COUNT(vkDestroyBuffer);
	free((void *)(uintptr_t)b);
}

/* Round the requested size up to the power-of-two alignment and list the allowed memory types. */
static void set_memory_requirements(VkMemoryRequirements *out, VkDeviceSize size, VkDeviceSize alignment, uint32_t types)
{
	out->alignment = alignment;
	out->size = (size + alignment - 1) & ~(alignment - 1);
	out->memoryTypeBits = types;
}

void vkGetBufferMemoryRequirements(VkDevice d, VkBuffer b, VkMemoryRequirements *out)
{
	(void)d;
	COUNT(vkGetBufferMemoryRequirements);
	set_memory_requirements(out, ((struct buffer *)(uintptr_t)b)->size, 256, ALL_MEMORY_TYPES);
}
VkResult vkBindBufferMemory(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize offset)
{
	(void)d;
	COUNT(vkBindBufferMemory);
	((struct buffer *)(uintptr_t)b)->memory = (struct memory *)(uintptr_t)m;
	((struct buffer *)(uintptr_t)b)->offset = offset;
	return VK_SUCCESS;
}

VkResult vkCreateImage(VkDevice d, const VkImageCreateInfo *info, const void *a, VkImage *out)
{
	struct image *i = calloc(1, sizeof(*i));
	uint32_t const texel = info->format == VK_FORMAT_R32G32B32A32_SFLOAT || info->format == VK_FORMAT_R32G32B32A32_SINT ? 16 :
		info->format == VK_FORMAT_D32_SFLOAT_S8_UINT ? 8 : 4;
	uint32_t level;
	(void)d; (void)a;
	COUNT(vkCreateImage);
	if (!i)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	for (level = 0; level < info->mipLevels; level++)
	{
		uint32_t w = info->extent.width >> level, h = info->extent.height >> level, z = info->extent.depth >> level;
		i->size += (uint64_t)(w ? w : 1) * (h ? h : 1) * (z ? z : 1) * info->arrayLayers * texel;
	}
	i->texel = texel;
	*out = (VkImage)(uintptr_t)i;
	return VK_SUCCESS;
}
void vkDestroyImage(VkDevice d, VkImage i, const void *a)
{
	(void)d; (void)a;
	COUNT(vkDestroyImage);
	free((void *)(uintptr_t)i);
}
void vkGetImageMemoryRequirements(VkDevice d, VkImage i, VkMemoryRequirements *out)
{
	(void)d;
	COUNT(vkGetImageMemoryRequirements);
	set_memory_requirements(out, ((struct image *)(uintptr_t)i)->size, 65536, DEVICE_ONLY_MASK);
}
VkResult vkBindImageMemory(VkDevice d, VkImage i, VkDeviceMemory m, VkDeviceSize offset)
{
	(void)d; (void)i; (void)m; (void)offset;
	COUNT(vkBindImageMemory);
	return VK_SUCCESS;
}

/* ---- Commands take effect as they arrive. Drawing does nothing.
   Copies between buffers and from buffers to images count bytes.
   Other copies count calls only. Visibility queries can write results. ---- */

VkResult vkAllocateCommandBuffers(VkDevice d, const VkCommandBufferAllocateInfo *info, VkCommandBuffer *out)
{
	uint32_t i;
	(void)d;
	COUNT(vkAllocateCommandBuffers);
	for (i = 0; i < info->commandBufferCount; i++)
		out[i] = (VkCommandBuffer)calloc(1, COMMAND_BUFFER_BYTES);
	return VK_SUCCESS;
}
VkResult vkBeginCommandBuffer(VkCommandBuffer c, const VkCommandBufferBeginInfo *info)
{
	(void)c; (void)info;
	COUNT(vkBeginCommandBuffer);
	return VK_SUCCESS;
}
VkResult vkEndCommandBuffer(VkCommandBuffer c) { (void)c; COUNT(vkEndCommandBuffer); return VK_SUCCESS; }
VkResult vkQueueSubmit(VkQueue q, uint32_t count, const VkSubmitInfo *info, VkFence f)
{
	(void)q; (void)count; (void)info; (void)f;
	if ((COUNT(vkQueueSubmit) & 255) == 255)
		write_log();
	return VK_SUCCESS;
}
VkResult vkQueueWaitIdle(VkQueue q) { (void)q; COUNT(vkQueueWaitIdle); return VK_SUCCESS; }
VkResult vkResetFences(VkDevice d, uint32_t count, const VkFence *f)
{
	(void)d; (void)count; (void)f;
	COUNT(vkResetFences);
	return VK_SUCCESS;
}
VkResult vkWaitForFences(VkDevice d, uint32_t count, const VkFence *f, VkBool32 all, uint64_t limit)
{
	(void)d; (void)count; (void)f; (void)all; (void)limit;
	COUNT(vkWaitForFences);
	return VK_SUCCESS;
}
VkResult vkGetFenceStatus(VkDevice d, VkFence f) { (void)d; (void)f; COUNT(vkGetFenceStatus); return VK_SUCCESS; }

void vkCmdPipelineBarrier(VkCommandBuffer c, VkFlags from, VkFlags to, VkFlags f, uint32_t n, const void *m, uint32_t bn,
	const void *b, uint32_t in, const VkImageMemoryBarrier *i)
{
	(void)c; (void)from; (void)to; (void)f; (void)n; (void)m; (void)bn; (void)b; (void)in; (void)i;
	COUNT(vkCmdPipelineBarrier);
}
void vkCmdBeginRenderPass(VkCommandBuffer c, const VkRenderPassBeginInfo *info, uint32_t subpass_contents)
{
	(void)c; (void)info; (void)subpass_contents;
	COUNT(vkCmdBeginRenderPass);
}
void vkCmdEndRenderPass(VkCommandBuffer c) { (void)c; COUNT(vkCmdEndRenderPass); }
void vkCmdClearAttachments(VkCommandBuffer c, uint32_t n, const VkClearAttachment *a, uint32_t rn, const VkClearRect *r)
{
	(void)c; (void)n; (void)a; (void)rn; (void)r;
	COUNT(vkCmdClearAttachments);
}
void vkCmdCopyBufferToImage(VkCommandBuffer c, VkBuffer b, VkImage i, uint32_t layout, uint32_t n, const VkBufferImageCopy *r)
{
	uint32_t const texel = ((struct image *)(uintptr_t)i)->texel;
	(void)c; (void)b; (void)layout;
	COUNT(vkCmdCopyBufferToImage);
	for (; n; n--, r++)
	{
		/* a texel in the buffer: a depth's has 4 bytes and its stencil's 1, whatever the image holds */
		VkFlags const part = r->imageSubresource.aspectMask;
		image_bytes += (uint64_t)r->imageExtent.width * r->imageExtent.height * r->imageExtent.depth *
			r->imageSubresource.layerCount *
			(part == VK_IMAGE_ASPECT_DEPTH_BIT ? 4 : part == VK_IMAGE_ASPECT_STENCIL_BIT ? 1 : texel);
	}
}
void vkCmdCopyImageToBuffer(VkCommandBuffer c, VkImage i, uint32_t layout, VkBuffer b, uint32_t n, const VkBufferImageCopy *r)
{
	(void)c; (void)i; (void)layout; (void)b; (void)n; (void)r;
	COUNT(vkCmdCopyImageToBuffer);
}
void vkCmdCopyImage(VkCommandBuffer c, VkImage a, uint32_t la, VkImage b, uint32_t lb, uint32_t n, const VkImageCopy *r)
{
	(void)c; (void)a; (void)la; (void)b; (void)lb; (void)n; (void)r;
	COUNT(vkCmdCopyImage);
}
void vkCmdCopyBuffer(VkCommandBuffer c, VkBuffer a, VkBuffer b, uint32_t n, const VkBufferCopy *r)
{
	(void)c; (void)a; (void)b;
	COUNT(vkCmdCopyBuffer);
	for (; n; n--, r++)
		buffer_bytes += r->size;
}
void vkCmdDispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z) { (void)c; (void)x; (void)y; (void)z; COUNT(vkCmdDispatch); }
void vkCmdPushConstants(VkCommandBuffer c, VkPipelineLayout l, VkFlags f, uint32_t at, uint32_t size, const void *p)
{
	(void)c; (void)l; (void)f; (void)at; (void)size; (void)p;
	COUNT(vkCmdPushConstants);
}
void vkCmdBindPipeline(VkCommandBuffer c, uint32_t point, VkPipeline p) { (void)c; (void)point; (void)p; COUNT(vkCmdBindPipeline); }
void vkCmdBindVertexBuffers(VkCommandBuffer c, uint32_t first, uint32_t n, const VkBuffer *b, const VkDeviceSize *at)
{
	(void)c; (void)first; (void)n; (void)b; (void)at;
	COUNT(vkCmdBindVertexBuffers);
}
void vkCmdSetViewport(VkCommandBuffer c, uint32_t first, uint32_t n, const VkViewport *v)
{
	(void)c; (void)first; (void)n; (void)v;
	COUNT(vkCmdSetViewport);
}
void vkCmdSetScissor(VkCommandBuffer c, uint32_t first, uint32_t n, const VkRect2D *r)
{
	(void)c; (void)first; (void)n; (void)r;
	COUNT(vkCmdSetScissor);
}
void vkCmdDraw(VkCommandBuffer c, uint32_t n, uint32_t instances, uint32_t first, uint32_t instance)
{
	(void)c; (void)n; (void)instances; (void)first; (void)instance;
	COUNT(vkCmdDraw);
}
void vkCmdDrawIndexed(VkCommandBuffer c, uint32_t n, uint32_t instances, uint32_t first, int32_t add, uint32_t instance)
{
	(void)c; (void)n; (void)instances; (void)first; (void)add; (void)instance;
	COUNT(vkCmdDrawIndexed);
}
void vkCmdBindIndexBuffer(VkCommandBuffer c, VkBuffer b, VkDeviceSize at, uint32_t type)
{
	(void)c; (void)b; (void)at; (void)type;
	COUNT(vkCmdBindIndexBuffer);
}
void vkCmdBindDescriptorSets(VkCommandBuffer c, uint32_t point, VkPipelineLayout l, uint32_t first, uint32_t n,
	const VkDescriptorSet *s, uint32_t dn, const uint32_t *d)
{
	(void)c; (void)point; (void)l; (void)first; (void)n; (void)s; (void)dn; (void)d;
	COUNT(vkCmdBindDescriptorSets);
}
void vkCmdSetBlendConstants(VkCommandBuffer c, const float *b) { (void)c; (void)b; COUNT(vkCmdSetBlendConstants); }
void vkCmdSetStencilCompareMask(VkCommandBuffer c, VkFlags f, uint32_t m) { (void)c; (void)f; (void)m; COUNT(vkCmdSetStencilCompareMask); }
void vkCmdSetStencilWriteMask(VkCommandBuffer c, VkFlags f, uint32_t m) { (void)c; (void)f; (void)m; COUNT(vkCmdSetStencilWriteMask); }
void vkCmdSetStencilReference(VkCommandBuffer c, VkFlags f, uint32_t r) { (void)c; (void)f; (void)r; COUNT(vkCmdSetStencilReference); }

/* ---- the visibility tests: the same answer to each occlusion query ---- */

void vkCmdResetQueryPool(VkCommandBuffer c, VkQueryPool p, uint32_t first, uint32_t n)
{
	(void)c; (void)p; (void)first; (void)n;
	COUNT(vkCmdResetQueryPool);
}
void vkCmdBeginQuery(VkCommandBuffer c, VkQueryPool p, uint32_t q, VkFlags f) { (void)c; (void)p; (void)q; (void)f; COUNT(vkCmdBeginQuery); }
void vkCmdEndQuery(VkCommandBuffer c, VkQueryPool p, uint32_t q) { (void)c; (void)p; (void)q; COUNT(vkCmdEndQuery); }

/* Each query result is a 32-bit or 64-bit number. With this flag, a second
   number of the same width follows it and indicates whether the result is available. */
#define VK_QUERY_RESULT_WITH_AVAILABILITY_BIT 0x4
/* Writes the same pixel count for each occlusion query, marking each result available if asked. */
static void answer(unsigned char *to, uint32_t n, VkDeviceSize step, VkFlags f)
{
	uint64_t const wide[] = { pixels_seen, 1 };
	uint32_t const narrow[] = { (uint32_t)pixels_seen, 1 };
	int const use_wide = (f & VK_QUERY_RESULT_64_BIT) != 0;
	void const *record = use_wide ? (void const *)wide : (void const *)narrow;
	size_t const width = use_wide ? sizeof(wide[0]) : sizeof(narrow[0]);
	size_t const bytes = f & VK_QUERY_RESULT_WITH_AVAILABILITY_BIT ? 2 * width : width;
	uint32_t i;
	for (i = 0; i < n; i++, to += step)
		memcpy(to, record, bytes);
}
VkResult vkGetQueryPoolResults(VkDevice d, VkQueryPool p, uint32_t first, uint32_t n, size_t size, void *out, VkDeviceSize step,
	VkFlags f)
{
	(void)d; (void)p; (void)first; (void)size;
	COUNT(vkGetQueryPoolResults);
	answer(out, n, step, f);
	return VK_SUCCESS;
}
void vkCmdCopyQueryPoolResults(VkCommandBuffer c, VkQueryPool p, uint32_t first, uint32_t n, VkBuffer to, VkDeviceSize at,
	VkDeviceSize step, VkFlags f)
{
	struct buffer *b = (struct buffer *)(uintptr_t)to;
	(void)c; (void)p; (void)first;
	COUNT(vkCmdCopyQueryPoolResults);
	if (b->memory && b->memory->at && n)
		answer((unsigned char *)b->memory->at + b->offset + at, n, step, f);
}
