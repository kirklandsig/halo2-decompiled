/* rules_test.c: a small program that breaks the rules of the public Vulkan
   specification that the stand-in for the host's loader (vulkan_watch.c)
   holds, one rule a run, so that test.py can see each of them reported, and
   one run that keeps them all and must be reported for nothing. It is no part
   of the port and draws nothing of the game: a buffer, an image, a piece of
   memory, a few commands that are recorded and, where a rule was broken,
   never given to the driver.

       rules_test NAME

   NAME is the rule to break (the list at the end of main; test.py has what
   each must be reported as, and which card the stand-in plays for it). The
   last line is "done NAME"; a line "result N" is what the call in question
   gave back, where the rule is a card's refusal.

   The program calls the loader the way the backend does: by name, from the
   library the system finds first, with the port's own declarations
   (../vulkan_api.h). */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include "../vulkan_api.h"

#define X(name, result, arguments) static result (PORT_VKAPI *name) arguments;
PORT_VULKAN_CALLS(X)
#undef X

/* the two calls for memory that is not coherent, and what they take */
typedef struct { uint32_t sType; const void *pNext; VkDeviceMemory memory; VkDeviceSize offset, size; } mapped_range;
static VkResult (PORT_VKAPI *flush_ranges)(VkDevice, uint32_t, const mapped_range *);
static VkResult (PORT_VKAPI *see_ranges)(VkDevice, uint32_t, const mapped_range *);
/* a buffer's barrier */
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
	STAGE_TOP = 0x1, STAGE_TRANSFER = 0x1000, STAGE_HOST = 0x4000, STAGE_COLOUR = 0x400,
	ACCESS_TRANSFER_READ = 0x800, ACCESS_TRANSFER_WRITE = 0x1000, ACCESS_HOST_READ = 0x2000, ACCESS_COLOUR_WRITE = 0x100,
	USE_FROM = 0x1, USE_INTO = 0x2, USE_SAMPLED = 0x4,
	SEEN = 0x2, COHERENT = 0x4, CACHED = 0x8,
	SIDE = 64, BYTES = SIDE * SIDE * 4
};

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
	flush_ranges = (VkResult (PORT_VKAPI *)(VkDevice, uint32_t, const mapped_range *))dlsym(library, "vkFlushMappedMemoryRanges");
	see_ranges = (VkResult (PORT_VKAPI *)(VkDevice, uint32_t, const mapped_range *))dlsym(library,
		"vkInvalidateMappedMemoryRanges");
}

/* the instance and the first card it has */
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

/* the device, with these features and this extension asked of it; what the
   card said */
