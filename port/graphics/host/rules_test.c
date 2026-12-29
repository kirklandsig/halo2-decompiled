/* port/graphics/host/rules_test.c tests the stand-in for the host's Vulkan loader (vulkan_watch.c).
   Each run selects one case. Some cases break a Vulkan rule or one of the port's own rules so that
   test.py can check the report. Others keep every rule and must produce no report. Some test how
   the stand-in counts calls across threads or tracks resources when a device hangs.

   The program draws nothing of the game. Most cases that break a command rule stop before
   submitting the command buffer. The stand-in can still pass a command to the driver
   while recording it, even when it reports a fault.

       rules_test NAME

   Start with the list at the end to find the function for NAME. RULES in card_tests.py gives
   the card the stand-in plays and the expected report or result for each case.
   The last line is "done NAME". A line "result N" gives a call's answer or a count of refusals. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dlfcn.h>
#include <pthread.h>

#include "../vulkan_api.h"

#define X(name, result, arguments) static result (PORT_VKAPI *name) arguments;
PORT_VULKAN_CALLS(X)
#undef X

/* Noncoherent memory needs an explicit flush after the host writes and invalidation before it reads.
   Look up both calls by name as the backend does. */
static VkResult (PORT_VKAPI *flush_ranges)(VkDevice, uint32_t, const VkMappedMemoryRange *);
static VkResult (PORT_VKAPI *invalidate_ranges)(VkDevice, uint32_t, const VkMappedMemoryRange *);

/* Match buffer_barrier in vulkan_watch.h. This program loads the watch's exports as function
   pointers, so it cannot include the header that declares them as functions. */
typedef struct
{
	uint32_t sType;
	const void *pNext;
	VkFlags src, dst;
	uint32_t from_family, to_family;
	VkBuffer buffer;
	VkDeviceSize offset, size;
} buffer_barrier;

enum
{
	STAGE_TOP = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
	STAGE_TRANSFER = VK_PIPELINE_STAGE_TRANSFER_BIT,
	STAGE_HOST = VK_PIPELINE_STAGE_HOST_BIT,
	STAGE_COLOUR = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
	ACCESS_TRANSFER_READ = VK_ACCESS_TRANSFER_READ_BIT,
	ACCESS_TRANSFER_WRITE = VK_ACCESS_TRANSFER_WRITE_BIT,
	ACCESS_HOST_READ = VK_ACCESS_HOST_READ_BIT,
	ACCESS_COLOUR_WRITE = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
	USE_FROM = VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
	USE_INTO = VK_IMAGE_USAGE_TRANSFER_DST_BIT,
	USE_SAMPLED = VK_IMAGE_USAGE_SAMPLED_BIT,
	SEEN = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
	COHERENT = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
	CACHED = VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
	PROTECTED = VK_MEMORY_PROPERTY_PROTECTED_BIT,
	BARRIER_OF_BUFFER = 44,                          /* buffer_barrier's structure type */
	SIDE = 64, BYTES = SIDE * SIDE * 4                /* every image here, and the buffers for its pixels */
};

enum { NS_PER_MICROSECOND = 1000, NS_PER_MILLISECOND = 1000 * NS_PER_MICROSECOND,
	NS_PER_SECOND = 1000 * NS_PER_MILLISECOND };

static VkInstance instance;
static VkPhysicalDevice physical;
static VkDevice device;
static VkQueue queue;
static VkCommandPool pool;
static VkCommandBuffer commands;
static VkFence fence;
static VkPhysicalDeviceMemoryProperties kinds;
static uint32_t family;
static port_vk_physical_device_properties card;

static void stop(char const *what)
{
	printf("could not: %s\n", what);
	exit(2);
}

