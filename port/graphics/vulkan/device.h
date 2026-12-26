/* port/graphics/vulkan/device.h: the chosen card opened: what the backend asks
   of its driver, what it does without where the driver has it not, and the
   command buffers, fences and render passes every frame needs.

   Vulkan 1.0 is enough, with nothing the specification does not promise every
   card. README.md, "What it asks of the card", lists what is used beyond that. */

#define PORT_VK_COLOUR_USES (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | \
	VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT)
#define PORT_VK_DEPTH_USES (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | \
	VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)

/* whether the card makes an image of this format and kind, all of these uses in
   one, this size and so many levels and layers. A driver asked for one it does
   not make need not refuse it */
static int port_vk_image_kind_fits(uint32_t format, uint32_t type, VkFlags flags, VkFlags usage, VkExtent3D const *size,
	uint32_t levels, uint32_t layers)
{
	VkImageFormatProperties most;
	if (!vkGetPhysicalDeviceImageFormatProperties)
		return 1;
	return vkGetPhysicalDeviceImageFormatProperties(port_vk_physical, format, type, VK_IMAGE_TILING_OPTIMAL, usage, flags,
		&most) == VK_SUCCESS && size->width <= most.maxExtent.width && size->height <= most.maxExtent.height &&
		size->depth <= most.maxExtent.depth && levels <= most.maxMipLevels && layers <= most.maxArrayLayers;
}

static int port_vk_image_fits(uint32_t format, VkFlags usage, VkExtent3D const *size, uint32_t levels, uint32_t layers)
{
	return port_vk_image_kind_fits(format, VK_IMAGE_TYPE_2D, 0, usage, size, levels, layers);
}

static int port_vk_hung;                 /* (commands.h) */

/* an image, where the card makes such a one; 1 when it did. A device that hangs
   is not asked: the wait for what was let go to make room may have shown it */
static int port_vk_image_make(VkImageCreateInfo const *info, VkImage *image)
{
	return !port_vk_hung && port_vk_image_kind_fits(info->format, info->imageType, info->flags, info->usage, &info->extent,
		info->mipLevels, info->arrayLayers) &&
		vkCreateImage(port_vk_device, info, NULL, image) == VK_SUCCESS;
}

/* Layers: libraries that the loader puts between the game and the card's
   driver, most of them another program's: an overlay, a recorder, a change of
   the picture. One that fails takes the game with it, at the first calls
   below, and the fault says nothing of where it came from. So the log names
   those the loader lists, before the first of these calls. The drivers' own
   and the interface's makers' are left out: they come with a PC, not by its
   owner's hand */
static void port_vk_layers_say(void)
{
	static char const *const makers[] = { "VK_LAYER_MESA_", "VK_LAYER_NV_", "VK_LAYER_AMD_", "VK_LAYER_INTEL_",
		"VK_LAYER_KHRONOS_" };
	static int said;
	VkResult (PORT_VKAPI *layers_of)(uint32_t *, VkLayerProperties *) =
		(VkResult (PORT_VKAPI *)(uint32_t *, VkLayerProperties *))dlsym(port_vulkan_library,
			"vkEnumerateInstanceLayerProperties");
	VkLayerProperties *layers;
	char names[1024];
	size_t used = 0, k;
	uint32_t count = 0, i;
	if (said++ || !layers_of || layers_of(&count, NULL) != VK_SUCCESS || !count)
		return;
	layers = calloc(count, sizeof(*layers));
	/* (a list that has grown meanwhile is cut short, which is no error) */
	if (!layers || layers_of(&count, layers) < 0)
		count = 0;
	for (i = 0; i < count; i++)
	{
		layers[i].layerName[sizeof(layers[i].layerName) - 1] = 0;
		for (k = 0; k < sizeof(makers) / sizeof(makers[0]); k++)
			if (!strncmp(layers[i].layerName, makers[k], strlen(makers[k])))
				break;
		if (k == sizeof(makers) / sizeof(makers[0]) && used < sizeof(names))
			used += (size_t)snprintf(names + used, sizeof(names) - used, "%s%s", used ? ", " : "", layers[i].layerName);
	}
	free(layers);
	if (used)
		fprintf(stderr, "graphics: other programs' layers for Vulkan on this PC: %s (one that is on works between the game "
			"and the graphics card: if the game ends at its start, turn it off first)\n", names);
}

