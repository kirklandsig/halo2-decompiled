/* Presentation has its own queue and device. Losing a window must not
   lose the renderer's off-screen images. A single mapped buffer and one
   submission in flight keep detach independent of the next game frame. */
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#include <android/native_window.h>
#include <android/log.h>
#include <stdlib.h>
#include "screen.h"

static struct surface
{
	VkInstance instance;
	VkSurfaceKHR surface;
	VkPhysicalDevice gpu;
	VkDevice device;
	VkQueue queue;
	VkSwapchainKHR chain;
	VkImage *images;
	VkExtent2D extent;
	VkCommandPool pool;
	VkCommandBuffer commands;
	VkSemaphore acquired;
	VkBuffer buffer;
	VkDeviceMemory memory;
	void *pixels;
	int rgba, coherent;
} view;

void port_surface_close(void)
{
	VkDevice device = view.device;
	if (device)
	{
		vkDeviceWaitIdle(device);
		if (view.pixels)
			vkUnmapMemory(device, view.memory);
		vkDestroyCommandPool(device, view.pool, NULL);
		vkDestroySemaphore(device, view.acquired, NULL);
		vkDestroyBuffer(device, view.buffer, NULL);
		vkFreeMemory(device, view.memory, NULL);
		vkDestroySwapchainKHR(device, view.chain, NULL);
		vkDestroyDevice(device, NULL);
	}
	if (view.instance)
	{
		vkDestroySurfaceKHR(view.instance, view.surface, NULL);
		vkDestroyInstance(view.instance, NULL);
	}
	free(view.images);
	view = (struct surface){0};
}

/* A partial open is always closed by the caller. */
static int failed(const char *call, VkResult code)
{
	/* Rotation and detach can invalidate a usable swapchain at any call. */
	if (code != VK_ERROR_OUT_OF_DATE_KHR && code != VK_ERROR_SURFACE_LOST_KHR)
	{
		__android_log_print(ANDROID_LOG_WARN, "halo2-port", "window: %s (%d)", call, code);
		port_surface_error(call, code);
	}
	return 0;
}
#define TRY(call) do { VkResult result = (call); if (result != VK_SUCCESS) return failed(#call, result); } while (0)

static int device_for_window(void)
{
	uint32_t count = 0;
	TRY(vkEnumeratePhysicalDevices(view.instance, &count, NULL));
	if (!count)
		return failed("no Vulkan device", 0);
	VkPhysicalDevice devices[count];
	TRY(vkEnumeratePhysicalDevices(view.instance, &count, devices));
	for (uint32_t i = 0; i < count; i++)
	{
		uint32_t n;
		vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &n, NULL);
		VkQueueFamilyProperties properties[n];
		vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &n, properties);
		for (uint32_t j = 0; j < n; j++)
		{
			VkBool32 can_show;
			if (!(properties[j].queueFlags & VK_QUEUE_GRAPHICS_BIT) || !properties[j].queueCount)
				continue;
			TRY(vkGetPhysicalDeviceSurfaceSupportKHR(devices[i], j, view.surface, &can_show));
			if (!can_show)
				continue;
			float priority = 1;
			VkDeviceQueueCreateInfo queue = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
				.queueFamilyIndex = j, .queueCount = 1, .pQueuePriorities = &priority};
			const char *extension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
			VkDeviceCreateInfo device = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
				.queueCreateInfoCount = 1, .pQueueCreateInfos = &queue,
				.enabledExtensionCount = 1, .ppEnabledExtensionNames = &extension};
			if (vkCreateDevice(devices[i], &device, NULL, &view.device))
				continue;
			view.gpu = devices[i];
			vkGetDeviceQueue(view.device, j, 0, &view.queue);
			VkCommandPoolCreateInfo pool = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
				.queueFamilyIndex = j};
			TRY(vkCreateCommandPool(view.device, &pool, NULL, &view.pool));
			return 1;
		}
	}
	return failed("no graphics queue with VK_KHR_swapchain for this surface", 0);
}

