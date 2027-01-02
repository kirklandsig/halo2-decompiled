/* port/graphics/vulkan/device.h: opens the backend's Vulkan device, chooses its features and formats
   and creates the command buffers, fences and render passes shared by all frames.
   It also has the calls with which the other files make images and buffers
   (port_vk_image_make, port_vk_create_buffer, port_vk_bind_and_map).
   Start at port_vulkan_start_one to see how the backend sets up one card.
   Vulkan 1.0 is enough. "What it asks of the card" in ../docs/vulkan.md covers optional features and fallbacks.
   Part of graphics_vulkan.c. */

#define PORT_VK_COLOR_USES (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | \
	VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT)
#define PORT_VK_DEPTH_USES (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | \
	VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)

/* Checks whether the card supports an image of this format, type, size, mip levels and array layers
   with all the requested uses together. A driver need not reject an unsupported image at creation.
   Assumes support if the query is unavailable. */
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

static int port_vk_hung;   /* 1: the device hangs, 2: a thread of the port hangs in its driver too */

/* A compiler can still be in the driver when a fence times out. */
static int port_vk_unresponsive(void)
{
	return __atomic_load_n(&port_vk_hung, __ATOMIC_ACQUIRE);
}

/* Checks whether the card supports the requested image and returns 1 if it creates the image.
   Skip a hung device. The wait to free resources for this image may reveal the hang.
   On failure IMAGE is empty, whatever the driver left there. */
static int port_vk_image_make(VkImageCreateInfo const *info, VkImage *image)
{
	if (!port_vk_hung && port_vk_image_kind_fits(info->format, info->imageType, info->flags, info->usage, &info->extent,
		info->mipLevels, info->arrayLayers) &&
		vkCreateImage(port_vk_device, info, NULL, image) == VK_SUCCESS)
		return 1;
	*image = VK_NULL_HANDLE;
	return 0;
}

/* Create an exclusive buffer and return 1 with its memory requirements on success.
   On failure BUFFER is empty, whatever the driver left there. */
static int port_vk_create_buffer(VkDeviceSize size, VkFlags usage, VkBuffer *buffer, VkMemoryRequirements *requirements)
{
	VkBufferCreateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	info.size = size;
	info.usage = usage;
	info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &info, NULL, buffer) != VK_SUCCESS)
	{
		*buffer = VK_NULL_HANDLE;
		return 0;
	}
	vkGetBufferMemoryRequirements(port_vk_device, *buffer, requirements);
	return 1;
}

/* Bind the buffer at offset zero and return 1 if the requested range maps to a usable address. */
static int port_vk_bind_and_map(VkBuffer buffer, VkDeviceMemory memory, VkDeviceSize size, void **mapped)
{
	return vkBindBufferMemory(port_vk_device, buffer, memory, 0) == VK_SUCCESS &&
		vkMapMemory(port_vk_device, memory, 0, size, 0, mapped) == VK_SUCCESS && *mapped;
}

/* Logs the layers the loader lists before instance creation, skipping known vendor and Khronos prefixes.
   An overlay or recorder can fail between the game and the driver during startup.
   The list can include inactive layers. */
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

/* Try the window extensions first. Each helper takes its own copy of the
   request so the caller can open without those extensions on failure. */
#ifdef PORT_ANDROID_APP
static int port_vk_can_present;
int port_android_queue(VkInstance instance, VkPhysicalDevice gpu, unsigned *family, int *computes);

static int port_vk_try_surface_instance(VkInstance *instance, VkInstanceCreateInfo info)
{
	char const *extensions[] = {"VK_KHR_surface", "VK_KHR_android_surface"};
	if (instance != &port_vk_instance)
		return 0;   /* A recovery probe leaves the renderer's choice alone. */
	char const *asked = getenv("HALO2_PORT_WINDOW_DIRECT");
	port_vk_can_present = asked && !strcmp(asked, "1");
	if (!port_vk_can_present)
		return 0;
	info.enabledExtensionCount = 2;
	info.ppEnabledExtensionNames = extensions;
	if (vkCreateInstance(&info, NULL, instance) == VK_SUCCESS)
		return 1;
	port_vk_can_present = 0;
	port_graphics_note("window: no Vulkan surface extension, using uploads");
	return 0;
}

