/* Show completed game frames in an Android window with Vulkan.
   Start at present() for the steps from receiving a frame to showing it.
   record() builds the commands that copy and scale the picture.

   For an upload the window owns its device. For a direct picture
   it borrows the renderer's device, queue and open command buffer.
   screen.c holds the window lock during presentation and teardown. */
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#include <android/native_window.h>
#include <android/log.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "app_calls.h"
#include "screen.h"
#include "../../graphics/vulkan/window_direct.h"
#include "../../runtime/monotonic.h"
#include "../../window/window_backend.h"

struct image
{
	VkExtent2D size;
	VkImage handle;
	VkDeviceMemory memory;
};

/* The CPU packs the frame into the mapped buffer. The GPU copies it
   into frame. The sharp filter also needs an enlarged image with each
   pixel repeated a whole number of times. */
struct upload
{
	VkBuffer buffer;
	VkDeviceMemory memory;
	void *pixels;
	int coherent;
	struct image frame, enlarged;
};

enum { FRAME_SLOT_COUNT = PORT_WINDOW_SLOTS, FRAME_PIXEL_BYTES = sizeof(uint32_t) };

struct frame_slot
{
	VkFence done; /* An upload's. A borrowed device has view.fences. */
	VkSemaphore acquired;
	VkCommandBuffer commands;
	struct upload upload;
};

static struct surface
{
	pthread_mutex_t *borrowed; /* The renderer's lock, even if attachment failed partway. */
	int failed; /* Close before the next picture, once the driver answers. */
	const uint64_t *fences; /* These two are the renderer's, if the device is borrowed. */
	const int *hung;
	VkInstance instance;
	VkSurfaceKHR surface;
	VkPhysicalDevice gpu;
	VkDevice device;
	VkQueue queue;
	VkCommandPool pool;
	VkSwapchainKHR chain;
	VkExtent2D extent;
	uint32_t count;  /* Zero until both arrays below are allocated and the images are known. */
	VkImage *images;
	VkSemaphore *ready;
	struct frame_slot slots[FRAME_SLOT_COUNT];  /* Alternate uploads while the previous frame is in flight. */
	unsigned next;
} view;

/* The renderer's request for a direct picture, NULL for an upload. The
   screen lock covers the whole call. */
static struct port_window_device *direct_job;

/* Report a borrowed device's failure to the renderer so it can send
   pixels instead. An upload failure stops the game unless rotation or
   detachment invalidated the surface, or the device was lost. */
static int log_failed_call(const char *call, VkResult code)
{
	if (direct_job)
	{
		direct_job->lost = code == VK_ERROR_DEVICE_LOST;
		direct_job->unsupported = code == VK_ERROR_FORMAT_NOT_SUPPORTED || code == VK_ERROR_FEATURE_NOT_PRESENT;
		return 0;
	}
	if (code != VK_ERROR_DEVICE_LOST && code != VK_ERROR_OUT_OF_DATE_KHR && code != VK_ERROR_SURFACE_LOST_KHR)
	{
		__android_log_print(ANDROID_LOG_WARN, "halo2-port", "window: %s (%d)", call, code);
		port_surface_error(call, code);
	}
	return 0;
}
#define TRY(call) do { \
	VkResult result = (call); \
	if (result != VK_SUCCESS) \
		return log_failed_call(#call, result); \
} while (0)

static int open_device(VkPhysicalDevice gpu, uint32_t family)
{
	float priority = 1;
	VkDeviceQueueCreateInfo queue = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
		.queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &priority};
	const char *extension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
	VkDeviceCreateInfo device = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
		.queueCreateInfoCount = 1, .pQueueCreateInfos = &queue,
		.enabledExtensionCount = 1, .ppEnabledExtensionNames = &extension};
	/* Teardown sees only successful outputs. A failed Vulkan call can
	   leave an undefined value in its output argument. */
	VkDevice opened;
	if (vkCreateDevice(gpu, &device, NULL, &opened) != VK_SUCCESS)
		return 0;
	view.device = opened;
	view.gpu = gpu;
	vkGetDeviceQueue(view.device, family, 0, &view.queue);
	return 1;
}

