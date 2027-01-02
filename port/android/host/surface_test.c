/* Test Android drawing and window removal on a Vulkan surface without a display.
   Start at main for failed window and swapchain setup and the choice of image sizes.
   check tests timeouts, reopening and removal while the driver holds a frame.
   For each filter, picture copies the finished swapchain image before presentation
   and compares it with the software drawing. */
#define _GNU_SOURCE
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#include <android/native_window.h>
#include <android/log.h>
#include <assert.h>
#include <stdarg.h>
#include "app_internal.h"
#include "app_calls.h"
#include "../../window/window_test_search.h"

/* Include the window's own sources, so that the test can change their private
   settings, such as the filter, between frames and for the reference drawing.
   The app's call that attaches a window and the private state of window.c are
   both named port_window, so the state gets another name here. */
#include "../../window/window_draw.c"
#define port_window window_state
#include "../../window/window.c"
#undef port_window

static struct port_session host = {.show = port_android_show};
struct port_session *session = &host;
struct ANativeWindow { int width, height, refs, hints, surfaces; };

void ANativeWindow_acquire(ANativeWindow *window) { window->refs++; }
void ANativeWindow_release(ANativeWindow *window) { window->refs--; }
int ANativeWindow_getWidth(ANativeWindow *window) { return window->width; }
int ANativeWindow_getHeight(ANativeWindow *window) { return window->height; }
int ANativeWindow_setFrameRate(ANativeWindow *window, float rate, int8_t compatibility)
{
	assert(window->refs == 1 && rate == 60 && compatibility == ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_DEFAULT);
	window->hints++;
	return 0;
}

static int late_driver_lines, reject_submit, fatal_loss;
int __android_log_print(int priority, const char *tag, const char *format, ...)
{
	(void)priority;
	(void)tag;
	if (strstr(format, "has not finished a frame"))
		return ++late_driver_lines;
	if (reject_submit)
		return 0;
	va_list args;
	va_start(args, format);
	int size = vfprintf(stderr, format, args);
	va_end(args);
	return size;
}

void port_surface_error(const char *what, int code)
{
	if (code == VK_ERROR_DEVICE_LOST)
	{
		fatal_loss = 1;
		return;
	}
	if (reject_submit && !strcmp(what, "vkQueueSubmit") && code == VK_ERROR_OUT_OF_DEVICE_MEMORY)
	{
		reject_submit = 0;
		return;
	}
	fprintf(stderr, "surface error %s (%d)\n", what, code);
	abort();
}

/* Advance a test clock by distinct amounts inside the four driver calls.
   A timed-out frame must end the sequence before submission. */