static int port_vk_try_swapchain_device(VkDeviceQueueCreateInfo *queue, VkDeviceCreateInfo info)
{
	char const *extensions[2];   /* optional ordered reads, then the swapchain */
	if (!port_vk_can_present)
		return 0;
	if (!port_vk_extension_named(port_vk_physical, "VK_KHR_swapchain") ||
		!port_android_queue(port_vk_instance, port_vk_physical, &port_vk_queue_family, &port_vk_queue_computes))
	{
		port_vk_can_present = 0;
		port_graphics_note("window: no swapchain or suitable queue, using uploads");
		return 0;
	}
	/* Keep the chosen queue even if the device refuses the swapchain. */
	queue->queueFamilyIndex = port_vk_queue_family;
	if (info.enabledExtensionCount)
		extensions[0] = info.ppEnabledExtensionNames[0];
	extensions[info.enabledExtensionCount++] = "VK_KHR_swapchain";
	info.ppEnabledExtensionNames = extensions;
	if (vkCreateDevice(port_vk_physical, &info, NULL, &port_vk_device) == VK_SUCCESS)
		return 1;
	port_vk_can_present = 0;
	port_graphics_note("window: the device refused a swapchain, using uploads");
	return 0;
}
#else
static int port_vk_try_surface_instance(VkInstance *instance, VkInstanceCreateInfo info)
{
	(void)instance;
	(void)info;
	return 0;
}

static int port_vk_try_swapchain_device(VkDeviceQueueCreateInfo *queue, VkDeviceCreateInfo info)
{
	(void)queue;
	(void)info;
	return 0;
}
#endif

/* Creates a Vulkan instance and returns the result of vkCreateInstance.
   Requests Vulkan 1.1 when the loader supports it and 1.0 otherwise.
   Sets *version_11 to 1 for a 1.1 request and 0 for a 1.0 request.
   port_vk_ordered_ask and port_vulkan_pick use the version to decide
   which features beyond 1.0 they can ask the card about. */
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
	if (port_vk_try_surface_instance(instance, info))
		return VK_SUCCESS;
	return vkCreateInstance(&info, NULL, instance);
}

/* whether the backend draws in a phone (a test's build on a PC plays one) */
#ifndef PORT_VK_PHONE
#ifdef __ANDROID__
#define PORT_VK_PHONE 1
#else
#define PORT_VK_PHONE 0
#endif
#endif

/* the makers' numbers in every driver's answer. Qualcomm makes the Adreno chips of many phones */
enum { PORT_VK_QUALCOMM = 0x5143, PORT_VK_INTEL = 0x8086 };

/* Returns 1 if the chosen card is one of this maker's. */
static int port_vk_is_made_by(uint32_t maker)
{
	port_vk_physical_device_properties card;
	vkGetPhysicalDeviceProperties(port_vk_physical, &card);
	return card.vendorID == maker;
}

/* Indexed draws lost the ends of texts and parts of panels on a Mali-G52 (#2385).
   In the lighter way the phone defaults to separate corners except on ARM
   devices with a design number of 9 or more in the high four bits. */
