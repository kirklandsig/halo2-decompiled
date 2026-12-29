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
struct ANativeWindow { int width, height, refs, hints; };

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

static int late_driver_lines;
int __android_log_print(int priority, const char *tag, const char *format, ...)
{
	(void)priority;
	(void)tag;
	if (strstr(format, "has not finished a frame"))
		return ++late_driver_lines;
	va_list args;
	va_start(args, format);
	int size = vfprintf(stderr, format, args);
	va_end(args);
	return size;
}

void port_surface_error(const char *what, int code)
{
	fprintf(stderr, "surface error %s (%d)\n", what, code);
	abort();
}

/* A driver that keeps the frames it was given. */
static int keeps_frames;
/* Checks the fence wait against the app's pause limit and simulates a timeout when the driver keeps frames. */
static VkResult wait_for_frames(VkDevice device, uint32_t count, const VkFence *fences, VkBool32 all, uint64_t timeout)
{
	assert(timeout <= PORT_APP_PAUSE_MS * 1000000ull);
	return keeps_frames ? VK_TIMEOUT : vkWaitForFences(device, count, fences, all, timeout);
}

#undef VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
#define VK_KHR_ANDROID_SURFACE_EXTENSION_NAME VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME

VkResult vkCreateAndroidSurfaceKHR(VkInstance instance, const VkAndroidSurfaceCreateInfoKHR *info,
	const VkAllocationCallbacks *allocator, VkSurfaceKHR *surface)
{
	assert(info->window->refs == 1);
	PFN_vkCreateHeadlessSurfaceEXT create =
		(PFN_vkCreateHeadlessSurfaceEXT)vkGetInstanceProcAddr(instance, "vkCreateHeadlessSurfaceEXT");
	VkHeadlessSurfaceCreateInfoEXT headless = {.sType = VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
	assert(create);
	return create(instance, &headless, allocator, surface);
}

/* Offer the presenter the preferred format alone if the driver has it, and the
   driver's own list otherwise. So the test can ask for each of the two byte
   orders. format is the one that the swapchain is made with. */
static VkFormat preferred, format;
static VkResult offer_format(VkPhysicalDevice gpu, VkSurfaceKHR surface, uint32_t *count, VkSurfaceFormatKHR *list)
{
	VkResult result = vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, count, list);
	if (result != VK_SUCCESS || !list)
		return result;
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
static VkResult acquire_error;
static VkResult acquire(VkDevice device, VkSwapchainKHR chain, uint64_t timeout, VkSemaphore semaphore,
	VkFence fence, uint32_t *index)
{
	if (acquire_error != VK_SUCCESS)
		return acquire_error;
	VkResult result = vkAcquireNextImageKHR(device, chain, timeout, semaphore, fence, index);
	if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR)
		acquired = *index;
	return result;
}

/* Intercept the presenter's calls below. The wrappers above still call
   the driver directly. finish adds the readback before recording ends. */
static VkResult finish(VkCommandBuffer commands);
#define vkGetPhysicalDeviceSurfaceFormatsKHR offer_format
#define vkCreateSwapchainKHR swapchain
#define vkAcquireNextImageKHR acquire
#define vkEndCommandBuffer finish
#define vkWaitForFences wait_for_frames
#include "surface.c"
#undef vkWaitForFences
#undef vkGetPhysicalDeviceSurfaceFormatsKHR
#undef vkCreateSwapchainKHR
#undef vkAcquireNextImageKHR
#undef vkEndCommandBuffer

static VkBuffer readback;
static VkResult finish(VkCommandBuffer commands)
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
			.image = image, .subresourceRange = colour};
		vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
			0, 0, NULL, 0, NULL, 1, &barrier);
	}
	return vkEndCommandBuffer(commands);
}

/* Compare the swapchain image with the software drawing in BGRA order.
   Require opaque pixels and black bars. Return the largest colour channel error. */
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