static uint64_t clock_ns;
static enum { BEFORE_FRAME, AFTER_FENCE, AFTER_ACQUIRE, AFTER_SUBMIT, AFTER_PRESENT } step;
enum { FENCE_NS = 2, ACQUIRE_NS = 3, SUBMIT_NS = 5, PRESENT_NS = 7 };
static VkSemaphore acquired_signal, ready_signal;
static VkFence upload_fence, unsubmitted;
static VkResult submit_frame(VkQueue queue, uint32_t count, const VkSubmitInfo *info, VkFence done)
{
	assert(step == AFTER_ACQUIRE && count == 1 && info->commandBufferCount == 1 && done == upload_fence);
	assert(info->waitSemaphoreCount == 1 && *info->pWaitSemaphores == acquired_signal);
	assert(*info->pWaitDstStageMask == VK_PIPELINE_STAGE_TRANSFER_BIT && info->signalSemaphoreCount == 1);
	ready_signal = *info->pSignalSemaphores;
	clock_ns += SUBMIT_NS;
	step = AFTER_SUBMIT;
	if (reject_submit)
	{
		unsubmitted = done;
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	return vkQueueSubmit(queue, count, info, done);
}

/* A driver that keeps the frames it was given. */
static int keeps_frames, keep_presented_frame;
static VkFence late_fence;
static void (*during_idle)(void);

static VkResult wait_idle(VkDevice device)
{
	assert(!keeps_frames && !late_fence); /* This wait would never return. */
	if (during_idle)
		during_idle();
	return vkDeviceWaitIdle(device);
}

/* Checks the fence wait against the app's pause limit and simulates a timeout when the driver keeps frames. */
static VkResult wait_for_frames(VkDevice device, uint32_t count, const VkFence *fences, VkBool32 all, uint64_t timeout)
{
	assert(timeout <= PORT_APP_PAUSE_MS * 1000000ull);
	for (uint32_t i = 0; i < count; i++)
	{
		assert(fences[i] != unsubmitted);
		if (late_fence && fences[i] == late_fence)
			return VK_TIMEOUT;
	}
	if (count == 1)
	{
		upload_fence = *fences;
		step = AFTER_FENCE;
		clock_ns += FENCE_NS;
	}
	return keeps_frames ? VK_TIMEOUT : vkWaitForFences(device, count, fences, all, timeout);
}

#undef VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
#define VK_KHR_ANDROID_SURFACE_EXTENSION_NAME VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME

/* Android gives a window one surface at a time. The headless driver
   does not know that rule, so the test keeps the count: one surface of
   the present window, and one that a late driver may still hold. */
static struct { VkSurfaceKHR surface; ANativeWindow *window; } made[2];

VkResult vkCreateAndroidSurfaceKHR(VkInstance instance, const VkAndroidSurfaceCreateInfoKHR *info,
	const VkAllocationCallbacks *allocator, VkSurfaceKHR *surface)
{
	assert(info->window->refs == 1);
	if (info->window->surfaces)
		return VK_ERROR_NATIVE_WINDOW_IN_USE_KHR;
	PFN_vkCreateHeadlessSurfaceEXT create =
		(PFN_vkCreateHeadlessSurfaceEXT)vkGetInstanceProcAddr(instance, "vkCreateHeadlessSurfaceEXT");
	VkHeadlessSurfaceCreateInfoEXT headless = {.sType = VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
	assert(create);
	VkResult result = create(instance, &headless, allocator, surface);
	if (result != VK_SUCCESS)
		return result;
	unsigned free = made[0].window ? 1 : 0;
	assert(!made[free].window);
	made[free].window = info->window;
	made[free].surface = *surface;
	info->window->surfaces++;
	return result;
}

static void destroy_surface(VkInstance instance, VkSurfaceKHR surface, const VkAllocationCallbacks *allocator)
{
	for (unsigned i = 0; surface && i < 2; i++)
		if (made[i].window && made[i].surface == surface)
		{
			made[i].window->surfaces--;
			made[i].window = NULL;
			break;
		}
	vkDestroySurfaceKHR(instance, surface, allocator);
}

static VkPhysicalDevice renderer_gpu;
static int refuse_queue, refuse_format, queue_checks;
static VkResult queue_error;

static VkResult check_queue(VkPhysicalDevice gpu, uint32_t family, VkSurfaceKHR surface, VkBool32 *supported)
{
	int renderer = !renderer_gpu || gpu == renderer_gpu;
	if (queue_error && renderer)
		return queue_error;
	if (refuse_queue && renderer)
	{
		queue_checks++;
		*supported = VK_FALSE;
		return VK_SUCCESS;
	}
	return vkGetPhysicalDeviceSurfaceSupportKHR(gpu, family, surface, supported);
}

/* Unless simulating a refusal, offer the preferred format alone if the
   driver has it, and the driver's own list otherwise. So the test can ask
   for each byte order. format is the one that the swapchain is made with. */
static VkFormat preferred, format;
static VkResult offer_format(VkPhysicalDevice gpu, VkSurfaceKHR surface, uint32_t *count, VkSurfaceFormatKHR *list)
{
	VkResult result = vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, count, list);
	if (result != VK_SUCCESS || !list)
		return result;
	if (gpu == renderer_gpu && refuse_format)
	{
		list[0].format = VK_FORMAT_R5G6B5_UNORM_PACK16;
		*count = 1;
		return VK_SUCCESS;
	}
	for (uint32_t i = 0; i < *count; i++)
		if (list[i].format == preferred)
		{
			list[0] = list[i];
			*count = 1;
			break;
		}
	return result;
}

static int reject_chain;
static VkResult swapchain(VkDevice device, const VkSwapchainCreateInfoKHR *info,
	const VkAllocationCallbacks *allocator, VkSwapchainKHR *chain)
{
	if (reject_chain)
	{
		/* A failed create need not leave its output untouched. */
		*chain = (VkSwapchainKHR)(uintptr_t)1;
		return VK_ERROR_OUT_OF_DATE_KHR;
	}
	VkSwapchainCreateInfoKHR copy = *info;
	assert(copy.presentMode == VK_PRESENT_MODE_FIFO_KHR);
	copy.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	format = copy.imageFormat;
	return vkCreateSwapchainKHR(device, &copy, allocator, chain);
}

static uint32_t acquired;
static VkResult acquire_error, present_error;
static int fail_once;
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static int hold_acquire, entered;
static VkResult acquire(VkDevice device, VkSwapchainKHR chain, uint64_t timeout, VkSemaphore semaphore,
	VkFence fence, uint32_t *index)
{
	assert(step == AFTER_FENCE && timeout == 50000000 && !fence);
	step = AFTER_ACQUIRE;
	clock_ns += ACQUIRE_NS;
	acquired_signal = semaphore;
	if (hold_acquire)
	{
		pthread_mutex_lock(&gate);
		entered = 1;
		pthread_cond_signal(&ready);
		while (hold_acquire)
			pthread_cond_wait(&ready, &gate);
		pthread_mutex_unlock(&gate);
	}
	if (acquire_error != VK_SUCCESS)
	{
		VkResult error = acquire_error;
		if (fail_once)
			acquire_error = VK_SUCCESS;
		return error;
	}
	VkResult result = vkAcquireNextImageKHR(device, chain, timeout, semaphore, fence, index);
	if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR)
		acquired = *index;
	return result;
}