static void port_vk_choose_corners(void)
{
	enum { ARM = 0x13b5, FIRST_SEEN_WHOLE = 9 };
	static char const *const names[] = {
		"graphics: corners: own", "graphics: corners: shared", "graphics: corners: chip" };
	char const *asked = getenv("HALO2_PORT_VULKAN_CORNERS");
	port_vk_physical_device_properties card;
	vkGetPhysicalDeviceProperties(port_vk_physical, &card);
	/* All three use the same read-only storage descriptor. Part offsets are
	   multiples of a MiB. Even the greatest permitted alignment is 256 bytes.
	   The Mac's part can exceed the guaranteed 128 MiB range. */
	port_vk_corner_range = card.rest.limits.maxStorageBufferRange;
	if (port_vk_corner_range > PORT_VULKAN_VERTEX_BYTES)
		port_vk_corner_range = PORT_VULKAN_VERTEX_BYTES;
	port_vk_corner_mode = PORT_VK_OWN;
	if (!port_vk_light)
		return;
	if (!PORT_VK_PHONE || (card.vendorID == ARM && card.deviceID >> 28 >= FIRST_SEEN_WHOLE))
		port_vk_corner_mode = PORT_VK_SHARED;
	if (asked && !strcmp(asked, "own"))
		port_vk_corner_mode = PORT_VK_OWN;
	else if (asked && !strcmp(asked, "shared"))
		port_vk_corner_mode = PORT_VK_SHARED;
	else if (asked && !strcmp(asked, "chip"))
		port_vk_corner_mode = PORT_VK_CHIP;
	port_graphics_note(names[port_vk_corner_mode]);
}

/* Chooses lighter or exact shading, and tells the app's report which one and why. HALO2_PORT_VULKAN_LIGHT selects lighter
   shading with 1 and exact with 0. Otherwise a PC gets the exact one. A phone gets the lighter one if its chip is one of
   Qualcomm's, works on fewer than 64 pixels at once or does not say on how many. The number is no measure of speed: see
   "Which way is taken" in ../docs/shaders.md. */
static void port_vk_light_choose(port_vk_physical_device_features const *has)
{
	char const *asked = getenv("HALO2_PORT_VULKAN_LIGHT");
	int const chosen = asked && (*asked == '0' || *asked == '1') && !asked[1];
	int const qualcomm = port_vk_is_made_by(PORT_VK_QUALCOMM);
	VkPhysicalDeviceSubgroupProperties subgroups;
	int const says = port_vk_subgroups_of(&subgroups) && subgroups.subgroupSize;
	int const wide = says && subgroups.subgroupSize >= 64;
	port_vk_light = chosen ? *asked == '1' : PORT_VK_PHONE && (qualcomm || !wide);
	port_vk_slants = port_vk_light && has->words[PORT_VK_FEATURE_SAMPLER_ANISOTROPY];
	port_vk_clamps = port_vk_light && has->words[PORT_VK_FEATURE_DEPTH_CLAMP];
	/* (The app's report knows these six lines by how they begin: port/android/app/java/Report.java. After a change look
	   at port/android/app/test/Test.java, which reads all six out of this file, and at port/graphics/card_tests.py, which
	   has their words. A PC writes one only when the player chose.) */
	if (chosen)
		port_graphics_note(port_vk_light ?
			"graphics: the lighter way of shading, as the player chose (HALO2_PORT_VULKAN_LIGHT=1)" :
			"graphics: the exact way of shading, as the player chose (HALO2_PORT_VULKAN_LIGHT=0)");
	else if (PORT_VK_PHONE)
		port_graphics_note(
			qualcomm ? "graphics: the lighter way of shading, as the phone's chip is one of Qualcomm's" :
			wide ? "graphics: the exact way of shading, as the phone's chip works on 64 or more pixels at once" :
			says ? "graphics: the lighter way of shading, as the phone's chip works on fewer than 64 pixels at once" :
			"graphics: the lighter way of shading, as the phone's driver does not say how many pixels its chip works on at once");
}

/* Whether to ask for early depth tests on the card (port_vk_nearest) and in the shader.
   HALO2_PORT_VULKAN_DEPTH_READ=0 turns both off, to compare on a card whose driver gets it wrong. */
static int port_vk_early_asked(void)
{
	char const *asked = getenv("HALO2_PORT_VULKAN_DEPTH_READ");
	return !(asked && !strcmp(asked, "0"));
}

static VkExtent3D const port_vk_largest_target = { PORT_HOST_VIEWPORT_HALF, PORT_HOST_VIEWPORT_HALF, 1 };

