/* Workers skip the warm-up build. They use the Vulkan cache
   if enabled and created successfully. */
enum { port_vk_code_none = 0 };

static int port_vk_cache_wanted(void)
{
	return port_code_wanted();
}

static void port_vk_warm_pipeline(struct port_vk_shape_record const *record, VkShaderModuleCreateInfo const *info)
{
	(void)record;
	(void)info;
}