static VkResult show_frame(VkQueue queue, const VkPresentInfoKHR *info)
{
	assert(step == AFTER_SUBMIT && info->swapchainCount == 1 && *info->pImageIndices == acquired);
	assert(info->waitSemaphoreCount == 1 && *info->pWaitSemaphores == ready_signal);
	step = AFTER_PRESENT;
	clock_ns += PRESENT_NS;
	VkResult result = vkQueuePresentKHR(queue, info);
	if (present_error)
	{
		keeps_frames = keep_presented_frame;
		result = present_error;
		present_error = VK_SUCCESS;
	}
	return result;
}

/* Intercept the presenter's calls below. The wrappers above still call
   the driver directly. finish adds the readback before recording ends. */
static VkResult finish(VkCommandBuffer commands);
#define vkGetPhysicalDeviceSurfaceFormatsKHR offer_format
#define vkGetPhysicalDeviceSurfaceSupportKHR check_queue
#define vkDestroySurfaceKHR destroy_surface
#define vkCreateSwapchainKHR swapchain
#define vkAcquireNextImageKHR acquire
#define vkEndCommandBuffer finish
#define vkWaitForFences wait_for_frames
#define vkDeviceWaitIdle wait_idle
#define port_monotonic_ns() clock_ns
#define vkQueueSubmit submit_frame
#define vkQueuePresentKHR show_frame
#include "surface.c"
#undef vkQueuePresentKHR
#undef vkQueueSubmit
#undef port_monotonic_ns
#undef vkWaitForFences
#undef vkDeviceWaitIdle
#undef vkGetPhysicalDeviceSurfaceFormatsKHR
#undef vkGetPhysicalDeviceSurfaceSupportKHR
#undef vkCreateSwapchainKHR
#undef vkDestroySurfaceKHR
#undef vkAcquireNextImageKHR
#undef vkEndCommandBuffer

static VkBuffer readback;
static VkDeviceMemory capture_memory;

static unsigned capture_bytes(void)
{
	return FRAME_PIXEL_BYTES * view.extent.width * view.extent.height;
}

static void begin_capture(void)
{
	VkBufferCreateInfo buffer = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = capture_bytes(), .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
	VkMemoryRequirements need;
	assert(!vkCreateBuffer(view.device, &buffer, NULL, &readback));
	vkGetBufferMemoryRequirements(view.device, readback, &need);
	assert(allocate(need, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		&capture_memory, NULL));
	assert(!vkBindBufferMemory(view.device, readback, capture_memory, 0));
}

static void *map_capture(void)
{
	void *mapped;
	assert(!vkMapMemory(view.device, capture_memory, 0, VK_WHOLE_SIZE, 0, &mapped));
	return mapped;
}

static void end_capture(void)
{
	vkUnmapMemory(view.device, capture_memory);
	vkDestroyBuffer(view.device, readback, NULL);
	readback = VK_NULL_HANDLE;
	vkFreeMemory(view.device, capture_memory, NULL);
}