/* Counts pixels missed by the equal and less-or-equal passes and returns their sum.
   Returns -1 if a clear, draw or read fails or the base misses any pixel.
   Positive steps move both passes nearer and use less or equal for both.
   Negative steps run the control with both depth comparisons set to always.

   Two sloping triangles cover the square. One read gives all three results
   because the base writes red, the first test green and the second blue.
   Both tests pass the vertex color through the final combiner and use an
   alpha test that every pixel should pass. */
static int port_vk_layer_draw(struct port_target const *color, struct port_target const *depth, int steps,
	int *equal, int *less_equal)
{
	enum { WRITE_RED = 0x10000, WRITE_GREEN = 0x100, WRITE_BLUE = 1 };
	static struct port_triangle const triangles[] = {
		{ .x = { 0, PORT_LAYER_SIDE, PORT_LAYER_SIDE }, .y = { 0, 0, PORT_LAYER_SIDE },
		  .w = { 13000000, 4200000, 120000 }, .color = { { 1, 1, 1, 1 }, { 1, 1, 1, 1 }, { 1, 1, 1, 1 } } },
		{ .x = { 0, PORT_LAYER_SIDE, 0 }, .y = { 0, PORT_LAYER_SIDE, PORT_LAYER_SIDE },
		  .w = { 13000000, 120000, 7000000 }, .color = { { 1, 1, 1, 1 }, { 1, 1, 1, 1 }, { 1, 1, 1, 1 } } }
	};
	struct port_pixel_state pixel = { 0 };
	DWORD const *pixels = (DWORD const *)color->bits;
	int i;
	/* The backend's optional comparison expects the clears in memory too. */
	memset(depth->bits, 0xff, PORT_LAYER_SAMPLES * sizeof(DWORD));
	memset(color->bits, 0, PORT_LAYER_SAMPLES * sizeof(DWORD));
	if (!port_vulkan_clear(color, 0, 0, color->width, color->height, 0) ||
		!port_vulkan_clear_depth(depth, 0, 0, depth->width, depth->height,
			PORT_VK_CLEAR_DEPTH | PORT_VK_CLEAR_STENCIL, 0xffffffffu))
		return -1;
	pixel.on = pixel.writes_depth = 1;
	pixel.depth = D3DZB_USEW;
	pixel.depth_function = D3DCMP_LESSEQUAL;
	pixel.depth_far = (float)PORT_DEPTH_MAX;
	pixel.depth_bits = depth->bits;
	pixel.depth_physical = depth->physical;
	pixel.depth_pitch = depth->pitch;
	pixel.depth_width = depth->width;
	pixel.depth_height = depth->height;
	if (!port_vulkan_pixel_draw(color, triangles, 2, 0, 0, color->width, color->height, WRITE_RED, &pixel))
		return -1;
	pixel.writes_depth = 0;
	pixel.program = pixel.alpha_test = 1;
	pixel.definition.PSFinalCombinerInputsABCD = 4;        /* D = vertex color */
	pixel.definition.PSFinalCombinerInputsEFG = 0x1400;    /* G = its alpha */
	pixel.alpha_function = D3DCMP_GREATER;
	pixel.alpha_reference = 16;
	pixel.depth_offset = steps > 0;
	pixel.depth_offset_units = -(float)steps;
	pixel.depth_function = steps < 0 ? D3DCMP_ALWAYS : steps > 0 ? D3DCMP_LESSEQUAL : D3DCMP_EQUAL;
	if (!port_vulkan_pixel_draw(color, triangles, 2, 0, 0, color->width, color->height, WRITE_GREEN, &pixel))
		return -1;
	pixel.depth_function = steps < 0 ? D3DCMP_ALWAYS : D3DCMP_LESSEQUAL;
	if (!port_vulkan_pixel_draw(color, triangles, 2, 0, 0, color->width, color->height, WRITE_BLUE, &pixel) ||
		!port_vulkan_read(color, color->bits))
		return -1;
	int green = 0, blue = 0;
	for (i = 0; i < PORT_LAYER_SAMPLES; i++)
	{
		if (!(pixels[i] & (WRITE_RED << 7)))
			return -1;
		green += !(pixels[i] & (WRITE_GREEN << 7));
		blue += !(pixels[i] & (WRITE_BLUE << 7));
	}
	*equal = green;
	*less_equal = blue;
	return green + blue;
}

