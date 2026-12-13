/* port/graphics/graphics_vulkan.c: the port's drawing backend on Vulkan,
   its first step. It is off unless HALO2_PORT_GRAPHICS is "vulkan"; the
   headless device stays the default. The host's Vulkan loader is loaded
   when the program runs (as port/sound loads the sound server's library),
   so the port builds on a host with no Vulkan development package: the
   interface the backend uses is declared in vulkan_api.h, written from
   the public Vulkan specification.

   What it does now, with no shaders: for each colour target the device
   works on (graphics_target.c: a linear 32-bit surface, known by where
   its pixels are) it keeps an image of the same size off screen. A clear
   is done on the image, within the viewport rectangle the target layer
   gives. The pixels the game writes into the target's memory itself
   (function_13d80 writes into the back buffer every frame) are copied
   into the image before the backend works on it again and when the frame
   is presented; the image's pixels are copied back into the memory before
   the game reads or writes it (a lock, the pixel finder). The image can
   be read back as it is, for the frame file and the tests.

   The image's format keeps a pixel's four bytes in the frame buffer's
   order (blue, green, red, alpha from the lowest address: the game's
   colour word, see graphics_target.c), so a copy either way is byte for
   byte. HALO2_PORT_VULKAN_DEVICE picks the host device whose name
   contains it (for example llvmpipe, the software one); without it the
   first device that is not a software one is taken, else the first.

   The check: with HALO2_PORT_GRAPHICS_CHECK set (to anything but 0) the
   headless device's memory is kept alongside. A clear is done both ways,
   on the image and in the memory; the image's pixels never come back to
   the memory; what the game writes into the memory is found by comparing
   the memory with a copy kept when the two were last in step, and only
   the rectangle that changed goes to the image. At every presented frame
   the image is read back and compared with the memory byte for byte, and
   the frames that differ are counted and noted. It holds as long as
   everything the backend draws has a twin in memory, which is true of
   this step (the clear).

   Drawing: the triangles the target layer gives (graphics_raster.c makes
   them from an immediate primitive's vertices, after the vertex stage)
   are drawn by one pipeline, whose two shaders are SPIR-V the port writes
   itself (port_spirv_vertex and port_spirv_fragment below): the vertex
   shader passes a corner's place and colour on, the fragment shader the
   colour, unweighted by depth. A corner's window place reaches the device
   unchanged: the viewport is twice a power of two wide and high, centred
   on the window's corner, so the device's scale is that power of two and
   the place is given as a fraction of it (both exact). The colour write
   mask picks one of 16 pipelines, each made when first needed. With the
   check the software rasteriser draws the same triangles into the memory
   and its kept copy, so the frame compares what the two drew.

   When the loader, a device or any call fails, a note says so once and
   the backend turns itself off: the headless device's own paths go on. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics.h"
#include "vulkan_api.h"

/* The loader was built for the host's own 32-bit rules, where a 64-bit
   member sits on a 4-byte boundary. A build of this file that lays
   structures out another way (the alignment switch the game's own code is
   compiled with, say) would hand the loader structures it reads wrongly,
   so such a build stops here. The sizes are counted from the
   specification's member lists. */
#define PORT_VULKAN_SIZE(type, bytes) typedef char port_vulkan_size_of_##type[sizeof(type) == (bytes) ? 1 : -1];
PORT_VULKAN_SIZE(VkMemoryHeap, 12)
PORT_VULKAN_SIZE(VkPhysicalDeviceMemoryProperties, 456)
PORT_VULKAN_SIZE(VkMemoryRequirements, 20)
PORT_VULKAN_SIZE(VkMemoryAllocateInfo, 20)
PORT_VULKAN_SIZE(VkImageCreateInfo, 68)
PORT_VULKAN_SIZE(VkImageViewCreateInfo, 64)
PORT_VULKAN_SIZE(VkBufferCreateInfo, 36)
PORT_VULKAN_SIZE(VkBufferImageCopy, 56)
PORT_VULKAN_SIZE(VkImageMemoryBarrier, 60)
PORT_VULKAN_SIZE(VkFramebufferCreateInfo, 40)
PORT_VULKAN_SIZE(VkRenderPassBeginInfo, 48)
PORT_VULKAN_SIZE(VkSubmitInfo, 36)
PORT_VULKAN_SIZE(VkShaderModuleCreateInfo, 20)
PORT_VULKAN_SIZE(VkPipelineShaderStageCreateInfo, 32)
PORT_VULKAN_SIZE(VkPipelineVertexInputStateCreateInfo, 28)
PORT_VULKAN_SIZE(VkPipelineRasterizationStateCreateInfo, 52)
PORT_VULKAN_SIZE(VkPipelineMultisampleStateCreateInfo, 36)
PORT_VULKAN_SIZE(VkPipelineColorBlendAttachmentState, 32)
PORT_VULKAN_SIZE(VkPipelineColorBlendStateCreateInfo, 44)
PORT_VULKAN_SIZE(VkGraphicsPipelineCreateInfo, 88)
PORT_VULKAN_SIZE(VkPipelineInputAssemblyStateCreateInfo, 20)
PORT_VULKAN_SIZE(VkPipelineViewportStateCreateInfo, 28)
PORT_VULKAN_SIZE(VkPipelineDynamicStateCreateInfo, 20)
PORT_VULKAN_SIZE(VkPipelineLayoutCreateInfo, 28)
PORT_VULKAN_SIZE(VkDescriptorSetLayoutBinding, 20)
PORT_VULKAN_SIZE(VkDescriptorSetLayoutCreateInfo, 20)
PORT_VULKAN_SIZE(VkViewport, 24)
#undef PORT_VULKAN_SIZE

/* one pointer per call, filled from the loader by name */
#define PORT_VULKAN_POINTER(name, result, arguments) static result (*name) arguments;
PORT_VULKAN_CALLS(PORT_VULKAN_POINTER)
#undef PORT_VULKAN_POINTER

static pthread_mutex_t port_vulkan_lock = PTHREAD_MUTEX_INITIALIZER;
static int port_vulkan_state;            /* 0 not tried yet, 1 on, -1 off */
static int port_vulkan_check;            /* HALO2_PORT_GRAPHICS_CHECK: the memory kept alongside and compared */
static void *port_vulkan_library;
static char port_vulkan_name[256];

static VkInstance port_vk_instance;
static VkPhysicalDevice port_vk_physical;
static VkDevice port_vk_device;
static VkQueue port_vk_queue;
static uint32_t port_vk_queue_family;
static VkPhysicalDeviceMemoryProperties port_vk_memory;
static VkCommandPool port_vk_pool;
static VkCommandBuffer port_vk_commands;
static int port_vk_recording;            /* commands recorded and not yet given to the host device */
static VkRenderPass port_vk_render_pass;
/* the depth and stencil buffer: the host format that holds it (0 when the
   host device has none: the depth stays in the device's memory), whether
   its depth is a float, and a pass with that one attachment */
static uint32_t port_vk_depth_format;
static int port_vk_depth_float;
static VkRenderPass port_vk_depth_pass;

/* an image over a target's memory (a colour target, or the depth and
   stencil buffer), with the buffer its pixels pass through on their way
   to and from the memory */
struct port_vulkan_image
{
	int used;
	int depth;                           /* the depth and stencil buffer */
	DWORD physical, width, height, pitch;
	VkImage image;
	VkDeviceMemory image_memory;
	VkImageView view;
	VkFramebuffer framebuffer;
	VkBuffer staging;
	VkDeviceMemory staging_memory;
	unsigned char *staging_bytes;        /* mapped: a colour target's rows as the memory has them (pitch *
	                                        height bytes); a depth buffer's depths (4 bytes each), then its
	                                        stencils (1 byte each), width a row */
	uint32_t layout;
	int image_newer;                     /* the backend drew since the memory last had the pixels */
	int memory_newer;                    /* the game may have written since the image last had them */
	int staging_busy;                    /* a recorded command still reads the buffer */
	unsigned char *shadow;               /* the check: the memory as it was when the two were last in step */
	unsigned long used_at;
};
#define PORT_VULKAN_IMAGES 8
static struct port_vulkan_image port_vulkan_images[PORT_VULKAN_IMAGES];
static unsigned long port_vulkan_clock;

/* drawing: the two shaders, the layout, a pipeline per colour write mask
   (made when first needed), and the buffer the corners go through
   (mapped; filled from its start after each time the host device is
   waited for) */