static void copy_swapchain(VkCommandBuffer commands)
{
	if (readback)
	{
		VkImage image = view.images[acquired];
		transition(commands, image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
		VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
			.imageExtent = {view.extent.width, view.extent.height, 1}};
		vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1, &copy);
		/* Unlike the presenter's last transfer, the copy reads the image. */
		VkImageMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
			.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
			.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
			.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.image = image, .subresourceRange = color};
		vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
			0, 0, NULL, 0, NULL, 1, &barrier);
	}
}

static VkResult finish(VkCommandBuffer commands)
{
	copy_swapchain(commands);
	return vkEndCommandBuffer(commands);
}

/* Compare the swapchain image with the software drawing in BGRA order.
   Require opaque pixels and black bars. Return the largest color channel error. */
static int compare(const unsigned char *actual, const unsigned char *reference, const struct port_window_picture *p)
{
	int worst = 0;
	for (unsigned y = 0; y < p->area_height; y++)
		for (unsigned x = 0; x < p->area_width; x++)
		{
			unsigned i = FRAME_PIXEL_BYTES * (y * p->area_width + x);
			assert(actual[i + 3] == 255);
			int bar = x < p->x || x >= p->x + p->width || y < p->y || y >= p->y + p->height;
			for (unsigned c = 0; c < 3; c++)
			{
				unsigned channel = format == VK_FORMAT_R8G8B8A8_UNORM ? 2 - c : c;
				int difference = abs(actual[i + channel] - reference[i + c]);
				assert(!bar || !actual[i + channel]);
				if (difference > worst)
					worst = difference;
			}
		}
	return worst;
}

static void picture(unsigned width, unsigned height, int filter, int corrected)
{
	unsigned surface_width = view.extent.width, surface_height = view.extent.height;
	/* Pad each source row so a copy that ignores pitch changes the picture. */
	unsigned pitch = FRAME_PIXEL_BYTES * width + 7;
	unsigned surface_pitch = FRAME_PIXEL_BYTES * surface_width;
	unsigned char *pixels = malloc(pitch * height), *reference = malloc(capture_bytes());
	assert(pixels && reference);
	uint32_t seed = 1234567 + filter;
	for (unsigned i = 0; i < pitch * height; i++)
	{
		seed = seed * 1664525 + 1013904223;
		pixels[i] = seed >> 24;
	}

	begin_capture();
	struct port_window_picture p, expected;
	port_window_view.filter = filter;
	const char *name = port_window_filter_name();
	struct frame_slot *slot = &view.slots[view.next];
	struct port_surface_times before = port_surface_times();
	unsigned char blue[256], green[256], red[256];
	for (unsigned i = 0; i < 256; i++)
	{
		blue[i] = 255 - i;
		green[i] = i / 2;
		red[i] = i ^ 73;
	}
	struct port_curve curve = {blue, green, red};
	struct port_window_frame frame = {pixels, width, height, pitch, corrected ? &curve : NULL};
	window_state.backend = &port_window_library_backend;
	assert(port_window_show_frame(&frame, &p));
	struct port_surface_times after = port_surface_times();
	assert(step == AFTER_PRESENT && after.fence - before.fence == FENCE_NS &&
		after.acquire - before.acquire == ACQUIRE_NS &&
		after.submit - before.submit == SUBMIT_NS && after.present - before.present == PRESENT_NS);
	/* For the reference drawing, apply any curve to the rows in place.
	   port_window_draw makes the pixels opaque as it scales them. */
	if (corrected)
		for (unsigned y = 0; y < height; y++)
			for (unsigned x = 0; x < width; x++)
			{
				unsigned char *pixel = pixels + y * pitch + 4 * x;
				unsigned rgb = port_window_rgb(&frame, pixel);
				pixel[0] = blue[pixel[0]];
				pixel[1] = green[pixel[1]];
				pixel[2] = red[pixel[2]];
				assert(rgb == (unsigned)(pixel[0] | pixel[1] << 8 | pixel[2] << 16));
			}
	assert(!vkWaitForFences(view.device, 1, &slot->done, VK_TRUE, UINT64_MAX));
	assert(slot->upload.frame.size.width == width && slot->upload.frame.size.height == height);

	port_window_fit(width, height, surface_width, surface_height, &expected);
	assert(!memcmp(&p, &expected, sizeof(p)));
	port_window_draw(reference, surface_pitch, pixels, width, height, pitch, &expected);

	int worst = compare(map_capture(), reference, &expected);
	int limit = filter == PORT_WINDOW_NEAREST ? 0 : 2;
	printf("%s %s %s %ux%u in %ux%u at %u,%u %ux%u max error %d\n", worst <= limit ? "PASS" : "FAIL",
		format == VK_FORMAT_R8G8B8A8_UNORM ? "RGBA" : "BGRA", name, width, height, surface_width, surface_height,
		p.x, p.y, p.width, p.height, worst);
	assert(worst <= limit);
	end_capture();
	free(reference);
	free(pixels);
}