/* Runs the layer trial on private targets and returns the total misses or -1 on failure.
   Release both images before freeing their shared block, even if the trial failed. */
static int port_vk_layer_misses(int steps, int *equal, int *less_equal)
{
	int misses = -1;
	BYTE *bits = port_video_alloc(2 * PORT_LAYER_SAMPLES * sizeof(DWORD), PORT_VIDEO_PAGE);
	if (bits)
	{
		struct port_target color = { port_video_physical(bits), bits, PORT_LAYER_SIDE, PORT_LAYER_SIDE,
			PORT_LAYER_SIDE * sizeof(DWORD), PORT_VK_LINEAR_ARGB8888, 0, 0 };
		BYTE *words = bits + PORT_LAYER_SAMPLES * sizeof(DWORD);
		struct port_target depth = { port_video_physical(words), words, PORT_LAYER_SIDE, PORT_LAYER_SIDE,
			PORT_LAYER_SIDE * sizeof(DWORD), PORT_DEPTH_FORMAT, 1, 0 };
		misses = port_vk_layer_draw(&color, &depth, steps, equal, less_equal);
		port_vulkan_forget(color.physical);
		port_vulkan_forget(depth.physical);
		port_video_free(bits);
	}
	return misses;
}

/* Chooses a supported depth and stencil format, normally preferring 24-bit depth.
   HALO2_PORT_VULKAN_DEPTH_FLOAT=1 or lighter shading favors floating-point depth, which can hold
   reciprocal depth (port_vulkan_depth_over). If neither fits, port_vk_depth_format stays zero
   and the depth buffer stays in console memory. */
static void port_vk_depth_choose(void)
{
	static uint32_t const formats[2] = { VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT };
	char const *asked = getenv("HALO2_PORT_VULKAN_DEPTH_FLOAT");
	int const first = (asked && !strcmp(asked, "1")) || port_vk_light;
	int const intel = port_vk_is_made_by(PORT_VK_INTEL);
	int k;
	port_vk_depth_format = 0;
	port_vk_depth_float = 0;
	for (k = 0; !port_vk_depth_format && k < 2; k++)
		if (port_vk_image_fits(formats[k ^ first], PORT_VK_DEPTH_USES, &port_vk_largest_target, 1, 1))
		{
			port_vk_depth_format = formats[k ^ first];
			port_vk_depth_float = (k ^ first) == 1;
		}
	/* An Intel Arc loses blocks of a surface's later layers with either depth format, others in each picture while the view
	   stands still. The check at the start finds nothing there. One step nearer mends it, so Intel's cards get
	   a minimum of one step for the automatic adjustment. */
	port_pixel_layers_device(port_vulkan_on, port_vk_depth_float || intel ? port_vk_layer_misses : NULL);
	port_pixel_layers_least(intel ? 1 : 0);
	port_shader_depth_float(port_vk_depth_float);
	port_shader_nearest_told(port_vk_early_asked());
}

/* Selects ordered color reads for shader blending and, only with them, depth reads for early depth tests.
   Lighter shading and HALO2_PORT_VULKAN_HOST_BLEND disable both. port_vk_early_asked can disable depth alone.
   Returns the extension name and fills reads with the features to enable, or returns NULL for the card's blend unit. */