/* the instance, of Vulkan 1.1 where the loader has it, for what a card is
   asked beyond 1.0 (port_vk_ordered_ask, port_vulkan_pick) */
static VkResult port_vk_instance_make(VkInstance *instance, int *version_11)
{
	VkResult (PORT_VKAPI *version_of)(uint32_t *) =
		(VkResult (PORT_VKAPI *)(uint32_t *))dlsym(port_vulkan_library, "vkEnumerateInstanceVersion");
	uint32_t version = 0;
	VkApplicationInfo application;
	VkInstanceCreateInfo info;
	*version_11 = version_of && version_of(&version) == VK_SUCCESS && version >= VK_API_VERSION_1_1;
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = *version_11 ? VK_API_VERSION_1_1 : VK_API_VERSION_1_0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	info.pApplicationInfo = &application;
	return vkCreateInstance(&info, NULL, instance);
}

/* Whether the card shades the lighter way (README.md, "The lighter way").
   HALO2_PORT_VULKAN_LIGHT: 1 so, 0 the exact way. Unset: so on a small chip of
   a phone, by three things the card says of itself. It has memory that lies in
   its tiles alone: a chip that draws tile by tile. Its shaders have no 64-bit
   integers, and they work on fewer than 64 pixels at once (or its driver is too
   old to say): a fast phone's chip may lack the first too, but works on more.
   The game was seen to wait 390 ms for a level's picture on such a small one,
   and 1 ms on a fast one */
static void port_vk_light_choose(void)
{
	char const *asked = getenv("HALO2_PORT_VULKAN_LIGHT");
	port_vk_physical_device_features has;
	VkPhysicalDeviceMemoryProperties memory;
	VkPhysicalDeviceSubgroupProperties subgroups;
	int const narrow = !port_vk_subgroups_of(&subgroups) || subgroups.subgroupSize < 64;
	int tiles = 0;
	uint32_t k;
	memset(&has, 0, sizeof(has));
	vkGetPhysicalDeviceFeatures(port_vk_physical, &has);
	vkGetPhysicalDeviceMemoryProperties(port_vk_physical, &memory);
	for (k = 0; k < memory.memoryTypeCount; k++)
		tiles |= (memory.memoryTypes[k].propertyFlags & VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT) != 0;
	port_vk_light = asked && (*asked == '0' || *asked == '1') && !asked[1] ? *asked == '1' :
		tiles && narrow && !has.words[PORT_VK_FEATURE_SHADER_INT64];
	port_vk_slants = port_vk_light && has.words[PORT_VK_FEATURE_SAMPLER_ANISOTROPY];
	port_vk_clamps = port_vk_light && has.words[PORT_VK_FEATURE_DEPTH_CLAMP];
	if (port_vk_light)
		port_graphics_note(asked ? "graphics: the lighter way of shading, as HALO2_PORT_VULKAN_LIGHT asks" :
			"graphics: the lighter way of shading, for a phone's small chip (HALO2_PORT_VULKAN_LIGHT=0: the exact one)");
}

/* The depth buffer's format: a 24-bit depth and an 8-bit stencil as the
   device's word has them, or else a floating-point depth (the word's depth as
   a fraction). Every card has one of the two; with neither the depth buffer
   stays in memory. HALO2_PORT_VULKAN_DEPTH_FLOAT=1: the second where the card
   has both, to draw as one without the first does. The lighter way takes the
   second first, as its depths need a float (port_vulkan_depth_over) */
static void port_vk_depth_choose(void)
{
	static uint32_t const formats[2] = { VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT };
	VkExtent3D const largest = { PORT_HOST_VIEWPORT_HALF, PORT_HOST_VIEWPORT_HALF, 1 };
	char const *asked = getenv("HALO2_PORT_VULKAN_DEPTH_FLOAT");
	int const first = (asked && !strcmp(asked, "1")) || port_vk_light;
	int k;
	port_vk_depth_format = 0;
	for (k = 0; !port_vk_depth_format && k < 2; k++)
		if (port_vk_image_fits(formats[k ^ first], PORT_VK_DEPTH_USES, &largest, 1, 1))
		{
			port_vk_depth_format = formats[k ^ first];
			port_vk_depth_float = (k ^ first) == 1;
		}
	port_shader_depth_float(port_vk_depth_float);
}