static void picture(unsigned width, unsigned height, int filter)
{
	unsigned surface_width = view.extent.width, surface_height = view.extent.height;
	/* Pad each source row so a copy that ignores pitch changes the picture. */
	unsigned pitch = FRAME_PIXEL_BYTES * width + 7;
	unsigned surface_pitch = FRAME_PIXEL_BYTES * surface_width;
	unsigned surface_bytes = surface_pitch * surface_height;
	unsigned char *pixels = malloc(pitch * height), *reference = malloc(surface_bytes);
	assert(pixels && reference);
	uint32_t seed = 1234567 + filter;
	for (unsigned i = 0; i < pitch * height; i++)
	{
		seed = seed * 1664525 + 1013904223;
		pixels[i] = seed >> 24;
	}

	VkBufferCreateInfo buffer = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = surface_bytes, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
	VkMemoryRequirements need;
	VkDeviceMemory memory;
	assert(!vkCreateBuffer(view.device, &buffer, NULL, &readback));
	vkGetBufferMemoryRequirements(view.device, readback, &need);
	assert(allocate(need, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		&memory, NULL));
	assert(!vkBindBufferMemory(view.device, readback, memory, 0));

	struct port_window_picture p, expected;
	port_window_view.filter = filter;
	const char *name = port_window_filter_name();
	struct frame_slot *slot = &view.slots[view.next];
	assert(port_window_library_backend.show(pixels, width, height, pitch, &p));
	assert(!vkWaitForFences(view.device, 1, &slot->done, VK_TRUE, UINT64_MAX));
	assert(slot->upload.frame.size.width == width && slot->upload.frame.size.height == height);

	port_window_fit(width, height, surface_width, surface_height, &expected);
	assert(!memcmp(&p, &expected, sizeof(p)));
	port_window_draw(reference, surface_pitch, pixels, width, height, pitch, &expected);

	void *mapped;
	assert(!vkMapMemory(view.device, memory, 0, VK_WHOLE_SIZE, 0, &mapped));
	int worst = compare(mapped, reference, &expected);
	int limit = filter == PORT_WINDOW_NEAREST ? 0 : 2;
	printf("%s %s %s %ux%u in %ux%u at %u,%u %ux%u max error %d\n", worst <= limit ? "PASS" : "FAIL",
		format == VK_FORMAT_R8G8B8A8_UNORM ? "RGBA" : "BGRA", name, width, height, surface_width, surface_height,
		p.x, p.y, p.width, p.height, worst);
	assert(worst <= limit);
	vkUnmapMemory(view.device, memory);
	vkDestroyBuffer(view.device, readback, NULL);
	readback = VK_NULL_HANDLE;
	vkFreeMemory(view.device, memory, NULL);
	free(reference);
	free(pixels);
}

enum { small_width = 5, small_height = 3, small_pitch = FRAME_PIXEL_BYTES * small_width };

/* Present the small test frame and return whether the window accepted it. */
static int show_small_frame(const unsigned char *pixels, struct port_window_picture *picture)
{
	return port_window_library_backend.show(pixels, small_width, small_height, small_pitch, picture);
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
	assert(!show_small_frame(small, &p));
	acquire_error = VK_SUCCESS;
	assert(window.hints == hints_after_open);
	assert(view.extent.width == (unsigned)window_width && view.extent.height == (unsigned)window_height);
	for (int filter = PORT_WINDOW_NEAREST; filter <= PORT_WINDOW_SHARP; filter++)
		picture(width, height, filter);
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

/* The size of the game's frame. */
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

int main(void)
{
	setbuf(stdout, NULL);
	preferred = VK_FORMAT_B8G8R8A8_UNORM;
	ANativeWindow gone = {-1, 72};
	port_window(&gone);
	unsigned char pixels[FRAME_PIXEL_BYTES] = {0};
	struct port_window_picture place;
	assert(!port_window_library_backend.show(pixels, 1, 1, sizeof(pixels), &place));
	assert(!view.device && gone.refs == 1);
	port_window(NULL);
	puts("PASS negative window width during detach");
	ANativeWindow rotated = {96, 72};
	port_window(&rotated);
	reject_chain = 1;
	assert(!open_surface(&rotated));
	assert(!view.chain && !view.count && !view.ready);
	port_window(NULL);
	assert(!view.device && !rotated.refs);
	reject_chain = 0;
	puts("PASS failed swapchain creation leaves no handle to destroy");
	check(96, 72, 32, 24);
	check(101, 159, 37, 23);
	preferred = VK_FORMAT_R8G8B8A8_UNORM;
	check(192, 72, 32, 24);
	check(43, 29, 79, 59);
	check(2992, 1344, FRAME_WIDTH, FRAME_HEIGHT);
	choices();
	port_window_view.whole = 1;
	check(173, 121, 40, 30);
	puts("PASS acquire timeout, out of date, reopen, repeated submissions, frame resize and detach");
	assert(late_driver_lines == 1);
	puts("PASS a driver that keeps a frame: detach without waiting for it, one line in the log, close once it is done");
	return 0;
}
