/* The app's picture accounting and driver cache, with a stand-in driver. */
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../graphics/graphics.h"
#include "../../graphics/vulkan_api.h"
#define PORT_APP_PAUSE_MS 300
#define __ANDROID__ 1
#define PORT_APP 1
#define PORT_ANDROID_APP 1
#include "pictures.h"

struct port_core_report port_core_report;
static int reports, resumes;
void port_cores_resumed(void) { resumes++; }

static int report(const struct port_frame *frame)
{
	assert(frame->cores == &port_core_report);
	reports++;
	return 1;
}

static struct port_session host = {.lock = PTHREAD_MUTEX_INITIALIZER, .input = PTHREAD_MUTEX_INITIALIZER, .show = report};
struct port_session *session = &host;
struct port_graphics_state port_graphics;
volatile int port_map_state;
volatile uint32_t port_map_request;
static int menus;
int port_level_menus(void) { return menus; }

static void pictures(void)
{
	struct port_pictures *p = &host.progress.pictures;
	unsigned black = 0xff000000, lit = black + 1;
	/* Of the five nanoseconds in the vertex stage, two go to a level
	   read, two to other work and one to time off the processor. */
	struct port_slow_frame times = {.frame_ns = 8, .worked_ns = 4, .held = 2,
		.ns = {[PORT_TIME_VERTEX] = 5, [PORT_TIME_FILE] = 3},
		.waits = {.ns = {[PORT_WORK_LEVEL] = 2}, .own_ns = 2}};
	port_android_begin_picture();
	port_android_program_made();
	port_android_shown(1, &lit, 1, 1, sizeof(lit));
	assert(!p->first_ns && !p->waiting_since);
	port_map_state = map_caches_active;
	menus = 1;
	host.film = 1;
	port_android_begin_picture();
	assert(!p->waiting_since);

	/* Frame 2 predates the wait and frame 3 is black. Only frame 4 ends the wait. */
	host.film = 0;
	port_graphics.swaps = 2;
	port_android_begin_picture();
	port_android_shown(2, &lit, 1, 1, sizeof(lit));
	port_android_shown(3, &black, 1, 1, sizeof(black));
	assert(p->waiting_since && !p->first_ns && port_android_waiting_for_picture());
	assert(!port_android_direct_picture());
	port_android_program_made();
	port_android_shown(4, &lit, 1, 1, sizeof(lit));
	measure_picture(&times);
	assert(!port_android_waiting_for_picture());
	assert(port_android_direct_picture());
	host.film = 1;
	assert(!port_android_direct_picture());
	host.film = 0;
	uint64_t first = p->first_ns;
	assert(first && !p->waiting_since && p->menus.count == 1 && p->menus.ns == 8);
	port_android_begin_picture();
	assert(!p->waiting_since);

	/* A pending map request makes this a loading frame even with the menu active. */
	port_map_request = 1;
	port_android_begin_picture();
	measure_picture(&times);
	assert(!p->waiting_since && p->menus.count == 1);
	assert(!port_android_direct_picture());
	port_map_request = 0;
	menus = 0;
	port_android_begin_picture();
	assert(p->waiting_since);
	port_android_program_made();
	port_android_shown(5, &lit, 1, 1, sizeof(lit));
	host.paused_duration = 100;
	times.frame_ns = 9;
	measure_picture(&times);
	assert(!p->waiting_since && p->first_ns == first && p->programs == 2);
	assert(reports == 3 && resumes == 1);
	assert(p->levels.count == 1 && p->levels.ns == 9 && p->vertex == 15 && p->show == 9);
	assert(p->files[PORT_WORK_LEVEL] == 6 && !p->files[PORT_WORK_NONE] && p->still == 3 && p->held == 6);
	puts("PASS loading, film, delayed and black pictures, menu and level times, waits, first picture and programs");
}

static VkDevice port_vk_device;
static VkPhysicalDevice port_vk_physical;
static int port_vk_lost, port_vk_hung;
/* The simulated cache has a driver header followed by four words of code.
   The test adds one word before each save. */
static const struct
{
	uint32_t header_bytes, version, vendor, device;
	uint32_t identifier[4];
	uint32_t code[4];
} cache_data = {
	.header_bytes = PORT_CODE_DRIVER_HEAD, .version = 1, .vendor = 7, .device = 9,
	.identifier = {0}, .code = {42, 43, 44, 45}
};
static size_t cache_bytes, expected_initial_bytes;

int port_root_folder(char *folder, size_t size)
{
	return getcwd(folder, size) ? 0 : -1;
}

static void vkGetPhysicalDeviceProperties(VkPhysicalDevice gpu, port_vk_physical_device_properties *p)
{
	p->vendorID = cache_data.vendor;
	p->deviceID = cache_data.device;
}