static int device_for_window(void)
{
	uint32_t count = 0;
	TRY(vkEnumeratePhysicalDevices(view.instance, &count, NULL));
	if (!count)
		return log_failed_call("no Vulkan device", 0);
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
			if (!can_show || !open_device(devices[i], j))
				continue;
			VkCommandPoolCreateInfo pool = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
				.queueFamilyIndex = j, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
			VkCommandPool commands;
			TRY(vkCreateCommandPool(view.device, &pool, NULL, &commands));
			view.pool = commands;
			return 1;
		}
	}
	return log_failed_call("no graphics queue with VK_KHR_swapchain for this surface", 0);
}

static int surface_format(VkSurfaceFormatKHR *chosen)
{
	VkFormatProperties properties;
	VkFormatFeatureFlags source = VK_FORMAT_FEATURE_BLIT_SRC_BIT |
		VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
	vkGetPhysicalDeviceFormatProperties(view.gpu, VK_FORMAT_B8G8R8A8_UNORM, &properties);
	if ((properties.optimalTilingFeatures & source) != source)
		return log_failed_call("no filtered BGRA blit source", VK_ERROR_FORMAT_NOT_SUPPORTED);

	uint32_t count = 0;
	TRY(vkGetPhysicalDeviceSurfaceFormatsKHR(view.gpu, view.surface, &count, NULL));
	if (!count)
		return log_failed_call("no surface formats", VK_ERROR_FORMAT_NOT_SUPPORTED);
	VkSurfaceFormatKHR formats[count];
	TRY(vkGetPhysicalDeviceSurfaceFormatsKHR(view.gpu, view.surface, &count, formats));
	for (uint32_t i = 0; i < count; i++)
	{
		VkFormat format = formats[i].format;
		if (format == VK_FORMAT_UNDEFINED)
			format = VK_FORMAT_R8G8B8A8_UNORM;
		if (format != VK_FORMAT_B8G8R8A8_UNORM && format != VK_FORMAT_R8G8B8A8_UNORM)
			continue;
		vkGetPhysicalDeviceFormatProperties(view.gpu, format, &properties);
		if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT)
		{
			*chosen = (VkSurfaceFormatKHR){format, formats[i].colorSpace};
			return 1;
		}
	}
	return log_failed_call("no RGBA or BGRA blit destination", VK_ERROR_FORMAT_NOT_SUPPORTED);
}

/* The longest side of a window that open_swapchain accepts. Vulkan scales the
   picture here. Only the test's reference drawing uses port_window_draw, whose
   32-bit pixel offsets hold up to this width (window_draw.c). */
enum { max_picture_dimension = 16384 };