/* the loader the system finds first, which is the stand-in, and its calls by name */
static void load(void)
{
	void *library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
	if (!library)
		stop("no Vulkan loader");
#define X(name, result, arguments) \
	name = (result (PORT_VKAPI *) arguments)dlsym(library, #name); \
	if (!name) \
		stop("the loader lacks " #name);
	PORT_VULKAN_CALLS(X)
#undef X
	flush_ranges = (VkResult (PORT_VKAPI *)(VkDevice, uint32_t, const VkMappedMemoryRange *))dlsym(library,
		"vkFlushMappedMemoryRanges");
	invalidate_ranges = (VkResult (PORT_VKAPI *)(VkDevice, uint32_t, const VkMappedMemoryRange *))dlsym(library,
		"vkInvalidateMappedMemoryRanges");
}

/* the instance, the first card it has, and that card's first queue family that draws */
static void open_instance(void)
{
	VkApplicationInfo application;
	VkInstanceCreateInfo info;
	VkQueueFamilyProperties families[16];
	uint32_t count = 1, i;
	load();
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "rules_test";
	application.apiVersion = VK_API_VERSION_1_0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	info.pApplicationInfo = &application;
	if (vkCreateInstance(&info, NULL, &instance) != VK_SUCCESS)
		stop("no instance");
	if (vkEnumeratePhysicalDevices(instance, &count, &physical) < 0 || count != 1)
		stop("no card");
	memset(&card, 0, sizeof(card));
	vkGetPhysicalDeviceProperties(physical, &card);
	count = 16;
	vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families);
	for (i = 0; i < count && !(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT); i++)
		;
	if (i == count)
		stop("no queue that draws");
	family = i;
}

/* Allocate one primary command buffer from the current pool or stop with the caller's diagnostic. */
static VkCommandBuffer allocate_primary(char const *failure)
{
	VkCommandBufferAllocateInfo allocate;
	VkCommandBuffer buffer = NULL;
	memset(&allocate, 0, sizeof(allocate));
	allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate.commandPool = pool;
	allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate.commandBufferCount = 1;
	if (vkAllocateCommandBuffers(device, &allocate, &buffer) != VK_SUCCESS)
		stop(failure);
	return buffer;
}

/* Create a pool for the chosen queue family and allocate its first command buffer. */
static void commands_of_new_pool(void)
{
	VkCommandPoolCreateInfo pool_info;
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	pool_info.queueFamilyIndex = family;
	if (vkCreateCommandPool(device, &pool_info, NULL, &pool) != VK_SUCCESS)
		stop("no command pool");
	commands = allocate_primary("no command buffer");
}

/* Opens the device with a queue, a command buffer and a fence. Returns the result of vkCreateDevice.
   If that call fails, nothing else is made. feature is the place of one feature to ask for (-1: none).
   extension is the name of one extension to ask for (NULL: none). */
static VkResult open_device_with(int feature, char const *extension)
{
	static float const priority = 1.0f;
	port_vk_physical_device_features features;
	VkDeviceQueueCreateInfo queue_info;
	VkDeviceCreateInfo info;
	VkFenceCreateInfo fence_info;
	VkResult result;
	memset(&queue_info, 0, sizeof(queue_info));
	queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	queue_info.queueFamilyIndex = family;
	queue_info.queueCount = 1;
	queue_info.pQueuePriorities = &priority;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	info.queueCreateInfoCount = 1;
	info.pQueueCreateInfos = &queue_info;
	memset(&features, 0, sizeof(features));
	if (feature >= 0)
	{
		features.words[feature] = 1;
		info.pEnabledFeatures = &features;
	}
	if (extension)
	{
		info.enabledExtensionCount = 1;
		info.ppEnabledExtensionNames = &extension;
	}
	result = vkCreateDevice(physical, &info, NULL, &device);
	if (result != VK_SUCCESS)
		return result;
	vkGetDeviceQueue(device, family, 0, &queue);
	vkGetPhysicalDeviceMemoryProperties(physical, &kinds);
	commands_of_new_pool();
	memset(&fence_info, 0, sizeof(fence_info));
	fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	if (vkCreateFence(device, &fence_info, NULL, &fence) != VK_SUCCESS)
		stop("no fence");
	return VK_SUCCESS;
}

static void open_device(void)
{
	if (open_device_with(-1, NULL) != VK_SUCCESS)
		stop("no device");
}

/* the first kind of memory among those allowed with these properties and without those; -1: there is none (kind_of then
   ends the program) */
static int kind_found(uint32_t allowed, VkFlags with, VkFlags without)
{
	uint32_t i;
	for (i = 0; i < kinds.memoryTypeCount; i++)
		if ((allowed & 1u << i) && (kinds.memoryTypes[i].propertyFlags & with) == with &&
			!(kinds.memoryTypes[i].propertyFlags & without))
			return (int)i;
	return -1;
}

/* Returns the first allowed kind of memory with the required properties and none forbidden, or ends the program. */
static uint32_t kind_of(uint32_t allowed, VkFlags with, VkFlags without)
{
	int const kind = kind_found(allowed, with, without);
	if (kind < 0)
		stop("no such kind of memory");
	return (uint32_t)kind;
}

/* Request one allocation and return the result of vkAllocateMemory, including a refusal. */
static VkResult try_allocate_memory(VkDeviceSize size, uint32_t kind, VkDeviceMemory *memory)
{
	VkMemoryAllocateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = size;
	info.memoryTypeIndex = kind;
	return vkAllocateMemory(device, &info, NULL, memory);
}

/* Allocate memory for a case that cannot proceed without it. */
static VkDeviceMemory memory_of(VkDeviceSize size, uint32_t kind)
{
	VkDeviceMemory memory = 0;
	if (try_allocate_memory(size, kind, &memory) != VK_SUCCESS)
		stop("no memory");
	return memory;
}

static VkBuffer buffer_of(VkDeviceSize size, VkFlags uses)
{
	VkBufferCreateInfo info;
	VkBuffer buffer = 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	info.size = size;
	info.usage = uses;
	if (vkCreateBuffer(device, &info, NULL, &buffer) != VK_SUCCESS)
		stop("no buffer");
	return buffer;
}

/* Creates a buffer and binds it to memory of its own. For a copy destination it prefers cached memory
   that meets the other requirements. With simulated memory types, the stand-in reports an uncached copy
   destination when its memory is mapped and cached, coherent memory visible to the host is available. */
static VkBuffer whole_buffer(VkFlags uses, VkFlags with, VkFlags without, VkDeviceMemory *memory)
{
	VkBuffer const buffer = buffer_of(BYTES, uses);
	VkMemoryRequirements needs;
	vkGetBufferMemoryRequirements(device, buffer, &needs);
	if ((uses & VK_BUFFER_USAGE_TRANSFER_DST_BIT) && kind_found(needs.memoryTypeBits, with | CACHED, without) >= 0)
		with |= CACHED;
	*memory = memory_of(needs.size, kind_of(needs.memoryTypeBits, with, without));
	if (vkBindBufferMemory(device, buffer, *memory, 0) != VK_SUCCESS)
		stop("the buffer was not put into its memory");
	return buffer;
}

/* Asks for an image of SIDE by SIDE with one level in this layout. Returns the result of vkCreateImage.
   image_of ends the program unless the image was made. */
static VkResult image_made(uint32_t format, VkFlags uses, uint32_t layout, VkImage *image)
{
	VkImageCreateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	info.imageType = VK_IMAGE_TYPE_2D;
	info.format = format;
	info.extent.width = SIDE;
	info.extent.height = SIDE;
	info.extent.depth = 1;
	info.mipLevels = 1;
	info.arrayLayers = 1;
	info.samples = VK_SAMPLE_COUNT_1_BIT;
	info.tiling = VK_IMAGE_TILING_OPTIMAL;
	info.usage = uses;
	info.initialLayout = layout;
	return vkCreateImage(device, &info, NULL, image);
}

static VkImage image_of(uint32_t format, VkFlags uses)
{
	VkImage image = 0;
	if (image_made(format, uses, VK_IMAGE_LAYOUT_UNDEFINED, &image) != VK_SUCCESS)
		stop("no image");
	return image;
}

/* an image in a piece of memory of its own, the first kind it allows */
static VkImage whole_image(uint32_t format, VkFlags uses, VkDeviceMemory *memory)
{
	VkImage const image = image_of(format, uses);
	VkMemoryRequirements needs;
	vkGetImageMemoryRequirements(device, image, &needs);
	*memory = memory_of(needs.size, kind_of(needs.memoryTypeBits, 0, 0));
	if (vkBindImageMemory(device, image, *memory, 0) != VK_SUCCESS)
		stop("the image was not put into its memory");
	return image;
}

/* the card's depth and stencil format */
static uint32_t depth_format(void)
{
	VkFormatProperties uses;
	memset(&uses, 0, sizeof(uses));
	vkGetPhysicalDeviceFormatProperties(physical, VK_FORMAT_D24_UNORM_S8_UINT, &uses);
	return uses.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT ? VK_FORMAT_D24_UNORM_S8_UINT :
		VK_FORMAT_D32_SFLOAT_S8_UINT;
}

static void begin(void)
{
	VkCommandBufferBeginInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (vkBeginCommandBuffer(commands, &info) != VK_SUCCESS)
		stop("the commands were not begun");
}

/* Submit the command buffer without waiting and return the queue's result. */
static VkResult submit_commands(VkFence completion)
{
	VkSubmitInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	info.commandBufferCount = 1;
	info.pCommandBuffers = &commands;
	return vkQueueSubmit(queue, 1, &info, completion);
}

/* Finish recording and submit the commands, leaving the wait to the caller. */
static void end_and_submit(void)
{
	if (vkEndCommandBuffer(commands) != VK_SUCCESS || submit_commands(fence) != VK_SUCCESS)
		stop("the commands were not taken");
}

/* Submit the commands, wait for completion and reset the fence for the next submission. */
static void run(void)
{
	end_and_submit();
	if (vkWaitForFences(device, 1, &fence, 1, 20ull * NS_PER_SECOND) != VK_SUCCESS ||
		vkResetFences(device, 1, &fence) != VK_SUCCESS)
		stop("the commands did not end");
}

/* the image's change of layout as the next command: of these parts of it and so many levels, between these two uses */
static void layout_parts(VkImage image, VkFlags parts, uint32_t from, uint32_t to, VkFlags from_stage, VkFlags from_access,
	VkFlags to_stage, VkFlags to_access, uint32_t levels)
{
	VkImageMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.srcAccessMask = from_access;
	barrier.dstAccessMask = to_access;
	barrier.oldLayout = from;
	barrier.newLayout = to;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	barrier.subresourceRange.aspectMask = parts;
	barrier.subresourceRange.levelCount = levels;
	barrier.subresourceRange.layerCount = 1;
	vkCmdPipelineBarrier(commands, from_stage, to_stage, 0, 0, NULL, 0, NULL, 1, &barrier);
}

/* a new image's first layout, for copies into it */
static void layout_first(VkImage image, VkFlags parts)
{
	layout_parts(image, parts, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, STAGE_TOP, 0, STAGE_TRANSFER,
		ACCESS_TRANSFER_WRITE, 1);
}

/* Changes the image's layout so a copy can read from it. Passing UNDEFINED as the old
   layout discards its contents, as rule_content requires. */
static void layout_out(VkImage image, VkFlags parts, uint32_t from)
{
	layout_parts(image, parts, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, STAGE_TRANSFER, ACCESS_TRANSFER_WRITE,
		STAGE_TRANSFER, ACCESS_TRANSFER_READ, 1);
}

/* Record the first layout change of a colour image for reads by the fragment shader. */
static void layout_for_shader_read(VkImage image)
{
	layout_parts(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		STAGE_TOP, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, 1);
}

/* the whole of an image's first level, the parts asked for, from the start of a buffer */
static void region_of(VkBufferImageCopy *region, VkFlags parts)
{
	memset(region, 0, sizeof(*region));
	region->imageSubresource.aspectMask = parts;
	region->imageSubresource.layerCount = 1;
	region->imageExtent.width = SIDE;
	region->imageExtent.height = SIDE;
	region->imageExtent.depth = 1;
}

static void copy_in(VkBuffer buffer, VkImage image, VkFlags parts, uint32_t layout)
{
	VkBufferImageCopy region;
	region_of(&region, parts);
	vkCmdCopyBufferToImage(commands, buffer, image, layout, 1, &region);
}

/* Record the initial layout change and the copy into a new colour image in the current command buffer. */
static void record_image_upload(VkBuffer buffer, VkImage image)
{
	layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
	copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
}

static void copy_out(VkImage image, VkBuffer buffer)
{
	VkBufferImageCopy region;
	region_of(&region, VK_IMAGE_ASPECT_COLOR_BIT);
	vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &region);
}

/* what a copy wrote into a buffer is the processor's to read */
static void to_processor(VkBuffer buffer)
{
	buffer_barrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = BARRIER_OF_BUFFER;
	barrier.src = ACCESS_TRANSFER_WRITE;
	barrier.dst = ACCESS_HOST_READ;
	barrier.from_family = VK_QUEUE_FAMILY_IGNORED;
	barrier.to_family = VK_QUEUE_FAMILY_IGNORED;
	barrier.buffer = buffer;
	barrier.size = BYTES;
	vkCmdPipelineBarrier(commands, STAGE_TRANSFER, STAGE_HOST, 0, 0, NULL, 1, &barrier, 0, NULL);
}

/* Describe a mapped range starting at the first byte of the allocation. */
static VkMappedMemoryRange make_mapped_range(VkDeviceMemory memory, VkDeviceSize size)
{
	VkMappedMemoryRange range = { 0 };
	range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
	range.memory = memory;
	range.size = size;
	return range;
}

/* a buffer's bytes written by the processor and flushed if asked. It stays mapped */
static void fill(VkDeviceMemory memory, int flush)
{
	void *at = NULL;
	if (vkMapMemory(device, memory, 0, BYTES, 0, &at) != VK_SUCCESS || !at)
		stop("the memory was not mapped");
	memset(at, 0x5a, BYTES);
	if (flush)
	{
		VkMappedMemoryRange const range = make_mapped_range(memory, BYTES);
		if (!flush_ranges || flush_ranges(device, 1, &range) != VK_SUCCESS)
			stop("the memory was not flushed");
	}
}

/* Make the card's writes to the mapped buffer visible to the processor. */
static void invalidate_buffer_memory(VkDeviceMemory memory)
{
	VkMappedMemoryRange const range = make_mapped_range(memory, BYTES);
	if (!invalidate_ranges || invalidate_ranges(device, 1, &range) != VK_SUCCESS)
		stop("the memory was not asked to be seen");
}

/* What module_of's shader does. The stand-in must report the step of SUM, REMAINDER and OPEN_CLAMP.
   It must not report the step of OWN_SUM and CLAMP.
   NO_STEP: nothing.
   SUM: a plain sum of two floats.
   OWN_SUM: the same sum, marked NoContraction as a step of its own.
   REMAINDER: a signed remainder.
   OPEN_CLAMP: a float held within bounds by FClamp, which leaves its answer for NaN open.
   CLAMP: the same by NClamp, which does not leave it open. */
enum { NO_STEP, SUM, OWN_SUM, REMAINDER, OPEN_CLAMP, CLAMP };

/* a compute shader with one such step and groups of ACROSS by DOWN, as the words of SPIR-V 1.0; WIDE: it names the
   capability of 64-bit integers. An instruction's first word is how many words it has and its number */
