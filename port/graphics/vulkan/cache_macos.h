#include "../graphics_settings.h"

/* MoltenVK stores Metal source and recompiles it serially when it
   opens the cache. Only an explicit request enables the cache file. */
static int port_vk_cache_wanted(void)
{
	char const *value = getenv("HALO2_PORT_DRIVER_CODE");
	return value && value[0] == '1' && !value[1];
}

/* With the MoltenVK cache enabled, workers first build each pipeline
   without it. They can compile in parallel and populate Metal's cache.
   The second build records the source for the file and can reuse Metal's
   compiled code while holding the MoltenVK lock.
   HALO2_PORT_MAC_WARM=0 skips the first build. */
static __thread int port_vk_code_none;
static int port_vk_mac_warm(void)
{
	static int wanted = -1;
	return port_graphics_enabled(&wanted, "HALO2_PORT_MAC_WARM");
}

/* Defined in shapes_ahead.h. */
static VkPipeline port_vk_make_shape_pipeline(struct port_vk_shape_record const *record,
	VkShaderModuleCreateInfo const *info);

static void port_vk_warm_pipeline(struct port_vk_shape_record const *record, VkShaderModuleCreateInfo const *info)
{
	/* Warm Metal's cache with a separate module before compiling with
	   the shared Vulkan cache locked. */
	if (port_vk_code && port_vk_mac_warm())
	{
		VkPipeline warm;
		port_vk_code_none = 1;
		warm = port_vk_make_shape_pipeline(record, info);
		if (warm)
			__atomic_load_n(&vkDestroyPipeline, __ATOMIC_ACQUIRE)(port_vk_device, warm, NULL);
		port_vk_code_none = 0;
	}
}