static VkResult vkCreatePipelineCache(VkDevice device, const VkPipelineCacheCreateInfo *info, void *alloc,
	VkPipelineCache *out)
{
	assert(info->initialDataSize == expected_initial_bytes);
	assert(!expected_initial_bytes || !memcmp(info->pInitialData, &cache_data, expected_initial_bytes));
	*out = 1;
	return VK_SUCCESS;
}

static void vkDestroyPipelineCache(VkDevice device, VkPipelineCache cache, void *alloc) {}

/* driver_stuck is 1 while the stand-in driver does not answer. driver_answers is what the app's screen was told last:
   0 that the driver does not answer, 1 that it has answered, -1 nothing yet. */
static atomic_int driver_stuck, driver_answers = -1, size_queries;
void port_android_driver_answers(int answers) { driver_answers = answers; }

static VkResult vkGetPipelineCacheData(VkDevice device, VkPipelineCache cache, size_t *size, void *data)
{
	size_queries += !data;
	while (driver_stuck)
		usleep(1000);
	if (data)
	{
		assert(*size >= cache_bytes);
		memcpy(data, &cache_data, cache_bytes);
	}
	*size = cache_bytes;
	return VK_SUCCESS;
}

#include "../../graphics/vulkan/driver_code.h"

/* Check that the saved driver cache contains every byte the driver supplied. */
static void check_saved_cache(void)
{
	size_t size;
	void *saved = port_code_read(&port_vk_code_card, &size);
	assert(saved && size == cache_bytes && !memcmp(saved, &cache_data, size));
	free(saved);
}

/* Check that a pause can finish while the driver still fails to answer.
   The first pause waits at least PORT_APP_PAUSE_MS. A second pause skips the wait for the driver. */
static void stuck_driver(void)
{
	const uint64_t pause_ns = PORT_APP_PAUSE_MS * 1000000ull;
	uint64_t start = port_monotonic_ns();
	driver_stuck = 1;
	cache_bytes += sizeof(cache_data.code[0]);
	port_vk_code_more();
	port_android_keep_programs();
	uint64_t waited = port_monotonic_ns() - start;
	assert(driver_answers == 0 && waited >= pause_ns);
	start = port_monotonic_ns();
	port_android_keep_programs();
	assert(port_monotonic_ns() - start < pause_ns);
	driver_stuck = 0;
	while (driver_answers != 1)
		usleep(1000);

	/* The pending save finishes when the driver answers.
	   Check that the complete cache is still available at the next pause. */
	port_android_keep_programs();
	check_saved_cache();
	puts("PASS a pause goes on without a driver that does not answer, and the screen is told of both");
}

static void *first_pipeline(void *unused)
{
	port_vk_code_more();
	return NULL;
}

/* A worker asks for the cache's size before there is a writer. A pause must not wait for that answer. */
static void stuck_size_query(void)
{
	pthread_t worker;
	driver_stuck = 1;
	assert(!pthread_create(&worker, NULL, first_pipeline, NULL));
	while (!size_queries)
		usleep(1000);
	alarm(10);   /* a pause that waits would never end */
	port_android_keep_programs();
	alarm(0);
	assert(driver_stuck && !port_vk_code_runs);
	driver_stuck = 0;
	pthread_join(worker, NULL);
	puts("PASS a pause goes on while a worker waits for the size of the driver's cache");
}

int main(int argc, char **argv)
{
	assert(argc == 2 && chdir(argv[1]) == 0);
	pictures();
	port_vk_code_open();

	/* The first save must happen without a pause or a device close.
	   counts[1] gives the last size in bytes and counts[2] the number of saves. */
	cache_bytes = cache_data.header_bytes + sizeof(cache_data.code[0]);
	stuck_size_query();
	unsigned long counts[3];
	enum { poll_interval_us = 10000, first_save_limit_us = 5 * 1000000 };
	for (int i = 0; i < first_save_limit_us / poll_interval_us; i++)
	{
		port_vulkan_code_counts(counts);
		if (counts[2])
			break;
		usleep(poll_interval_us);
	}
	assert(counts[2] && counts[1] == cache_bytes);
	cache_bytes += sizeof(cache_data.code[0]);
	port_vk_code_more();
	port_android_keep_programs();
	/* This file must already be usable, without a device close. */
	check_saved_cache();
	stuck_driver();

	/* Closing saves the last word. The next open must receive the whole cache. */
	cache_bytes = sizeof(cache_data);
	port_vk_code_more();
	port_vk_code_close();
	expected_initial_bytes = cache_bytes;
	port_vk_code_open();
	port_vk_code_close();
	puts("PASS early driver save, pause before close, exit and reuse on the next start");
	return 0;
}