static int open_swapchain(ANativeWindow *window)
{
	VkSurfaceCapabilitiesKHR caps;
	TRY(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(view.gpu, view.surface, &caps));
	if (!caps.supportedCompositeAlpha || !caps.maxImageArrayLayers)
		return log_failed_call("no opaque or composited surface layer", VK_ERROR_FEATURE_NOT_PRESENT);
	if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
		return log_failed_call("surface does not accept transfers", VK_ERROR_FEATURE_NOT_PRESENT);
	view.extent = caps.currentExtent;
	/* UINT32_MAX leaves the choice of size to us. Use the native window's size. */
	if (view.extent.width == UINT32_MAX)
	{
		int width = ANativeWindow_getWidth(window), height = ANativeWindow_getHeight(window);
		if (width <= 0 || height <= 0)
			return 0;
		view.extent = (VkExtent2D){width, height};
	}
	if (!view.extent.width || !view.extent.height)
		return 0;
	if (view.extent.width > max_picture_dimension || view.extent.height > max_picture_dimension ||
		view.extent.width < caps.minImageExtent.width || view.extent.height < caps.minImageExtent.height ||
		view.extent.width > caps.maxImageExtent.width || view.extent.height > caps.maxImageExtent.height)
		return log_failed_call("unsupported surface size", 0);

	VkSurfaceFormatKHR chosen;
	if (!surface_format(&chosen))
		return 0;
	/* Leave room to acquire while the previous frame waits for refresh. */
	uint32_t count = caps.minImageCount;
	if (!caps.maxImageCount || count < caps.maxImageCount)
		count++;
	VkSwapchainCreateInfoKHR chain = {.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
		.surface = view.surface, .minImageCount = count,
		.imageFormat = chosen.format, .imageColorSpace = chosen.colorSpace,
		.imageExtent = view.extent, .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT,
		.preTransform = caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR ?
			VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform,
		/* The lowest bit that is set: opaque where the surface offers it. */
		.compositeAlpha = caps.supportedCompositeAlpha & -caps.supportedCompositeAlpha,
		.presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE};
	VkSwapchainKHR opened;
	TRY(vkCreateSwapchainKHR(view.device, &chain, NULL, &opened));
	view.chain = opened;
	TRY(vkGetSwapchainImagesKHR(view.device, view.chain, &count, NULL));
	view.images = calloc(count, sizeof(*view.images));
	view.ready = calloc(count, sizeof(*view.ready));
	if (!count || !view.images || !view.ready)
		return log_failed_call("no swapchain images", 0);
	TRY(vkGetSwapchainImagesKHR(view.device, view.chain, &count, view.images));
	view.count = count;
	return 1;
}

static int open_frames(void)
{
	VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	VkSemaphore signal;
	/* A submission fence covers the upload. Only reacquiring an image
	   tells us that presentation has consumed its semaphore. */
	for (uint32_t i = 0; i < view.count; i++)
	{
		TRY(vkCreateSemaphore(view.device, &semaphore, NULL, &signal));
		view.ready[i] = signal;
	}

	VkFenceCreateInfo fence = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
	VkCommandBufferAllocateInfo commands = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = view.pool, .commandBufferCount = 1};
	for (unsigned i = 0; i < FRAME_SLOT_COUNT; i++)
	{
		struct frame_slot *slot = &view.slots[i];
		TRY(vkCreateSemaphore(view.device, &semaphore, NULL, &signal));
		slot->acquired = signal;
		if (view.borrowed)
			continue;
		VkFence done;
		TRY(vkCreateFence(view.device, &fence, NULL, &done));
		slot->done = done;
		TRY(vkAllocateCommandBuffers(view.device, &commands, &slot->commands));
	}
	return 1;
}

/* Prefer a graphics queue that also runs compute shaders. If the
   surface goes away during selection, defer the check to attachment. */
static int choose_queue(ANativeWindow *window, struct port_window_device *job)
{
	VkAndroidSurfaceCreateInfoKHR android = {.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR,
		.window = window};
	VkSurfaceKHR surface;
	if (vkCreateAndroidSurfaceKHR(job->instance, &android, NULL, &surface) != VK_SUCCESS)
		return 1;
	uint32_t count;
	vkGetPhysicalDeviceQueueFamilyProperties(job->gpu, &count, NULL);
	VkQueueFamilyProperties families[count];
	vkGetPhysicalDeviceQueueFamilyProperties(job->gpu, &count, families);
	int found = 0, deferred = 0;
	for (uint32_t i = 0; i < count; i++)
	{
		VkBool32 supported;
		if (!families[i].queueCount || !(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT))
			continue;
		if (vkGetPhysicalDeviceSurfaceSupportKHR(job->gpu, i, surface, &supported) != VK_SUCCESS)
			deferred = 1;
		else if (supported)
		{
			found = 1;
			job->family = i;
			job->computes = !!(families[i].queueFlags & VK_QUEUE_COMPUTE_BIT);
			if (job->computes)
				break;
		}
	}
	vkDestroySurfaceKHR(job->instance, surface, NULL);
	return found || deferred;
}