enum { small_width = 5, small_height = 3, small_pitch = FRAME_PIXEL_BYTES * small_width };

/* Present the small test frame and return whether the window accepted it. */
static int show_small_frame(const unsigned char *pixels, struct port_window_picture *picture)
{
	return port_window_library_backend.show(pixels, small_width, small_height, small_pitch, picture);
}

/* Try loss in either slot and during recovery. A missing image can
   skip one picture. Losing the device must leave the game running. */
enum upload_step { normal, timeout, lose_device, lose_surface };
static const char *const upload_steps[] = {"frame", "timeout", "device-lost", "surface-lost"};

static const char *uploads(struct path p, unsigned *key)
{
	ANativeWindow window = {96, 72};
	unsigned char pixels[small_pitch * small_height] = {0};
	struct port_window_picture place;
	port_window(&window);
	for (int i = 0; i < p.length; i++)
	{
		int action = p.steps[i];
		if (action == timeout)
			acquire_error = VK_TIMEOUT;
		if (action == lose_device)
			acquire_error = VK_ERROR_DEVICE_LOST;
		if (action == lose_surface)
			present_error = VK_ERROR_SURFACE_LOST_KHR;
		int shown = show_small_frame(pixels, &place);
		acquire_error = VK_SUCCESS;
		if (fatal_loss)
			return "device loss ended the game";
		if (shown != (action == normal) || !!view.chain != (action == normal || action == timeout))
			return "wrong picture or surface after driver response";
	}
	*key = view.chain ? 1 + view.next : 0;
	if (!show_small_frame(pixels, &place))
		return "no picture after recovery";
	port_window(NULL);
	return window.refs || window.surfaces ? "window still in use" : NULL;
}

static void *held_picture(void *unused)
{
	unsigned char pixels[small_pitch * small_height] = {0};
	struct port_window_picture place;
	assert(!show_small_frame(pixels, &place));
	return unused;
}

/* The driver will not answer until the callback returns. Until then
   the old window must stay alive. No submission may follow its removal. */
static void remove_during_acquire(void)
{
	ANativeWindow window = {96, 72};
	pthread_t thread;
	port_window(&window);
	pthread_mutex_lock(&gate);
	hold_acquire = 1;
	assert(!pthread_create(&thread, NULL, held_picture, NULL));
	while (!entered)
		pthread_cond_wait(&ready, &gate);
	pthread_mutex_unlock(&gate);
	port_window(NULL);
	assert(port_surface_replaced() && window.refs && window.surfaces);
	pthread_mutex_lock(&gate);
	hold_acquire = 0;
	pthread_cond_signal(&ready);
	pthread_mutex_unlock(&gate);
	assert(!pthread_join(thread, NULL) && step == AFTER_ACQUIRE);

	ANativeWindow replacement = {72, 96};
	unsigned char pixels[small_pitch * small_height] = {0};
	struct port_window_picture place;
	port_window(&replacement);
	/* With the driver back, the change must finish even before the next frame. */
	assert(!port_surface_replaced() && !window.refs && !window.surfaces);
	assert(show_small_frame(pixels, &place) && replacement.surfaces == 1);
	port_window(NULL);
	assert(!replacement.refs && !replacement.surfaces);
	puts("PASS detach returns before acquire answers and only the replacement gets a picture");
}

/* Fail acquire while the previous upload is late, or fail present
   while the driver still has the upload it just accepted. */
