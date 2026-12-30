/* Window half of direct_test.py. Use the same headless surface and
   readback as the ordinary upload test. */
#define main upload_test
#include "surface_test.c"
#undef main

void direct_start(unsigned width, unsigned height, unsigned const *pixels);
int direct_picture(const unsigned char *blue, const unsigned char *green, const unsigned char *red);
void direct_end(void);
void direct_busy(void *(*detach)(void *));
uint64_t direct_fail_submission(void);
uint64_t direct_other_work(void);
void direct_hang(int hangs);
VkPhysicalDevice direct_gpu(void);
void direct_check_disabled(void);

static void *detach(void *unused)
{
	port_window(NULL);
	return NULL;
}

static int capturing;
static VkDeviceMemory capture_memory;

static void begin_capture(void)
{
	VkBufferCreateInfo buffer = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = 4 * view.extent.width * view.extent.height, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
	VkMemoryRequirements need;
	assert(!vkCreateBuffer(view.device, &buffer, NULL, &readback));
	vkGetBufferMemoryRequirements(view.device, readback, &need);
	assert(allocate(need, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		&capture_memory, NULL));
	assert(!vkBindBufferMemory(view.device, readback, capture_memory, 0));
}

static void take_capture(unsigned *out)
{
	void *mapped;
	assert(!vkDeviceWaitIdle(view.device));
	assert(!vkMapMemory(view.device, capture_memory, 0, VK_WHOLE_SIZE, 0, &mapped));
	memcpy(out, mapped, 4 * view.extent.width * view.extent.height);
	vkUnmapMemory(view.device, capture_memory);
	vkDestroyBuffer(view.device, readback, NULL);
	readback = VK_NULL_HANDLE;
	vkFreeMemory(view.device, capture_memory, NULL);
}

void direct_capture(VkCommandBuffer commands)
{
	if (capturing)
	{
		assert(view.borrowed);
		begin_capture();
		copy_swapchain(commands);
	}
}

void direct_signals(uint64_t semaphore, uint64_t ready)
{
	assert(step == 2 && semaphore == (uint64_t)acquired_signal);
	ready_signal = (VkSemaphore)ready;
	clock_ns += 5;
	step++;
}

enum { width = 320, height = 240 };
static unsigned pattern[width * height];
static unsigned char blue[256], green[256], red[256];

static int draw(int bent)
{
	step = 1; /* port_vk_begin already reclaimed this slot */
	return direct_picture(bent ? blue : NULL, green, red);
}

static void upload_picture(void)
{
	struct port_window_picture picture;
	assert(port_android_window_show((const unsigned char *)pattern, width, height, width * 4, &picture, NULL));
	assert(view.chain && !view.borrowed);
}

static void check_refusal(ANativeWindow *window, ANativeWindow *other)
{
	upload_picture();
	int hints = window->hints;
	renderer_gpu = direct_gpu();
	refuse_queue = !!getenv("TEST_FAMILY");
	refuse_format = !!getenv("TEST_FORMAT");
	/* The window has room for one surface. So the first try costs the
	   upload device once, and this very picture opens it anew. */
	assert(draw(1) == 1 && step == 4 && view.chain && !view.borrowed && window->hints == ++hints);
	VkDevice device = view.device;
	VkSwapchainKHR chain = view.chain;
	for (int i = 0; i < 3; i++)
	{
		direct_check_disabled();
		upload_picture();
	}
	assert(window->hints == hints && view.device == device && view.chain == chain);
	refuse_queue = refuse_format = 0;
	port_window(other);
	assert(!window->refs && draw(0) == 1 && view.borrowed);
	puts("PASS a refusal ends direct pictures until the window changes, and uploads go on with one device");
}

static void check_retry(void)
{
	assert(draw(1) == 1 && step == 4 && view.chain && !view.borrowed);
	const unsigned *pixels = view.slots[0].upload.pixels;
	for (unsigned i = 0; i < width * height; i++)
	{
		unsigned p = pattern[i];
		assert(pixels[i] == (0xff000000u | blue[p & 255] | green[(p >> 8) & 255] << 8 |
			red[(p >> 16) & 255] << 16));
	}
}

static void compare_window(ANativeWindow *window)
{
	unsigned bytes = 4 * window->width * window->height;
	unsigned *expected = malloc(bytes), *actual = malloc(bytes);
	struct port_window_picture picture;
	struct port_curve curve = {blue, green, red};
	assert(expected && actual);
	port_window(window);
	for (int wide = 0; wide <= 1; wide++)
		for (int stretch = 0; stretch <= 1; stretch++)
			for (int filter = PORT_WINDOW_NEAREST; filter <= PORT_WINDOW_SHARP; filter++)
				for (int bent = 0; bent <= 1; bent++)
				{
					port_window_view.wide = wide;
					port_window_view.stretched = stretch;
					port_window_view.filter = filter;
					for (int i = 0; i < 2; i++)
					{
						if (i)
							begin_capture();
						assert(port_android_window_show((const unsigned char *)pattern,
							width, height, width * 4, &picture, bent ? &curve : NULL));
					}
					take_capture(expected);
					capturing = 1;
					assert(draw(bent) == 1 && step == 4);
					capturing = 0;
					take_capture(actual);
					assert(!memcmp(actual, expected, bytes));
					assert(!view.slots[0].upload.buffer && !view.slots[1].upload.buffer);
				}
	free(actual);
	free(expected);
	printf("PASS %dx%d every byte, three filters, normal and wide, fitted and stretched, straight and bent ramps\n",
		window->width, window->height);
}

