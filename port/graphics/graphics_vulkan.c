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

/* an image over a colour target's memory, with the buffer its pixels
   pass through on their way to and from the memory */
struct port_vulkan_image
{
	int used;
	DWORD physical, width, height, pitch;
	VkImage image;
	VkDeviceMemory image_memory;
	VkImageView view;
	VkFramebuffer framebuffer;
	VkBuffer staging;
	VkDeviceMemory staging_memory;
	unsigned char *staging_bytes;        /* pitch * height bytes, mapped */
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
			fprintf(stderr, "graphics: Vulkan backend on (%s)%s\n", port_vulkan_name,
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
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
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
	memset(image, 0, sizeof(*image));
	image->used = 1;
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
	image_info.format = VK_FORMAT_B8G8R8A8_UNORM;
	image_info.extent.width = target->width;
	image_info.extent.height = target->height;
	image_info.extent.depth = 1;
	image_info.mipLevels = 1;
	image_info.arrayLayers = 1;
	image_info.samples = VK_SAMPLE_COUNT_1_BIT;
	image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
	image_info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
		VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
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
	view_info.format = VK_FORMAT_B8G8R8A8_UNORM;
	view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.levelCount = 1;
	view_info.subresourceRange.layerCount = 1;
	if (vkCreateImageView(port_vk_device, &view_info, NULL, &image->view) != VK_SUCCESS)
		return 0;

	memset(&framebuffer_info, 0, sizeof(framebuffer_info));
	framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	framebuffer_info.renderPass = port_vk_render_pass;
	framebuffer_info.attachmentCount = 1;
	framebuffer_info.pAttachments = &image->view;
	framebuffer_info.width = target->width;
	framebuffer_info.height = target->height;
	framebuffer_info.layers = 1;
	if (vkCreateFramebuffer(port_vk_device, &framebuffer_info, NULL, &image->framebuffer) != VK_SUCCESS)
		return 0;

	/* the buffer the pixels pass through: the memory's rows as they are,
	   pitch bytes each */
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = (VkDeviceSize)target->pitch * target->height;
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

/* the memory's pixels to the image */
static int port_vk_upload(struct port_vulkan_image *image)
{
	VkBufferImageCopy region;
	if (image->staging_busy && !port_vk_flush())
		return 0;
	memcpy(image->staging_bytes, port_video_pointer(image->physical), (size_t)image->pitch * image->height);
	if (image->shadow)
		memcpy(image->shadow, image->staging_bytes, (size_t)image->pitch * image->height);
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_vk_copy_region(image, &region);
	vkCmdCopyBufferToImage(port_vk_commands, image->staging, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&region);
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
	VkBufferImageCopy region;
	DWORD row;
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_region(image, &region);
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->staging, 1,
		&region);
	if (!port_vk_flush())
		return 0;
	for (row = 0; row < image->height; row++)
		memcpy(rows + row * line_stride, image->staging_bytes + (size_t)row * image->pitch, (size_t)image->width * 4);
	return 1;
}

/* the check at a presented frame: the image, read back, against the
   memory, byte for byte; counted, and the first few differences noted */
static void port_vk_check_frame(struct port_vulkan_image *image)
{
	unsigned char const *memory = port_video_pointer(image->physical);
	VkBufferImageCopy region;
	DWORD row, column;
	if (!port_vk_begin())
		return;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_region(image, &region);
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->staging, 1,
		&region);
	if (!port_vk_flush())
		return;
	port_target_counts.frames_checked++;
	for (row = 0; row < image->height; row++)
	{
		DWORD const *drawn = (DWORD const *)(image->staging_bytes + (size_t)row * image->pitch);
		DWORD const *kept = (DWORD const *)(memory + (size_t)row * image->pitch);
		if (memcmp(drawn, kept, (size_t)image->width * 4) == 0)
			continue;
		for (column = 0; drawn[column] == kept[column]; column++)
		{
		}
		if (port_target_counts.frames_different++ < 8)
			fprintf(stderr, "graphics: check: frame %lu: the image differs from the device's memory, first at %lu, %lu: "
				"%08lx against %08lx\n", port_graphics.swaps + 1, (unsigned long)column, (unsigned long)row,
				(unsigned long)drawn[column], (unsigned long)kept[column]);
		break;
	}
	/* a line now and then, for a run that is stopped from outside */
	if (port_target_counts.frames_checked == 1 || port_target_counts.frames_checked % 600 == 0)
		fprintf(stderr, "graphics: check: %lu frames compared with the device's memory byte for byte, %lu different\n",
			port_target_counts.frames_checked, port_target_counts.frames_different);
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
			image->height == target->height && image->pitch == target->pitch)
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
		port_vulkan_fail("an image for a colour target could not be made");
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
		vkDestroyRenderPass(port_vk_device, port_vk_render_pass, NULL);
		vkDestroyCommandPool(port_vk_device, port_vk_pool, NULL);
		vkDestroyDevice(port_vk_device, NULL);
		vkDestroyInstance(port_vk_instance, NULL);
		port_vulkan_state = -1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}