static VkShaderModule module_of(uint32_t across, uint32_t down, int wide, int step)
{
	uint32_t words[96], n = 0;
	VkShaderModuleCreateInfo info;
	VkShaderModule module = 0;
	/* the head */
	words[n++] = 0x07230203;                    /* SPIR-V */
	words[n++] = 0x00010000;                    /* 1.0 */
	words[n++] = 0;
	words[n++] = 13;                            /* the names end below 13 */
	words[n++] = 0;
	/* what it needs, and how it is started */
	words[n++] = 2u << 16 | 17, words[n++] = 1;             /* OpCapability Shader */
	if (wide)
		words[n++] = 2u << 16 | 17, words[n++] = 11;        /* OpCapability Int64 */
	/* %11 = OpExtInstImport "GLSL.std.450" */
	words[n++] = 6u << 16 | 11, words[n++] = 11;
	words[n++] = 0x4c534c47, words[n++] = 0x6474732e, words[n++] = 0x3035342e, words[n++] = 0;
	words[n++] = 3u << 16 | 14, words[n++] = 0, words[n++] = 1;             /* OpMemoryModel Logical GLSL450 */
	/* OpEntryPoint GLCompute %3 "main" */
	words[n++] = 5u << 16 | 15, words[n++] = 5, words[n++] = 3, words[n++] = 0x6e69616d, words[n++] = 0;
	/* OpExecutionMode %3 LocalSize */
	words[n++] = 6u << 16 | 16, words[n++] = 3, words[n++] = 17, words[n++] = across, words[n++] = down, words[n++] = 1;
	if (step == OWN_SUM)
		words[n++] = 3u << 16 | 71, words[n++] = 7, words[n++] = 42;        /* OpDecorate %7 NoContraction */
	/* its types and constants */
	words[n++] = 2u << 16 | 19, words[n++] = 1;             /* %1 = OpTypeVoid */
	words[n++] = 3u << 16 | 22, words[n++] = 5, words[n++] = 32;            /* %5 = OpTypeFloat 32 */
	words[n++] = 4u << 16 | 43, words[n++] = 5, words[n++] = 6, words[n++] = 0x3f800000;    /* %6 = OpConstant %5 1 */
	words[n++] = 4u << 16 | 21, words[n++] = 8, words[n++] = 32, words[n++] = 1;            /* %8 = OpTypeInt 32 1 */
	words[n++] = 4u << 16 | 43, words[n++] = 8, words[n++] = 9, words[n++] = 1;             /* %9 = OpConstant %8 1 */
	words[n++] = 3u << 16 | 33, words[n++] = 2, words[n++] = 1;             /* %2 = OpTypeFunction %1 */
	/* its one function: %3 = OpFunction %1 None %2 */
	words[n++] = 5u << 16 | 54, words[n++] = 1, words[n++] = 3, words[n++] = 0, words[n++] = 2;
	words[n++] = 2u << 16 | 248, words[n++] = 4;            /* %4 = OpLabel */
	if (step == REMAINDER)
		/* %10 = OpSMod %8 %9 %9 */
		words[n++] = 5u << 16 | 139, words[n++] = 8, words[n++] = 10, words[n++] = 9, words[n++] = 9;
	else if (step == OPEN_CLAMP || step == CLAMP)
		/* %12 = OpExtInst %5 %11 NClamp (81) or FClamp (43) %6 %6 %6 */
		words[n++] = 8u << 16 | 12, words[n++] = 5, words[n++] = 12, words[n++] = 11, words[n++] = step == CLAMP ? 81 : 43,
			words[n++] = 6, words[n++] = 6, words[n++] = 6;
	else if (step == SUM || step == OWN_SUM)
		/* %7 = OpFAdd %5 %6 %6 */
		words[n++] = 5u << 16 | 129, words[n++] = 5, words[n++] = 7, words[n++] = 6, words[n++] = 6;
	words[n++] = 1u << 16 | 253;                            /* OpReturn */
	words[n++] = 1u << 16 | 56;                             /* OpFunctionEnd */
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = n * 4;
	info.pCode = words;
	if (vkCreateShaderModule(device, &info, NULL, &module) != VK_SUCCESS)
		stop("no shader module");
	return module;
}

/* Create a sampler, optionally enabling anisotropy up to 2 for textures viewed at a slant. */
static VkSampler sampler_of(int anisotropy)
{
	VkSamplerCreateInfo info;
	VkSampler sampler = 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	info.maxAnisotropy = 1.0f;
	if (anisotropy)
	{
		info.anisotropyEnable = 1;
		info.maxAnisotropy = 2.0f;
	}
	if (vkCreateSampler(device, &info, NULL, &sampler) != VK_SUCCESS)
		stop("no sampler");
	return sampler;
}

static VkQueryPool queries_of(uint32_t count)
{
	VkQueryPoolCreateInfo info;
	VkQueryPool queries = 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
	info.queryType = VK_QUERY_TYPE_OCCLUSION;
	info.queryCount = count;
	if (vkCreateQueryPool(device, &info, NULL, &queries) != VK_SUCCESS)
		stop("no queries");
	return queries;
}

/* Creates a render pass for one color image and returns the result of vkCreateRenderPass.
   On success, *pass holds the new handle. The pass loads the image from first_layout.
   access specifies the preceding access at the color attachment output stage. */
static VkResult pass_made(uint32_t first_layout, VkFlags access, VkRenderPass *pass)
{
	VkAttachmentDescription attachment;
	VkAttachmentReference reference;
	VkSubpassDescription subpass;
	VkSubpassDependency order;
	VkRenderPassCreateInfo info;
	memset(&attachment, 0, sizeof(attachment));
	attachment.format = VK_FORMAT_B8G8R8A8_UNORM;
	attachment.samples = VK_SAMPLE_COUNT_1_BIT;
	attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	attachment.initialLayout = first_layout;
	attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	reference.attachment = 0;
	reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	memset(&subpass, 0, sizeof(subpass));
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 1;
	subpass.pColorAttachments = &reference;
	memset(&order, 0, sizeof(order));
	order.srcSubpass = VK_SUBPASS_EXTERNAL;
	order.srcStageMask = STAGE_COLOUR;
	order.srcAccessMask = access;
	order.dstStageMask = STAGE_COLOUR;
	order.dstAccessMask = ACCESS_COLOUR_WRITE;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	info.attachmentCount = 1;
	info.pAttachments = &attachment;
	info.subpassCount = 1;
	info.pSubpasses = &subpass;
	info.dependencyCount = 1;
	info.pDependencies = &order;
	return vkCreateRenderPass(device, &info, NULL, pass);
}

/* Makes a pipeline layout of so many sets (at most 16) and so many bytes of push constants, then destroys it.
   Returns the result of vkCreatePipelineLayout. */
static VkResult layout_made(uint32_t sets, uint32_t pushed)
{
	VkDescriptorSetLayoutCreateInfo set_info;
	VkDescriptorSetLayout set = 0, list[16];
	VkPipelineLayout layout = 0;
	VkPushConstantRange range;
	VkPipelineLayoutCreateInfo info;
	VkResult result;
	uint32_t i;
	memset(&set_info, 0, sizeof(set_info));
	set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	if (vkCreateDescriptorSetLayout(device, &set_info, NULL, &set) != VK_SUCCESS)
		stop("no set layout");
	for (i = 0; i < 16; i++)
		list[i] = set;
	range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
	range.offset = 0;
	range.size = pushed;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	info.setLayoutCount = sets;
	info.pSetLayouts = list;
	info.pushConstantRangeCount = pushed ? 1 : 0;
	info.pPushConstantRanges = &range;
	result = vkCreatePipelineLayout(device, &info, NULL, &layout);
	if (result == VK_SUCCESS)
		vkDestroyPipelineLayout(device, layout, NULL);
	vkDestroyDescriptorSetLayout(device, set, NULL);
	return result;
}

/* Create a layout with one descriptor visible to the fragment shader. */
static VkDescriptorSetLayout make_set_layout(uint32_t type)
{
	VkDescriptorSetLayoutBinding binding;
	VkDescriptorSetLayoutCreateInfo info;
	VkDescriptorSetLayout layout = 0;
	memset(&binding, 0, sizeof(binding));
	binding.descriptorType = type;
	binding.descriptorCount = 1;
	binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	info.bindingCount = 1;
	info.pBindings = &binding;
	if (vkCreateDescriptorSetLayout(device, &info, NULL, &layout) != VK_SUCCESS)
		stop("no pool of sets");
	return layout;
}

/* Create a pool with separate limits on sets and descriptors of the requested type. */
static VkDescriptorPool make_descriptor_pool(uint32_t type, uint32_t sets_most, uint32_t descriptors_most)
{
	VkDescriptorPoolSize size;
	VkDescriptorPoolCreateInfo info;
	VkDescriptorPool sets = 0;
	size.type = type;
	size.descriptorCount = descriptors_most;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	info.maxSets = sets_most;
	info.poolSizeCount = 1;
	info.pPoolSizes = &size;
	if (vkCreateDescriptorPool(device, &info, NULL, &sets) != VK_SUCCESS)
		stop("no pool of sets");
	return sets;
}

/* Request one set and return the result of vkAllocateDescriptorSets. The stand-in refuses a full pool. */
static VkResult allocate_one_set(VkDescriptorPool sets, VkDescriptorSetLayout layout, VkDescriptorSet *set)
{
	VkDescriptorSetAllocateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	info.descriptorPool = sets;
	info.descriptorSetCount = 1;
	info.pSetLayouts = &layout;
	return vkAllocateDescriptorSets(device, &info, set);
}