static VkShaderModule port_vk_vertex_shader, port_vk_fragment_shader;
static VkPipelineLayout port_vk_pipeline_layout;
static VkPipeline port_vk_pipelines[16];
static VkBuffer port_vk_vertex_buffer;
static VkDeviceMemory port_vk_vertex_memory;
static float *port_vk_vertex_floats;
static size_t port_vk_vertex_used;      /* bytes */
static int port_vk_drawing;             /* 0 not tried yet, 1 ready, -1 failed */
#define PORT_VULKAN_VERTEX_BYTES (4u << 20)
#define PORT_VULKAN_CORNER_FLOATS 8     /* a place (x, y, z, w) and a colour */

/* ---- failing ---- */

/* a call failed: say so once and go back to the headless paths (the
   images stay as they are; nothing reads them again) */
static int port_vulkan_fail(char const *what)
{
	fprintf(stderr, "graphics: Vulkan backend off, the headless device goes on: %s\n", what);
	port_vulkan_state = -1;
	return 0;
}

/* ---- starting ---- */

static int port_vulkan_load(void)
{
	port_vulkan_library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
	if (!port_vulkan_library)
		return port_vulkan_fail("the host has no Vulkan loader (libvulkan.so.1)");
#define PORT_VULKAN_LOOKUP(name, result, arguments) \
	name = (result (*) arguments)dlsym(port_vulkan_library, #name); \
	if (!name) \
		return port_vulkan_fail("the Vulkan loader lacks " #name);
	PORT_VULKAN_CALLS(PORT_VULKAN_LOOKUP)
#undef PORT_VULKAN_LOOKUP
	return 1;
}

/* the host device: the one HALO2_PORT_VULKAN_DEVICE names, else the first
   that is not a software device, else the first; and its first queue
   family that draws */
static int port_vulkan_pick(void)
{
	VkPhysicalDevice devices[16];
	VkQueueFamilyProperties families[16];
	uint32_t count = 0, i, family_count;
	int chosen = -1, software = -1;
	char software_name[sizeof(port_vulkan_name)];
	char const *wanted = getenv("HALO2_PORT_VULKAN_DEVICE");
	if (wanted && !*wanted)
		wanted = NULL;
	if (vkEnumeratePhysicalDevices(port_vk_instance, &count, NULL) != VK_SUCCESS || count == 0)
		return port_vulkan_fail("the host has no Vulkan device");
	if (count > 16)
		count = 16;
	/* a short list is not an error: the first 16 are enough to choose from */
	if (vkEnumeratePhysicalDevices(port_vk_instance, &count, devices) < 0 || count == 0)
		return port_vulkan_fail("the host's Vulkan devices could not be listed");
	for (i = 0; i < count && chosen < 0; i++)
	{
		static port_vk_physical_device_properties properties;
		memset(&properties, 0, sizeof(properties));
		vkGetPhysicalDeviceProperties(devices[i], &properties);
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		if (wanted ? strstr(properties.deviceName, wanted) != NULL :
			properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU)
		{
			chosen = (int)i;
			memcpy(port_vulkan_name, properties.deviceName, sizeof(port_vulkan_name));
		}
		else if (!wanted && software < 0)
		{
			software = (int)i;
			memcpy(software_name, properties.deviceName, sizeof(software_name));
		}
	}
	if (chosen < 0 && software >= 0)
	{
		chosen = software;
		memcpy(port_vulkan_name, software_name, sizeof(port_vulkan_name));
	}
	if (chosen < 0)
		return port_vulkan_fail("no Vulkan device has the name HALO2_PORT_VULKAN_DEVICE asks for");
	port_vk_physical = devices[chosen];
	family_count = 0;
	vkGetPhysicalDeviceQueueFamilyProperties(port_vk_physical, &family_count, NULL);
	if (family_count > 16)
		family_count = 16;
	vkGetPhysicalDeviceQueueFamilyProperties(port_vk_physical, &family_count, families);
	for (i = 0; i < family_count; i++)
		if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[i].queueCount)
		{
			port_vk_queue_family = i;
			return 1;
		}
	return port_vulkan_fail("the Vulkan device has no queue that draws");
}

static void port_vulkan_stop(void);

static int port_vulkan_start(void)
{
	static float const priority = 1.0f;
	VkApplicationInfo application;
	VkInstanceCreateInfo instance_info;
	VkDeviceQueueCreateInfo queue_info;
	VkDeviceCreateInfo device_info;
	VkCommandPoolCreateInfo pool_info;
	VkCommandBufferAllocateInfo allocate_info;
	VkAttachmentDescription attachment;
	VkAttachmentReference reference;
	VkSubpassDescription subpass;
	VkRenderPassCreateInfo pass_info;
	if (!port_vulkan_load())
		return 0;
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = VK_API_VERSION_1_0;
	memset(&instance_info, 0, sizeof(instance_info));
	instance_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	instance_info.pApplicationInfo = &application;
	if (vkCreateInstance(&instance_info, NULL, &port_vk_instance) != VK_SUCCESS)
		return port_vulkan_fail("no Vulkan instance");
	if (!port_vulkan_pick())
		return 0;
	memset(&queue_info, 0, sizeof(queue_info));
	queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	queue_info.queueFamilyIndex = port_vk_queue_family;
	queue_info.queueCount = 1;
	queue_info.pQueuePriorities = &priority;
	memset(&device_info, 0, sizeof(device_info));
	device_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	device_info.queueCreateInfoCount = 1;
	device_info.pQueueCreateInfos = &queue_info;
	if (vkCreateDevice(port_vk_physical, &device_info, NULL, &port_vk_device) != VK_SUCCESS)
		return port_vulkan_fail("the Vulkan device could not be opened");
	vkGetDeviceQueue(port_vk_device, port_vk_queue_family, 0, &port_vk_queue);
	vkGetPhysicalDeviceMemoryProperties(port_vk_physical, &port_vk_memory);
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	pool_info.queueFamilyIndex = port_vk_queue_family;
	if (vkCreateCommandPool(port_vk_device, &pool_info, NULL, &port_vk_pool) != VK_SUCCESS)
		return port_vulkan_fail("no command pool");
	memset(&allocate_info, 0, sizeof(allocate_info));
	allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate_info.commandPool = port_vk_pool;
	allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate_info.commandBufferCount = 1;
	if (vkAllocateCommandBuffers(port_vk_device, &allocate_info, &port_vk_commands) != VK_SUCCESS)
		return port_vulkan_fail("no command buffer");
	/* one colour attachment that keeps what the image holds: the clear is
	   a command inside the pass, over the rectangle asked for */
	memset(&attachment, 0, sizeof(attachment));
	attachment.format = VK_FORMAT_B8G8R8A8_UNORM;
	attachment.samples = VK_SAMPLE_COUNT_1_BIT;
	attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	attachment.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	reference.attachment = 0;
	reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	memset(&subpass, 0, sizeof(subpass));
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 1;
	subpass.pColorAttachments = &reference;
	memset(&pass_info, 0, sizeof(pass_info));
	pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	pass_info.attachmentCount = 1;
	pass_info.pAttachments = &attachment;
	pass_info.subpassCount = 1;
	pass_info.pSubpasses = &subpass;
	if (vkCreateRenderPass(port_vk_device, &pass_info, NULL, &port_vk_render_pass) != VK_SUCCESS)
		return port_vulkan_fail("no render pass");
	/* the depth and stencil buffer: a 24-bit depth and an 8-bit stencil
	   as the device's word has them, or else a floating-point depth (the
	   word's 24-bit depth as a fraction), in a pass of its own that keeps
	   both parts; with neither the depth buffer stays in memory */
	{
		VkFormatProperties properties;
		memset(&properties, 0, sizeof(properties));
		vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_D24_UNORM_S8_UINT, &properties);
		if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
			port_vk_depth_format = VK_FORMAT_D24_UNORM_S8_UINT;
		else
		{
			memset(&properties, 0, sizeof(properties));
			vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_D32_SFLOAT_S8_UINT, &properties);
			if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
			{
				port_vk_depth_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
				port_vk_depth_float = 1;
			}
		}
	}
	if (port_vk_depth_format)
	{
		attachment.format = port_vk_depth_format;
		attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
		attachment.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		attachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		reference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		subpass.colorAttachmentCount = 0;
		subpass.pColorAttachments = NULL;
		subpass.pDepthStencilAttachment = &reference;
		if (vkCreateRenderPass(port_vk_device, &pass_info, NULL, &port_vk_depth_pass) != VK_SUCCESS)
			return port_vulkan_fail("no render pass for the depth buffer");
	}
	/* registered after the host device exists, so it runs before the
	   driver's own exit handlers */
	atexit(port_vulkan_stop);
	return 1;
}

