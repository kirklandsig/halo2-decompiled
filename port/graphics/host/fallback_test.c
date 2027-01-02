/* The game reads a completed visibility test and waits for a blank while
   the second drawing thread loses the card and queues a software clear.
   second_tests.py supplies the Vulkan result and the expected number of
   workers left active after the wait. No driver is needed. */
#include "../graphics_threads.c"
#include "../graphics_vulkan.c"
#include "../graphics_calls_internal.h"

#define TEST_NAME "fallback"
#include "host_test.h"

PORT_GFX_CALL(Direct3D_CreateDevice);
PORT_CALL_NAMED(D3DDevice_Clear, "_D3DDevice_Clear@24");
PORT_CALL_NAMED(D3DDevice_EndVisibilityTest, "_D3DDevice_EndVisibilityTest@4");
PORT_CALL_NAMED(D3DDevice_GetVisibilityTestResult, "_D3DDevice_GetVisibilityTestResult@12");
PORT_CALL_NAMED(D3DDevice_Release, "_D3DDevice_Release@0");

static cpu_set_t cores;

static void lose_card(void const *result)
{
	port_worker_cores = &cores;
	pthread_mutex_lock(&port_vulkan_lock);
	port_vk_broke(*(VkResult const *)result, "test loss");
	pthread_mutex_unlock(&port_vulkan_lock);
}

static void complete_query(void)
{
	port_visibility_clear(1);
	port_visibility_enable(1);
	unsigned long const serial = port_visibility_serial();
	port_visibility_query_made(serial);
	port_game_D3DDevice_EndVisibilityTest(6);
	port_visibility_query_read(serial, 37);
}

static unsigned active_workers(void)
{
	return port_pipe_active < port_pipe_threads ? port_pipe_active : port_pipe_threads;
}

int main(int argc, char **argv)
{
	D3DPRESENT_PARAMETERS parameters = { .BackBufferWidth = 64, .BackBufferHeight = 64 };
	PORT_ADDRESS(struct D3DDevice *) device;
	DWORD const color = 0xff123456;
	UINT pixels = 0;
	ULONGLONG timestamp = 1;
	if (argc != 3)
		return 1;
	unsigned const after = (unsigned)atoi(argv[2]);
	CPU_SET(0, &cores);
	CPU_SET(1, &cores);
	port_worker_cores = &cores;
	port_Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, 0, &parameters, &device);
	if (!device)
		return 1;
	port_raster_wait(PORT_STEP_CLEAR);
	port_vulkan_state = 1;
	complete_query();
	/* Open the queue without touching a driver. The next clear has to draw in memory. */
	port_game_D3DDevice_Clear(0, NULL, 0, 0, 1, 0);
	if (!port_calls_open)
		return 1;
	*(VkResult *)port_second_call(lose_card, sizeof(VkResult)) = atoi(argv[1]);
	port_game_D3DDevice_Clear(0, NULL, 0xf0, color, 1, 0);
	test_check("the game gets the earlier pixel count without draining the queue",
		port_game_D3DDevice_GetVisibilityTestResult(6, &pixels, &timestamp) == S_OK && pixels == 37 && !timestamp && port_calls_away);
	/* Let the first clear enter the software queue during the wait.
	   A blank does not synchronize the game with the drawing thread. */
	port_raster_device_sleeps(1);
	for (int i = 0; i < 1000 && !__atomic_load_n(&port_raster_queued_count, __ATOMIC_RELAXED); i++)
		usleep(1000);
	port_raster_device_sleeps(0);
	port_calls_finish();
	test_check("the first wait leaves the expected workers active", port_pipe_threads == 2 && active_workers() == after);
	port_raster_wait(PORT_STEP_CLEAR);
	test_check("the queued clear reaches the last pixel after the loss",
		!port_vulkan_on() && ((DWORD *)port_graphics.back_buffer->memory)[64 * 64 - 1] == color);
	port_raster_device_sleeps(1);
	test_check("both workers can draw during a blank wait", active_workers() == 2);
	port_raster_device_sleeps(0);
	test_check(after == 1 ? "only the spare parks after the wait" : "both workers stay active after the wait",
		active_workers() == after && port_pipe_follow_least == after && port_pipe_follow_most == 2);
	port_game_D3DDevice_Release();
	return test_done();
}