static void check_late_upload(int at_present)
{
	ANativeWindow window = {96, 72};
	unsigned char pixels[small_pitch * small_height] = {0};
	struct port_window_picture p;
	port_window(&window);
	assert(show_small_frame(pixels, &p));
	VkSwapchainKHR chain = view.chain;
	if (at_present)
	{
		keep_presented_frame = 1;
		present_error = VK_ERROR_SURFACE_LOST_KHR;
	}
	else
	{
		late_fence = upload_fence;
		acquire_error = VK_ERROR_OUT_OF_DATE_KHR;
	}
	assert(!show_small_frame(pixels, &p));
	assert(step == (at_present ? AFTER_PRESENT : AFTER_ACQUIRE));
	acquire_error = VK_SUCCESS;
	step = BEFORE_FRAME;
	assert(!show_small_frame(pixels, &p) && step == BEFORE_FRAME);
	assert(view.chain == chain && window.refs == 1 && window.surfaces == 1);
	assert(!vkDeviceWaitIdle(view.device));
	late_fence = VK_NULL_HANDLE;
	keeps_frames = keep_presented_frame = 0;
	assert(show_small_frame(pixels, &p) && window.hints == 2);
	port_window(NULL);
	assert(!window.refs && !window.surfaces);
}

static void check(int window_width, int window_height, unsigned width, unsigned height)
{
	enum { hints_after_open = 1, hints_after_reopen = hints_after_open + 1 };
	ANativeWindow window = {window_width, window_height, 0, 0};
	unsigned char small[small_pitch * small_height] = {0};
	struct port_window_picture p;
	port_window(&window);
	/* A timeout leaves the surface open for the filter tests below. */
	acquire_error = VK_TIMEOUT;
	struct port_surface_times before = port_surface_times();
	assert(!show_small_frame(small, &p));
	struct port_surface_times after = port_surface_times();
	assert(step == AFTER_ACQUIRE && after.fence - before.fence == FENCE_NS &&
		after.acquire - before.acquire == ACQUIRE_NS &&
		after.submit == before.submit && after.present == before.present && view.next == 0);
	acquire_error = VK_SUCCESS;
	assert(window.hints == hints_after_open);
	assert(view.extent.width == (unsigned)window_width && view.extent.height == (unsigned)window_height);
	for (int filter = PORT_WINDOW_NEAREST; filter <= PORT_WINDOW_SHARP; filter++)
	{
		picture(width, height, filter, 0);
		if (width < 100)
			picture(width, height, filter, 1);
	}
	acquire_error = VK_ERROR_OUT_OF_DATE_KHR;
	assert(!show_small_frame(small, &p));
	assert(!view.device && window.refs == 1);
	acquire_error = VK_SUCCESS;
	/* Reuse both slots and detach without any readback waits. */
	for (int i = 0; i < 8; i++)
	{
		small[0]++;
		assert(show_small_frame(small, &p));
	}
	/* While the driver keeps a frame, port_window returns, and the port keeps the surface and its reference to the
	   window. The first frame after the driver is done lets go of both. */
	keeps_frames = 1;
	assert(!show_small_frame(small, &p));
	port_window(NULL);
	assert(view.device && window.refs == 1);
	keeps_frames = 0;
	assert(!show_small_frame(small, &p));
	assert(!view.device && !window.refs && window.hints == hints_after_reopen);
}

/* The player's two choices for the picture: how much the game shows, and whether it keeps its shape on the screen. */
enum shown { NORMAL, WIDE };
enum shape { FITTED, STRETCHED };

enum { FRAME_WIDTH = 640, FRAME_HEIGHT = 480 };

/* Draw the game's frame on one screen in the shape that the player chose, and check where its picture lies. */
static void check_choice(enum shown shown, enum shape shape, const struct port_window_picture *expected)
{
	struct port_window_picture place;
	port_window_view.wide = shown == WIDE;
	port_window_view.stretched = shape == STRETCHED;
	port_window_fit(FRAME_WIDTH, FRAME_HEIGHT, expected->area_width, expected->area_height, &place);
	assert(!memcmp(&place, expected, sizeof(place)));
	check(expected->area_width, expected->area_height, FRAME_WIDTH, FRAME_HEIGHT);
	port_window_view.wide = port_window_view.stretched = 0;
}

/* What the player can choose for the picture, on screens of 20:9, 16:9 and 4:3. The wide one is 16:9 on each, whole and
   as large as fits, with bars where the screen has another shape. The normal and the wide one, stretched, fill each.
   No dot of these screens lies exactly between two of the frame's, where the filter that takes the nearest one could
   take either. */
