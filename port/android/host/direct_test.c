/* Test direct presentation from the renderer's Vulkan device to the
   Android window without copying the picture through the processor.
   Start at main in surface_direct_test.c, the window half of this test.
   direct_test.py lists the TEST_ settings for both halves. */
#define _GNU_SOURCE
#define PORT_ANDROID_APP 1
#include "app_calls.h"
#include <assert.h>
void port_android_program_made(void) {}
int port_android_preparing(void) { return 0; }
void port_android_shown(unsigned long frame, const void *pixels, unsigned width, unsigned height, unsigned pitch) {}
#include "../../graphics/graphics_vulkan.c"
#include "../../graphics/graphics_present.c"

int port_android_direct_picture(void) { return 1; }
int port_android_waiting_for_picture(void) { return 0; }

static __typeof__(vkCreateInstance) create;
static __typeof__(vkCreateDevice) open_device;
static __typeof__(vkQueueSubmit) submit;
static __typeof__(vkResetFences) reset;
static VkFence refuse_fence;
static __typeof__(vkEndCommandBuffer) end;
static pthread_t game;
static struct port_target target;
static struct port_resource back;
void direct_capture(VkCommandBuffer commands);
void direct_signals(uint64_t acquired, uint64_t ready);

/* Replace vkCreateInstance and swap the requested Android surface extension
   for a headless one. TEST_ORDINARY must request no extensions. */
static VkResult headless(const VkInstanceCreateInfo *info, const void *allocator, VkInstance *instance)
{
	if (getenv("TEST_ORDINARY"))
	{
		assert(!info->enabledExtensionCount);
		return create(info, allocator, instance);
	}
	assert(info->enabledExtensionCount == 2);
	assert(!strcmp(info->ppEnabledExtensionNames[1], "VK_KHR_android_surface"));
	const char *extensions[] = {"VK_KHR_surface", "VK_EXT_headless_surface"};
	VkInstanceCreateInfo copy = *info;
	copy.ppEnabledExtensionNames = extensions;
	return create(&copy, allocator, instance);
}

/* Replace vkCreateDevice and check when the renderer requests a swapchain.
   With TEST_REFUSE, reject the first such request and expect a retry without it. */