/* Whether the shaders may read the target in the order pixels are drawn: its
   colour (they then blend themselves, in the software path's steps) and its
   depth (they then test it early). It is an extension, under one of two names,
   and each of the two reads is a feature of its own. HALO2_PORT_VULKAN_HOST_BLEND
   leaves both off, HALO2_PORT_VULKAN_DEPTH_READ=0 the second. Returns the
   extension's name; NULL: neither, and the card's own unit blends */
static char const *port_vk_ordered_ask(VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT *reads)
{
	static char const *const names[2] = { "VK_EXT_rasterization_order_attachment_access",
		"VK_ARM_rasterization_order_attachment_access" };
	VkExtent3D const largest = { PORT_HOST_VIEWPORT_HALF, PORT_HOST_VIEWPORT_HALF, 1 };
	void (PORT_VKAPI *features_of)(VkPhysicalDevice, port_vk_physical_device_features2 *) =
		(void (PORT_VKAPI *)(VkPhysicalDevice, port_vk_physical_device_features2 *))dlsym(port_vulkan_library,
			"vkGetPhysicalDeviceFeatures2");
	static port_vk_physical_device_properties card;
	port_vk_physical_device_features2 features;
	char const *name = NULL, *depth = getenv("HALO2_PORT_VULKAN_DEPTH_READ");
	int k;
	port_vk_blend_reads = port_vk_depth_reads = 0;
	vkGetPhysicalDeviceProperties(port_vk_physical, &card);
	if (port_vk_light || !features_of || !port_vk_instance_11 || card.apiVersion < VK_API_VERSION_1_1 ||
		getenv("HALO2_PORT_VULKAN_HOST_BLEND"))
		return NULL;
	for (k = 0; k < 2 && !name; k++)
		if (port_vk_extension_named(port_vk_physical, names[k]))
			name = names[k];
	if (!name)
		return NULL;
	memset(&features, 0, sizeof(features));
	memset(reads, 0, sizeof(*reads));
	features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
	features.pNext = reads;
	reads->sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT;
	features_of(port_vk_physical, &features);
	port_vk_blend_reads = reads->rasterizationOrderColorAttachmentAccess &&
		port_vk_image_fits(VK_FORMAT_B8G8R8A8_UNORM, PORT_VK_COLOUR_USES | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT, &largest, 1, 1);
	port_vk_depth_reads = port_vk_blend_reads && reads->rasterizationOrderDepthAttachmentAccess &&
		!(depth && !strcmp(depth, "0")) && port_vk_depth_format &&
		port_vk_image_fits(port_vk_depth_format, PORT_VK_DEPTH_USES | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT, &largest, 1, 1);
	reads->pNext = NULL;
	reads->rasterizationOrderColorAttachmentAccess = 1;
	reads->rasterizationOrderDepthAttachmentAccess = (VkBool32)port_vk_depth_reads;
	reads->rasterizationOrderStencilAttachmentAccess = 0;
	return port_vk_blend_reads ? name : NULL;
}

/* the device, with what it has of the features and the extension wanted */
static int port_vk_device_open(void)
{
	static float const priority = 1.0f;
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT reads;
	char const *const ordered = port_vk_ordered_ask(&reads);
	port_vk_physical_device_features has, wanted;
	VkDeviceQueueCreateInfo queue;
	VkDeviceCreateInfo info;
	VkResult opened;
	uint32_t k;
	memset(&has, 0, sizeof(has));
	vkGetPhysicalDeviceFeatures(port_vk_physical, &has);
	port_vk_query_precise = has.words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] != 0;
	memset(&wanted, 0, sizeof(wanted));
	wanted.words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] = (VkBool32)port_vk_query_precise;
	wanted.words[PORT_VK_FEATURE_SAMPLER_ANISOTROPY] = (VkBool32)port_vk_slants;
	wanted.words[PORT_VK_FEATURE_DEPTH_CLAMP] = (VkBool32)port_vk_clamps;
#ifdef __ANDROID__
	/* Every card has it, and it costs time. No read passes a buffer's end
	   (each range handed to a card is bounded first), so a PC's card is not
	   asked for it; a phone is, until some have shown that they need it not */
	wanted.words[PORT_VK_FEATURE_ROBUST_BUFFER_ACCESS] = 1;