/* Ask for two uniform buffer sets and return the second result. Resetting the pool must restore its capacity. */
static VkResult sets_asked(uint32_t sets_most, uint32_t buffers_most)
{
	VkDescriptorSetLayout const layout = make_set_layout(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
	VkDescriptorPool const sets = make_descriptor_pool(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sets_most, buffers_most);
	VkDescriptorSet set = 0;
	VkResult result;
	if (allocate_one_set(sets, layout, &set) != VK_SUCCESS)
		stop("no set");
	result = allocate_one_set(sets, layout, &set);
	if (vkResetDescriptorPool(device, sets, 0) != VK_SUCCESS || allocate_one_set(sets, layout, &set) != VK_SUCCESS)
		stop("no set from the pool emptied");
	vkDestroyDescriptorPool(device, sets, NULL);
	vkDestroyDescriptorSetLayout(device, layout, NULL);
	return result;
}

/* what main has open, given back */
static void all_back(void)
{
	vkDeviceWaitIdle(device);
	if (fence)
		vkDestroyFence(device, fence, NULL);
	vkDestroyCommandPool(device, pool, NULL);
	vkDestroyDevice(device, NULL);
	vkDestroyInstance(instance, NULL);
}

/* Tests the order of two command buffers recorded side by side. Normally the first buffer
   fills the image and the frame's buffer changes its layout. They run in that order.
   With FRAME_FIRST, the frame fills the image and the buffer due to run first changes its
   layout. This breaks the rule against using an image the frame already uses. The stand-in
   detects it while recording, so this case stops before submission.
   With SWAPPED, the commands stay in their normal buffers but the submission reverses them. */
static void ahead_of_frame(VkBuffer buffer, VkImage image, int frame_first, int swapped)
{
	VkCommandBuffer const frame = commands;
	VkCommandBuffer const ahead = allocate_primary("no second command buffer");
	VkCommandBuffer given[2];
	VkSubmitInfo info;
	begin();
	if (frame_first)
		record_image_upload(buffer, image);
	commands = ahead;
	begin();
	if (!frame_first)
	{
		record_image_upload(buffer, image);
		commands = frame;
	}
	layout_out(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	commands = frame;
	if (vkEndCommandBuffer(frame) != VK_SUCCESS || vkEndCommandBuffer(ahead) != VK_SUCCESS)
		stop("the commands were not ended");
	/* With frame_first the stand-in detects the fault while recording.
	   The swapped case needs a submission for it to check the order. */
	if (frame_first)
		return;
	given[swapped] = ahead;
	given[!swapped] = frame;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	info.commandBufferCount = 2;
	info.pCommandBuffers = given;
	printf("result %d\n", (int)vkQueueSubmit(queue, 1, &info, 0));
	vkDeviceWaitIdle(device);
}

/* Return a descriptor set with one binding. Store the pipeline layout that uses
   this set's descriptor set layout in *pipeline_layout.
   These binding tests create the pipeline layout before asking for the pool. */
static VkDescriptorSet set_of_one(uint32_t type, VkPipelineLayout *pipeline_layout)
{
	VkDescriptorSetLayout const layout = make_set_layout(type);
	VkPipelineLayoutCreateInfo info;
	VkDescriptorPool sets;
	VkDescriptorSet set = 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	info.setLayoutCount = 1;
	info.pSetLayouts = &layout;
	if (vkCreatePipelineLayout(device, &info, NULL, pipeline_layout) != VK_SUCCESS)
		stop("no pool of sets");
	sets = make_descriptor_pool(type, 1, 1);
	if (allocate_one_set(sets, layout, &set) != VK_SUCCESS)
		stop("no set");
	return set;
}

/* Each rule_ function from here on runs one or more cases of the list at the end. Its parameter is the
   variant that the case's line gives: which of its ways to break the rule, where it has several.
   A function with two ways names the parameter after the second (stale, below, past).
   A function with one way does not use it. */

/* a set with a texture's place that nothing was written to, bound for drawing */
static void rule_empty_place(int variant)
{
	VkPipelineLayout pipeline_layout = 0;
	VkDescriptorSet const set = set_of_one(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &pipeline_layout);
	begin();
	vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout, 0, 1, &set, 0, NULL);
}

/* ---- what a card refuses when the device is opened ---- */

/* 64-bit floats in shaders, which a card may not have */
static void rule_feature_refused(int variant)
{
	printf("result %d\n", (int)open_device_with(PORT_VK_FEATURE_SHADER_FLOAT64, NULL));
}

static void rule_extension_refused(int variant)
{
	printf("result %d\n", (int)open_device_with(-1, "VK_EXT_rasterization_order_attachment_access"));
}

/* ---- every rule kept ---- */

struct copy_resources
{
	VkDeviceMemory source_memory, destination_memory, image_memory;
	VkBuffer source, destination;
	VkImage image;
};

/* Allocate two transfer buffers with the requested memory properties and an image between them. */
static struct copy_resources make_copy_resources(uint32_t format, VkFlags required, VkFlags forbidden)
{
	struct copy_resources copy = { 0 };
	copy.source = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, required, forbidden, &copy.source_memory);
	copy.destination = whole_buffer(VK_BUFFER_USAGE_TRANSFER_DST_BIT, required, forbidden, &copy.destination_memory);
	copy.image = whole_image(format, USE_FROM | USE_INTO, &copy.image_memory);
	return copy;
}

/* Begin recording and copy the source buffer into the new image. */
static void record_copy_in(struct copy_resources const *copy)
{
	begin();
	record_image_upload(copy->source, copy->image);
}

/* Copy the image to the destination buffer and wait for completion. Noncoherent memory still needs invalidation. */
static void copy_back_and_wait(struct copy_resources const *copy)
{
	layout_out(copy->image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	copy_out(copy->image, copy->destination);
	to_processor(copy->destination);
	run();
}

/* Destroy the image and both buffers before freeing their memory. */
static void destroy_copy_resources(struct copy_resources const *copy)
{
	vkDestroyImage(device, copy->image, NULL);
	vkDestroyBuffer(device, copy->destination, NULL);
	vkDestroyBuffer(device, copy->source, NULL);
	vkFreeMemory(device, copy->image_memory, NULL);
	vkFreeMemory(device, copy->destination_memory, NULL);
	vkFreeMemory(device, copy->source_memory, NULL);
}

/* Check a round trip from the source buffer through an image to the destination, then free everything in order.
   With stale set, both buffers use noncoherent memory. Flush the source before the copy and invalidate
   the destination before reading it. */
static void rule_clean(int stale)
{
	VkFlags const required = stale ? SEEN : SEEN | COHERENT;
	VkFlags const forbidden = stale ? COHERENT : 0;
	struct copy_resources const copy = make_copy_resources(VK_FORMAT_R8G8B8A8_UNORM, required, forbidden);
	void *at = NULL;
	fill(copy.source_memory, stale);
	record_copy_in(&copy);
	copy_back_and_wait(&copy);
	if (vkMapMemory(device, copy.destination_memory, 0, BYTES, 0, &at) != VK_SUCCESS || !at)
		stop("the second buffer was not mapped");
	if (stale)
		invalidate_buffer_memory(copy.destination_memory);
	printf("%s rules the bytes copied into the image and out of it are the ones written\n",
		((unsigned char *)at)[0] == 0x5a && ((unsigned char *)at)[BYTES - 1] == 0x5a ? "PASS" : "FAIL");
	vkUnmapMemory(device, copy.destination_memory);
	vkUnmapMemory(device, copy.source_memory);
	destroy_copy_resources(&copy);
}

/* ---- an object named after it was destroyed, or a buffer used without memory ---- */

struct image_upload
{
	VkDeviceMemory source_memory, image_memory;
	VkBuffer source;
	VkImage image;
};

/* Allocate the source and image and begin recording up to the point just before the copy. */
static struct image_upload begin_upload(VkFlags buffer_uses)
{
	struct image_upload upload = { 0 };
	upload.source = whole_buffer(buffer_uses, SEEN | COHERENT, 0, &upload.source_memory);
	upload.image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &upload.image_memory);
	begin();
	layout_first(upload.image, VK_IMAGE_ASPECT_COLOR_BIT);
	return upload;
}

static void rule_buffer_gone(int variant)
{
	struct image_upload const upload = begin_upload(VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	vkDestroyBuffer(device, upload.source, NULL);
	copy_in(upload.source, upload.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
}

static void rule_image_gone(int variant)
{
	VkDeviceMemory image_memory = 0;
	VkImage image = 0;
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &image_memory);
	begin();
	vkDestroyImage(device, image, NULL);
	layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
}

static void rule_memory_gone(int variant)
{
	struct image_upload const upload = begin_upload(VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	vkFreeMemory(device, upload.source_memory, NULL);
	copy_in(upload.source, upload.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
}

/* Leave the source unbound so the stand-in sees a buffer without memory. */
static void rule_no_memory(int variant)
{
	VkDeviceMemory image_memory = 0;
	VkBuffer buffer = 0;
	VkImage image = 0;
	buffer = buffer_of(BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &image_memory);
	begin();
	record_image_upload(buffer, image);
}

/* Describe a 2D colour view of the image's only level and layer. */
static VkImageViewCreateInfo make_colour_view_info(VkImage image, uint32_t format)
{
	VkImageViewCreateInfo info = { 0 };
	info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	info.image = image;
	info.viewType = VK_IMAGE_VIEW_TYPE_2D;
	info.format = format;
	info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	info.subresourceRange.levelCount = 1;
	info.subresourceRange.layerCount = 1;
	return info;
}

static void rule_view_of_gone(int variant)
{
	VkDeviceMemory image_memory = 0;
	VkImage image = 0;
	VkImageViewCreateInfo info;
	VkImageView view = 0;
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_SAMPLED | USE_INTO, &image_memory);
	vkDestroyImage(device, image, NULL);
	info = make_colour_view_info(image, VK_FORMAT_R8G8B8A8_UNORM);
	printf("result %d\n", (int)vkCreateImageView(device, &info, NULL, &view));
}

static void rule_fence_gone(int variant)
{
	vkDestroyFence(device, fence, NULL);
	printf("result %d\n", (int)vkWaitForFences(device, 1, &fence, 1, 0));
	fence = 0;
}

/* ---- memory ---- */

static void rule_map_twice(int variant)
{
	VkDeviceMemory memory = 0;
	void *at = NULL;
	(void)whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &memory);
	vkMapMemory(device, memory, 0, BYTES, 0, &at);
	printf("result %d\n", (int)vkMapMemory(device, memory, 0, BYTES, 0, &at));
}

/* Requests a mapping that extends past the allocation. Both variants start 64 bytes in.
   The first asks for the full allocation size. With below set, the unsigned size wraps
   to 2^64 - 16, so adding the offset would wrap again. */
static void rule_map_past(int below)
{
	VkDeviceMemory memory = 0;
	VkBuffer buffer = 0;
	VkMemoryRequirements needs;
	void *at = NULL;
	buffer = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &memory);
	vkGetBufferMemoryRequirements(device, buffer, &needs);
	printf("result %d\n", (int)vkMapMemory(device, memory, 64, below ? (VkDeviceSize)0 - 16 : needs.size, 0, &at));
}