int port_vulkan_on(void)
{
	int state = port_vulkan_state;
	if (state)
		return state > 0;
	pthread_mutex_lock(&port_vulkan_lock);
	if (!port_vulkan_state)
	{
		char const *wanted = getenv("HALO2_PORT_GRAPHICS");
		char const *check = getenv("HALO2_PORT_GRAPHICS_CHECK");
		if (!wanted || strcmp(wanted, "vulkan") != 0)
			port_vulkan_state = -1;
		else if (port_vulkan_start())
		{
			port_vulkan_check = check && *check && strcmp(check, "0") != 0;
			port_vulkan_state = 1;
			fprintf(stderr, "graphics: Vulkan backend on (%s), depth buffer: %s%s\n", port_vulkan_name,
				port_vulkan_depth_format_name(),
				port_vulkan_check ? ", every frame checked against the device's memory" : "");
		}
		else
			port_vulkan_state = -1;
	}
	state = port_vulkan_state;
	pthread_mutex_unlock(&port_vulkan_lock);
	return state > 0;
}

int port_vulkan_checking(void)
{
	return port_vulkan_on() && port_vulkan_check;
}

char const *port_vulkan_device_name(void)
{
	return port_vulkan_name;
}

/* ---- commands ---- */

static int port_vk_begin(void)
{
	VkCommandBufferBeginInfo info;
	if (port_vk_recording)
		return 1;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (vkBeginCommandBuffer(port_vk_commands, &info) != VK_SUCCESS)
		return port_vulkan_fail("a command buffer could not be begun");
	port_vk_recording = 1;
	return 1;
}

/* gives the recorded commands to the host device and waits for them */
static int port_vk_flush(void)
{
	VkSubmitInfo submit;
	int i;
	if (!port_vk_recording)
		return 1;
	port_vk_recording = 0;
	if (vkEndCommandBuffer(port_vk_commands) != VK_SUCCESS)
		return port_vulkan_fail("a command buffer could not be ended");
	memset(&submit, 0, sizeof(submit));
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = &port_vk_commands;
	if (vkQueueSubmit(port_vk_queue, 1, &submit, VK_NULL_HANDLE) != VK_SUCCESS ||
		vkQueueWaitIdle(port_vk_queue) != VK_SUCCESS)
		return port_vulkan_fail("the host device did not take the commands");
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
		port_vulkan_images[i].staging_busy = 0;
	port_vk_vertex_used = 0;
	return 1;
}

/* moves the image to the layout the next command needs, keeping its
   pixels (a new image has none to keep) */
static void port_vk_layout(struct port_vulkan_image *image, uint32_t layout)
{
	VkImageMemoryBarrier barrier;
	VkFlags stages[2], access[2];
	uint32_t which[2];
	int i;
	if (image->layout == layout)
		return;
	which[0] = image->layout;
	which[1] = layout;
	for (i = 0; i < 2; i++)
	{
		switch (which[i])
		{
		case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
			access[i] = VK_ACCESS_TRANSFER_WRITE_BIT;
			stages[i] = VK_PIPELINE_STAGE_TRANSFER_BIT;
			break;
		case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
			access[i] = VK_ACCESS_TRANSFER_READ_BIT;
			stages[i] = VK_PIPELINE_STAGE_TRANSFER_BIT;
			break;
		case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
			access[i] = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
			stages[i] = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
			break;
		case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
			access[i] = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
			stages[i] = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
			break;
		default:
			access[i] = 0;
			stages[i] = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
			break;
		}
	}
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.srcAccessMask = access[0];
	barrier.dstAccessMask = access[1];
	barrier.oldLayout = image->layout;
	barrier.newLayout = layout;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image->image;
	barrier.subresourceRange.aspectMask = image->depth ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT :
		VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.layerCount = 1;
	vkCmdPipelineBarrier(port_vk_commands, stages[0], stages[1], 0, 0, NULL, 0, NULL, 1, &barrier);
	image->layout = layout;
}

/* ---- images ---- */

/* host memory of a kind the requirements allow, with the properties
   wanted (or, failing those, any kind allowed) */
static int port_vk_allocate(VkMemoryRequirements const *requirements, VkFlags wanted, VkDeviceMemory *memory)
{
	VkMemoryAllocateInfo info;
	uint32_t i, type = ~0u;
	for (i = 0; i < port_vk_memory.memoryTypeCount && i < 32; i++)
		if ((requirements->memoryTypeBits & (1u << i)) &&
			(port_vk_memory.memoryTypes[i].propertyFlags & wanted) == wanted)
		{
			type = i;
			break;
		}
	if (type == ~0u)
	{
		if (wanted & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
			return 0;
		for (i = 0; i < port_vk_memory.memoryTypeCount && i < 32; i++)
			if (requirements->memoryTypeBits & (1u << i))
			{
				type = i;
				break;
			}
		if (type == ~0u)
			return 0;
	}
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = requirements->size;
	info.memoryTypeIndex = type;
	return vkAllocateMemory(port_vk_device, &info, NULL, memory) == VK_SUCCESS;
}

static void port_vk_image_destroy(struct port_vulkan_image *image)
{
	if (!image->used)
		return;
	/* nothing recorded may still name it */
	port_vk_flush();
	if (image->framebuffer)
		vkDestroyFramebuffer(port_vk_device, image->framebuffer, NULL);
	if (image->view)
		vkDestroyImageView(port_vk_device, image->view, NULL);
	if (image->image)
		vkDestroyImage(port_vk_device, image->image, NULL);
	if (image->image_memory)
		vkFreeMemory(port_vk_device, image->image_memory, NULL);
	if (image->staging)
		vkDestroyBuffer(port_vk_device, image->staging, NULL);
	if (image->staging_memory)
		vkFreeMemory(port_vk_device, image->staging_memory, NULL);   /* unmaps it too */
	free(image->shadow);
	memset(image, 0, sizeof(*image));
}

static int port_vk_image_create(struct port_vulkan_image *image, struct port_target const *target)
{
	VkImageCreateInfo image_info;
	VkImageViewCreateInfo view_info;
	VkFramebufferCreateInfo framebuffer_info;
	VkBufferCreateInfo buffer_info;
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	uint32_t format = target->depth ? port_vk_depth_format : VK_FORMAT_B8G8R8A8_UNORM;
	memset(image, 0, sizeof(*image));
	image->used = 1;
	image->depth = target->depth;
	if (!format)
		return 0;
	image->physical = target->physical;
	image->width = target->width;
	image->height = target->height;
	image->pitch = target->pitch;
	image->layout = VK_IMAGE_LAYOUT_UNDEFINED;
	/* the memory has the pixels: they go to the image before its first use */
	image->memory_newer = 1;

	memset(&image_info, 0, sizeof(image_info));
	image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	image_info.imageType = VK_IMAGE_TYPE_2D;
	image_info.format = format;
	image_info.extent.width = target->width;
	image_info.extent.height = target->height;
	image_info.extent.depth = 1;
	image_info.mipLevels = 1;
	image_info.arrayLayers = 1;
	image_info.samples = VK_SAMPLE_COUNT_1_BIT;
	image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
	image_info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
		(target->depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT :
			VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
	image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	if (vkCreateImage(port_vk_device, &image_info, NULL, &image->image) != VK_SUCCESS)
		return 0;
	vkGetImageMemoryRequirements(port_vk_device, image->image, &requirements);
	if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &image->image_memory) ||
		vkBindImageMemory(port_vk_device, image->image, image->image_memory, 0) != VK_SUCCESS)
		return 0;

	memset(&view_info, 0, sizeof(view_info));
	view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view_info.image = image->image;
	view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
	view_info.format = format;
	view_info.subresourceRange.aspectMask = target->depth ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT :
		VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.levelCount = 1;
	view_info.subresourceRange.layerCount = 1;
	if (vkCreateImageView(port_vk_device, &view_info, NULL, &image->view) != VK_SUCCESS)
		return 0;

	memset(&framebuffer_info, 0, sizeof(framebuffer_info));
	framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	framebuffer_info.renderPass = target->depth ? port_vk_depth_pass : port_vk_render_pass;
	framebuffer_info.attachmentCount = 1;
	framebuffer_info.pAttachments = &image->view;
	framebuffer_info.width = target->width;
	framebuffer_info.height = target->height;
	framebuffer_info.layers = 1;
	if (vkCreateFramebuffer(port_vk_device, &framebuffer_info, NULL, &image->framebuffer) != VK_SUCCESS)
		return 0;

	/* the buffer the pixels pass through: a colour target's rows as the
	   memory has them, pitch bytes each; a depth buffer's two parts */
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = target->depth ? (VkDeviceSize)target->width * target->height * 5 :
		(VkDeviceSize)target->pitch * target->height;
	buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &buffer_info, NULL, &image->staging) != VK_SUCCESS)
		return 0;
	vkGetBufferMemoryRequirements(port_vk_device, image->staging, &requirements);
	if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			&image->staging_memory) ||
		vkBindBufferMemory(port_vk_device, image->staging, image->staging_memory, 0) != VK_SUCCESS ||
		vkMapMemory(port_vk_device, image->staging_memory, 0, buffer_info.size, 0, &mapped) != VK_SUCCESS || !mapped)
		return 0;
	image->staging_bytes = mapped;
	if (port_vulkan_check)
	{
		image->shadow = malloc((size_t)target->pitch * target->height);
		if (!image->shadow)
			return 0;
	}
	return 1;
}