static int open_surface(ANativeWindow *window)
{
	const char *extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
	VkInstanceCreateInfo instance = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
		.enabledExtensionCount = 2, .ppEnabledExtensionNames = extensions};
	TRY(vkCreateInstance(&instance, NULL, &view.instance));
	VkAndroidSurfaceCreateInfoKHR android = {.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR,
		.window = window};
	TRY(vkCreateAndroidSurfaceKHR(view.instance, &android, NULL, &view.surface));
	if (!device_for_window())
		return 0;
	VkSurfaceCapabilitiesKHR caps;
	TRY(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(view.gpu, view.surface, &caps));
	if (!caps.supportedCompositeAlpha || !caps.maxImageArrayLayers)
		return failed("no opaque or composited surface layer", 0);
	if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
		return failed("surface does not accept copies", 0);
	view.extent = caps.currentExtent;
	if (view.extent.width == UINT32_MAX)
		view.extent = (VkExtent2D){ANativeWindow_getWidth(window), ANativeWindow_getHeight(window)};
	if (!view.extent.width || !view.extent.height)
		return 0;
	if (view.extent.width > 16384 || view.extent.height > 16384 ||
		view.extent.width < caps.minImageExtent.width || view.extent.height < caps.minImageExtent.height ||
		view.extent.width > caps.maxImageExtent.width || view.extent.height > caps.maxImageExtent.height)
		return failed("unsupported surface size", 0);
	uint32_t count = 0;
	TRY(vkGetPhysicalDeviceSurfaceFormatsKHR(view.gpu, view.surface, &count, NULL));
	if (!count)
		return failed("no surface formats", 0);
	VkSurfaceFormatKHR formats[count], chosen = {0};
	TRY(vkGetPhysicalDeviceSurfaceFormatsKHR(view.gpu, view.surface, &count, formats));
	for (uint32_t i = 0; i < count; i++)
	{
		if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM)
		{
			chosen = formats[i];
			break;
		}
		if (formats[i].format == VK_FORMAT_R8G8B8A8_UNORM || formats[i].format == VK_FORMAT_UNDEFINED)
			chosen = (VkSurfaceFormatKHR){VK_FORMAT_R8G8B8A8_UNORM, formats[i].colorSpace};
	}
	if (!chosen.format)
		return failed("no 8-bit RGBA or BGRA surface", 0);
	view.rgba = chosen.format == VK_FORMAT_R8G8B8A8_UNORM;
	VkSwapchainCreateInfoKHR chain = {.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
		.surface = view.surface, .minImageCount = caps.minImageCount,
		.imageFormat = chosen.format, .imageColorSpace = chosen.colorSpace,
		.imageExtent = view.extent, .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT,
		.preTransform = caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR ?
			VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform,
		.compositeAlpha = caps.supportedCompositeAlpha & -caps.supportedCompositeAlpha,
		.presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE};
	TRY(vkCreateSwapchainKHR(view.device, &chain, NULL, &view.chain));
	TRY(vkGetSwapchainImagesKHR(view.device, view.chain, &count, NULL));
	view.images = calloc(count, sizeof(*view.images));
	if (!count || !view.images)
		return failed("no swapchain images", 0);
	TRY(vkGetSwapchainImagesKHR(view.device, view.chain, &count, view.images));
	VkCommandBufferAllocateInfo commands = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = view.pool, .commandBufferCount = 1};
	TRY(vkAllocateCommandBuffers(view.device, &commands, &view.commands));
	VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	TRY(vkCreateSemaphore(view.device, &semaphore, NULL, &view.acquired));

	VkBufferCreateInfo buffer = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = view.extent.width * view.extent.height * 4, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
	TRY(vkCreateBuffer(view.device, &buffer, NULL, &view.buffer));
	VkMemoryRequirements need;
	VkPhysicalDeviceMemoryProperties memory;
	vkGetBufferMemoryRequirements(view.device, view.buffer, &need);
	vkGetPhysicalDeviceMemoryProperties(view.gpu, &memory);
	/* Cached memory first: swapping red and blue reads the picture back,
	   which is very slow in memory the processor does not cache. */
	for (uint32_t turn = 0; turn < 2 * memory.memoryTypeCount; turn++)
	{
		uint32_t i = turn % memory.memoryTypeCount;
		VkMemoryPropertyFlags flags = memory.memoryTypes[i].propertyFlags;
		VkMemoryPropertyFlags wanted = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
			(turn < memory.memoryTypeCount ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT : 0);
		if (!(need.memoryTypeBits & (1u << i)) || (flags & wanted) != wanted)
			continue;
		VkMemoryAllocateInfo info = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
			.allocationSize = need.size, .memoryTypeIndex = i};
		if (vkAllocateMemory(view.device, &info, NULL, &view.memory))
			continue;
		view.coherent = flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
		TRY(vkBindBufferMemory(view.device, view.buffer, view.memory, 0));
		TRY(vkMapMemory(view.device, view.memory, 0, VK_WHOLE_SIZE, 0, &view.pixels));
		return 1;
	}
	return failed("no host-visible upload buffer", 0);
}