static char const *port_vk_ordered_ask(VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT *reads)
{
	static char const *const names[2] = { "VK_EXT_rasterization_order_attachment_access",
		"VK_ARM_rasterization_order_attachment_access" };
	void (PORT_VKAPI *features_of)(VkPhysicalDevice, port_vk_physical_device_features2 *) =
		(void (PORT_VKAPI *)(VkPhysicalDevice, port_vk_physical_device_features2 *))dlsym(port_vulkan_library,
			"vkGetPhysicalDeviceFeatures2");
	static port_vk_physical_device_properties card;
	port_vk_physical_device_features2 features;
	char const *name = NULL;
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
		port_vk_image_fits(VK_FORMAT_B8G8R8A8_UNORM, PORT_VK_COLOR_USES | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT,
			&port_vk_largest_target, 1, 1);
	port_vk_depth_reads = port_vk_blend_reads && reads->rasterizationOrderDepthAttachmentAccess &&
		port_vk_early_asked() && port_vk_depth_format &&
		port_vk_image_fits(port_vk_depth_format, PORT_VK_DEPTH_USES | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT,
			&port_vk_largest_target, 1, 1);
	reads->pNext = NULL;
	reads->rasterizationOrderColorAttachmentAccess = 1;
	reads->rasterizationOrderDepthAttachmentAccess = (VkBool32)port_vk_depth_reads;
	reads->rasterizationOrderStencilAttachmentAccess = 0;
	return port_vk_blend_reads ? name : NULL;
}

/* Request one queue from the selected family for startup or a recovery probe. */
static void port_vk_request_queue(uint32_t family, VkDeviceQueueCreateInfo *queue, VkDeviceCreateInfo *info)
{
	static float const priority = 1.0f;
	*queue = (VkDeviceQueueCreateInfo){
		.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family,
		.queueCount = 1, .pQueuePriorities = &priority };
	*info = (VkDeviceCreateInfo){
		.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = queue };
}

/* Request robust buffer access on Android as an extra check. Other builds rely on the range checks
   before submission and save its cost. */
#ifdef __ANDROID__
enum { PORT_VK_CARD_CHECKS_BUFFERS = 1 };
#else
enum { PORT_VK_CARD_CHECKS_BUFFERS = 0 };
#endif

/* Opens the logical device with the selected features and optional extension.
   Gets its queue and records which memory types the backend can use.
   Returns 1 on success. */
static int port_vk_device_open(port_vk_physical_device_features const *has)
{
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT reads;
	char const *const ordered = port_vk_ordered_ask(&reads);
	port_vk_physical_device_features wanted;
	VkDeviceQueueCreateInfo queue;
	VkDeviceCreateInfo info;
	uint32_t k;
	port_vk_query_precise = has->words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] != 0;
	memset(&wanted, 0, sizeof(wanted));
	wanted.words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] = (VkBool32)port_vk_query_precise;
	wanted.words[PORT_VK_FEATURE_SAMPLER_ANISOTROPY] = (VkBool32)port_vk_slants;
	wanted.words[PORT_VK_FEATURE_DEPTH_CLAMP] = (VkBool32)port_vk_clamps;
	wanted.words[PORT_VK_FEATURE_ROBUST_BUFFER_ACCESS] = PORT_VK_CARD_CHECKS_BUFFERS;
	port_vk_request_queue(port_vk_queue_family, &queue, &info);
	info.pEnabledFeatures = &wanted;
	if (ordered)
	{
		info.pNext = &reads;
		info.enabledExtensionCount = 1;
		info.ppEnabledExtensionNames = &ordered;
	}
	if (!port_vk_try_swapchain_device(&queue, info))
	{
		VkResult const opened = vkCreateDevice(port_vk_physical, &info, NULL, &port_vk_device);
		if (opened != VK_SUCCESS)
			return port_vulkan_fail(port_vk_refused("the Vulkan device could not be opened", opened));
	}
	vkGetDeviceQueue(port_vk_device, port_vk_queue_family, 0, &port_vk_queue);
	/* The images outlive their render passes. Exclude transient tile memory and protected memory. */
	port_vk_kinds_usable = 0;
	for (k = 0; k < port_vk_memory.memoryTypeCount && k < 32; k++)
		if (!(port_vk_memory.memoryTypes[k].propertyFlags &
			(VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT | VK_MEMORY_PROPERTY_PROTECTED_BIT)))
			port_vk_kinds_usable |= 1u << k;
	return 1;
}

/* Chooses the shading and depth format and opens the device. Returns 1 if the device is open and has its queue.
   First query the card's basic features and memory types, then check the candidate depth formats.
   When opening the device, port_vk_ordered_ask may also query support for ordered color and depth reads. */