static void port_vk_copy_region(struct port_vulkan_image const *image, VkBufferImageCopy *region)
{
	memset(region, 0, sizeof(*region));
	region->bufferRowLength = image->pitch / 4;
	region->bufferImageHeight = image->height;
	region->imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region->imageSubresource.layerCount = 1;
	region->imageExtent.width = image->width;
	region->imageExtent.height = image->height;
	region->imageExtent.depth = 1;
}

/* the regions of a whole copy: one for a colour image; two for the depth
   buffer, its depths (4 bytes each: the 24-bit depth in the low bits, or
   the float) and then its stencils (a byte each), width texels a row */
static uint32_t port_vk_copy_regions(struct port_vulkan_image const *image, VkBufferImageCopy region[2])
{
	port_vk_copy_region(image, &region[0]);
	if (!image->depth)
		return 1;
	region[0].bufferRowLength = image->width;
	region[0].imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
	region[1] = region[0];
	region[1].bufferOffset = (VkDeviceSize)image->width * image->height * 4;
	region[1].imageSubresource.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
	return 2;
}

/* the depth buffer's words (rows of line_stride bytes) to its two parts
   in the buffer, and back */
static void port_vk_depth_to_staging(struct port_vulkan_image *image, unsigned char const *rows, size_t line_stride)
{
	uint32_t *depths = (uint32_t *)image->staging_bytes;
	unsigned char *stencils = image->staging_bytes + (size_t)image->width * image->height * 4;
	DWORD row, column;
	for (row = 0; row < image->height; row++)
	{
		DWORD const *words = (DWORD const *)(rows + (size_t)row * line_stride);
		for (column = 0; column < image->width; column++)
		{
			size_t at = (size_t)row * image->width + column;
			if (port_vk_depth_float)
			{
				float f = (float)((double)(words[column] >> 8) / PORT_DEPTH_MAX);
				memcpy(&depths[at], &f, 4);
			}
			else
				depths[at] = words[column] >> 8;
			stencils[at] = (unsigned char)words[column];
		}
	}
}

static void port_vk_depth_from_staging(struct port_vulkan_image const *image, unsigned char *rows, size_t line_stride)
{
	uint32_t const *depths = (uint32_t const *)image->staging_bytes;
	unsigned char const *stencils = image->staging_bytes + (size_t)image->width * image->height * 4;
	DWORD row, column;
	for (row = 0; row < image->height; row++)
	{
		DWORD *words = (DWORD *)(rows + (size_t)row * line_stride);
		for (column = 0; column < image->width; column++)
		{
			size_t at = (size_t)row * image->width + column;
			DWORD depth;
			if (port_vk_depth_float)
			{
				float f;
				memcpy(&f, &depths[at], 4);
				depth = port_depth_of(f);
			}
			else
				depth = depths[at] & PORT_DEPTH_MAX;
			words[column] = PORT_DEPTH_WORD(depth, stencils[at]);
		}
	}
}

/* the memory's pixels to the image */
static int port_vk_upload(struct port_vulkan_image *image)
{
	VkBufferImageCopy region[2];
	uint32_t regions;
	unsigned char const *memory = port_video_pointer(image->physical);
	if (image->staging_busy && !port_vk_flush())
		return 0;
	if (image->depth)
		port_vk_depth_to_staging(image, memory, image->pitch);
	else
		memcpy(image->staging_bytes, memory, (size_t)image->pitch * image->height);
	if (image->shadow)
		memcpy(image->shadow, memory, (size_t)image->pitch * image->height);
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	regions = port_vk_copy_regions(image, region);
	vkCmdCopyBufferToImage(port_vk_commands, image->staging, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		regions, region);
	image->staging_busy = 1;
	image->memory_newer = 0;
	port_target_counts.uploads++;
	return 1;
}

/* the check: the pixels the game wrote since the image and the memory
   were last in step (the memory against the copy kept then) go to the
   image, their bounding rectangle alone, so the rest of the image stays
   what the backend drew */
static int port_vk_upload_changes(struct port_vulkan_image *image)
{
	unsigned char const *memory = port_video_pointer(image->physical);
	DWORD row, top = image->height, bottom = 0, left = image->width, right = 0;
	VkBufferImageCopy region;
	/* the depth buffer goes whole when anything in it changed */
	if (image->depth)
		return memcmp(memory, image->shadow, (size_t)image->pitch * image->height) ? port_vk_upload(image) : 1;
	for (row = 0; row < image->height; row++)
	{
		DWORD const *now = (DWORD const *)(memory + (size_t)row * image->pitch);
		DWORD const *then = (DWORD const *)(image->shadow + (size_t)row * image->pitch);
		DWORD first, last;
		if (memcmp(now, then, (size_t)image->width * 4) == 0)
			continue;
		for (first = 0; now[first] == then[first]; first++)
		{
		}
		for (last = image->width - 1; now[last] == then[last]; last--)
		{
		}
		if (top > row)
			top = row;
		bottom = row;
		if (first < left)
			left = first;
		if (last > right)
			right = last;
	}
	if (top == image->height)
		return 1;
	if (image->staging_busy && !port_vk_flush())
		return 0;
	for (row = top; row <= bottom; row++)
	{
		size_t at = (size_t)row * image->pitch + (size_t)left * 4, bytes = (size_t)(right - left + 1) * 4;
		memcpy(image->staging_bytes + at, memory + at, bytes);
		memcpy(image->shadow + at, memory + at, bytes);
	}
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_vk_copy_region(image, &region);
	region.bufferOffset = (VkDeviceSize)top * image->pitch + (VkDeviceSize)left * 4;
	region.bufferImageHeight = 0;
	region.imageOffset.x = (int32_t)left;
	region.imageOffset.y = (int32_t)top;
	region.imageExtent.width = right - left + 1;
	region.imageExtent.height = bottom - top + 1;
	vkCmdCopyBufferToImage(port_vk_commands, image->staging, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&region);
	image->staging_busy = 1;
	port_target_counts.uploads++;
	return 1;
}

/* what the memory has and the image lacks goes to the image, before the
   backend works on the image and when the frame is presented */
static int port_vk_bring_memory(struct port_vulkan_image *image)
{
	if (image->memory_newer)
		return port_vk_upload(image);
	return image->shadow ? port_vk_upload_changes(image) : 1;
}

/* the image's pixels to rows of line_stride each (the image's width * 4
   bytes of every row are written, the rest of a row is left alone) */
static int port_vk_download(struct port_vulkan_image *image, unsigned char *rows, size_t line_stride)
{
	VkBufferImageCopy region[2];
	uint32_t regions;
	DWORD row;
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	regions = port_vk_copy_regions(image, region);
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->staging,
		regions, region);
	if (!port_vk_flush())
		return 0;
	if (image->depth)
	{
		port_vk_depth_from_staging(image, rows, line_stride);
		return 1;
	}
	for (row = 0; row < image->height; row++)
		memcpy(rows + row * line_stride, image->staging_bytes + (size_t)row * image->pitch, (size_t)image->width * 4);
	return 1;
}

/* the check at a presented frame: the image, read back, against the
   memory, byte for byte; counted, and the first few differences noted */
