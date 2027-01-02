/* Compare direct pictures with uploads to the same headless Android
   window. Start at main for the window changes and driver failures
   that direct_test.py simulates. This window half shares the headless
   surface and readback helpers with the upload test in surface_test.c.
   direct_test.c supplies the renderer. */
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

static void *change_window(void *window)
{
	port_window(window);
	return NULL;
}

static int capturing;

static void take_capture(unsigned *out)
{
	assert(!vkDeviceWaitIdle(view.device));
	memcpy(out, map_capture(), capture_bytes());
	end_capture();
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
	assert(step == AFTER_ACQUIRE && semaphore == (uint64_t)acquired_signal);
	ready_signal = (VkSemaphore)ready;
	clock_ns += SUBMIT_NS;
	step = AFTER_SUBMIT;
}

enum { width = 320, height = 240 };
static unsigned pattern[width * height];
static unsigned char blue[256], green[256], red[256];

/* Present the pattern, applying the brightness curve if apply_gamma is set.
   Return 1 for a direct picture, upload or skip, and -1 after device loss. */
static int draw(int apply_gamma)
{
	step = AFTER_FENCE; /* The renderer handles the fence before handoff. */
	return direct_picture(apply_gamma ? blue : NULL, green, red);
}

static void upload_picture(void)
{
	struct port_window_picture picture;
	assert(port_android_window_show((const unsigned char *)pattern, width, height, width * 4, &picture, NULL));
	assert(view.chain && !view.borrowed);
}

static ANativeWindow *replacement;
static pthread_t app;

static void interrupt_close(void)
{
	during_idle = NULL;
	assert(!pthread_create(&app, NULL, change_window, replacement));
	while (!port_surface_replaced())
		sched_yield();
}

static int no_upload(const struct port_frame *frame)
{
	assert(!frame->pixels);
	return port_android_show(frame);
}

/* The first direct picture closes the upload device. Android can remove
   or replace the window before that device finishes. */