static VkResult open_device_with(int feature, char const *extension)
{
	static float const priority = 1.0f;
	port_vk_physical_device_features features;
	VkDeviceQueueCreateInfo queue_info;
	VkDeviceCreateInfo info;
	VkCommandPoolCreateInfo pool_info;
	VkCommandBufferAllocateInfo allocate;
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
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	pool_info.queueFamilyIndex = family;
	if (vkCreateCommandPool(device, &pool_info, NULL, &pool) != VK_SUCCESS)
		stop("no command pool");
	memset(&allocate, 0, sizeof(allocate));
	allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate.commandPool = pool;
	allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate.commandBufferCount = 1;
	if (vkAllocateCommandBuffers(device, &allocate, &commands) != VK_SUCCESS)
		stop("no command buffer");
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

/* the first kind of memory among those allowed with these properties and
   without those */
static uint32_t kind_of(uint32_t allowed, VkFlags with, VkFlags without)
{
	uint32_t i;
	for (i = 0; i < kinds.memoryTypeCount; i++)
		if ((allowed & 1u << i) && (kinds.memoryTypes[i].propertyFlags & with) == with &&
			!(kinds.memoryTypes[i].propertyFlags & without))
			return i;
	stop("no such kind of memory");
	return 0;
}

/* whether there is such a kind */
static int kind_there(uint32_t allowed, VkFlags with, VkFlags without)
{
	uint32_t i;
	for (i = 0; i < kinds.memoryTypeCount; i++)
		if ((allowed & 1u << i) && (kinds.memoryTypes[i].propertyFlags & with) == with &&
			!(kinds.memoryTypes[i].propertyFlags & without))
			return 1;
	return 0;
}

static VkDeviceMemory memory_of(VkDeviceSize size, uint32_t kind)
{
	VkMemoryAllocateInfo info;
	VkDeviceMemory memory = 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = size;
	info.memoryTypeIndex = kind;
	if (vkAllocateMemory(device, &info, NULL, &memory) != VK_SUCCESS)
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

/* a buffer in a piece of memory of its own that the processor sees; one that
   copies go into in memory the processor reads through its cache, where the
   card has such a kind (a read of the other is slow, which the stand-in says) */
static VkBuffer whole_buffer(VkFlags uses, VkFlags with, VkFlags without, VkDeviceMemory *memory)
{
	VkBuffer const buffer = buffer_of(BYTES, uses);
	VkMemoryRequirements needs;
	vkGetBufferMemoryRequirements(device, buffer, &needs);
	if ((uses & USE_INTO) && kind_there(needs.memoryTypeBits, with | CACHED, without))
		with |= CACHED;
	*memory = memory_of(needs.size, kind_of(needs.memoryTypeBits, with, without));
	if (vkBindBufferMemory(device, buffer, *memory, 0) != VK_SUCCESS)
		stop("the buffer was not put into its memory");
	return buffer;
}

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

static VkResult give(void)
{
	VkSubmitInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	info.commandBufferCount = 1;
	info.pCommandBuffers = &commands;
	return vkQueueSubmit(queue, 1, &info, fence);
}

/* the commands ended, given to the card and waited for */
static void run(void)
{
	if (vkEndCommandBuffer(commands) != VK_SUCCESS || give() != VK_SUCCESS)
		stop("the commands were not taken");
	if (vkWaitForFences(device, 1, &fence, 1, 20000000000ull) != VK_SUCCESS || vkResetFences(device, 1, &fence) != VK_SUCCESS)
		stop("the commands did not end");
}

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

/* from the layout copies go into to the one they come out of */
static void layout_out(VkImage image, VkFlags parts, uint32_t from)
{
	layout_parts(image, parts, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, STAGE_TRANSFER, ACCESS_TRANSFER_WRITE,
		STAGE_TRANSFER, ACCESS_TRANSFER_READ, 1);
}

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
	barrier.sType = 44;                         /* a buffer's barrier */
	barrier.src = ACCESS_TRANSFER_WRITE;
	barrier.dst = ACCESS_HOST_READ;
	barrier.from_family = VK_QUEUE_FAMILY_IGNORED;
	barrier.to_family = VK_QUEUE_FAMILY_IGNORED;
	barrier.buffer = buffer;
	barrier.size = BYTES;
	vkCmdPipelineBarrier(commands, STAGE_TRANSFER, STAGE_HOST, 0, 0, NULL, 1, &barrier, 0, NULL);
}

static void fill(VkDeviceMemory memory, int flush)
{
	void *at = NULL;
	if (vkMapMemory(device, memory, 0, BYTES, 0, &at) != VK_SUCCESS || !at)
		stop("the memory was not mapped");
	memset(at, 0x5a, BYTES);
	if (flush)
	{
		mapped_range range;
		memset(&range, 0, sizeof(range));
		range.sType = 6;                        /* a range of mapped memory */
		range.memory = memory;
		range.size = BYTES;
		if (!flush_ranges || flush_ranges(device, 1, &range) != VK_SUCCESS)
			stop("the memory was not flushed");
	}
}

static void see(VkDeviceMemory memory)
{
	mapped_range range;
	memset(&range, 0, sizeof(range));
	range.sType = 6;
	range.memory = memory;
	range.size = BYTES;
	if (!see_ranges || see_ranges(device, 1, &range) != VK_SUCCESS)
		stop("the memory was not asked to be seen");
}

/* a compute shader that does nothing, in groups of across by down, as the
   words of SPIR-V 1.0; wide: it names the capability of 64-bit integers;
   step: it adds two floats, or does so marked as a step of its own, or takes
   a signed remainder */
enum { NO_STEP, SUM, OWN_SUM, REMAINDER };
static VkShaderModule module_of(uint32_t across, uint32_t down, int wide, int step)
{
	uint32_t words[64], n = 0;
	VkShaderModuleCreateInfo info;
	VkShaderModule module = 0;
	words[n++] = 0x07230203;                    /* SPIR-V */
	words[n++] = 0x00010000;                    /* 1.0 */
	words[n++] = 0;
	words[n++] = 11;                            /* the names end below 11 */
	words[n++] = 0;
	words[n++] = 2u << 16 | 17, words[n++] = 1;                 /* OpCapability Shader */
	if (wide)
		words[n++] = 2u << 16 | 17, words[n++] = 11;            /* OpCapability Int64 */
	words[n++] = 3u << 16 | 14, words[n++] = 0, words[n++] = 1; /* OpMemoryModel Logical GLSL450 */
	words[n++] = 5u << 16 | 15, words[n++] = 5, words[n++] = 3, words[n++] = 0x6e69616d, words[n++] = 0;   /* OpEntryPoint GLCompute %3 "main" */
	words[n++] = 6u << 16 | 16, words[n++] = 3, words[n++] = 17, words[n++] = across, words[n++] = down, words[n++] = 1;   /* OpExecutionMode %3 LocalSize */
	if (step == OWN_SUM)
		words[n++] = 3u << 16 | 71, words[n++] = 7, words[n++] = 42;   /* OpDecorate %7 NoContraction */
	words[n++] = 2u << 16 | 19, words[n++] = 1;                 /* %1 = OpTypeVoid */
	words[n++] = 3u << 16 | 22, words[n++] = 5, words[n++] = 32;    /* %5 = OpTypeFloat 32 */
	words[n++] = 4u << 16 | 43, words[n++] = 5, words[n++] = 6, words[n++] = 0x3f800000;   /* %6 = OpConstant %5 1 */
	words[n++] = 4u << 16 | 21, words[n++] = 8, words[n++] = 32, words[n++] = 1;   /* %8 = OpTypeInt 32 1 */
	words[n++] = 4u << 16 | 43, words[n++] = 8, words[n++] = 9, words[n++] = 1;    /* %9 = OpConstant %8 1 */
	words[n++] = 3u << 16 | 33, words[n++] = 2, words[n++] = 1; /* %2 = OpTypeFunction %1 */
	words[n++] = 5u << 16 | 54, words[n++] = 1, words[n++] = 3, words[n++] = 0, words[n++] = 2;   /* %3 = OpFunction %1 None %2 */
	words[n++] = 2u << 16 | 248, words[n++] = 4;                /* %4 = OpLabel */
	if (step == REMAINDER)
		words[n++] = 5u << 16 | 139, words[n++] = 8, words[n++] = 10, words[n++] = 9, words[n++] = 9;   /* %10 = OpSMod %8 %9 %9 */
	else if (step)
		words[n++] = 5u << 16 | 129, words[n++] = 5, words[n++] = 7, words[n++] = 6, words[n++] = 6;   /* %7 = OpFAdd %5 %6 %6 */
	words[n++] = 1u << 16 | 253;                                /* OpReturn */
	words[n++] = 1u << 16 | 56;                                 /* OpFunctionEnd */
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = n * 4;
	info.pCode = words;
	if (vkCreateShaderModule(device, &info, NULL, &module) != VK_SUCCESS)
		stop("no shader module");
	return module;
}

static VkSampler sampler_of(int slant)
{
	VkSamplerCreateInfo info;
	VkSampler sampler = 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	info.maxAnisotropy = 1.0f;
	if (slant)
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

/* a pass of one colour image: kept (loaded) from this layout, with this
   access of the colour stage before it */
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

static VkResult layout_made(uint32_t sets, uint32_t pushed, VkPipelineLayout *layout)
{
	VkDescriptorSetLayoutCreateInfo set_info;
	VkDescriptorSetLayout set = 0, list[16];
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
	result = vkCreatePipelineLayout(device, &info, NULL, layout);
	if (result == VK_SUCCESS)
		vkDestroyPipelineLayout(device, *layout, NULL);
	vkDestroyDescriptorSetLayout(device, set, NULL);
	return result;
}

/* two sets, of one uniform buffer each, asked of a pool made for so many
   sets and so many uniform buffers: what the second was answered with */
static VkResult sets_asked(uint32_t sets_most, uint32_t buffers_most)
{
	VkDescriptorSetLayoutBinding binding;
	VkDescriptorSetLayoutCreateInfo layout_info;
	VkDescriptorSetLayout layout = 0;
	VkDescriptorPoolSize size;
	VkDescriptorPoolCreateInfo pool_info;
	VkDescriptorPool sets = 0;
	VkDescriptorSetAllocateInfo info;
	VkDescriptorSet set = 0;
	VkResult result;
	memset(&binding, 0, sizeof(binding));
	binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	binding.descriptorCount = 1;
	binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	layout_info.bindingCount = 1;
	layout_info.pBindings = &binding;
	size.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	size.descriptorCount = buffers_most;
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	pool_info.maxSets = sets_most;
	pool_info.poolSizeCount = 1;
	pool_info.pPoolSizes = &size;
	if (vkCreateDescriptorSetLayout(device, &layout_info, NULL, &layout) != VK_SUCCESS ||
		vkCreateDescriptorPool(device, &pool_info, NULL, &sets) != VK_SUCCESS)
		stop("no pool of sets");
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	info.descriptorPool = sets;
	info.descriptorSetCount = 1;
	info.pSetLayouts = &layout;
	if (vkAllocateDescriptorSets(device, &info, &set) != VK_SUCCESS)
		stop("no set");
	result = vkAllocateDescriptorSets(device, &info, &set);
	/* (emptied and filled again: the room is the pool's own once more) */
	if (vkResetDescriptorPool(device, sets, 0) != VK_SUCCESS || vkAllocateDescriptorSets(device, &info, &set) != VK_SUCCESS)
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

/* A submission of two command buffers, the first recorded beside the frame's
   and run before it. Both fill the image or, with FRAME_FIRST, the frame's does
   and the other then changes its layout; SWAPPED: given in the wrong order */
static void ahead_of_frame(VkBuffer buffer, VkImage image, int frame_first, int swapped)
{
	VkCommandBuffer const frame = commands;
	VkCommandBufferAllocateInfo allocate;
	VkCommandBuffer ahead = NULL, given[2];
	VkSubmitInfo info;
	memset(&allocate, 0, sizeof(allocate));
	allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate.commandPool = pool;
	allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate.commandBufferCount = 1;
	if (vkAllocateCommandBuffers(device, &allocate, &ahead) != VK_SUCCESS)
		stop("no second command buffer");
	begin();
	if (frame_first)
	{
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	}
	commands = ahead;
	begin();
	if (frame_first)
		layout_out(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	else
	{
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		commands = frame;
		layout_out(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	}
	commands = frame;
	if (vkEndCommandBuffer(frame) != VK_SUCCESS || vkEndCommandBuffer(ahead) != VK_SUCCESS)
		stop("the commands were not ended");
	/* (what breaks a rule is not given to the driver) */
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

/* a set with a texture's place that nothing was written to, bound for drawing */
static void empty_place(void)
{
	VkDescriptorSetLayoutBinding binding;
	VkDescriptorSetLayoutCreateInfo layout_info;
	VkPipelineLayoutCreateInfo whole_info;
	VkDescriptorSetLayout layout = 0;
	VkPipelineLayout whole = 0;
	VkDescriptorPoolSize size;
	VkDescriptorPoolCreateInfo pool_info;
	VkDescriptorPool sets = 0;
	VkDescriptorSetAllocateInfo info;
	VkDescriptorSet set = 0;
	memset(&binding, 0, sizeof(binding));
	binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	binding.descriptorCount = 1;
	binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	layout_info.bindingCount = 1;
	layout_info.pBindings = &binding;
	size.type = binding.descriptorType;
	size.descriptorCount = 1;
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	pool_info.maxSets = 1;
	pool_info.poolSizeCount = 1;
	pool_info.pPoolSizes = &size;
	memset(&whole_info, 0, sizeof(whole_info));
	whole_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	whole_info.setLayoutCount = 1;
	whole_info.pSetLayouts = &layout;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	info.descriptorSetCount = 1;
	info.pSetLayouts = &layout;
	if (vkCreateDescriptorSetLayout(device, &layout_info, NULL, &layout) != VK_SUCCESS ||
		vkCreatePipelineLayout(device, &whole_info, NULL, &whole) != VK_SUCCESS ||
		vkCreateDescriptorPool(device, &pool_info, NULL, &sets) != VK_SUCCESS)
		stop("no pool of sets");
	info.descriptorPool = sets;
	if (vkAllocateDescriptorSets(device, &info, &set) != VK_SUCCESS)
		stop("no set");
	begin();
	vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, whole, 0, 1, &set, 0, NULL);
}

int main(int argc, char **argv)
{
	char const *const name = argc > 1 ? argv[1] : "";
	VkDeviceMemory memory = 0, other = 0, third = 0;
	VkBuffer buffer = 0, into = 0;
	VkImage image = 0;
	VkMemoryRequirements needs;
	void *at = NULL;
#define IS(rule) (!strcmp(name, rule))
	setvbuf(stdout, NULL, _IOLBF, 0);
	open_instance();

	/* ---- what a card refuses when the device is opened ---- */
	if (IS("feature_refused"))
	{
		/* 64-bit floats in shaders, which a card may not have */
		printf("result %d\n", (int)open_device_with(PORT_VK_FEATURE_SHADER_FLOAT64, NULL));
		printf("done %s\n", name);
		return 0;
	}
	if (IS("extension_refused"))
	{
		printf("result %d\n", (int)open_device_with(-1, "VK_EXT_rasterization_order_attachment_access"));
		printf("done %s\n", name);
		return 0;
	}
	open_device();

	/* ---- every rule kept: a buffer the processor fills, copied into an
	   image and out again into a second buffer, which the processor reads;
	   all let go in order ---- */
	if (IS("clean") || IS("stale_kept"))
	{
		/* (stale_kept: both buffers in memory that is not coherent, flushed
		   before the card reads and asked to be seen after it wrote) */
		int const stale = IS("stale_kept");
		buffer = whole_buffer(USE_FROM, SEEN | (stale ? 0 : COHERENT), stale ? COHERENT : 0, &memory);
		into = whole_buffer(USE_INTO, SEEN | (stale ? 0 : COHERENT), stale ? COHERENT : 0, &other);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_FROM | USE_INTO, &third);
		fill(memory, stale);
		begin();
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		layout_out(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		copy_out(image, into);
		to_processor(into);
		run();
		if (vkMapMemory(device, other, 0, BYTES, 0, &at) != VK_SUCCESS || !at)
			stop("the second buffer was not mapped");
		if (stale)
			see(other);
		printf("%s rules the bytes copied into the image and out of it are the ones written\n",
			((unsigned char *)at)[0] == 0x5a && ((unsigned char *)at)[BYTES - 1] == 0x5a ? "PASS" : "FAIL");
		vkUnmapMemory(device, other);
		vkUnmapMemory(device, memory);
		vkDestroyImage(device, image, NULL);
		vkDestroyBuffer(device, into, NULL);
		vkDestroyBuffer(device, buffer, NULL);
		vkFreeMemory(device, third, NULL);
		vkFreeMemory(device, other, NULL);
		vkFreeMemory(device, memory, NULL);
	}

	/* ---- an object named after it was destroyed ---- */
	else if (IS("buffer_gone"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &third);
		begin();
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		vkDestroyBuffer(device, buffer, NULL);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	}
	else if (IS("image_gone"))
	{
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &third);
		begin();
		vkDestroyImage(device, image, NULL);
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
	}
	else if (IS("memory_gone"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &third);
		begin();
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		vkFreeMemory(device, memory, NULL);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	}
	else if (IS("no_memory"))
	{
		buffer = buffer_of(BYTES, USE_FROM);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &third);
		begin();
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	}
	else if (IS("view_of_gone"))
	{
		VkImageViewCreateInfo info;
		VkImageView view = 0;
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_SAMPLED | USE_INTO, &third);
		vkDestroyImage(device, image, NULL);
		memset(&info, 0, sizeof(info));
		info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		info.image = image;
		info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		info.format = VK_FORMAT_R8G8B8A8_UNORM;
		info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		info.subresourceRange.levelCount = 1;
		info.subresourceRange.layerCount = 1;
		printf("result %d\n", (int)vkCreateImageView(device, &info, NULL, &view));
	}
	else if (IS("fence_gone"))
	{
		vkDestroyFence(device, fence, NULL);
		printf("result %d\n", (int)vkWaitForFences(device, 1, &fence, 1, 0));
		fence = 0;
	}

	/* ---- memory ---- */
	else if (IS("map_twice"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		vkMapMemory(device, memory, 0, BYTES, 0, &at);
		printf("result %d\n", (int)vkMapMemory(device, memory, 0, BYTES, 0, &at));
	}
	else if (IS("map_past"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		vkGetBufferMemoryRequirements(device, buffer, &needs);
		printf("result %d\n", (int)vkMapMemory(device, memory, 16, needs.size, 0, &at));
	}
	else if (IS("unmap_unmapped"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		vkUnmapMemory(device, memory);
	}
	else if (IS("put_twice"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		vkGetBufferMemoryRequirements(device, buffer, &needs);
		other = memory_of(needs.size, kind_of(needs.memoryTypeBits, SEEN | COHERENT, 0));
		printf("result %d\n", (int)vkBindBufferMemory(device, buffer, other, 0));
	}
	else if (IS("put_unasked"))
	{
		/* (the size and the kind are taken from a buffer like it) */
		into = buffer_of(BYTES, USE_FROM);
		vkGetBufferMemoryRequirements(device, into, &needs);
		buffer = buffer_of(BYTES, USE_FROM);
		memory = memory_of(needs.size, kind_of(needs.memoryTypeBits, SEEN | COHERENT, 0));
		vkBindBufferMemory(device, buffer, memory, 0);
	}
	else if (IS("put_askew"))
	{
		buffer = buffer_of(BYTES, USE_FROM);
		vkGetBufferMemoryRequirements(device, buffer, &needs);
		memory = memory_of(needs.size + 4096, kind_of(needs.memoryTypeBits, SEEN | COHERENT, 0));
		if (needs.alignment < 2)
			stop("this card puts a buffer anywhere");
		vkBindBufferMemory(device, buffer, memory, 1);
	}
	else if (IS("put_short"))
	{
		buffer = buffer_of(BYTES, USE_FROM);
		vkGetBufferMemoryRequirements(device, buffer, &needs);
		memory = memory_of(needs.size, kind_of(needs.memoryTypeBits, SEEN | COHERENT, 0));
		vkBindBufferMemory(device, buffer, memory, needs.alignment * 4);
	}
	else if (IS("kind_wrong"))
	{
		/* an image in memory the processor sees, on a card whose images lie
		   in its own alone */
		image = image_of(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO);
		vkGetImageMemoryRequirements(device, image, &needs);
		memory = memory_of(needs.size, kind_of(~needs.memoryTypeBits, SEEN | COHERENT, 0));
		vkBindImageMemory(device, image, memory, 0);
	}
	else if (IS("one_piece"))
	{
		/* an image and a buffer side by side in one piece */
		VkMemoryRequirements image_needs;
		VkDeviceSize place;
		image = image_of(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO);
		vkGetImageMemoryRequirements(device, image, &image_needs);
		buffer = buffer_of(BYTES, USE_FROM);
		vkGetBufferMemoryRequirements(device, buffer, &needs);
		place = (image_needs.size + needs.alignment - 1) / needs.alignment * needs.alignment;
		memory = memory_of(place + needs.size, kind_of(image_needs.memoryTypeBits & needs.memoryTypeBits, 0, 0));
		vkBindImageMemory(device, image, memory, 0);
		vkBindBufferMemory(device, buffer, memory, place);
	}
	else if (IS("stale_unflushed") || IS("stale_unseen"))
	{
		/* memory that is not coherent: the processor's bytes not flushed
		   before the card reads them, or the card's never asked for */
		int const unseen = IS("stale_unseen");
		buffer = whole_buffer(USE_FROM, SEEN, COHERENT, &memory);
		into = whole_buffer(USE_INTO, SEEN, COHERENT, &other);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_FROM | USE_INTO, &third);
		fill(memory, unseen);
		begin();
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		if (unseen)
		{
			layout_out(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
			copy_out(image, into);
			to_processor(into);
			run();
			vkDestroyBuffer(device, into, NULL);
			vkFreeMemory(device, other, NULL);
		}
	}

	/* ---- an image's content, its layouts and its parts ---- */
	else if (IS("read_unwritten") || IS("content_given_up"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		into = whole_buffer(USE_INTO, SEEN | COHERENT, 0, &other);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_FROM | USE_INTO, &third);
		begin();
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		if (IS("content_given_up"))
			copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		/* (from no layout: what the image held is given up) */
		layout_out(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED);
		copy_out(image, into);
	}
	else if (IS("part_alone") || IS("both_parts"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		image = whole_image(depth_format(), USE_INTO | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, &third);
		begin();
		if (IS("part_alone"))
			layout_first(image, VK_IMAGE_ASPECT_DEPTH_BIT);
		else
		{
			layout_first(image, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
			copy_in(buffer, image, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		}
	}
	else if (IS("part_of_levels"))
	{
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &third);
		begin();
		layout_parts(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, STAGE_TOP, 0,
			STAGE_TRANSFER, ACCESS_TRANSFER_WRITE, 0);
	}
	else if (IS("access_of_no_stage"))
	{
		/* a write of a colour image, which the copies' stage never makes */
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &third);
		begin();
		layout_parts(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			STAGE_TRANSFER, ACCESS_COLOUR_WRITE, STAGE_TRANSFER, ACCESS_TRANSFER_WRITE, 1);
	}
	else if (IS("layout_not_made_for"))
	{
		/* to the layout shaders read in, an image not made to be read */
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &third);
		begin();
		layout_parts(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, STAGE_TOP,
			0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, 1);
	}
	else if (IS("layout_of_its_own"))
	{
		printf("result %d\n", (int)image_made(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &image));
	}
	else if (IS("copy_not_made_for"))
	{
		/* out of a buffer made only to be copied into */
		buffer = whole_buffer(USE_INTO, SEEN | COHERENT, 0, &memory);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO, &third);
		begin();
		layout_first(image, VK_IMAGE_ASPECT_COLOR_BIT);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	}
	else if (IS("copy_wrong_layout"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_INTO | USE_SAMPLED, &third);
		begin();
		layout_parts(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, STAGE_TOP,
			0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, 1);
		copy_in(buffer, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	}

	/* ---- formats ---- */
	else if (IS("format_missing"))
	{
		/* the 24-bit depth with a stencil, which one maker's cards have not */
		printf("result %d\n", (int)image_made(VK_FORMAT_D24_UNORM_S8_UINT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
			VK_IMAGE_LAYOUT_UNDEFINED, &image));
		image = 0;
	}
	else if (IS("format_use"))
	{
		/* a depth format as a colour image to draw into */
		printf("result %d\n", (int)image_made(depth_format(), VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
			&image));
	}

	/* ---- features and counts ---- */
	else if (IS("slant"))
		sampler_of(1);
	else if (IS("samplers"))
	{
		uint32_t i, most = card.rest.limits.maxSamplerAllocationCount;
		if (most > 8192)
			stop("this card makes more samplers than the test tries");
		for (i = 0; i <= most; i++)
			sampler_of(0);
	}
	else if (IS("exact_count") || IS("query_past"))
	{
		VkQueryPool const queries = queries_of(2);
		begin();
		vkCmdResetQueryPool(commands, queries, 0, 2);
		if (IS("exact_count"))
			vkCmdBeginQuery(commands, queries, 0, VK_QUERY_CONTROL_PRECISE_BIT);
		else
			vkCmdBeginQuery(commands, queries, 5, 0);
	}
	else if (IS("capability"))
		module_of(1, 1, 1, NO_STEP);
	else if (IS("group"))
		module_of(16, 16, 0, NO_STEP);
	else if (IS("joined") || IS("own_step") || IS("remainder"))
		/* a sum a card may join with another; one it may not; a remainder whose answer it may choose */
		vkDestroyShaderModule(device, module_of(1, 1, 0, IS("joined") ? SUM : IS("own_step") ? OWN_SUM : REMAINDER), NULL);
	else if (IS("sets") || IS("pushed"))
	{
		VkPipelineLayout layout = 0;
		printf("result %d\n", (int)layout_made(IS("sets") ? card.rest.limits.maxBoundDescriptorSets + 1 : 1,
			IS("pushed") ? card.rest.limits.maxPushConstantsSize + 4 : 0, &layout));
	}
	else if (IS("pool_sets"))
		printf("result %d\n", (int)sets_asked(1, 2));
	else if (IS("pool_room"))
		printf("result %d\n", (int)sets_asked(2, 1));
	else if (IS("pool_kept"))
		printf("result %d\n", (int)sets_asked(2, 2));
	else if (IS("corners"))
	{
		/* a pipeline of 17 buffers of corners, for a pass that is gone, so
		   that no driver is given it */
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
	else if (IS("stale_askew"))
	{
		/* memory that is not coherent, flushed for a size no card's pieces fit */
		mapped_range range;
		buffer = whole_buffer(USE_FROM, SEEN, COHERENT, &memory);
		if (vkMapMemory(device, memory, 0, BYTES, 0, &at) != VK_SUCCESS)
			stop("the memory was not mapped");
		memset(&range, 0, sizeof(range));
		range.sType = 6;
		range.memory = memory;
		range.size = 100;
		printf("result %d\n", flush_ranges ? (int)flush_ranges(device, 1, &range) : 1);
	}
	else if (IS("empty_place"))
		empty_place();
	else if (IS("unbound"))
	{
		begin();
		vkCmdDispatch(commands, 1, 1, 1);
	}

	/* ---- passes ---- */
	else if (IS("pass_keeps_nothing") || IS("pass_access"))
	{
		/* a pass that keeps what an image in no layout holds; a pass ordered
		   after a copy's write by the stage that writes colours */
		VkRenderPass pass = 0;
		printf("result %d\n", (int)pass_made(IS("pass_keeps_nothing") ? VK_IMAGE_LAYOUT_UNDEFINED :
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, IS("pass_access") ? ACCESS_TRANSFER_WRITE : ACCESS_COLOUR_WRITE, &pass));
	}

	/* ---- command buffers ---- */
	else if (IS("not_ended"))
	{
		begin();
		printf("result %d\n", (int)give());
	}
	else if (IS("not_begun"))
		printf("result %d\n", (int)vkEndCommandBuffer(commands));
	else if (IS("given_twice"))
	{
		/* (on a card that holds its work back: the first is still out) */
		begin();
		if (vkEndCommandBuffer(commands) != VK_SUCCESS || give() != VK_SUCCESS)
			stop("the commands were not taken");
		{
			VkSubmitInfo info;
			memset(&info, 0, sizeof(info));
			info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
			info.commandBufferCount = 1;
			info.pCommandBuffers = &commands;
			printf("result %d\n", (int)vkQueueSubmit(queue, 1, &info, 0));
		}
		vkDeviceWaitIdle(device);
	}
	else if (IS("ahead_kept") || IS("ahead_used") || IS("ahead_order"))
	{
		buffer = whole_buffer(USE_FROM, SEEN | COHERENT, 0, &memory);
		image = whole_image(VK_FORMAT_R8G8B8A8_UNORM, USE_FROM | USE_INTO | USE_SAMPLED, &third);
		ahead_of_frame(buffer, image, IS("ahead_used"), IS("ahead_order"));
		vkDestroyImage(device, image, NULL);
		vkDestroyBuffer(device, buffer, NULL);
		vkFreeMemory(device, third, NULL);
		vkFreeMemory(device, memory, NULL);
	}

	/* ---- the program's end: the device never given back; given back by an
	   exit-time function, which the one the stand-in registers at the first
	   pipeline runs before; given back in time ---- */
	else if (IS("left_open"))
	{
		printf("done %s\n", name);
		return 0;
	}
	else if (IS("end_late") || IS("end_in_time"))
	{
		VkPipeline pipeline = 0;
		if (IS("end_late"))
			atexit(all_back);
		/* (the card refuses it: WATCH_FAIL) */
		if (vkCreateGraphicsPipelines(device, 0, 1, NULL, NULL, &pipeline) == VK_SUCCESS)
			stop("a pipeline of nothing was made");
		if (IS("end_late"))
		{
			printf("done %s\n", name);
			return 0;
		}
	}
	else
		stop("no such rule");
	all_back();
	printf("done %s\n", name);
	return 0;
}