static void port_vk_check_frame(struct port_vulkan_image *image)
{
	unsigned char const *memory = port_video_pointer(image->physical);
	unsigned char *composed = NULL;
	unsigned char const *base = image->staging_bytes;
	size_t line = image->pitch;
	VkBufferImageCopy region[2];
	uint32_t regions;
	unsigned long *checked = image->depth ? &port_target_counts.depth_checked : &port_target_counts.frames_checked;
	unsigned long *different = image->depth ? &port_target_counts.depth_different : &port_target_counts.frames_different;
	DWORD row, column;
	if (!port_vk_begin())
		return;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	regions = port_vk_copy_regions(image, region);
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->staging,
		regions, region);
	if (!port_vk_flush())
		return;
	if (image->depth)
	{
		/* the depth buffer's two parts as the device's words */
		line = (size_t)image->width * 4;
		composed = malloc(line * image->height);
		if (!composed)
			return;
		port_vk_depth_from_staging(image, composed, line);
		base = composed;
	}
	(*checked)++;
	{
		/* every pixel: how many differ, and whether only by one step in a
		   byte (a colour image's blended colours, PORT_RASTER_NUDGE) */
		unsigned long pixels = 0, first_column = 0, first_row = 0;
		DWORD first_drawn = 0, first_kept = 0;
		int far = 0;
		for (row = 0; row < image->height; row++)
		{
			DWORD const *drawn = (DWORD const *)(base + (size_t)row * line);
			DWORD const *kept = (DWORD const *)(memory + (size_t)row * image->pitch);
			if (memcmp(drawn, kept, (size_t)image->width * 4) == 0)
				continue;
			for (column = 0; column < image->width; column++)
			{
				int shift;
				if (drawn[column] == kept[column])
					continue;
				if (!pixels++)
				{
					first_column = column;
					first_row = row;
					first_drawn = drawn[column];
					first_kept = kept[column];
				}
				for (shift = 0; shift < 32; shift += 8)
				{
					int a = (int)((drawn[column] >> shift) & 0xff), b = (int)((kept[column] >> shift) & 0xff);
					if (a - b > 1 || b - a > 1)
						far = 1;
				}
			}
		}
		/* a few pixels a step apart: about one in ten thousand at most */
		if (pixels && !image->depth && !far && pixels <= (unsigned long)image->width * image->height / 10000 + 1)
		{
			if (port_target_counts.frames_near++ < 8)
				fprintf(stderr, "graphics: check: frame %lu: %lu pixels of the colour image are one step from the "
					"device's memory in a byte (blended colours), first at %lu, %lu\n", port_graphics.swaps + 1, pixels,
					first_column, first_row);
		}
		else if (pixels && (*different)++ < 8)
			fprintf(stderr, "graphics: check: frame %lu: the %s image differs from the device's memory in %lu pixels, "
				"first at %lu, %lu: %08lx against %08lx\n", port_graphics.swaps + 1,
				image->depth ? "depth and stencil" : "colour", pixels, first_column, first_row,
				(unsigned long)first_drawn, (unsigned long)first_kept);
	}
	free(composed);
	/* a line now and then, for a run that is stopped from outside */
	if (!image->depth && (port_target_counts.frames_checked == 1 || port_target_counts.frames_checked % 600 == 0))
		fprintf(stderr, "graphics: check: %lu frames compared with the device's memory byte for byte, %lu different, "
			"%lu one step apart in a few blended pixels\n", port_target_counts.frames_checked,
			port_target_counts.frames_different, port_target_counts.frames_near);
}

/* the image whose memory holds this physical address */
static struct port_vulkan_image *port_vk_image_at(DWORD physical)
{
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (image->used && physical >= image->physical && physical - image->physical < image->pitch * image->height)
			return image;
	}
	return NULL;
}

/* an image leaves the table while its memory stays: the memory gets the
   pixels first when the image's are newer */
static void port_vk_image_retire(struct port_vulkan_image *image)
{
	if (image->image_newer && port_vulkan_state > 0)
	{
		if (port_vk_download(image, port_video_pointer(image->physical), image->pitch))
			port_target_counts.downloads++;
	}
	port_vk_image_destroy(image);
}

/* the image of a target: the one over its memory when it has the target's
   shape; one of another shape or overlapping it is retired first, and
   when the table is full the one unused for longest is */
static struct port_vulkan_image *port_vk_image_of(struct port_target const *target, int create)
{
	struct port_vulkan_image *slot = NULL, *oldest = NULL;
	DWORD end = target->physical + target->pitch * target->height;
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (!image->used)
		{
			if (!slot)
				slot = image;
			continue;
		}
		if (image->physical == target->physical && image->width == target->width &&
			image->height == target->height && image->pitch == target->pitch && image->depth == target->depth)
		{
			image->used_at = ++port_vulkan_clock;
			return image;
		}
		if (create && image->physical < end && target->physical < image->physical + image->pitch * image->height)
		{
			port_vk_image_retire(image);
			if (!slot)
				slot = image;
			continue;
		}
		if (!oldest || image->used_at < oldest->used_at)
			oldest = image;
	}
	if (!create || port_vulkan_state <= 0)
		return NULL;
	if (!slot)
	{
		port_vk_image_retire(oldest);
		slot = oldest;
	}
	if (!port_vk_image_create(slot, target))
	{
		port_vk_image_destroy(slot);
		port_vulkan_fail(target->depth ? "an image for the depth buffer could not be made" :
			"an image for a colour target could not be made");
		return NULL;
	}
	slot->used_at = ++port_vulkan_clock;
	return slot;
}

/* ---- what the target layer asks for ---- */