static void check_interrupted_close(ANativeWindow *wide, ANativeWindow *turned)
{
	ANativeWindow *changes[] = {NULL, turned};
	for (unsigned i = 0; i < sizeof changes / sizeof *changes; i++)
	{
		port_window(wide);
		upload_picture();
		replacement = changes[i];
		during_idle = interrupt_close;
		host.show = no_upload;
		assert(draw(1) == 1 && !during_idle && step == AFTER_FENCE);
		assert(!pthread_join(app, NULL));
		assert(!wide->refs && !wide->surfaces && !view.device);
		if (replacement)
			assert(draw(0) == 1 && step == AFTER_PRESENT && view.borrowed);
		host.show = port_android_show;
	}
	puts("PASS removal or rotation while closing the upload device skips the direct frame without a retry");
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
	assert(draw(1) == 1 && step == AFTER_PRESENT && view.chain && !view.borrowed && window->hints == ++hints);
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

/* Check that a failed direct picture arrives as an upload of the same
   frame with the brightness curve applied. */
static void check_retry(void)
{
	assert(draw(1) == 1 && step == AFTER_PRESENT && view.chain && !view.borrowed);
	const unsigned *pixels = view.slots[0].upload.pixels;
	for (unsigned i = 0; i < width * height; i++)
	{
		unsigned p = pattern[i];
		assert(pixels[i] == (0xff000000u | blue[p & 255] | green[(p >> 8) & 255] << 8 |
			red[(p >> 16) & 255] << 16));
	}
}

/* A failure still sends this picture back for upload. While the driver
   is late the screen must turn that upload away too. */
static int retries;
static int check_failed_picture(const struct port_frame *frame)
{
	assert(!port_android_show(frame));
	if (frame->pixels)
		retries++;
	else
		assert(!((const struct port_device_frame *)frame)->job->skipped);
	return 0;
}

static void fail_picture(void)
{
	retries = 0;
	host.show = check_failed_picture;
	assert(draw(1) == 1 && retries == 1);
	host.show = port_android_show;
}

static void check_late_picture(ANativeWindow *window, int at_present)
{
	int hints = window->hints;
	VkSwapchainKHR chain = view.chain;
	assert(chain && view.borrowed);
	if (at_present)
	{
		keep_presented_frame = 1;
		present_error = VK_ERROR_OUT_OF_DATE_KHR;
	}
	else
	{
		late_fence = (VkFence)direct_other_work();
		acquire_error = VK_ERROR_SURFACE_LOST_KHR;
	}
	fail_picture();
	assert(step == (at_present ? AFTER_PRESENT : AFTER_ACQUIRE));
	acquire_error = VK_SUCCESS;
	assert(draw(0) == 1 && step == AFTER_FENCE);
	assert(view.chain == chain && window->refs == 1 && window->surfaces == 1);
	/* Even a skipped picture submits the game's work. Finish it before
	   the screen polls the fences with a zero timeout. */
	assert(!vkDeviceWaitIdle(view.device));
	late_fence = VK_NULL_HANDLE;
	keeps_frames = keep_presented_frame = 0;
	assert(draw(0) == 1 && step == AFTER_PRESENT && view.borrowed && window->hints == hints + 1);
}

static void check_late_attachment(ANativeWindow *window)
{
	port_window(window);
	assert(!view.device);
	late_fence = (VkFence)direct_other_work();
	queue_error = VK_ERROR_SURFACE_LOST_KHR;
	fail_picture();
	assert(view.borrowed && !view.chain && window->surfaces == 1);
	queue_error = VK_SUCCESS;
	assert(!vkDeviceWaitIdle(view.device));
	late_fence = VK_NULL_HANDLE;
	/* Even a partial attachment needs the renderer lock to close. */
	direct_busy(change_window);
	assert(window->refs == 1 && window->surfaces == 1);
	assert(draw(0) == 1 && !window->refs && !window->surfaces);
	port_window(window);
	assert(draw(0) == 1 && view.borrowed && step == AFTER_PRESENT);
	puts("PASS a failed attachment waits for the renderer's other work before closing");
}

static void compare_window(ANativeWindow *window)
{
	unsigned bytes = FRAME_PIXEL_BYTES * window->width * window->height;
	unsigned *expected = malloc(bytes), *actual = malloc(bytes);
	struct port_window_picture picture;
	struct port_curve curve = {blue, green, red};
	assert(expected && actual);
	port_window(window);
	for (int wide = 0; wide <= 1; wide++)
		for (int stretch = 0; stretch <= 1; stretch++)
			for (int filter = PORT_WINDOW_NEAREST; filter <= PORT_WINDOW_SHARP; filter++)
				for (int apply_gamma = 0; apply_gamma <= 1; apply_gamma++)
				{
					port_window_view.wide = wide;
					port_window_view.stretched = stretch;
					port_window_view.filter = filter;
					for (int i = 0; i < 2; i++)
					{
						if (i)
							begin_capture();
						assert(port_android_window_show((const unsigned char *)pattern,
							width, height, width * 4, &picture, apply_gamma ? &curve : NULL));
					}
					take_capture(expected);
					capturing = 1;
					assert(draw(apply_gamma) == 1 && step == AFTER_PRESENT);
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
	check_interrupted_close(wide, turned);
	compare_window(wide);
	preferred = VK_FORMAT_R8G8B8A8_UNORM;
	compare_window(turned);
	assert(!wide->refs && turned->refs == 1);
	/* A direct picture adds no upload fence wait. The test clock advances
	   3 ns on acquire, 5 ns on submission and 7 ns on presentation. */
	struct port_surface_times before = port_surface_times();
	enum { pictures = 12 };
	for (int i = 0; i < pictures; i++)
		assert(draw(i & 1) == 1 && step == AFTER_PRESENT);
	struct port_surface_times after = port_surface_times();
	assert(before.fence == after.fence && after.acquire - before.acquire == pictures * ACQUIRE_NS &&
		after.submit - before.submit == pictures * SUBMIT_NS &&
		after.present - before.present == pictures * PRESENT_NS);
	acquire_error = VK_TIMEOUT;
	assert(draw(0) == 1 && step == AFTER_ACQUIRE && view.borrowed);
	acquire_error = VK_SUCCESS;
	port_android_screen_driver(0);
	port_window(NULL);
	assert(turned->refs == 1 && view.borrowed);
	port_android_screen_driver(1);
	direct_busy(change_window);
	assert(turned->refs == 1 && view.borrowed);
	assert(draw(1) == 1 && step == AFTER_FENCE);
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
	check_late_picture(wide, 0);
	check_late_picture(wide, 1);
	puts("PASS a failed acquire or present keeps the surface until the renderer finishes, then reopens it");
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
		upload_picture(); /* Stand in for a film before renderer selection. */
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
		direct_busy(change_window);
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
		check_late_attachment(&turned);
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