#endif
	memset(&queue, 0, sizeof(queue));
	queue.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	queue.queueFamilyIndex = port_vk_queue_family;
	queue.queueCount = 1;
	queue.pQueuePriorities = &priority;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	info.queueCreateInfoCount = 1;
	info.pQueueCreateInfos = &queue;
	info.pEnabledFeatures = &wanted;
	if (ordered)
	{
		info.pNext = &reads;
		info.enabledExtensionCount = 1;
		info.ppEnabledExtensionNames = &ordered;
	}
	opened = vkCreateDevice(port_vk_physical, &info, NULL, &port_vk_device);
	if (opened != VK_SUCCESS)
		return port_vulkan_fail(port_vk_refused("the Vulkan device could not be opened", opened));
	vkGetDeviceQueue(port_vk_device, port_vk_queue_family, 0, &port_vk_queue);
	vkGetPhysicalDeviceMemoryProperties(port_vk_physical, &port_vk_memory);
	/* two kinds of memory phones have are for nothing here: one that only a
	   target that is never kept may lie in, and one for protected films */
	port_vk_kinds_usable = 0;
	for (k = 0; k < port_vk_memory.memoryTypeCount && k < 32; k++)
		if (!(port_vk_memory.memoryTypes[k].propertyFlags &
			(VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT | VK_MEMORY_PROPERTY_PROTECTED_BIT)))
			port_vk_kinds_usable |= 1u << k;
	return 1;
}

/* the command buffers, each pair with its fence, and one fence more for the
   submission that is waited for at once */
static int port_vk_submits_make(void)
{
	VkCommandPoolCreateInfo pool;
	VkCommandBufferAllocateInfo buffers;
	VkFenceCreateInfo fence;
	int k;
	memset(&pool, 0, sizeof(pool));
	pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	pool.queueFamilyIndex = port_vk_queue_family;
	if (vkCreateCommandPool(port_vk_device, &pool, NULL, &port_vk_pool) != VK_SUCCESS)
		return port_vulkan_fail("no command pool");
	memset(&buffers, 0, sizeof(buffers));
	buffers.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	buffers.commandPool = port_vk_pool;
	buffers.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	buffers.commandBufferCount = PORT_VULKAN_SUBMITS;
	if (vkAllocateCommandBuffers(port_vk_device, &buffers, port_vk_command_buffers) != VK_SUCCESS ||
		vkAllocateCommandBuffers(port_vk_device, &buffers, port_vk_ahead_buffers) != VK_SUCCESS)
		return port_vulkan_fail("no command buffer");
	port_vk_current = 0;
	port_vk_commands = port_vk_command_buffers[0];
	memset(&fence, 0, sizeof(fence));
	fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (vkCreateFence(port_vk_device, &fence, NULL, &port_vk_fences[k]) != VK_SUCCESS)
			return port_vulkan_fail("no fence");
	return vkCreateFence(port_vk_device, &fence, NULL, &port_vk_idle_fence) == VK_SUCCESS || port_vulkan_fail("no fence");
}

/* A render pass on the target's colour image, on the depth buffer's, or on
   both, by what it does with each when it starts (PORT_VK_ABSENT and the
   others, state.h). With port_vk_blend_reads the colour is an input attachment
   too (in the general layout, which both uses need), and with
   port_vk_depth_reads the depth beside it.

   The order with the commands before and after it: without it the card may
   start a pass, with the change of layout the pass itself makes, while an
   earlier pass still draws into the same images or the barrier before the pass
   is still at work, and a tile of the last draws may be missing or an earlier
   depth be tested. Everything before that writes the attachments comes first (a
   barrier's change of layout ends at these stages too, port_vk_layout), and the
   pass's writes before whatever follows */
