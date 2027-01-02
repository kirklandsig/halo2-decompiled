/* Run under ThreadSanitizer by second_tests.py. Two workers start building
   shaders together. A band can also be a whole ring behind when it checks
   again whether the draw it left waiting has been unblocked. */
#include "../graphics_bands.c"
#include "../vulkan_api.h"

#define TEST_NAME "workers"
#include "host_test.h"

struct port_vk_shape_record;
static VkPipelineCache port_vk_code = 1;
static VkDevice port_vk_device;
static void destroy_pipeline(VkDevice device, VkPipeline pipeline, void const *allocator) {}
static __typeof__(&destroy_pipeline) vkDestroyPipeline = destroy_pipeline;
#include "../vulkan/cache_macos.h"

static unsigned warm;
static VkPipeline port_vk_make_shape_pipeline(struct port_vk_shape_record const *record,
	VkShaderModuleCreateInfo const *info)
{
	if (port_vk_code_none)
		__atomic_add_fetch(&warm, 1, __ATOMIC_RELAXED);
	return 1;
}

static void *next_draw(void *unused)
{
	port_vk_warm_pipeline(NULL, NULL);
	port_pipe_prepare(port_pipe_flight);
	return NULL;
}

static void test_corner_lists(void)
{
	struct port_pipe_draw *d = &port_pipe_draws[0];
	size_t const share = PORT_QUEUED_KEPT / port_pipe_flight;
	unsigned const large = 65536;
	test_check("a large draw can still use a corner list", port_pipe_list_of(d, large) &&
		d->room >= port_raster_list_bytes(large));
	port_pipe_count_done(d);
	test_check("a retired draw leaves at most its share of the corner lists", d->room <= share);
	struct port_raster_corners *small = port_pipe_list_of(d, 1);
	port_pipe_count_done(d);
	test_check("the next small draw keeps its list", small && port_pipe_list_of(d, 1) == small);
	port_pipe_list_of(&port_pipe_draws[port_pipe_flight - 1], 1);
	port_raster_lists_empty(NULL);
	test_check("emptying the triangle buffers releases the first and last corner lists",
		!d->memory && !d->room && !port_pipe_draws[port_pipe_flight - 1].memory && !port_pipe_draws[port_pipe_flight - 1].room);
}

int main(void)
{
	pthread_t thread;
	struct port_pipe_draw *d = &port_pipe_draws[0];
	setenv("HALO2_PORT_MAC_WARM", "1", 1);
	if (pthread_create(&thread, NULL, next_draw, NULL))
		return 1;
	port_vk_warm_pipeline(NULL, NULL);
	/* The second read in port_pipe_next, after giving up the band. */
	int blocked = __atomic_load_n(&d->blocked, __ATOMIC_SEQ_CST);
	pthread_join(thread, NULL);
	test_check("both workers warm their pipelines without the shared cache", warm == 2);
	test_check("the band can recheck a slot during reuse", !blocked && d->prepared == port_pipe_flight + 1);
	test_corner_lists();
	return test_done();
}