static int open_instance(void)
{
	const char *extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
	VkInstanceCreateInfo instance = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
		.enabledExtensionCount = 2, .ppEnabledExtensionNames = extensions};
	VkInstance opened;
	TRY(vkCreateInstance(&instance, NULL, &opened));
	view.instance = opened;
	return 1;
}

static int queue_supported(const struct port_window_device *job)
{
	VkBool32 supported;
	TRY(vkGetPhysicalDeviceSurfaceSupportKHR(view.gpu, job->family, view.surface, &supported));
	return supported || log_failed_call("queue cannot present to this surface", VK_ERROR_FEATURE_NOT_PRESENT);
}

/* Give the window to the renderer's device or to one of our own. Android
   allows a window only one surface at a time (vkCreateAndroidSurfaceKHR),
   so the caller has closed the last one. After PORT_WINDOW_ABANDON the hung
   driver still holds it: this fails until Android hands over a new window,
   and the game ends with that error. The surface can refuse the renderer's
   queue or formats, which only shows here. */
static int attach(ANativeWindow *window, const struct port_window_device *job)
{
	if (!job && !open_instance())
		return 0;
	VkAndroidSurfaceCreateInfoKHR android = {.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR,
		.window = window};
	VkSurfaceKHR surface;
	TRY(vkCreateAndroidSurfaceKHR(job ? job->instance : view.instance, &android, NULL, &surface));
	if (job)
		view = (struct surface){.borrowed = job->lock, .fences = job->fences, .hung = job->hung,
			.instance = job->instance, .device = job->device, .gpu = job->gpu, .queue = job->queue};
	view.surface = surface;
	if (!(job ? queue_supported(job) : device_for_window()) || !open_swapchain(window) || !open_frames())
		return 0;
	/* Menus can present on every refresh, and Android chooses the display rate. */
	ANativeWindow_setFrameRate(window, 60.0f, ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_DEFAULT);
	return 1;
}

static int allocate(VkMemoryRequirements need, VkMemoryPropertyFlags wanted, VkDeviceMemory *out, int *coherent)
{
	VkPhysicalDeviceMemoryProperties memory;
	vkGetPhysicalDeviceMemoryProperties(view.gpu, &memory);
	for (uint32_t i = 0; i < memory.memoryTypeCount; i++)
	{
		VkMemoryPropertyFlags flags = memory.memoryTypes[i].propertyFlags;
		if (!(need.memoryTypeBits & (1u << i)) || (flags & wanted) != wanted)
			continue;
		VkMemoryAllocateInfo info = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
			.allocationSize = need.size, .memoryTypeIndex = i};
		VkDeviceMemory allocated;
		if (vkAllocateMemory(view.device, &info, NULL, &allocated) != VK_SUCCESS)
			continue;
		*out = allocated;
		if (coherent)
			*coherent = flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
		return 1;
	}
	return log_failed_call("no memory for frame upload", 0);
}

static void free_image(struct image *i)
{
	vkDestroyImage(view.device, i->handle, NULL);
	vkFreeMemory(view.device, i->memory, NULL);
	*i = (struct image){0};
}

static int size_image(struct image *i, unsigned width, unsigned height)
{
	if (i->size.width == width && i->size.height == height)
		return 1;
	free_image(i);
	VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	VkImageFormatProperties limits;
	TRY(vkGetPhysicalDeviceImageFormatProperties(view.gpu, VK_FORMAT_B8G8R8A8_UNORM,
		VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, usage, 0, &limits));
	if (width > limits.maxExtent.width || height > limits.maxExtent.height)
		return log_failed_call("frame exceeds the BGRA image limit", 0);

	VkImageCreateInfo image = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
		.imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_B8G8R8A8_UNORM, .extent = {width, height, 1},
		.mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
		.usage = usage};
	VkMemoryRequirements need;
	VkImage handle;
	TRY(vkCreateImage(view.device, &image, NULL, &handle));
	i->handle = handle;
	vkGetImageMemoryRequirements(view.device, i->handle, &need);
	if (!allocate(need, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &i->memory, NULL))
		return 0;
	TRY(vkBindImageMemory(view.device, i->handle, i->memory, 0));
	i->size = (VkExtent2D){width, height};
	return 1;
}