static int port_vk_prepare_device(void)
{
	port_vk_physical_device_features has = { 0 };
	vkGetPhysicalDeviceFeatures(port_vk_physical, &has);
	vkGetPhysicalDeviceMemoryProperties(port_vk_physical, &port_vk_memory);
	port_vk_light_choose(&has);
	port_vk_choose_corners();
	port_vk_depth_choose();
	port_shader_divider(port_vk_divides);
	return port_vk_device_open(&has);
}

/* Creates the command pool, command buffers and fences. Each frame command
   buffer shares a fence with the buffer that runs ahead of it. A separate
   fence serves submissions that the backend waits for immediately.
   Returns 1 if all these resources are ready and 0 on failure. */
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

/* Add the color attachment and allow ordered reads when the shader blends the target. */
static void port_vk_add_color(VkSubpassDescription *subpass, VkAttachmentDescription *part,
	VkAttachmentReference *ref, uint32_t format, int color_start)
{
	part->format = format;
	part->loadOp = color_start == PORT_VK_CLEARED ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
	part->stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	part->stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	part->initialLayout = part->finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	ref->layout = port_vk_blend_reads ? VK_IMAGE_LAYOUT_GENERAL : part->initialLayout;
	subpass->colorAttachmentCount = 1;
	subpass->pColorAttachments = ref;
	if (port_vk_blend_reads)
		subpass->flags |= VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_COLOR_ACCESS_BIT_EXT;
}

/* Add the depth and stencil attachment, loading or clearing both parts together.
   read means that the shader can read the depth too, in the order the pixels are drawn. */
static void port_vk_add_depth(VkSubpassDescription *subpass, VkAttachmentDescription *part,
	VkAttachmentReference *ref, int depth, int read)
{
	part->format = port_vk_depth_format;
	part->loadOp = part->stencilLoadOp =
		depth == PORT_VK_CLEARED ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
	part->stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
	part->initialLayout = part->finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	ref->layout = read ? VK_IMAGE_LAYOUT_GENERAL : part->initialLayout;
	subpass->pDepthStencilAttachment = ref;
	if (read)
		subpass->flags |= VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT;
}

/* Names the attachments that the shader reads as the subpass's inputs. Without a color attachment or
   without shader blending there are none. Color is the first input and depth is the optional second
   input. Both use the layouts of their attachments. */
static void port_vk_set_pass_inputs(VkSubpassDescription *subpass, VkAttachmentReference const *attachment_refs)
{
	if (subpass->colorAttachmentCount && port_vk_blend_reads)
	{
		subpass->inputAttachmentCount = subpass->pDepthStencilAttachment && port_vk_depth_reads ? 2 : 1;
		subpass->pInputAttachments = attachment_refs;
	}
}

/* the stages in which a pass writes its images, and those writes */
#define PORT_VK_PASS_STAGES (VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | \
	VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT)
#define PORT_VK_PASS_WRITES (VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)

/* Wait for earlier writes and layout changes and make this pass's writes visible to later accesses.
   The incoming dependency covers the stages where port_vk_layout ends its barriers. Without it, the pass's
   own layout transition can race an earlier draw or barrier, leaving a tile missing or testing stale depth.
   The third dependency is the subpass's on itself, for a pass whose shaders read its images. It allows the barrier
   after a clear (port_vk_clears_before_reads). */
static void port_vk_set_pass_dependencies(VkSubpassDependency order[3])
{
	VkFlags const stages = PORT_VK_PASS_STAGES, writes = PORT_VK_PASS_WRITES;
	VkFlags const reads = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
	memset(order, 0, 3 * sizeof(*order));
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
	order[2].srcStageMask = stages;
	order[2].srcAccessMask = writes;
	order[2].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	order[2].dstAccessMask = VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
	order[2].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;
}

/* Creates a render pass and returns 1 on success. On failure, sets *pass to VK_NULL_HANDLE and returns 0.
   Each color or depth attachment is absent, loaded or cleared at the start (state.h).
   format gives the color image's format. Attachments the shader reads use the general layout during the subpass. */