int port_vulkan_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, D3DCOLOR color)
{
	struct port_vulkan_image *image;
	int done = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 1) : NULL;
	if (image && port_vk_bring_memory(image) && port_vk_begin())
	{
		if (width && height)
		{
			VkRenderPassBeginInfo pass;
			VkClearAttachment attachment;
			VkClearRect rectangle;
			port_vk_layout(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
			memset(&pass, 0, sizeof(pass));
			pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
			pass.renderPass = port_vk_render_pass;
			pass.framebuffer = image->framebuffer;
			pass.renderArea.extent.width = image->width;
			pass.renderArea.extent.height = image->height;
			/* the colour word's bytes as the image's channels: each byte
			   over 255 comes back as that byte */
			memset(&attachment, 0, sizeof(attachment));
			attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			attachment.clearValue.color.float32[0] = (float)((color >> 16) & 0xff) / 255.0f;
			attachment.clearValue.color.float32[1] = (float)((color >> 8) & 0xff) / 255.0f;
			attachment.clearValue.color.float32[2] = (float)(color & 0xff) / 255.0f;
			attachment.clearValue.color.float32[3] = (float)(color >> 24) / 255.0f;
			memset(&rectangle, 0, sizeof(rectangle));
			rectangle.rect.offset.x = (int32_t)x;
			rectangle.rect.offset.y = (int32_t)y;
			rectangle.rect.extent.width = width;
			rectangle.rect.extent.height = height;
			rectangle.layerCount = 1;
			vkCmdBeginRenderPass(port_vk_commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
			vkCmdClearAttachments(port_vk_commands, 1, &attachment, 1, &rectangle);
			vkCmdEndRenderPass(port_vk_commands);
			if (image->shadow)
			{
				/* the check: the caller does the same clear in the memory,
				   so the copy of the memory gets it too and the two stay
				   in step */
				DWORD row, column;
				for (row = y; row < y + height; row++)
				{
					DWORD *pixels = (DWORD *)(image->shadow + (size_t)row * image->pitch) + x;
					for (column = 0; column < width; column++)
						pixels[column] = color;
				}
			}
			else
				image->image_newer = 1;
		}
		done = image->shadow ? 2 : 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

int port_vulkan_clear_depth(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD aspects, DWORD word)
{
	struct port_vulkan_image *image;
	int done = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 && port_vk_depth_format && target->depth ? port_vk_image_of(target, 1) : NULL;
	if (image && port_vk_bring_memory(image) && port_vk_begin())
	{
		if (width && height && (aspects & 3))
		{
			VkRenderPassBeginInfo pass;
			VkClearAttachment attachment;
			VkClearRect rectangle;
			port_vk_layout(image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
			memset(&pass, 0, sizeof(pass));
			pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
			pass.renderPass = port_vk_depth_pass;
			pass.framebuffer = image->framebuffer;
			pass.renderArea.extent.width = image->width;
			pass.renderArea.extent.height = image->height;
			/* the word's 24-bit depth as the fraction it stands for, and
			   its stencil byte; each part alone keeps the other */
			memset(&attachment, 0, sizeof(attachment));
			attachment.aspectMask = ((aspects & 1) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
				((aspects & 2) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
			attachment.clearValue.depthStencil.depth = (float)((double)(word >> 8) / PORT_DEPTH_MAX);
			attachment.clearValue.depthStencil.stencil = word & 0xffu;
			memset(&rectangle, 0, sizeof(rectangle));
			rectangle.rect.offset.x = (int32_t)x;
			rectangle.rect.offset.y = (int32_t)y;
			rectangle.rect.extent.width = width;
			rectangle.rect.extent.height = height;
			rectangle.layerCount = 1;
			vkCmdBeginRenderPass(port_vk_commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
			vkCmdClearAttachments(port_vk_commands, 1, &attachment, 1, &rectangle);
			vkCmdEndRenderPass(port_vk_commands);
			if (image->shadow)
			{
				/* the check: the caller clears the memory too; the copy of
				   the memory gets the same */
				DWORD mask = ((aspects & 1) ? 0xffffff00u : 0) | ((aspects & 2) ? 0xffu : 0), row, column;
				for (row = y; row < y + height; row++)
				{
					DWORD *words = (DWORD *)(image->shadow + (size_t)row * image->pitch) + x;
					for (column = 0; column < width; column++)
						words[column] = (words[column] & ~mask) | (word & mask);
				}
			}
			else
				image->image_newer = 1;
		}
		done = image->shadow ? 2 : 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

/* ---- drawing ---- */

/* The shaders, SPIR-V words written here from the public SPIR-V
   specification (version 1.0, the Shader capability, the logical
   addressing and GLSL450 memory model every Vulkan device takes). Each
   instruction is its word count and operation code in one word, then its
   operands; the ids are numbered by hand:
   1 the void type, 2 a function type returning it, 3 the 32-bit float,
   4 a vector of four of them, 5 and 6 pointers to such a vector as an
   input and an output, 7 the entry function, 8 its first block,
   9 and 10 the inputs, 11 and 12 the outputs, 13 and 14 loaded values
   (the fragment shader adds 15 and 16, constants, and 17, a result). */
#define PORT_SPIRV_OP(words, code) (((uint32_t)(words) << 16) | (code))
#define PORT_SPIRV_MAIN 0x6e69616du     /* "main", then a zero word ends it */

/* the header and the declarations both shaders share, after their
   entry point and decorations */
#define PORT_SPIRV_HEADER(bound) 0x07230203u, 0x00010000u, 0u, (bound), 0u, \
	PORT_SPIRV_OP(2, 17), 1,              /* the Shader capability */ \
	PORT_SPIRV_OP(3, 14), 0, 1           /* logical addressing, GLSL450 memory */
#define PORT_SPIRV_TYPES \
	PORT_SPIRV_OP(2, 19), 1,              /* 1: void */ \
	PORT_SPIRV_OP(3, 33), 2, 1,           /* 2: a function returning 1 */ \
	PORT_SPIRV_OP(3, 22), 3, 32,          /* 3: a 32-bit float */ \
	PORT_SPIRV_OP(4, 23), 4, 3, 4,        /* 4: four of them */ \
	PORT_SPIRV_OP(4, 32), 5, 1, 4,        /* 5: an input pointer to 4 */ \
	PORT_SPIRV_OP(4, 32), 6, 3, 4         /* 6: an output pointer to 4 */

/* the vertex shader: input 0 (the place, already where the device puts the
   window: see port_vulkan_draw) to the position, input 1 (the colour) to
   output 0, unweighted by depth */
static uint32_t const port_spirv_vertex[] = {
	PORT_SPIRV_HEADER(15),
	PORT_SPIRV_OP(9, 15), 0, 7, PORT_SPIRV_MAIN, 0, 9, 10, 11, 12,   /* entry point: vertex, 7, its variables */
	PORT_SPIRV_OP(4, 71), 9, 30, 0,       /* 9 at location 0 */
	PORT_SPIRV_OP(4, 71), 10, 30, 1,      /* 10 at location 1 */
	PORT_SPIRV_OP(4, 71), 11, 11, 0,      /* 11 is the built-in position */
	PORT_SPIRV_OP(4, 71), 12, 30, 0,      /* 12 at location 0 */
	PORT_SPIRV_OP(3, 71), 12, 13,         /* 12 not weighted by depth */
	PORT_SPIRV_TYPES,
	PORT_SPIRV_OP(4, 59), 5, 9, 1,        /* the variables: 9 and 10 inputs */
	PORT_SPIRV_OP(4, 59), 5, 10, 1,
	PORT_SPIRV_OP(4, 59), 6, 11, 3,       /* 11 and 12 outputs */
	PORT_SPIRV_OP(4, 59), 6, 12, 3,
	PORT_SPIRV_OP(5, 54), 1, 7, 0, 2,     /* function 7 */
	PORT_SPIRV_OP(2, 248), 8,             /* block 8 */
	PORT_SPIRV_OP(4, 61), 4, 13, 9,       /* 13 = load 9 */
	PORT_SPIRV_OP(3, 62), 11, 13,         /* store 13 in 11 */
	PORT_SPIRV_OP(4, 61), 4, 14, 10,      /* 14 = load 10 */
	PORT_SPIRV_OP(3, 62), 12, 14,         /* store 14 in 12 */
	PORT_SPIRV_OP(1, 253),                /* return */
	PORT_SPIRV_OP(1, 56)                  /* the function ends */
};

/* the fragment shader: input 0 (the colour, unweighted by depth) less
   PORT_RASTER_NUDGE in each part (15, made a vector 16) to output 0, the
   image */
static uint32_t const port_spirv_fragment[] = {
	PORT_SPIRV_HEADER(18),
	PORT_SPIRV_OP(7, 15), 4, 7, PORT_SPIRV_MAIN, 0, 9, 10,   /* entry point: fragment, 7, its variables */
	PORT_SPIRV_OP(3, 16), 7, 7,           /* the window's origin at its upper left */
	PORT_SPIRV_OP(4, 71), 9, 30, 0,       /* 9 at location 0 */
	PORT_SPIRV_OP(3, 71), 9, 13,          /* 9 not weighted by depth */
	PORT_SPIRV_OP(4, 71), 10, 30, 0,      /* 10 at location 0 */
	PORT_SPIRV_TYPES,
	PORT_SPIRV_OP(4, 43), 3, 15, PORT_RASTER_NUDGE_BITS,   /* 15: the nudge, a float */
	PORT_SPIRV_OP(7, 44), 4, 16, 15, 15, 15, 15,           /* 16: four of it */
	PORT_SPIRV_OP(4, 59), 5, 9, 1,        /* 9 an input */
	PORT_SPIRV_OP(4, 59), 6, 10, 3,       /* 10 an output */
	PORT_SPIRV_OP(5, 54), 1, 7, 0, 2,     /* function 7 */
	PORT_SPIRV_OP(2, 248), 8,             /* block 8 */
	PORT_SPIRV_OP(4, 61), 4, 13, 9,       /* 13 = load 9 */
	PORT_SPIRV_OP(5, 131), 4, 17, 13, 16, /* 17 = 13 less 16 */
	PORT_SPIRV_OP(3, 62), 10, 17,         /* store 17 in 10 */
	PORT_SPIRV_OP(1, 253),
	PORT_SPIRV_OP(1, 56)
};

static int port_vk_shader(uint32_t const *words, size_t bytes, VkShaderModule *out)
{
	VkShaderModuleCreateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = (uint32_t)bytes;
	info.pCode = words;
	return vkCreateShaderModule(port_vk_device, &info, NULL, out) == VK_SUCCESS;
}

/* the shaders, the layout and the corners' buffer, the first time a draw
   needs them */
static int port_vk_drawing_ready(void)
{
	VkPipelineLayoutCreateInfo layout_info;
	VkBufferCreateInfo buffer_info;
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	if (port_vk_drawing)
		return port_vk_drawing > 0;
	port_vk_drawing = -1;
	if (!port_vk_shader(port_spirv_vertex, sizeof(port_spirv_vertex), &port_vk_vertex_shader) ||
		!port_vk_shader(port_spirv_fragment, sizeof(port_spirv_fragment), &port_vk_fragment_shader))
		return port_vulkan_fail("the host device did not take the port's shaders");
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_pipeline_layout) != VK_SUCCESS)
		return port_vulkan_fail("no pipeline layout");
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = PORT_VULKAN_VERTEX_BYTES;
	buffer_info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
	buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &buffer_info, NULL, &port_vk_vertex_buffer) != VK_SUCCESS)
		return port_vulkan_fail("no buffer for the corners");
	vkGetBufferMemoryRequirements(port_vk_device, port_vk_vertex_buffer, &requirements);
	if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			&port_vk_vertex_memory) ||
		vkBindBufferMemory(port_vk_device, port_vk_vertex_buffer, port_vk_vertex_memory, 0) != VK_SUCCESS ||
		vkMapMemory(port_vk_device, port_vk_vertex_memory, 0, PORT_VULKAN_VERTEX_BYTES, 0, &mapped) != VK_SUCCESS ||
		!mapped)
		return port_vulkan_fail("no memory for the corners");
	port_vk_vertex_floats = mapped;
	port_vk_vertex_used = 0;
	port_vk_drawing = 1;
	return 1;
}

/* a pipeline on the colour pass: the two shaders, the layout, the number
   of four-float vectors each corner has (each an input at its own
   location, in order), the colour parts written (the device's bits: red 1,
   green 2, blue 4, alpha 8); 1 when the host device made it */
static int port_vk_make_pipeline(VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout layout,
	uint32_t vectors, VkFlags write, VkPipeline *out)
{
	VkPipelineShaderStageCreateInfo stages[2];
	VkVertexInputBindingDescription binding;
	VkVertexInputAttributeDescription attributes[8];
	VkPipelineVertexInputStateCreateInfo input;
	VkPipelineInputAssemblyStateCreateInfo assembly;
	VkPipelineViewportStateCreateInfo viewport;
	VkPipelineRasterizationStateCreateInfo raster;
	VkPipelineMultisampleStateCreateInfo multisample;
	VkPipelineColorBlendAttachmentState blend_attachment;
	VkPipelineColorBlendStateCreateInfo blend;
	VkPipelineDynamicStateCreateInfo dynamic;
	VkGraphicsPipelineCreateInfo info;
	static uint32_t const dynamic_states[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	uint32_t i;
	memset(stages, 0, sizeof(stages));
	for (i = 0; i < 2; i++)
	{
		stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stages[i].pName = "main";
	}
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertex;
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = fragment;
	if (vectors > 8)
		vectors = 8;
	binding.binding = 0;
	binding.stride = vectors * 4 * sizeof(float);
	binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
	for (i = 0; i < vectors; i++)
	{
		attributes[i].location = i;
		attributes[i].binding = 0;
		attributes[i].format = VK_FORMAT_R32G32B32A32_SFLOAT;
		attributes[i].offset = i * 4 * sizeof(float);
	}
	memset(&input, 0, sizeof(input));
	input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	input.vertexBindingDescriptionCount = 1;
	input.pVertexBindingDescriptions = &binding;
	input.vertexAttributeDescriptionCount = vectors;
	input.pVertexAttributeDescriptions = attributes;
	memset(&assembly, 0, sizeof(assembly));
	assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	memset(&viewport, 0, sizeof(viewport));
	viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	viewport.viewportCount = 1;
	viewport.scissorCount = 1;
	memset(&raster, 0, sizeof(raster));
	raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.cullMode = VK_CULL_MODE_NONE;
	raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	raster.lineWidth = 1.0f;
	memset(&multisample, 0, sizeof(multisample));
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	memset(&blend_attachment, 0, sizeof(blend_attachment));
	blend_attachment.colorWriteMask = write & 15;
	memset(&blend, 0, sizeof(blend));
	blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	blend.logicOp = VK_LOGIC_OP_COPY;
	blend.attachmentCount = 1;
	blend.pAttachments = &blend_attachment;
	memset(&dynamic, 0, sizeof(dynamic));
	dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamic.dynamicStateCount = 2;
	dynamic.pDynamicStates = dynamic_states;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	info.stageCount = 2;
	info.pStages = stages;
	info.pVertexInputState = &input;
	info.pInputAssemblyState = &assembly;
	info.pViewportState = &viewport;
	info.pRasterizationState = &raster;
	info.pMultisampleState = &multisample;
	info.pColorBlendState = &blend;
	info.pDynamicState = &dynamic;
	info.layout = layout;
	info.renderPass = port_vk_render_pass;
	info.basePipelineIndex = -1;
	if (vkCreateGraphicsPipelines(port_vk_device, VK_NULL_HANDLE, 1, &info, NULL, out) != VK_SUCCESS)
	{
		*out = VK_NULL_HANDLE;
		return 0;
	}
	return 1;
}

/* the pipeline that writes the colour parts the mask names (the device's
   bits: red 1, green 2, blue 4, alpha 8) */
static VkPipeline port_vk_pipeline(VkFlags write)
{
	write &= 15;
	if (port_vk_pipelines[write])
		return port_vk_pipelines[write];
	if (!port_vk_make_pipeline(port_vk_vertex_shader, port_vk_fragment_shader, port_vk_pipeline_layout, 2, write,
			&port_vk_pipelines[write]))
		port_vulkan_fail("the host device did not make the drawing pipeline");
	return port_vk_pipelines[write];
}

/* ---- the pixel stage's shaders (graphics_shader.c) ----

   Each shape of pixel stage the game draws with (struct port_shader_key)
   is made into a fragment shader and a pipeline once, with the vertex
   shader that passes a corner's seven vectors on and a layout of the
   textures (bindings 0 to 3) and the uniform buffer (binding 4): this
   round the host device's compiler takes the shaders of the game's own
   programs, and the draws themselves still go through the software path
   (drawing them here needs the textures as images, the blend and the
   depth and stencil tests as pipeline state, and the uniform buffer:
   README.md). */

#define PORT_VULKAN_SHADERS 512
struct port_vulkan_shader
{
	struct port_shader_key key;
	VkShaderModule module;
	VkPipeline pipeline;
	int made;
};
static struct port_vulkan_shader *port_vk_shaders;
static int port_vk_shader_count;
static unsigned long port_vk_shaders_made, port_vk_shaders_refused, port_vk_shaders_over;
static VkShaderModule port_vk_pixel_vertex;
static VkDescriptorSetLayout port_vk_pixel_set_layout;
static VkPipelineLayout port_vk_pixel_layout;
static int port_vk_pixel_ready;          /* 0 not tried yet, 1 ready, -1 failed */

static int port_vk_pixel_start(void)
{
	VkDescriptorSetLayoutBinding bindings[PORT_TEXTURE_STAGES + 1];
	VkDescriptorSetLayoutCreateInfo set_info;
	VkPipelineLayoutCreateInfo layout_info;
	uint32_t *words, i;
	size_t count = 0;
	int taken;
	if (port_vk_pixel_ready)
		return port_vk_pixel_ready > 0;
	port_vk_pixel_ready = -1;
	port_vk_shaders = calloc(PORT_VULKAN_SHADERS, sizeof(*port_vk_shaders));
	words = port_shader_vertex(&count);
	if (!port_vk_shaders || !words)
	{
		free(words);
		return 0;
	}
	taken = port_vk_shader(words, count * sizeof(uint32_t), &port_vk_pixel_vertex);
	free(words);
	if (!taken)
		return 0;
	memset(bindings, 0, sizeof(bindings));
	for (i = 0; i <= PORT_TEXTURE_STAGES; i++)
	{
		bindings[i].binding = i;
		bindings[i].descriptorType = i < PORT_TEXTURE_STAGES ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER :
			VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		bindings[i].descriptorCount = 1;
		bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	}
	memset(&set_info, 0, sizeof(set_info));
	set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	set_info.bindingCount = PORT_TEXTURE_STAGES + 1;
	set_info.pBindings = bindings;
	if (vkCreateDescriptorSetLayout(port_vk_device, &set_info, NULL, &port_vk_pixel_set_layout) != VK_SUCCESS)
		return 0;
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layout_info.setLayoutCount = 1;
	layout_info.pSetLayouts = &port_vk_pixel_set_layout;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_pixel_layout) != VK_SUCCESS)
		return 0;
	port_vk_pixel_ready = 1;
	return 1;
}

int port_vulkan_pixel_shader(struct port_pixel_state const *state)
{
	struct port_shader_key key;
	struct port_vulkan_shader *shader = NULL;
	int i, made = 0;
	port_shader_key_of(state, &key);
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0 && port_vk_pixel_start())
	{
		for (i = 0; i < port_vk_shader_count; i++)
			if (!memcmp(&port_vk_shaders[i].key, &key, sizeof(key)))
			{
				shader = &port_vk_shaders[i];
				break;
			}
		if (!shader && port_vk_shader_count < PORT_VULKAN_SHADERS)
		{
			size_t count = 0;
			uint32_t *words = port_shader_fragment(&key, &count);
			shader = &port_vk_shaders[port_vk_shader_count++];
			shader->key = key;
			shader->made = words && port_vk_shader(words, count * sizeof(uint32_t), &shader->module) &&
				port_vk_make_pipeline(port_vk_pixel_vertex, shader->module, port_vk_pixel_layout, 7, 15, &shader->pipeline);
			free(words);
			if (shader->made)
				port_vk_shaders_made++;
			else
				port_vk_shaders_refused++;
		}
		else if (!shader)
			port_vk_shaders_over++;
		made = shader && shader->made;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return made;
}

void port_vulkan_shader_counts(unsigned long counts[3])
{
	counts[0] = port_vk_shaders_made;
	counts[1] = port_vk_shaders_refused;
	counts[2] = port_vk_shaders_over;
}

/* the smallest power of two the target fits in: the viewport's half size */
static DWORD port_vk_half_viewport(struct port_target const *target)
{
	DWORD half = 1;
	while (half < target->width || half < target->height)
		half <<= 1;
	return half;
}

int port_vulkan_draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask)
{
	struct port_vulkan_image *image;
	int done = 0;
	VkFlags write = ((mask & 0x00ff0000u) ? 1u : 0) | ((mask & 0x0000ff00u) ? 2u : 0) | ((mask & 0x000000ffu) ? 4u : 0) |
		((mask & 0xff000000u) ? 8u : 0);
	pthread_mutex_lock(&port_vulkan_lock);
	/* the viewport is at most 4096 wide, which every device takes */
	image = port_vulkan_state > 0 && port_vk_half_viewport(target) <= 2048 ? port_vk_image_of(target, 1) : NULL;
	if (image && port_vk_drawing_ready() && port_vk_pipeline(write) && port_vk_bring_memory(image) && port_vk_begin())
	{
		DWORD half = port_vk_half_viewport(target);
		float scale = 1.0f / (float)half;
		unsigned first = 0;
		if (x1 > image->width)
			x1 = image->width;
		if (y1 > image->height)
			y1 = image->height;
		while (first < count && x0 < x1 && y0 < y1 && port_vulkan_state > 0)
		{
			size_t room = (PORT_VULKAN_VERTEX_BYTES - port_vk_vertex_used) / (3 * PORT_VULKAN_CORNER_FLOATS * sizeof(float));
			unsigned some = count - first, t;
			VkRenderPassBeginInfo pass;
			VkViewport view;
			VkRect2D scissor;
			VkDeviceSize offset = port_vk_vertex_used;
			float *corner;
			if (room == 0)
			{
				/* the buffer is full: the host device finishes what it has */
				if (!port_vk_flush() || !port_vk_begin())
					break;
				continue;
			}
			if (some > room)
				some = (unsigned)room;
			corner = port_vk_vertex_floats + port_vk_vertex_used / sizeof(float);
			for (t = 0; t < some; t++)
			{
				struct port_triangle const *triangle = &triangles[first + t];
				int i;
				for (i = 0; i < 3; i++, corner += PORT_VULKAN_CORNER_FLOATS)
				{
					/* the window place over the viewport's half size: the
					   device multiplies it back exactly */
					corner[0] = triangle->x[i] * scale;
					corner[1] = triangle->y[i] * scale;
					corner[2] = 0.5f;
					corner[3] = 1.0f;
					memcpy(corner + 4, triangle->color[i], 4 * sizeof(float));
				}
			}
			port_vk_vertex_used += (size_t)some * 3 * PORT_VULKAN_CORNER_FLOATS * sizeof(float);
			port_vk_layout(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
			memset(&pass, 0, sizeof(pass));
			pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
			pass.renderPass = port_vk_render_pass;
			pass.framebuffer = image->framebuffer;
			pass.renderArea.extent.width = image->width;
			pass.renderArea.extent.height = image->height;
			vkCmdBeginRenderPass(port_vk_commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
			vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, port_vk_pipeline(write));
			/* centred on the window's corner, twice the half size each way:
			   the device's scale is the half size, its offset 0 */
			view.x = -(float)half;
			view.y = -(float)half;
			view.width = 2.0f * (float)half;
			view.height = 2.0f * (float)half;
			view.minDepth = 0.0f;
			view.maxDepth = 1.0f;
			vkCmdSetViewport(port_vk_commands, 0, 1, &view);
			scissor.offset.x = (int32_t)x0;
			scissor.offset.y = (int32_t)y0;
			scissor.extent.width = x1 - x0;
			scissor.extent.height = y1 - y0;
			vkCmdSetScissor(port_vk_commands, 0, 1, &scissor);
			vkCmdBindVertexBuffers(port_vk_commands, 0, 1, &port_vk_vertex_buffer, &offset);
			vkCmdDraw(port_vk_commands, some * 3, 1, 0, 0);
			vkCmdEndRenderPass(port_vk_commands);
			first += some;
		}
		if (port_vulkan_state > 0)
		{
			if (image->shadow)
			{
				/* the check: the caller draws the same in the memory, and
				   the kept copy of the memory gets it too */
				struct port_target kept = *target;
				kept.bits = image->shadow;
				port_raster(&kept, triangles, count, x0, y0, x1, y1, mask, NULL);
			}
			else
				image->image_newer = 1;
			done = image->shadow ? 2 : 1;
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

char const *port_vulkan_depth_format_name(void)
{
	if (port_vulkan_state <= 0 || !port_vk_depth_format)
		return "none (the depth buffer stays in the device's memory)";
	return port_vk_depth_float ? "32-bit float depth and 8-bit stencil" : "24-bit depth and 8-bit stencil";
}

void port_vulkan_memory_access(DWORD physical)
{
	struct port_vulkan_image *image;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_at(physical) : NULL;
	/* with the check the memory is never behind the image, and what the
	   game writes is found by comparing (port_vk_upload_changes) */
	if (image && !image->shadow)
	{
		if (image->image_newer)
		{
			if (port_vk_download(image, port_video_pointer(image->physical), image->pitch))
				port_target_counts.downloads++;
			image->image_newer = 0;
		}
		image->memory_newer = 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

int port_vulkan_settle(struct port_target const *target)
{
	struct port_vulkan_image *image;
	int settled = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
	{
		settled = port_vk_bring_memory(image) && port_vk_flush();
		if (settled && image->shadow)
			port_vk_check_frame(image);
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return settled;
}

int port_vulkan_sync(struct port_target const *target)
{
	struct port_vulkan_image *image;
	int synced = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
		synced = port_vk_bring_memory(image) && port_vk_flush();
	pthread_mutex_unlock(&port_vulkan_lock);
	return synced;
}

int port_vulkan_read(struct port_target const *target, unsigned char *pixels)
{
	struct port_vulkan_image *image;
	int read = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
		read = port_vk_download(image, pixels, (size_t)image->width * 4);
	pthread_mutex_unlock(&port_vulkan_lock);
	return read;
}

void port_vulkan_forget(DWORD physical)
{
	struct port_vulkan_image *image;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
		while ((image = port_vk_image_at(physical)) != NULL)
			port_vk_image_destroy(image);
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_forget_all(void)
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
		for (i = 0; i < PORT_VULKAN_IMAGES; i++)
			port_vk_image_destroy(&port_vulkan_images[i]);
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* when the program ends: the host device finishes and goes, unless
   another thread is inside the backend at that moment */
static void port_vulkan_stop(void)
{
	int i;
	if (pthread_mutex_trylock(&port_vulkan_lock) != 0)
		return;
	if (port_vulkan_state > 0)
	{
		port_vk_flush();
		for (i = 0; i < PORT_VULKAN_IMAGES; i++)
			port_vk_image_destroy(&port_vulkan_images[i]);
		vkDeviceWaitIdle(port_vk_device);
		for (i = 0; i < 16; i++)
			if (port_vk_pipelines[i])
				vkDestroyPipeline(port_vk_device, port_vk_pipelines[i], NULL);
		if (port_vk_pipeline_layout)
			vkDestroyPipelineLayout(port_vk_device, port_vk_pipeline_layout, NULL);
		for (i = 0; i < port_vk_shader_count; i++)
		{
			if (port_vk_shaders[i].pipeline)
				vkDestroyPipeline(port_vk_device, port_vk_shaders[i].pipeline, NULL);
			if (port_vk_shaders[i].module)
				vkDestroyShaderModule(port_vk_device, port_vk_shaders[i].module, NULL);
		}
		free(port_vk_shaders);
		port_vk_shaders = NULL;
		port_vk_shader_count = 0;
		if (port_vk_pixel_layout)
			vkDestroyPipelineLayout(port_vk_device, port_vk_pixel_layout, NULL);
		if (port_vk_pixel_set_layout)
			vkDestroyDescriptorSetLayout(port_vk_device, port_vk_pixel_set_layout, NULL);
		if (port_vk_pixel_vertex)
			vkDestroyShaderModule(port_vk_device, port_vk_pixel_vertex, NULL);
		if (port_vk_vertex_shader)
			vkDestroyShaderModule(port_vk_device, port_vk_vertex_shader, NULL);
		if (port_vk_fragment_shader)
			vkDestroyShaderModule(port_vk_device, port_vk_fragment_shader, NULL);
		if (port_vk_vertex_buffer)
			vkDestroyBuffer(port_vk_device, port_vk_vertex_buffer, NULL);
		if (port_vk_vertex_memory)
			vkFreeMemory(port_vk_device, port_vk_vertex_memory, NULL);
		vkDestroyRenderPass(port_vk_device, port_vk_render_pass, NULL);
		if (port_vk_depth_pass)
			vkDestroyRenderPass(port_vk_device, port_vk_depth_pass, NULL);
		vkDestroyCommandPool(port_vk_device, port_vk_pool, NULL);
		vkDestroyDevice(port_vk_device, NULL);
		vkDestroyInstance(port_vk_instance, NULL);
		port_vulkan_state = -1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}