static void free_upload(struct upload *u)
{
	if (u->pixels)
		vkUnmapMemory(view.device, u->memory);
	vkDestroyBuffer(view.device, u->buffer, NULL);
	vkFreeMemory(view.device, u->memory, NULL);
	free_image(&u->frame);
	free_image(&u->enlarged);
	*u = (struct upload){0};
}

/* Prepare this slot's upload buffer and image for the given frame size.
   Return 1 when both are ready. The caller must wait for this slot's
   fence first. A size change replaces only this slot's upload. */
static int size_upload(struct upload *u, unsigned width, unsigned height)
{
	if (u->frame.size.width == width && u->frame.size.height == height)
		return 1;
	free_upload(u);
	VkMemoryRequirements need;
	VkBufferCreateInfo buffer = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = width * height * FRAME_PIXEL_BYTES, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
	VkBuffer handle;
	TRY(vkCreateBuffer(view.device, &buffer, NULL, &handle));
	u->buffer = handle;
	vkGetBufferMemoryRequirements(view.device, u->buffer, &need);
	if (!allocate(need, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, &u->memory, &u->coherent))
		return 0;
	TRY(vkBindBufferMemory(view.device, u->buffer, u->memory, 0));
	void *pixels;
	TRY(vkMapMemory(view.device, u->memory, 0, VK_WHOLE_SIZE, 0, &pixels));
	u->pixels = pixels;
	return size_image(&u->frame, width, height);
}

static int upload_frame(struct upload *u, const struct port_frame *frame)
{
	/* The game's fourth byte can contain anything. Make the picture
	   opaque as we pack the rows, without reading the mapped upload buffer. */
	const struct port_curve *curve = frame->curve;
	uint32_t *restrict out = u->pixels;
	size_t width = frame->width;
	for (unsigned y = 0; y < frame->height; y++)
	{
		const unsigned char *row = frame->pixels + (size_t)y * frame->pitch;
		if (curve)
		{
			for (size_t x = 0; x < width; x++, row += FRAME_PIXEL_BYTES)
				out[x] = 0xff000000u | port_curve_rgb(curve, row);
		}
		else
		{
			for (size_t x = 0; x < width; x++)
			{
				uint32_t pixel;
				memcpy(&pixel, row + x * FRAME_PIXEL_BYTES, sizeof(pixel));
				out[x] = pixel | 0xff000000u;
			}
		}
		out += width;
	}
	if (!u->coherent)
	{
		VkMappedMemoryRange range = {.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
			.memory = u->memory, .size = VK_WHOLE_SIZE};
		TRY(vkFlushMappedMemoryRanges(view.device, 1, &range));
	}
	return 1;
}

static const VkImageSubresourceRange color = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

static void transition(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to)
{
	VkImageMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
		.srcAccessMask = from == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_TRANSFER_WRITE_BIT,
		.dstAccessMask = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL ? VK_ACCESS_TRANSFER_WRITE_BIT :
			to == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL ? VK_ACCESS_TRANSFER_READ_BIT : 0,
		.oldLayout = from, .newLayout = to, .image = image, .subresourceRange = color,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED};
	vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
		to == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR ?
			VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT,
		0, 0, NULL, 0, NULL, 1, &barrier);
}