static int port_vk_pass_make(uint32_t format, int color_start, int depth, VkRenderPass *pass)
{
	VkAttachmentDescription parts[2] = { 0 };
	VkAttachmentReference attachment_refs[2];
	VkSubpassDescription subpass = { 0 };
	VkSubpassDependency order[3];
	VkRenderPassCreateInfo info = { 0 };
	uint32_t count = 0, i;
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	if (color_start)
	{
		port_vk_add_color(&subpass, &parts[count], &attachment_refs[count], format, color_start);
		count++;
	}
	if (depth)
	{
		port_vk_add_depth(&subpass, &parts[count], &attachment_refs[count], depth, color_start && port_vk_depth_reads);
		count++;
	}
	for (i = 0; i < count; i++)
	{
		parts[i].samples = VK_SAMPLE_COUNT_1_BIT;
		parts[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		attachment_refs[i].attachment = i;
	}
	port_vk_set_pass_inputs(&subpass, attachment_refs);
	port_vk_set_pass_dependencies(order);
	info.attachmentCount = count;
	info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	info.pAttachments = parts;
	info.subpassCount = 1;
	info.pSubpasses = &subpass;
	info.dependencyCount = subpass.inputAttachmentCount ? 3 : 2;
	info.pDependencies = order;
	if (vkCreateRenderPass(port_vk_device, &info, NULL, pass) == VK_SUCCESS)
		return 1;
	*pass = VK_NULL_HANDLE;
	return 0;
}

/* Creates every render pass with at least one attachment, loading or clearing each
   attachment at the start. Includes depth only if the card has a suitable format.
   With such a format it also makes port_vk_stencil_pass, whose color image holds
   a depth buffer's stencil bytes, one byte a pixel (stencil_bytes.h).
   Returns 1 if all the required passes are ready. */
static int port_vk_passes_make(void)
{
	int color_start, depth;
	for (color_start = PORT_VK_ABSENT; color_start < PORT_VK_STARTS; color_start++)
		for (depth = PORT_VK_ABSENT; depth < (port_vk_depth_format ? PORT_VK_STARTS : PORT_VK_KEPT); depth++)
			if ((color_start || depth) &&
				!port_vk_pass_make(VK_FORMAT_B8G8R8A8_UNORM, color_start, depth, &port_vk_passes[color_start][depth]))
				return 0;
	return !port_vk_depth_format || port_vk_pass_make(VK_FORMAT_R8_UNORM, PORT_VK_KEPT, PORT_VK_KEPT, &port_vk_stencil_pass);
}

/* Starts the backend on one card and returns 1 on success. Loads Vulkan, creates an instance,
   selects a card, opens its device and creates the resources shared by all frames.
   On failure, returns 0 and leaves the reason in port_vk_why. If a card was selected and another
   eligible card remains, port_vulkan_start releases these resources and tries the next card.
   Asking for a card by name limits the choice. */
static int port_vulkan_start_one(void)
{
	VkResult made;
	if (!port_vulkan_load())
		return 0;
	port_vk_layers_say();
	made = port_vk_instance_make(&port_vk_instance, &port_vk_instance_11);
	if (made != VK_SUCCESS)
		return port_vulkan_fail(port_vk_refused("no Vulkan instance", made));
	if (!port_vulkan_pick())
		return 0;
	if (!port_vk_image_fits(VK_FORMAT_B8G8R8A8_UNORM, PORT_VK_COLOR_USES, &port_vk_largest_target, 1, 1))
		return port_vulkan_fail("the card draws on no image of the game's pixels, blue first");
	if (!port_vk_prepare_device() || !port_vk_submits_make())
		return 0;
	port_vk_code_open();
	if (!port_vk_passes_make())
		return port_vulkan_fail("no render pass");
#ifdef PORT_VK_ROOM_WATCH
	/* Where the processor draws, the window's watch over the addresses asks
	   the driver too. If already watching with enough room, it asks for any
	   configured reserve at once (memory.h). */
	port_window_room_driver(port_vk_processor ? port_vulkan_room : NULL);
#endif
	return 1;
}
