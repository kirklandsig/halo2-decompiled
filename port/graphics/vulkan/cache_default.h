/* The driver compiles each pipeline once, using the Vulkan cache
   unless the player turned it off. */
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