static void rule_unmap_unmapped(int variant)
{
	VkDeviceMemory memory = 0;
	(void)whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &memory);
	vkUnmapMemory(device, memory);
}

static void rule_put_twice(int variant)
{
	VkDeviceMemory original_memory = 0, replacement_memory = 0;
	VkBuffer buffer = 0;
	VkMemoryRequirements needs;
	buffer = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &original_memory);
	vkGetBufferMemoryRequirements(device, buffer, &needs);
	replacement_memory = memory_of(needs.size, kind_of(needs.memoryTypeBits, SEEN | COHERENT, 0));
	printf("result %d\n", (int)vkBindBufferMemory(device, buffer, replacement_memory, 0));
}

static void rule_put_unasked(int variant)
{
	VkDeviceMemory memory = 0;
	VkBuffer buffer = 0, like = 0;
	VkMemoryRequirements needs;
	/* (the size and the kind are taken from a buffer like it) */
	like = buffer_of(BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	vkGetBufferMemoryRequirements(device, like, &needs);
	buffer = buffer_of(BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	memory = memory_of(needs.size, kind_of(needs.memoryTypeBits, SEEN | COHERENT, 0));
	vkBindBufferMemory(device, buffer, memory, 0);
}

static void rule_put_askew(int variant)
{
	VkDeviceMemory memory = 0;
	VkBuffer buffer = 0;
	VkMemoryRequirements needs;
	buffer = buffer_of(BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	vkGetBufferMemoryRequirements(device, buffer, &needs);
	memory = memory_of(needs.size + 4096, kind_of(needs.memoryTypeBits, SEEN | COHERENT, 0));
	if (needs.alignment < 2)
		stop("this card puts a buffer anywhere");
	vkBindBufferMemory(device, buffer, memory, 1);
}

/* Tries to bind a buffer at an offset that leaves too little room for it.
   The allocation fits the buffer exactly at offset zero. The usual offset is four
   alignment units. With below set, subtracting those units from zero gives a huge
   unsigned offset. */
static void rule_put_short(int below)
{
	VkDeviceMemory memory = 0;
	VkBuffer buffer = 0;
	VkMemoryRequirements needs;
	buffer = buffer_of(BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	vkGetBufferMemoryRequirements(device, buffer, &needs);
	memory = memory_of(needs.size, kind_of(needs.memoryTypeBits, SEEN | COHERENT, 0));
	vkBindBufferMemory(device, buffer, memory, below ? (VkDeviceSize)0 - needs.alignment * 4 : needs.alignment * 4);
}

/* an image in memory the processor sees, on a card whose images lie
   in its own alone */
static void rule_kind_wrong(int variant)
{
	VkDeviceMemory memory = 0;
	VkImage image = 0;
	VkMemoryRequirements needs;
	image = image_of(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO);
	vkGetImageMemoryRequirements(device, image, &needs);
	memory = memory_of(needs.size, kind_of(~needs.memoryTypeBits, SEEN | COHERENT, 0));
	vkBindImageMemory(device, image, memory, 0);
}

/* an image in the memory a phone keeps for protected films */
static void rule_kind_protected(int variant)
{
	VkImage const image = image_of(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO);
	VkMemoryRequirements needs;
	vkGetImageMemoryRequirements(device, image, &needs);
	vkBindImageMemory(device, image, memory_of(needs.size, kind_of(needs.memoryTypeBits, PROTECTED, 0)), 0);
}

/* Tests whether the stand-in reports an image and a buffer that share one allocation.
   It reports this when the card's bufferImageGranularity exceeds one byte.
   The buffer starts at the first aligned offset after the image. */
static void rule_one_piece(int variant)
{
	VkDeviceMemory memory = 0;
	VkBuffer buffer = 0;
	VkImage image = 0;
	VkMemoryRequirements needs;
	VkMemoryRequirements image_needs;
	VkDeviceSize place;
	image = image_of(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO);
	vkGetImageMemoryRequirements(device, image, &image_needs);
	buffer = buffer_of(BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	vkGetBufferMemoryRequirements(device, buffer, &needs);
	place = (image_needs.size + needs.alignment - 1) / needs.alignment * needs.alignment;
	memory = memory_of(place + needs.size, kind_of(image_needs.memoryTypeBits & needs.memoryTypeBits, 0, 0));
	vkBindImageMemory(device, image, memory, 0);
	vkBindBufferMemory(device, buffer, memory, place);
}

/* Omit one of rule_clean's steps for noncoherent memory. With unseen set, skip the destination
   invalidation. Otherwise skip the source flush and stop after recording the first copy. */
static void rule_stale(int unseen)
{
	struct copy_resources const copy = make_copy_resources(VK_FORMAT_R8G8B8A8_UNORM, SEEN, COHERENT);
	fill(copy.source_memory, unseen);   /* Only the unseen case flushes the source. */
	record_copy_in(&copy);
	if (!unseen)
		return;
	copy_back_and_wait(&copy);
	/* Free the destination without invalidating its memory. */
	vkDestroyBuffer(device, copy.destination, NULL);
	vkFreeMemory(device, copy.destination_memory, NULL);
}

/* ---- an image's content, its layouts and its parts ---- */

/* Tests a copy from an image with no valid contents. With given_up set, the test
   writes the image and then discards its contents by changing the layout.
   Otherwise it never writes the image. */
static void rule_content(int given_up)
{
	struct copy_resources const copy = make_copy_resources(VK_FORMAT_R8G8B8A8_UNORM, SEEN | COHERENT, 0);
	begin();
	layout_first(copy.image, VK_IMAGE_ASPECT_COLOR_BIT);
	if (given_up)
		copy_in(copy.source, copy.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	/* (from no layout: what the image held is given up) */
	layout_out(copy.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED);
	copy_out(copy.image, copy.destination);
}

/* a barrier of the depth alone of a depth and stencil image, or a copy into both of its parts at once */
static void rule_parts(int both)
{
	VkDeviceMemory source_memory = 0, image_memory = 0;
	VkBuffer buffer = 0;
	VkImage image = 0;
	buffer = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &source_memory);
	image = whole_image(depth_format(), USE_INTO | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, &image_memory);
	begin();
	if (!both)
		layout_first(image, VK_IMAGE_ASPECT_DEPTH_BIT);
	else
	{
		layout_first(image, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
		copy_in(buffer, image, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	}
}

/* a barrier of no level at all, where the image has one */
static void rule_part_of_levels(int variant)
{
	VkDeviceMemory image_memory = 0;
	VkImage image = 0;
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &image_memory);
	begin();
	layout_parts(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		STAGE_TOP, 0, STAGE_TRANSFER, ACCESS_TRANSFER_WRITE, 0);
}

/* a color attachment write, which the copies' stage never makes */
static void rule_access_of_no_stage(int variant)
{
	VkDeviceMemory image_memory = 0;
	VkImage image = 0;
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &image_memory);
	begin();
	layout_parts(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		STAGE_TRANSFER, ACCESS_COLOUR_WRITE, STAGE_TRANSFER, ACCESS_TRANSFER_WRITE, 1);
}

/* Tests a barrier that names the compute shader stage. The stand-in must report it
   when the queue supports only drawing and accept it when the queue also supports compute. */
static void rule_stage_of_no_queue(int variant)
{
	VkMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
	barrier.dstAccessMask = ACCESS_TRANSFER_READ;
	begin();
	vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, STAGE_TRANSFER, 0, 1, &barrier, 0, NULL, 0,
		NULL);
}

/* Changes an image to the layout that shaders read in, although it was made only as a copy destination. */
static void rule_layout_not_made_for(int variant)
{
	VkDeviceMemory image_memory = 0;
	VkImage image = 0;
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &image_memory);
	begin();
	layout_for_shader_read(image);
}

/* Asks for a new image that starts in the layout for copies into it.
   The stand-in reports any initial layout other than UNDEFINED or PREINITIALIZED.
   It still passes the request to the driver. */
static void rule_layout_of_its_own(int variant)
{
	VkImage image = 0;
	printf("result %d\n", (int)image_made(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &image));
}

/* Copies out of a buffer that was made only as a copy destination. */
static void rule_copy_not_made_for(int variant)
{
	struct image_upload const upload = begin_upload(VK_BUFFER_USAGE_TRANSFER_DST_BIT);
	copy_in(upload.source, upload.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
}

static void rule_copy_wrong_layout(int variant)
{
	VkDeviceMemory source_memory = 0, image_memory = 0;
	VkBuffer buffer = 0;
	VkImage image = 0;
	buffer = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &source_memory);
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO | USE_SAMPLED, &image_memory);
	begin();
	layout_for_shader_read(image);
	copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

/* Copies one image into another one row too low, so that the copy ends a row past the other's edge.
   The stand-in reports the copy and still passes it on. The software driver accepts it. */
static void rule_image_copy_past(int variant)
{
	VkDeviceMemory buffer_memory = 0, source_memory = 0, destination_memory = 0;
	VkBuffer buffer = 0;
	VkImage image = 0, into = 0;
	VkImageCopy region;
	buffer = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &buffer_memory);
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_FROM | USE_INTO, &source_memory);
	into = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &destination_memory);
	begin();
	layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
	layout_first(into, VK_IMAGE_ASPECT_COLOR_BIT);
	copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	layout_out(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	memset(&region, 0, sizeof(region));
	region.srcSubresource.aspectMask = region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.srcSubresource.layerCount = region.dstSubresource.layerCount = 1;
	region.dstOffset.y = 1;
	region.extent.width = region.extent.height = SIDE;
	region.extent.depth = 1;
	vkCmdCopyImage(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, into, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
}

/* an image with a byte a pixel copied into the end of a buffer: its last pixel is the buffer's last byte, or PAST it by
   four */
static void rule_byte_image(int past)
{
	struct copy_resources const copy = make_copy_resources(VK_FORMAT_R8_UNORM, SEEN | COHERENT, 0);
	VkBufferImageCopy region;
	record_copy_in(&copy);
	layout_out(copy.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	region_of(&region, VK_IMAGE_ASPECT_COLOR_BIT);
	region.bufferOffset = BYTES - SIDE * SIDE + (past ? 4 : 0);
	vkCmdCopyImageToBuffer(commands, copy.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, copy.destination, 1, &region);
	if (past)
		return;
	to_processor(copy.destination);
	run();
	destroy_copy_resources(&copy);
}

/* Tests whether the stand-in catches a buffer copy whose end wraps around.
   The unsigned copy size is 2^64 - 16. Adding either offset to it
   wraps to 48, which looks like an end inside the buffer. */
static void rule_buffer_copy_below(int variant)
{
	VkDeviceMemory source_memory = 0, destination_memory = 0;
	VkBufferCopy region;
	VkBuffer const buffer = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &source_memory);
	VkBuffer const into = whole_buffer(VK_BUFFER_USAGE_TRANSFER_DST_BIT, SEEN | COHERENT, 0, &destination_memory);
	begin();
	region.srcOffset = region.dstOffset = 64;
	region.size = (VkDeviceSize)0 - 16;
	vkCmdCopyBuffer(commands, buffer, into, 1, &region);
}

/* ---- formats ---- */

/* the 24-bit depth with a stencil, which one maker's cards have not */
static void rule_format_missing(int variant)
{
	VkImage image = 0;
	printf("result %d\n", (int)image_made(VK_FORMAT_D24_UNORM_S8_UINT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
		VK_IMAGE_LAYOUT_UNDEFINED, &image));
}

/* a depth format as a colour image to draw into */
static void rule_format_use(int variant)
{
	VkImage image = 0;
	printf("result %d\n", (int)image_made(depth_format(), VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
		&image));
}

/* ---- features and counts ---- */

static void rule_sampler_anisotropy(int variant)
{
	sampler_of(1);
}

static void rule_samplers(int variant)
{
	uint32_t i, most = card.rest.limits.maxSamplerAllocationCount;
	if (most > 8192)
		stop("this card makes more samplers than the test tries");
	for (i = 0; i <= most; i++)
		sampler_of(0);
}

/* Begins a query that breaks a rule. With past set, it begins query 5 of a pool of two.
   Otherwise it asks for an exact count of pixels, a feature the device was not opened with. */
static void rule_query(int past)
{
	VkQueryPool const queries = queries_of(2);
	begin();
	vkCmdResetQueryPool(commands, queries, 0, 2);
	if (!past)
		vkCmdBeginQuery(commands, queries, 0, VK_QUERY_CONTROL_PRECISE_BIT);
	else
		vkCmdBeginQuery(commands, queries, 5, 0);
}

static void rule_capability(int variant)
{
	module_of(1, 1, 1, NO_STEP);
}

/* Tests a compute workgroup of 16 by 16 invocations.
   Its 256 invocations exceed the WATCH_LEAST limit of 128. */
static void rule_group(int variant)
{
	module_of(16, 16, 0, NO_STEP);
}

/* Tests which sums, remainders and clamps the stand-in reports when it sees them in a compute shader. */
static void rule_step(int step)
{
	vkDestroyShaderModule(device, module_of(1, 1, 0, step), NULL);
}

/* one set, or four bytes of push constants, more than the card takes */
static void rule_layout(int pushed)
{
	uint32_t const sets = pushed ? 1 : card.rest.limits.maxBoundDescriptorSets + 1;
	uint32_t const bytes = pushed ? card.rest.limits.maxPushConstantsSize + 4 : 0;
	printf("result %d\n", (int)layout_made(sets, bytes));
}

static void rule_pool_sets(int variant)
{
	printf("result %d\n", (int)sets_asked(1, 2));
}

static void rule_pool_room(int variant)
{
	printf("result %d\n", (int)sets_asked(2, 1));
}

static void rule_pool_kept(int variant)
{
	printf("result %d\n", (int)sets_asked(2, 2));
}

/* Tests a pipeline with 17 vertex input bindings. WATCH_LEAST allows only 16.
   The test destroys the render pass first so the stand-in keeps the request
   from reaching the driver. */
static void rule_corners(int variant)
{
	VkVertexInputBindingDescription from[17];
	VkPipelineVertexInputStateCreateInfo corners;
	VkGraphicsPipelineCreateInfo info;
	VkRenderPass pass = 0;
	VkPipeline pipeline = 0;
	uint32_t i;
	if (pass_made(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, ACCESS_COLOUR_WRITE, &pass) != VK_SUCCESS)
		stop("no pass");
	vkDestroyRenderPass(device, pass, NULL);
	for (i = 0; i < 17; i++)
	{
		from[i].binding = i;
		from[i].stride = 16;
		from[i].inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
	}
	memset(&corners, 0, sizeof(corners));
	corners.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	corners.vertexBindingDescriptionCount = 17;
	corners.pVertexBindingDescriptions = from;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	info.pVertexInputState = &corners;
	info.renderPass = pass;
	printf("result %d\n", (int)vkCreateGraphicsPipelines(device, 0, 1, &info, NULL, &pipeline));
}

/* memory that is not coherent, flushed for 100 bytes, where a card may ask for a multiple of 256.
   TO_END maps only 100 bytes and requests a flush to the end of that mapping. */
static void rule_stale_askew(int to_end)
{
	VkDeviceMemory memory = 0;
	void *at = NULL;
	VkMappedMemoryRange range;
	(void)whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN, COHERENT, &memory);
	if (vkMapMemory(device, memory, 0, to_end ? 100 : BYTES, 0, &at) != VK_SUCCESS)
		stop("the memory was not mapped");
	range = make_mapped_range(memory, to_end ? VK_WHOLE_SIZE : 100);
	printf("result %d\n", flush_ranges ? (int)flush_ranges(device, 1, &range) : 1);
}

/* a set written with a part of a buffer that ends 16 bytes past it. With below set, its size wraps to 2^64 - 16 */
static void rule_set_past(int below)
{
	VkDeviceMemory memory = 0;
	VkPipelineLayout pipeline_layout = 0;
	VkDescriptorBufferInfo part;
	VkWriteDescriptorSet write;
	part.buffer = whole_buffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, SEEN | COHERENT, 0, &memory);
	part.offset = 256;
	part.range = below ? (VkDeviceSize)0 - 16 : BYTES - 256 + 16;
	memset(&write, 0, sizeof(write));
	write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write.dstSet = set_of_one(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &pipeline_layout);
	write.descriptorCount = 1;
	write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	write.pBufferInfo = &part;
	vkUpdateDescriptorSets(device, 1, &write, 0, NULL);
}