static void blit(VkCommandBuffer commands, const struct image *from, VkImage to, VkOffset3D start, VkOffset3D end,
	VkFilter filter)
{
	VkImageSubresourceLayers layer = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
	VkImageBlit picture = {.srcSubresource = layer, .dstSubresource = layer,
		.srcOffsets = {{0, 0, 0}, {from->size.width, from->size.height, 1}}, .dstOffsets = {start, end}};
	vkCmdBlitImage(commands, from->handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &picture, filter);
}

static int record(struct frame_slot *slot, VkImage target, const struct port_window_picture *p, int smoothing,
	const struct port_window_device *job)
{
	VkCommandBuffer commands = slot->commands;
	struct upload *u = &slot->upload;
	struct image corrected;
	const struct image *source = &u->frame;
	VkImageLayout dst = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, src = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
	if (job)
	{
		commands = job->commands;
		corrected = (struct image){.size = u->frame.size, .handle = (VkImage)job->image};
		source = &corrected;
	}
	else
	{
		TRY(vkBeginCommandBuffer(commands, &begin));
		transition(commands, u->frame.handle, VK_IMAGE_LAYOUT_UNDEFINED, dst);
		VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
			.imageExtent = {u->frame.size.width, u->frame.size.height, 1}};
		vkCmdCopyBufferToImage(commands, u->buffer, u->frame.handle, dst, 1, &copy);
		transition(commands, u->frame.handle, dst, src);
	}

	/* Repeat whole pixels first. The blend to size then only softens
	   their seams. */
	if (smoothing == PORT_WINDOW_SHARP)
	{
		transition(commands, u->enlarged.handle, VK_IMAGE_LAYOUT_UNDEFINED, dst);
		blit(commands, source, u->enlarged.handle, (VkOffset3D){0, 0, 0},
			(VkOffset3D){u->enlarged.size.width, u->enlarged.size.height, 1}, VK_FILTER_NEAREST);
		source = &u->enlarged;
		transition(commands, source->handle, dst, src);
	}

	transition(commands, target, VK_IMAGE_LAYOUT_UNDEFINED, dst);
	if (p->width != p->area_width || p->height != p->area_height)
	{
		VkClearColorValue black = {.float32 = {0, 0, 0, 1}};
		vkCmdClearColorImage(commands, target, dst, &black, 1, &color);
		/* The clear must finish before the blit writes the same pixels.
		   The barrier orders the writes even though the layout stays the same. */
		transition(commands, target, dst, dst);
	}
	blit(commands, source, target, (VkOffset3D){p->x, p->y, 0}, (VkOffset3D){p->x + p->width, p->y + p->height, 1},
		smoothing == PORT_WINDOW_NEAREST ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
	transition(commands, target, dst, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
	if (!job)
		TRY(vkEndCommandBuffer(commands));
	return 1;
}

/* The report can be requested even while the driver holds the window
   lock. Keep running totals across surface replacements. Only the bridge
   formats them, when it saves a report. */
static _Atomic uint64_t fence_ns, acquire_time_ns, submit_ns, present_ns;

struct port_surface_times port_surface_times(void)
{
	return (struct port_surface_times){
		atomic_load_explicit(&fence_ns, memory_order_relaxed),
		atomic_load_explicit(&acquire_time_ns, memory_order_relaxed),
		atomic_load_explicit(&submit_ns, memory_order_relaxed),
		atomic_load_explicit(&present_ns, memory_order_relaxed), port_android_core_report()};
}

static void elapsed(_Atomic uint64_t *total, uint64_t start)
{
	atomic_fetch_add_explicit(total, port_monotonic_ns() - start, memory_order_relaxed);
}

enum { PRESENTED = 1, SKIPPED = -1, DRIVER_LATE = -2 };

/* Only an upload needs a separate wait. The renderer has already
   reclaimed its own slot before lending us a command buffer. */
static int prepare_upload(struct frame_slot *slot, const struct port_frame *frame)
{
	uint64_t start = port_monotonic_ns();
	VkResult done = vkWaitForFences(view.device, 1, &slot->done, VK_TRUE, PORT_APP_PAUSE_MS * 1000000ull);
	elapsed(&fence_ns, start);
	if (done == VK_TIMEOUT)
	{
		static int timeout_reported;
		if (!timeout_reported)
		{
			timeout_reported = 1;
			__android_log_print(ANDROID_LOG_WARN, "halo2-port", "window: the graphics driver has not finished a frame for "
				"%d seconds. No picture is shown until it answers", PORT_APP_PAUSE_MS / 1000);
		}
		return DRIVER_LATE;
	}
	TRY(done);
	return size_upload(&slot->upload, frame->width, frame->height);
}

/* Show one frame. Return PRESENTED if the queue accepts it, SKIPPED if
   no window image is ready in time, or DRIVER_LATE if the driver still
   holds an earlier frame after the wait. Return 0 to discard the surface. */
static int present(ANativeWindow *window, const struct port_frame *frame, struct port_window_device *job)
{
	if (!view.chain || view.failed || view.borrowed != (job ? job->lock : NULL))
	{
		if (!port_surface_idle(PORT_APP_PAUSE_MS))
			return DRIVER_LATE;
		port_surface_close();
		if (port_surface_replaced() || !attach(window, job))
			return 0;
	}
	struct frame_slot *slot = &view.slots[job ? job->slot : view.next];
	uint64_t start;
	if (job)
		slot->upload.frame.size = (VkExtent2D){frame->width, frame->height};
	else
	{
		int prepared = prepare_upload(slot, frame);
		if (prepared != 1)
			return prepared;
	}

	/* Leave acquired images to teardown if the window goes away. */
	if (port_surface_replaced())
		return SKIPPED;
	const uint64_t acquire_ns = 50000000;
	uint32_t index;
	start = port_monotonic_ns();
	VkResult acquired = vkAcquireNextImageKHR(view.device, view.chain, acquire_ns,
		slot->acquired, VK_NULL_HANDLE, &index);
	elapsed(&acquire_time_ns, start);
	if (acquired == VK_TIMEOUT || acquired == VK_NOT_READY)
		return SKIPPED;
	if (acquired != VK_SUBOPTIMAL_KHR && acquired != VK_SUCCESS)
		return log_failed_call("acquire", acquired);
	unsigned across, down;
	int smoothing = frame->fit(frame, view.extent.width, view.extent.height, &across, &down);
	if (smoothing == PORT_WINDOW_SHARP &&
		!size_image(&slot->upload.enlarged, frame->width * across, frame->height * down))
		return 0;
	if (port_surface_replaced())
		return SKIPPED;
	if ((!job && !upload_frame(&slot->upload, frame)) ||
		!record(slot, view.images[index], frame->picture, smoothing, job))
		return 0;

	if (job)
	{
		start = port_monotonic_ns();
		int submitted = job->submit((uint64_t)slot->acquired, (uint64_t)view.ready[index]);
		elapsed(&submit_ns, start);
		if (!submitted)
			return 0;
	}
	else
	{
		VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
			.waitSemaphoreCount = 1, .pWaitSemaphores = &slot->acquired, .pWaitDstStageMask = &stage,
			.commandBufferCount = 1, .pCommandBuffers = &slot->commands,
			.signalSemaphoreCount = 1, .pSignalSemaphores = &view.ready[index]};
		TRY(vkResetFences(view.device, 1, &slot->done));
		start = port_monotonic_ns();
		VkResult submitted = port_surface_replaced() ? VK_ERROR_OUT_OF_DATE_KHR :
			vkQueueSubmit(view.queue, 1, &submit, slot->done);
		elapsed(&submit_ns, start);
		if (submitted != VK_SUCCESS)
		{
			/* No submission will signal the fence we just reset. */
			vkDestroyFence(view.device, slot->done, NULL);
			slot->done = VK_NULL_HANDLE;
			return log_failed_call("vkQueueSubmit", submitted);
		}
		view.next = (view.next + 1) % FRAME_SLOT_COUNT;
	}
	if (port_surface_replaced())
		return SKIPPED;
	VkPresentInfoKHR show = {.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
		.waitSemaphoreCount = 1, .pWaitSemaphores = &view.ready[index],
		.swapchainCount = 1, .pSwapchains = &view.chain, .pImageIndices = &index};
	/* A sideways phone can report suboptimal on every frame. The app
	   reattaches the window when the size changes. */
	start = port_monotonic_ns();
	VkResult shown = vkQueuePresentKHR(view.queue, &show);
	elapsed(&present_ns, start);
	return shown == VK_SUCCESS || shown == VK_SUBOPTIMAL_KHR ? PRESENTED : log_failed_call("present", shown);
}