static int port_vk_pass_make(int colour, int depth)
{
	VkFlags const stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
		VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	VkFlags const writes = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	VkFlags const reads = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
	VkAttachmentDescription parts[2];
	VkAttachmentReference as[2], inputs[2];
	VkSubpassDescription subpass;
	VkSubpassDependency order[2];
	VkRenderPassCreateInfo info;
	uint32_t count = 0;
	memset(parts, 0, sizeof(parts));
	memset(&subpass, 0, sizeof(subpass));
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	if (colour)
	{
		parts[count].format = VK_FORMAT_B8G8R8A8_UNORM;
		parts[count].loadOp = colour == PORT_VK_CLEARED ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
		parts[count].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
		parts[count].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
		parts[count].initialLayout = parts[count].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		as[count].layout = port_vk_blend_reads ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		subpass.colorAttachmentCount = 1;
		subpass.pColorAttachments = &as[count];
		if (port_vk_blend_reads)
			subpass.flags |= VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_COLOR_ACCESS_BIT_EXT;
		count++;
	}
	if (depth)
	{
		int const read = colour && port_vk_depth_reads;
		parts[count].format = port_vk_depth_format;
		parts[count].loadOp = parts[count].stencilLoadOp =
			depth == PORT_VK_CLEARED ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
		parts[count].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
		parts[count].initialLayout = parts[count].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		as[count].layout = read ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		subpass.pDepthStencilAttachment = &as[count];
		if (read)
			subpass.flags |= VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT;
		count++;
	}
	memset(&info, 0, sizeof(info));
	info.attachmentCount = count;
	while (count--)
	{
		parts[count].samples = VK_SAMPLE_COUNT_1_BIT;
		parts[count].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		as[count].attachment = count;
		inputs[count] = as[count];
	}
	if (colour && port_vk_blend_reads)
	{
		subpass.inputAttachmentCount = depth && port_vk_depth_reads ? 2 : 1;
		subpass.pInputAttachments = inputs;
	}
	memset(order, 0, sizeof(order));
	order[0].srcSubpass = VK_SUBPASS_EXTERNAL;
	order[0].srcStageMask = stages;
	order[0].srcAccessMask = writes;
	order[0].dstStageMask = stages | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	order[0].dstAccessMask = reads | writes | VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
	order[1].dstSubpass = VK_SUBPASS_EXTERNAL;
	order[1].srcStageMask = stages;
	order[1].srcAccessMask = writes;
	order[1].dstStageMask = stages;
	order[1].dstAccessMask = reads | writes;
	info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	info.pAttachments = parts;
	info.subpassCount = 1;
	info.pSubpasses = &subpass;
	info.dependencyCount = 2;
	info.pDependencies = order;
	if (vkCreateRenderPass(port_vk_device, &info, NULL, &port_vk_passes[colour][depth]) == VK_SUCCESS)
		return 1;
	port_vk_passes[colour][depth] = VK_NULL_HANDLE;
	return 0;
}

/* all of them: the colour's, and the depth buffer's where the card has a
   format for it */
static int port_vk_passes_make(void)
{
	int colour, depth;
	for (colour = PORT_VK_ABSENT; colour < PORT_VK_STARTS; colour++)
		for (depth = PORT_VK_ABSENT; depth < (port_vk_depth_format ? PORT_VK_STARTS : PORT_VK_KEPT); depth++)
			if ((colour || depth) && !port_vk_pass_make(colour, depth))
				return 0;
	return 1;
}

/* the backend's start on one card: the loader, an instance, the card, the device
   on it and what every frame needs. 0, and the reason in port_vk_why, where that
   card cannot be used */
static int port_vulkan_start_one(void)
{
	VkExtent3D const largest = { PORT_HOST_VIEWPORT_HALF, PORT_HOST_VIEWPORT_HALF, 1 };
	VkResult made;
	if (!port_vulkan_load())
		return 0;
	port_vk_layers_say();
	made = port_vk_instance_make(&port_vk_instance, &port_vk_instance_11);
	if (made != VK_SUCCESS)
		return port_vulkan_fail(port_vk_refused("no Vulkan instance", made));
	if (!port_vulkan_pick())
		return 0;
	if (!port_vk_image_fits(VK_FORMAT_B8G8R8A8_UNORM, PORT_VK_COLOUR_USES, &largest, 1, 1))
		return port_vulkan_fail("the card draws on no image of the game's pixels, blue first");
	port_vk_light_choose();
	port_vk_depth_choose();
	port_shader_divider(port_vk_divides);
	if (!port_vk_device_open() || !port_vk_submits_make())
		return 0;
	port_vk_code_open();
	if (!port_vk_passes_make())
		return port_vulkan_fail("no render pass");
#ifdef PORT_VK_ROOM_WATCH
	/* where the processor draws, the window's watch over the addresses asks
	   the driver too, and has it hold a piece back at once where it already
	   watches (memory.h) */
	port_window_room_driver(port_vk_processor ? port_vulkan_room : NULL);
#endif
	return 1;
}