static void rule_unbound(int variant)
{
	begin();
	vkCmdDispatch(commands, 1, 1, 1);
}

/* ---- passes ---- */

/* Tests two invalid render passes. With access clear, the pass asks to load
   the image's contents even though its initial layout is UNDEFINED.
   With access set, the dependency assigns a transfer write to the color
   attachment output stage, which cannot perform that write. */
static void rule_pass(int access)
{
	VkRenderPass pass = 0;
	printf("result %d\n", (int)pass_made(!access ? VK_IMAGE_LAYOUT_UNDEFINED :
		VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, access ? ACCESS_TRANSFER_WRITE : ACCESS_COLOUR_WRITE, &pass));
}

/* a pass and the image it draws into */
static struct
{
	VkDeviceMemory memory;
	VkImage image;
	VkImageView view;
	VkFramebuffer framebuffer;
	VkRenderPass pass;
} drawn;

/* a pass begun on an image of its own; ACROSS: the width of its area, which begins 8 pixels in */
static void pass_begun(uint32_t across)
{
	VkImageViewCreateInfo view_info;
	VkFramebufferCreateInfo info;
	VkRenderPassBeginInfo begins;
	drawn.image = whole_image(VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &drawn.memory);
	view_info = make_colour_view_info(drawn.image, VK_FORMAT_B8G8R8A8_UNORM);
	if (pass_made(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, ACCESS_COLOUR_WRITE, &drawn.pass) != VK_SUCCESS ||
		vkCreateImageView(device, &view_info, NULL, &drawn.view) != VK_SUCCESS)
		stop("no pass");
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	info.renderPass = drawn.pass;
	info.attachmentCount = 1;
	info.pAttachments = &drawn.view;
	info.width = info.height = SIDE;
	info.layers = 1;
	if (vkCreateFramebuffer(device, &info, NULL, &drawn.framebuffer) != VK_SUCCESS)
		stop("no framebuffer");
	begin();
	layout_parts(drawn.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		STAGE_TOP, 0, STAGE_COLOUR, ACCESS_COLOUR_WRITE | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, 1);
	memset(&begins, 0, sizeof(begins));
	begins.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	begins.renderPass = drawn.pass;
	begins.framebuffer = drawn.framebuffer;
	begins.renderArea.offset.x = 8;
	begins.renderArea.extent.width = across;
	begins.renderArea.extent.height = SIDE;
	vkCmdBeginRenderPass(commands, &begins, VK_SUBPASS_CONTENTS_INLINE);
}