int port_surface_present(ANativeWindow *window, const struct port_frame *frame)
{
	struct port_window_device *job = frame->pixels ? NULL : ((const struct port_device_frame *)frame)->job;
	if (job && job->operation == PORT_WINDOW_QUEUE)
		return view.surface || choose_queue(window, job); /* With a surface open, attach checks the queue. */
	if (job && job->operation == PORT_WINDOW_RELEASE)
	{
		port_surface_close();
		return 1;
	}
	if (job && job->operation == PORT_WINDOW_ABANDON)
	{
		/* The driver still owns these handles. Keep its native window alive too. */
		ANativeWindow_acquire(window);
		free(view.ready);
		free(view.images);
		view = (struct surface){0};
		return 1;
	}
	direct_job = job;
	int result = present(window, frame, job);
	direct_job = NULL;
	/* The renderer submits skipped work without an upload, retries a failed
	   direct picture by upload and counts only pictures the window accepts. */
	if (job && result < 0)
		job->skipped = 1;
	if (!result)
	{
		if (!port_surface_idle(PORT_APP_PAUSE_MS))
		{
			view.failed = 1;
			return -1;
		}
		port_surface_close();
	}
	return result == DRIVER_LATE ? -1 : result == PRESENTED;
}

pthread_mutex_t *port_surface_renderer(void)
{
	return view.borrowed;
}