static void check_pictures(ANativeWindow *wide, ANativeWindow *turned)
{
	compare_window(wide);
	preferred = VK_FORMAT_R8G8B8A8_UNORM;
	compare_window(turned);
	assert(!wide->refs && turned->refs == 1);
	struct port_surface_times before = port_surface_times();
	for (int i = 0; i < 12; i++)
		assert(draw(i & 1) == 1 && step == 4);
	struct port_surface_times after = port_surface_times();
	assert(before.fence == after.fence && after.acquire - before.acquire == 12 * 3 &&
		after.submit - before.submit == 12 * 5 && after.present - before.present == 12 * 7);
	acquire_error = VK_TIMEOUT;
	assert(draw(0) == 1 && step == 2 && view.borrowed);
	acquire_error = VK_SUCCESS;
	port_android_screen_driver(0);
	port_window(NULL);
	assert(turned->refs == 1 && view.borrowed);
	port_android_screen_driver(1);
	direct_busy(detach);
	assert(turned->refs == 1 && view.borrowed);
	assert(draw(1) == 1 && step == 1);
	assert(!turned->refs && !view.device);
	port_window(wide);
	assert(draw(0) == 1);
	puts("PASS reuse, pause, detach and return");
	fail_once = 1;
	acquire_error = VK_ERROR_SURFACE_LOST_KHR;
	check_retry();
	assert(draw(0) == 1 && view.borrowed);
	present_error = VK_ERROR_OUT_OF_DATE_KHR;
	check_retry();
	assert(draw(1) == 1 && view.borrowed);
	puts("PASS failed acquire and present upload this same frame, then resume direct drawing");
	if (getenv("TEST_LOSS"))
	{
		acquire_error = VK_ERROR_DEVICE_LOST;
		assert(draw(1) < 0 && !view.chain);
		puts("PASS device loss keeps back the lost frame");
	}
}

int main(void)
{
	ANativeWindow wide = {816, 538}, turned = {271, 393};
	setbuf(stdout, NULL);
	preferred = VK_FORMAT_B8G8R8A8_UNORM;
	for (unsigned i = 0; i < width * height; i++)
		pattern[i] = i * 2654435761u;
	for (int i = 0; i < 256; i++)
	{
		red[i] = 255 - i;
		green[i] = i ^ 139;
		blue[i] = i * i / 255;
	}
	port_window(&wide);
	assert(port_window_wanted());
	refuse_queue = !!getenv("TEST_QUEUE");
	if (getenv("TEST_TEMPORARY"))
	{
		upload_picture(); /* The opening film precedes renderer selection. */
		queue_error = VK_ERROR_SURFACE_LOST_KHR;
	}
	direct_start(width, height, pattern);
	if (getenv("TEST_QUEUE"))
	{
		assert(queue_checks && !wide.surfaces);
		puts("PASS a renderer without a queue for this window opens as if nobody had asked for direct pictures");
	}
	else if (getenv("TEST_FAMILY") || getenv("TEST_FORMAT"))
		check_refusal(&wide, &turned);
	else if (getenv("TEST_SUBMIT") || getenv("TEST_RESET"))
	{
		assert(draw(0) == 1 && draw(1) == 1 && view.borrowed);
		unsubmitted = (VkFence)direct_fail_submission();
		if (getenv("TEST_RESET"))
		{
			port_window(NULL);
			assert(!wide.refs && !view.device);
		}
		else
			upload_picture();
		puts("PASS no wait on the borrowed fence after the renderer fails to reset or submit");
	}
	else if (getenv("TEST_SLOW") || getenv("TEST_HANG"))
	{
		assert(draw(0) == 1 && view.borrowed);
		if (getenv("TEST_HANG"))
			direct_hang(1);
		else
			late_fence = (VkFence)direct_other_work();
		port_window(NULL);
		assert(wide.refs == 1 && view.borrowed);
		direct_hang(0);
		late_fence = VK_NULL_HANDLE;
		assert(!vkDeviceWaitIdle(view.device));
		port_window(NULL);
		assert(!wide.refs && !view.device);
		puts("PASS the window stays while the driver is late with other work of the renderer or hangs");
	}
	else if (getenv("TEST_DETACH"))
	{
		assert(draw(0) == 1 && view.borrowed);
		direct_busy(detach);
		assert(wide.refs == 1);
		direct_end();
		assert(!wide.refs && !view.device);
		puts("PASS end releases a pending removal without another picture");
		return 0;
	}
	else if (getenv("TEST_TEMPORARY"))
	{
		renderer_gpu = direct_gpu();
		assert(draw(1) == 1 && !view.borrowed && wide.hints == 2);
		queue_error = VK_SUCCESS;
		assert(draw(0) == 1 && view.borrowed);
		puts("PASS a temporary queue error allows direct drawing on the same window");
	}
	else if (getenv("TEST_SETUP"))
		check_retry();
	else if (!getenv("TEST_ORDINARY") && !getenv("TEST_REFUSE"))
		check_pictures(&wide, &turned);
	direct_end();
	port_window(NULL);
	assert(!wide.refs && !turned.refs && !view.device);
	puts("PASS end");
	return 0;
}