static void pass_back(void)
{
	vkDestroyFramebuffer(device, drawn.framebuffer, NULL);
	vkDestroyRenderPass(device, drawn.pass, NULL);
	vkDestroyImageView(device, drawn.view, NULL);
	vkDestroyImage(device, drawn.image, NULL);
	vkFreeMemory(device, drawn.memory, NULL);
}

/* Give the pass, or just its clear rectangle, an unsigned width of
   2^32 - 4. Adding the starting column of 8 in 32 bits wraps to 4. */
static void rule_area_below(int clear)
{
	pass_begun(clear ? SIDE - 8 : (uint32_t)-4);
	if (clear)
	{
		VkClearAttachment black;
		VkClearRect rectangle;
		memset(&black, 0, sizeof(black));
		black.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		memset(&rectangle, 0, sizeof(rectangle));
		rectangle.rect.offset.x = 8;
		rectangle.rect.extent.width = (uint32_t)-4;
		rectangle.rect.extent.height = SIDE;
		rectangle.layerCount = 1;
		vkCmdClearAttachments(commands, 1, &black, 1, &rectangle);
	}
}

/* ---- command buffers ---- */

/* Destroys a command pool while its commands are in the middle of a pass, as when a card is lost.
   Then it records and runs commands from a new pool. This keeps every rule, so nothing may be reported. */
static void rule_pass_dropped(int variant)
{
	VkDeviceMemory memory = 0;
	VkImage const image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &memory);
	pass_begun(SIDE - 8);
	vkDestroyCommandPool(device, pool, NULL);
	pass_back();
	commands_of_new_pool();
	begin();
	layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
	run();
	vkDestroyImage(device, image, NULL);
	vkFreeMemory(device, memory, NULL);
}

/* commands given after their pool was destroyed */
static void rule_commands_gone(int variant)
{
	begin();
	if (vkEndCommandBuffer(commands) != VK_SUCCESS)
		stop("the commands were not ended");
	vkDestroyCommandPool(device, pool, NULL);
	printf("result %d\n", (int)submit_commands(fence));
	commands_of_new_pool();
}

/* a buffer that a barrier alone names, destroyed while the commands are out */
static void rule_barrier_out(int variant)
{
	VkDeviceMemory memory = 0;
	VkBuffer const buffer = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		SEEN | COHERENT, 0, &memory);
	begin();
	to_processor(buffer);
	end_and_submit();
	vkDestroyBuffer(device, buffer, NULL);
	vkFreeMemory(device, memory, NULL);
	vkDeviceWaitIdle(device);
}

/* Objects made and let go on several threads at once, as those that make a level's pipelines do with their shader
   modules. (Fences: with WATCH_NODRAW the driver has no part in them, so that the threads meet all the time) */
enum { MAKERS = 8, HELD = 8192, ROUNDS = 10 };
static void *fences_main(void *unused)
{
	VkFenceCreateInfo info;
	VkFence held[HELD];
	int round, i;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	for (round = 0; round < ROUNDS; round++)
	{
		for (i = 0; i < HELD; i++)
			if (vkCreateFence(device, &info, NULL, &held[i]) != VK_SUCCESS)
				stop("no fence on a thread");
		for (i = 0; i < HELD; i++)
			vkDestroyFence(device, held[i], NULL);
	}
	return unused;
}

/* Start count copies of the worker before waiting for any of them. */
static void at_once(int count, void *(*worker)(void *))
{
	pthread_t threads[count];
	int i;
	for (i = 0; i < count; i++)
		if (pthread_create(&threads[i], NULL, worker, NULL))
			stop("no thread");
	for (i = 0; i < count; i++)
		pthread_join(threads[i], NULL);
}

static void rule_threads(int variant)
{
	at_once(MAKERS, fences_main);
}

static void rule_not_ended(int variant)
{
	begin();
	printf("result %d\n", (int)submit_commands(fence));
}

static void rule_not_begun(int variant)
{
	printf("result %d\n", (int)vkEndCommandBuffer(commands));
}

static void rule_given_twice(int variant)
{
	/* (on a card that holds its work back: the first is still out) */
	begin();
	end_and_submit();
	printf("result %d\n", (int)submit_commands(0));
	vkDeviceWaitIdle(device);
}

enum { AHEAD_KEPT, AHEAD_USED, AHEAD_SWAPPED };
static void rule_ahead(int way)
{
	VkDeviceMemory source_memory = 0, image_memory = 0;
	VkBuffer buffer = 0;
	VkImage image = 0;
	buffer = whole_buffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, SEEN | COHERENT, 0, &source_memory);
	image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_FROM | USE_INTO | USE_SAMPLED, &image_memory);
	ahead_of_frame(buffer, image, way == AHEAD_USED, way == AHEAD_SWAPPED);
	vkDestroyImage(device, image, NULL);
	vkDestroyBuffer(device, buffer, NULL);
	vkFreeMemory(device, image_memory, NULL);
	vkFreeMemory(device, source_memory, NULL);
}

/* ---- the stand-in's own lists: what several threads bring it at once, and what is left of a device that hangs ---- */

enum { THREADS = 4, TIMES = 50000 };

static int refusals;

static void *ask_the_fence(void *unused)
{
	int i, refused = 0;
	for (i = 0; i < TIMES; i++)
		refused += vkGetFenceStatus(device, fence) == VK_ERROR_OUT_OF_DEVICE_MEMORY;
	__atomic_add_fetch(&refusals, refused, __ATOMIC_SEQ_CST);
	return NULL;
}

/* WATCH_FAIL asks for so many failures of a call: no more and no fewer, whichever threads make it */
static void rule_refused_at_once(int variant)
{
	at_once(THREADS, ask_the_fence);
	printf("result %d\n", refusals);
}

static void *ask_for_the_format(void *unused)
{
	VkImage image = 0;
	int i;
	for (i = 0; i < TIMES; i++)
		image_made(VK_FORMAT_D24_UNORM_S8_UINT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_LAYOUT_UNDEFINED, &image);
	return NULL;
}

/* a rule broken by several threads: one line of the report, with every time counted */
static void rule_reported_at_once(int variant)
{
	at_once(THREADS, ask_for_the_format);
}

/* one of the calls the stand-in has for a test alone */
static void *own_call(char const *name)
{
	void *const library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_NOLOAD), *const call = library ? dlsym(library, name) : NULL;
	if (!call)
		stop("this is not the stand-in");
	return call;
}

static int instance_done;

static void *open_an_instance(void *unused)
{
	VkInstanceCreateInfo info;
	VkInstance other = NULL;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	if (vkCreateInstance(&info, NULL, &other) == VK_SUCCESS)
		vkDestroyInstance(other, NULL);
	__atomic_store_n(&instance_done, 1, __ATOMIC_SEQ_CST);
	return NULL;
}

/* Tests whether the stand-in reports shutdown while another thread is in vkCreateInstance.
   Call watch_ended repeatedly until the thread finishes. */
static void rule_ended_inside(int variant)
{
	struct timespec const rest = { 0, 200 * NS_PER_MICROSECOND };
	void (*const ended)(void) = (void (*)(void))own_call("watch_ended");
	pthread_t thread;
	if (pthread_create(&thread, NULL, open_an_instance, NULL))
		stop("no thread");
	while (!__atomic_load_n(&instance_done, __ATOMIC_SEQ_CST))
	{
		ended();
		nanosleep(&rest, NULL);
	}
	pthread_join(thread, NULL);
}

/* Tests whether a new device gets its full sampler and memory limits after the first device hangs.
   The test leaves the first device open and opens another, as the backend does.
   Each device requests 3000 samplers and 768 KiB of card memory the host can write.
   WATCH_SEEN=1 gives each device 1 MiB of that memory. Each request uses more than
   half its limit, so counting both devices together would exceed both limits. */
static void rule_room_after_hang(int variant)
{
	static VkSampler samplers[3000];
	uint32_t const count = sizeof(samplers) / sizeof(samplers[0]);
	VkDeviceSize const bytes = 768 << 10;
	uint32_t const kind = kind_of(~0u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | SEEN, 0);
	VkDeviceMemory memory = memory_of(bytes, kind);
	VkResult result;
	uint32_t i;
	for (i = 0; i < count; i++)
		samplers[i] = sampler_of(0);
	/* (WATCH_HANG=1: the first submission) */
	begin();
	end_and_submit();
	open_device();
	result = try_allocate_memory(bytes, kind, &memory);
	printf("result %d\n", (int)result);
	for (i = 0; i < count; i++)
		samplers[i] = sampler_of(0);
	for (i = 0; i < count; i++)
		vkDestroySampler(device, samplers[i], NULL);
	if (result == VK_SUCCESS)
		vkFreeMemory(device, memory, NULL);
}

/* Tests whether the stand-in reports opening a second device while the first is still open.
   The second device must inherit none of the first device's allocations.
   Its live allocation count must print as "result 0". */
static void rule_second_device(int variant)
{
	long (*const ask)(char const *) = (long (*)(char const *))own_call("watch_ask");
	memory_of(BYTES, 0);
	open_device();
	printf("result %ld\n", ask("live"));
}

/* ---- the program's end ---- */