int port_surface_idle(unsigned milliseconds)
{
	VkFence held[FRAME_SLOT_COUNT];
	unsigned count = 0;
	if (view.borrowed && *view.hung)
		return 0; /* until the renderer gives the device up (PORT_WINDOW_ABANDON) */
	for (unsigned i = 0; i < FRAME_SLOT_COUNT; i++)
	{
		VkFence done = view.borrowed ? (VkFence)view.fences[i] : view.slots[i].done;
		if (done)
			held[count++] = done;
	}
	return !count || vkWaitForFences(view.device, count, held, VK_TRUE, milliseconds * 1000000ull) != VK_TIMEOUT;
}

/* Wait for the device and release all presentation resources, even if
   opening the surface fails partway through. Nothing may outlive the
   window reference. */
void port_surface_close(void)
{
	VkDevice device = view.device;
	if (device)
	{
		vkDeviceWaitIdle(device);
		for (unsigned i = 0; i < FRAME_SLOT_COUNT; i++)
		{
			struct frame_slot *slot = &view.slots[i];
			free_upload(&slot->upload);
			vkDestroySemaphore(device, slot->acquired, NULL);
			if (!view.borrowed)
				vkDestroyFence(device, slot->done, NULL);
		}
		for (uint32_t i = 0; i < view.count; i++)
			vkDestroySemaphore(device, view.ready[i], NULL);
		vkDestroyCommandPool(device, view.pool, NULL);
		vkDestroySwapchainKHR(device, view.chain, NULL);
		if (!view.borrowed)
			vkDestroyDevice(device, NULL);
	}
	if (view.instance)
	{
		vkDestroySurfaceKHR(view.instance, view.surface, NULL);
		if (!view.borrowed)
			vkDestroyInstance(view.instance, NULL);
	}
	free(view.ready);
	free(view.images);
	view = (struct surface){0};
}