static VkResult check_device(VkPhysicalDevice gpu, const VkDeviceCreateInfo *info, const void *allocator,
	VkDevice *device)
{
	static int refused;
	int swapchain = 0;
	for (unsigned i = 0; i < info->enabledExtensionCount; i++)
		swapchain |= !strcmp(info->ppEnabledExtensionNames[i], "VK_KHR_swapchain");
	assert(swapchain == (!getenv("TEST_ORDINARY") && !getenv("TEST_QUEUE") && !refused));
	if (swapchain && getenv("TEST_REFUSE"))
	{
		refused = 1;
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	return open_device(gpu, info, allocator, device);
}

static VkResult no_framebuffer(VkDevice device, const VkFramebufferCreateInfo *info, const void *allocator,
	VkFramebuffer *out)
{
	*out = 1; /* A failed create can overwrite its output. */
	return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

static VkResult finish_frame(VkCommandBuffer commands)
{
	if (commands == port_vk_commands)
		direct_capture(commands);
	return end(commands);
}

/* Replace vkQueueSubmit and reject work tied to refuse_fence. For direct
   pictures, check the game thread, queue, fence and transfer stage, then
   pass the two semaphores to the window test. */
static VkResult check_submit(VkQueue queue, uint32_t count, const VkSubmitInfo *info, VkFence fence)
{
	if (refuse_fence && fence == refuse_fence)
	{
		assert(count && !info->waitSemaphoreCount);
		assert(vkGetFenceStatus(port_vk_device, fence) != VK_SUCCESS);
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	if (count && info->waitSemaphoreCount)
	{
		assert(pthread_equal(pthread_self(), game));
		assert(queue == port_vk_queue && fence == port_vk_fences[port_vk_current]);
		assert(count == 1 && info->waitSemaphoreCount == 1 && info->signalSemaphoreCount == 1);
		assert(*info->pWaitDstStageMask == VK_PIPELINE_STAGE_TRANSFER_BIT);
		direct_signals(*info->pWaitSemaphores, *info->pSignalSemaphores);
	}
	return submit(queue, count, info, fence);
}

static VkResult check_reset(VkDevice device, uint32_t count, const VkFence *fences)
{
	if (refuse_fence && *fences == refuse_fence && getenv("TEST_RESET"))
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	return reset(device, count, fences);
}

/* Give work without a picture for the window. Return its fence. */
uint64_t direct_other_work(void)
{
	uint64_t fence = port_vk_fences[port_vk_current];
	assert(port_vk_begin() && port_vulkan_give());
	return fence;
}

void direct_hang(int hangs)
{
	port_vk_hung = hangs;
}

/* Fail the next submission, or its fence reset with TEST_RESET.
   Return the fence the window must avoid waiting on. */
uint64_t direct_fail_submission(void)
{
	refuse_fence = port_vk_fences[port_vk_current];
	assert(port_vk_begin());
	assert(!port_vulkan_give() && port_vk_lost && port_vk_device);
	return refuse_fence;
}

VkPhysicalDevice direct_gpu(void) { return port_vk_physical; }

void direct_check_disabled(void)
{
	assert(port_vulkan_direct(&target, NULL) == 0);
	assert(!port_vk_recording);
}

/* Open the renderer with the driver stand-ins above and fill its back buffer with pixels. */
void direct_start(unsigned width, unsigned height, unsigned const *pixels)
{
	game = pthread_self();
	/* Keep the window on the native loader. The stand-in checks the
	   renderer's objects, fences and command buffers. */
	const char *watch = getenv("TEST_WATCH");
	if (watch)
	{
		port_vulkan_library = dlopen(watch, RTLD_NOW | RTLD_LOCAL);
		assert(port_vulkan_library);
	}
	assert(port_vulkan_load());
	create = vkCreateInstance;
	open_device = vkCreateDevice;
	vkCreateDevice = check_device;
	submit = vkQueueSubmit;
	reset = vkResetFences;
	vkResetFences = check_reset;
	end = vkEndCommandBuffer;
	vkCreateInstance = headless;
	vkQueueSubmit = check_submit;
	vkEndCommandBuffer = finish_frame;
	assert(port_vulkan_on());
	assert(port_vk_can_present == (!getenv("TEST_ORDINARY") && !getenv("TEST_REFUSE") && !getenv("TEST_QUEUE")));
	unsigned bytes = width * height * 4;
	unsigned char *memory = port_video_alloc(bytes, PORT_VIDEO_PAGE);
	assert(memory);
	memcpy(memory, pixels, bytes);
	target = (struct port_target){port_video_physical(memory), memory, width, height, width * 4,
		PORT_VK_LINEAR_ARGB8888};
	port_graphics.exists = 1;
	port_graphics.back_buffer = &back;
	back.header.container.Data = target.physical;
	assert(port_linear_layout(target.format, width, height, &back.header.container.Format,
		&back.header.container.Size) == width * 4);
	/* Upload the test pattern, then leave a pending clear on its first pixel. */
	assert(port_vulkan_clear(&target, 0, 0, 1, 1, *pixels));
	if (getenv("TEST_SETUP"))
		vkCreateFramebuffer = no_framebuffer;
	if (port_second_mode())
		assert(port_second_ready());
}

static void deliver(void const *unused)
{
	assert(!!port_second_here() == !!port_second_mode());
	port_target_present_drawn();
	port_graphics.swaps++;
}

/* Present the back buffer using the three brightness tables, or none if
   blue is NULL. Return 1 for a direct picture, an upload or a skipped
   frame, and -1 if device loss has held back a frame. */
int direct_picture(const unsigned char *blue, const unsigned char *green, const unsigned char *red)
{
	port_graphics.gamma_set = blue != NULL;
	if (blue)
	{
		memcpy(port_graphics.gamma.blue, blue, 256);
		memcpy(port_graphics.gamma.green, green, 256);
		memcpy(port_graphics.gamma.red, red, 256);
	}
	if (port_second_mode())
	{
		assert(port_second_call(deliver, 0));
		port_second_go();
		port_second_wait();
	}
	else
		deliver(NULL);
	for (int i = 0; i < PORT_VULKAN_WINDOW_COPIES; i++)
		assert(!port_vk_window_copies[i].buffer);
	if (port_frames_kept_back())
		return -1;
	assert(port_window_taken == port_graphics.swaps);
	return 1;
}

/* Run detach on another thread while this one holds the renderer's lock.
   The app must be able to return from detach without waiting for that lock. */
void direct_busy(void *(*detach)(void *))
{
	pthread_t app;
	pthread_mutex_lock(&port_vulkan_lock);
	assert(!pthread_create(&app, NULL, detach, NULL));
	assert(!pthread_join(app, NULL));
	pthread_mutex_unlock(&port_vulkan_lock);
}

void direct_end(void)
{
	port_second_end();
	port_vulkan_end();
	assert(!port_vk_device && !port_vk_instance);
	port_video_free(target.bits);
}
