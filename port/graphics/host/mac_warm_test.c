/* Two shader workers read the Mac setting for the first time.
   Add -fsanitize=thread to check the order of their accesses.
   clang -std=gnu99 -O1 -g -pthread port/graphics/host/mac_warm_test.c \
       -o build/mac_warm_test && build/mac_warm_test */
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "../vulkan_api.h"

struct port_vk_shape_record;
static VkDevice port_vk_device;
static VkPipelineCache port_vk_code;
static void destroy_pipeline(VkDevice device, VkPipeline pipeline, void const *allocator) {}
static __typeof__(&destroy_pipeline) vkDestroyPipeline = destroy_pipeline;
#include "../vulkan/cache_macos.h"

#define TEST_NAME "Mac warm-up"
#include "host_test.h"

static __thread int warmed;
static VkPipeline port_vk_make_shape_pipeline(struct port_vk_shape_record const *record,
	VkShaderModuleCreateInfo const *info)
{
	warmed += port_vk_code_none;
	return VK_NULL_HANDLE;
}

static void *warm(void *result)
{
	port_vk_warm_pipeline(NULL, NULL);
	*(int *)result = warmed;
	return NULL;
}

int main(void)
{
	pthread_t worker;
	int first, second;
	char const *value = getenv("HALO2_PORT_MAC_WARM");
	port_vk_code = port_vk_cache_wanted();
	int const expected = port_vk_code && (!value || strcmp(value, "0"));
	if (pthread_create(&worker, NULL, warm, &first))
		return 1;
	warm(&second);
	pthread_join(worker, NULL);
	test_check("both workers warm an enabled cache unless disabled", first == expected && second == expected);
	return test_done();
}