unsigned char *port_surface_begin(ANativeWindow *window, unsigned *width, unsigned *height)
{
	if (!view.chain && !open_surface(window))
	{
		port_surface_close();
		return NULL;
	}
	*width = view.extent.width;
	*height = view.extent.height;
	return view.pixels;
}

static int present(void)
{
	uint32_t index;
	VkResult acquired = vkAcquireNextImageKHR(view.device, view.chain, 50000000, view.acquired, VK_NULL_HANDLE, &index);
	if (acquired == VK_TIMEOUT || acquired == VK_NOT_READY)
		return -1;
	if (acquired != VK_SUBOPTIMAL_KHR && acquired != VK_SUCCESS)
		return failed("acquire", acquired);
	if (view.rgba)
	{
		unsigned char *p = view.pixels;
		for (unsigned i = 0; i < view.extent.width * view.extent.height; i++, p += 4)
		{
			unsigned char blue = p[0];
			p[0] = p[2];
			p[2] = blue;
		}
	}
	if (!view.coherent)
	{
		VkMappedMemoryRange range = {.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
			.memory = view.memory, .size = VK_WHOLE_SIZE};
		TRY(vkFlushMappedMemoryRanges(view.device, 1, &range));
	}
	TRY(vkResetCommandPool(view.device, view.pool, 0));
	VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
	TRY(vkBeginCommandBuffer(view.commands, &begin));
	VkImageMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
		.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = view.images[index], .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
	vkCmdPipelineBarrier(view.commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		0, 0, NULL, 0, NULL, 1, &barrier);
	VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
		.imageExtent = {view.extent.width, view.extent.height, 1}};
	vkCmdCopyBufferToImage(view.commands, view.buffer, barrier.image, barrier.newLayout, 1, &copy);
	barrier.srcAccessMask = barrier.dstAccessMask;
	barrier.dstAccessMask = 0;
	barrier.oldLayout = barrier.newLayout;
	barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	vkCmdPipelineBarrier(view.commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
		0, 0, NULL, 0, NULL, 1, &barrier);
	TRY(vkEndCommandBuffer(view.commands));
	VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
	VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.waitSemaphoreCount = 1, .pWaitSemaphores = &view.acquired, .pWaitDstStageMask = &stage,
		.commandBufferCount = 1, .pCommandBuffers = &view.commands};
	TRY(vkQueueSubmit(view.queue, 1, &submit, VK_NULL_HANDLE));
	/* Once idle both the upload and the acquire semaphore can be reused.
	   No present semaphore is needed or left in use by the compositor. */
	TRY(vkQueueWaitIdle(view.queue));
	VkPresentInfoKHR show = {.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
		.swapchainCount = 1, .pSwapchains = &view.chain, .pImageIndices = &index};
	/* On a phone held sideways the system turns the picture itself and calls
	   every frame suboptimal. It is on the screen all the same, and a new
	   size comes with a new window. */
	VkResult shown = vkQueuePresentKHR(view.queue, &show);
	return shown == VK_SUCCESS || shown == VK_SUBOPTIMAL_KHR ? 1 : failed("present", shown);
}

int port_surface_present(void)
{
	int result = present();
	if (!result)
		port_surface_close();
	return result > 0;
}