/* the device never given back: main leaves it (LEFT_OPEN) */
static void rule_left_open(int variant)
{
}

/* the device given back IN_TIME by main, or too late: by an exit-time function that was registered before the first
   pipeline, and so runs after the one the stand-in registers there */
static void rule_end(int in_time)
{
	VkPipeline pipeline = 0;
	if (!in_time)
		atexit(all_back);
	/* (the card refuses it: WATCH_FAIL) */
	if (vkCreateGraphicsPipelines(device, 0, 1, NULL, NULL, &pipeline) == VK_SUCCESS)
		stop("a pipeline of nothing was made");
}

/* a wait for a device that hangs ends without an answer (WATCH_HANG), and
   something is made on it all the same */
static void rule_made_on_hung(int variant)
{
	VkFenceCreateInfo info;
	VkFence another = 0;
	begin();
	end_and_submit();
	if (vkWaitForFences(device, 1, &fence, 1, NS_PER_MILLISECOND) != VK_TIMEOUT)
		stop("the device does not hang");
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	printf("result %d\n", (int)vkCreateFence(device, &info, NULL, &another));
}

/* the thread of rule_memory_asked: asks the device for memory once */
static void *memory_asked(void *unused)
{
	(void)unused;
	memory_of(BYTES, 0);
	return NULL;
}

/* Returns to main, which gives the device back, while a thread still asks it for memory. That call takes
   seconds (WATCH_SLOW). The wait of 300 ms lets the thread reach the call first.
   The program is over before that thread comes back. */
static void rule_memory_asked(int variant)
{
	struct timespec const rest = { 0, 300 * NS_PER_MILLISECOND };
	pthread_t thread;
	if (pthread_create(&thread, NULL, memory_asked, NULL) != 0)
		stop("no thread");
	nanosleep(&rest, NULL);
}

/* ---- the list ---- */

/* what main does with the device: gives it back once the rule was run; never opens it; leaves it open; leaves it to the
   rule's exit-time function */
enum { GIVEN_BACK, NOT_OPENED, LEFT_OPEN, AT_EXIT };

static struct
{
	char const *name;
	void (*run)(int variant);
	int variant, device;
} const rules[] = {
	{ "feature_refused", rule_feature_refused, 0, NOT_OPENED },
	{ "extension_refused", rule_extension_refused, 0, NOT_OPENED },
	{ "clean", rule_clean, 0, GIVEN_BACK },
	{ "stale_kept", rule_clean, 1, GIVEN_BACK },
	{ "buffer_gone", rule_buffer_gone, 0, GIVEN_BACK },
	{ "image_gone", rule_image_gone, 0, GIVEN_BACK },
	{ "memory_gone", rule_memory_gone, 0, GIVEN_BACK },
	{ "no_memory", rule_no_memory, 0, GIVEN_BACK },
	{ "view_of_gone", rule_view_of_gone, 0, GIVEN_BACK },
	{ "fence_gone", rule_fence_gone, 0, GIVEN_BACK },
	{ "map_twice", rule_map_twice, 0, GIVEN_BACK },
	{ "map_past", rule_map_past, 0, GIVEN_BACK },
	{ "map_below", rule_map_past, 1, GIVEN_BACK },
	{ "unmap_unmapped", rule_unmap_unmapped, 0, GIVEN_BACK },
	{ "put_twice", rule_put_twice, 0, GIVEN_BACK },
	{ "put_unasked", rule_put_unasked, 0, GIVEN_BACK },
	{ "put_askew", rule_put_askew, 0, GIVEN_BACK },
	{ "put_short", rule_put_short, 0, GIVEN_BACK },
	{ "put_below", rule_put_short, 1, GIVEN_BACK },
	{ "kind_wrong", rule_kind_wrong, 0, GIVEN_BACK },
	{ "kind_protected", rule_kind_protected, 0, GIVEN_BACK },
	{ "one_piece", rule_one_piece, 0, GIVEN_BACK },
	{ "stale_unflushed", rule_stale, 0, GIVEN_BACK },
	{ "stale_unseen", rule_stale, 1, GIVEN_BACK },
	{ "read_unwritten", rule_content, 0, GIVEN_BACK },
	{ "content_given_up", rule_content, 1, GIVEN_BACK },
	{ "part_alone", rule_parts, 0, GIVEN_BACK },
	{ "both_parts", rule_parts, 1, GIVEN_BACK },
	{ "part_of_levels", rule_part_of_levels, 0, GIVEN_BACK },
	{ "access_of_no_stage", rule_access_of_no_stage, 0, GIVEN_BACK },
	{ "stage_of_no_queue", rule_stage_of_no_queue, 0, GIVEN_BACK },
	{ "layout_not_made_for", rule_layout_not_made_for, 0, GIVEN_BACK },
	{ "layout_of_its_own", rule_layout_of_its_own, 0, GIVEN_BACK },
	{ "copy_not_made_for", rule_copy_not_made_for, 0, GIVEN_BACK },
	{ "copy_wrong_layout", rule_copy_wrong_layout, 0, GIVEN_BACK },
	{ "image_copy_past", rule_image_copy_past, 0, GIVEN_BACK },
	{ "byte_image", rule_byte_image, 0, GIVEN_BACK },
	{ "byte_image_past", rule_byte_image, 1, GIVEN_BACK },
	{ "buffer_copy_below", rule_buffer_copy_below, 0, GIVEN_BACK },
	{ "format_missing", rule_format_missing, 0, GIVEN_BACK },
	{ "format_use", rule_format_use, 0, GIVEN_BACK },
	{ "slant", rule_sampler_anisotropy, 0, GIVEN_BACK },
	{ "samplers", rule_samplers, 0, GIVEN_BACK },
	{ "exact_count", rule_query, 0, GIVEN_BACK },
	{ "query_past", rule_query, 1, GIVEN_BACK },
	{ "capability", rule_capability, 0, GIVEN_BACK },
	{ "group", rule_group, 0, GIVEN_BACK },
	{ "joined", rule_step, SUM, GIVEN_BACK },
	{ "own_step", rule_step, OWN_SUM, GIVEN_BACK },
	{ "remainder", rule_step, REMAINDER, GIVEN_BACK },
	{ "open_clamp", rule_step, OPEN_CLAMP, GIVEN_BACK },
	{ "clamp", rule_step, CLAMP, GIVEN_BACK },
	{ "sets", rule_layout, 0, GIVEN_BACK },
	{ "pushed", rule_layout, 1, GIVEN_BACK },
	{ "pool_sets", rule_pool_sets, 0, GIVEN_BACK },
	{ "pool_room", rule_pool_room, 0, GIVEN_BACK },
	{ "pool_kept", rule_pool_kept, 0, GIVEN_BACK },
	{ "corners", rule_corners, 0, GIVEN_BACK },
	{ "stale_askew", rule_stale_askew, 0, GIVEN_BACK },
	{ "stale_part", rule_stale_askew, 1, GIVEN_BACK },
	{ "empty_place", rule_empty_place, 0, GIVEN_BACK },
	{ "set_past", rule_set_past, 0, GIVEN_BACK },
	{ "set_below", rule_set_past, 1, GIVEN_BACK },
	{ "unbound", rule_unbound, 0, GIVEN_BACK },
	{ "pass_keeps_nothing", rule_pass, 0, GIVEN_BACK },
	{ "pass_access", rule_pass, 1, GIVEN_BACK },
	{ "area_below", rule_area_below, 0, GIVEN_BACK },
	{ "clear_below", rule_area_below, 1, GIVEN_BACK },
	{ "pass_dropped", rule_pass_dropped, 0, GIVEN_BACK },
	{ "commands_gone", rule_commands_gone, 0, GIVEN_BACK },
	{ "barrier_out", rule_barrier_out, 0, GIVEN_BACK },
	{ "threads", rule_threads, 0, GIVEN_BACK },
	{ "not_ended", rule_not_ended, 0, GIVEN_BACK },
	{ "not_begun", rule_not_begun, 0, GIVEN_BACK },
	{ "given_twice", rule_given_twice, 0, GIVEN_BACK },
	{ "ahead_kept", rule_ahead, AHEAD_KEPT, GIVEN_BACK },
	{ "ahead_used", rule_ahead, AHEAD_USED, GIVEN_BACK },
	{ "ahead_order", rule_ahead, AHEAD_SWAPPED, GIVEN_BACK },
	{ "refused_at_once", rule_refused_at_once, 0, GIVEN_BACK },
	{ "reported_at_once", rule_reported_at_once, 0, GIVEN_BACK },
	{ "ended_inside", rule_ended_inside, 0, GIVEN_BACK },
	{ "room_after_hang", rule_room_after_hang, 0, GIVEN_BACK },
	{ "second_device", rule_second_device, 0, GIVEN_BACK },
	{ "left_open", rule_left_open, 0, LEFT_OPEN },
	{ "made_on_hung", rule_made_on_hung, 0, LEFT_OPEN },
	{ "memory_asked", rule_memory_asked, 0, GIVEN_BACK },
	{ "end_late", rule_end, 0, AT_EXIT },
	{ "end_in_time", rule_end, 1, GIVEN_BACK },
};

int main(int argc, char **argv)
{
	char const *const name = argc > 1 ? argv[1] : "";
	unsigned const count = sizeof(rules) / sizeof(rules[0]);
	unsigned i;
	setvbuf(stdout, NULL, _IOLBF, 0);
	for (i = 0; i < count && strcmp(rules[i].name, name); i++)
		;
	if (i == count)
		stop("no such rule");
	open_instance();
	if (rules[i].device != NOT_OPENED)
		open_device();
	rules[i].run(rules[i].variant);
	if (rules[i].device == GIVEN_BACK)
		all_back();
	printf("done %s\n", name);
	return 0;
}