static void choices(void)
{
	static const struct port_window_picture wide[] = {
		{2560, 1152, 256, 0, 2048, 1152},
		{2048, 1152, 0, 0, 2048, 1152},
		{2048, 1536, 0, 192, 2048, 1152}
	};
	for (unsigned i = 0; i < sizeof(wide) / sizeof(*wide); i++)
	{
		const unsigned width = wide[i].area_width, height = wide[i].area_height;
		const struct port_window_picture whole_screen = {width, height, 0, 0, width, height};
		check_choice(WIDE, FITTED, &wide[i]);
		check_choice(NORMAL, STRETCHED, &whole_screen);
		check_choice(WIDE, STRETCHED, &whole_screen);
	}
	puts("PASS the wide picture is 16:9 on screens of 20:9, 16:9 and 4:3");
	puts("PASS stretched, the normal and the wide picture fill the same three screens");
}

/* Compare the upload byte for byte, including all channel inputs,
   unaligned padded rows and alpha values that must become opaque. */
static void check_upload(void)
{
	enum { width = 257, pitch = 4 * width + 3 };
	unsigned char pixels[pitch * 2], blue[256], green[256], red[256];
	uint32_t packed[2 * width];
	struct port_curve curve = {blue, green, red};
	struct port_frame frame = {.pixels = pixels, .width = width, .height = 2, .pitch = pitch, .curve = &curve};
	struct upload upload = {.pixels = packed, .coherent = 1};
	for (unsigned i = 0; i < 256; i++)
	{
		blue[i] = i / 3;
		green[i] = i ^ 117;
		red[i] = 255 - i;
	}
	for (unsigned i = 0; i < sizeof(pixels); i++)
		pixels[i] = i / 4 + i % 4;
	assert(upload_frame(&upload, &frame));
	for (unsigned i = 0; i < 2 * width; i++)
	{
		const unsigned char *pixel = pixels + (i / width) * pitch + (i % width) * 4;
		const unsigned char *out = (const unsigned char *)&packed[i];
		assert(out[0] == blue[pixel[0]] && out[1] == green[pixel[1]] && out[2] == red[pixel[2]] && out[3] == 255);
	}
	puts("PASS the upload applies each brightness table before scaling, ignoring row padding and alpha");
}

int main(void)
{
	check_upload();
	setbuf(stdout, NULL);
	preferred = VK_FORMAT_B8G8R8A8_UNORM;
	ANativeWindow gone = {-1, 72};
	port_window(&gone);
	unsigned char pixels[small_pitch * small_height] = {0};
	struct port_window_picture place;
	assert(!show_small_frame(pixels, &place));
	assert(!view.device && gone.refs == 1);
	port_window(NULL);
	puts("PASS negative window width during detach");
	ANativeWindow rotated = {96, 72};
	port_window(&rotated);
	reject_chain = 1;
	assert(!attach(&rotated, NULL));
	assert(!view.chain && !view.count && !view.ready);
	port_window(NULL);
	assert(!view.device && !rotated.refs);
	reject_chain = 0;
	puts("PASS failed swapchain creation leaves no handle to destroy");
	port_window(&rotated);
	reject_submit = 1;
	assert(!show_small_frame(pixels, &place));
	assert(!reject_submit && unsubmitted && !view.device);
	unsubmitted = VK_NULL_HANDLE;
	port_window(NULL);
	puts("PASS no wait on an upload fence after the queue refuses the submission");
	remove_during_acquire();
	if (search(upload_steps, sizeof upload_steps / sizeof *upload_steps, 4, uploads))
		return 1;
	check_late_upload(0);
	check_late_upload(1);
	puts("PASS a failed acquire or present keeps the surface until the upload finishes, then reopens it");
	check(96, 72, 32, 24);
	check(101, 159, 37, 23);
	preferred = VK_FORMAT_R8G8B8A8_UNORM;
	check(192, 72, 32, 24);
	check(43, 29, 79, 59);
	check(2992, 1344, FRAME_WIDTH, FRAME_HEIGHT);
	choices();
	port_window_view.whole = 1;
	check(173, 121, 40, 30);
	puts("PASS fence, acquire, submit and present in order with separate times and matching semaphores");
	puts("PASS acquire timeout, out of date, reopen, repeated submissions, frame resize and detach");
	assert(late_driver_lines == 1);
	puts("PASS a driver that keeps a frame: detach without waiting for it, one line in the log, close once it is done");
	return 0;
}
