/* Driver failures during drawing and shutdown. Included by vulkan_test.c. */
static unsigned after_timeout;
static VkResult later_result;   /* what every wait after the first one gives */

static VkResult PORT_VKAPI wait_for_card(VkDevice device, uint32_t count, VkFence const *fences, VkBool32 all,
	uint64_t timeout)
{
	VkResult const result = test_wait_fences(device, count, fences, all, timeout);
	after_timeout += !!port_vk_hung;
	elapsed++;
	wait_result = later_result;
	return result;
}

static VkResult PORT_VKAPI fence_status(VkDevice device, VkFence fence)
{
	after_timeout += !!port_vk_hung;
	return VK_TIMEOUT;
}

static VkResult PORT_VKAPI submit_to_card(VkQueue queue, uint32_t count, VkSubmitInfo const *info, VkFence fence)
{
	after_timeout += !!port_vk_hung;
	return test_queue_submit(queue, count, info, fence);
}

static VkResult PORT_VKAPI end_ok(VkCommandBuffer commands) { return VK_SUCCESS; }
static VkResult PORT_VKAPI device_idle(VkDevice device)
{
	after_timeout += !!port_vk_hung;
	return wait_result;
}

/* Each of these waits for the first picture. When that fails each could hand in more work. */
static void park_target(void)
{
	struct port_target target = { .physical = 0x10000, .width = 4, .height = 8, .pitch = 16 };
	struct port_vulkan_image image = { .used = 1, .physical = target.physical, .width = 8, .pitch = 32,
		.height = 8, .image_newer = 1 };
	port_vk_image_park(&image, &target);
	test_check("a target is parked after a failure too", image.parked);
}

static void free_texture(void)
{
	struct port_vulkan_texture texture = { .used = 1, .memory = 1 };
	port_vk_draws_given[0] = port_vk_draws_given_last = 1;
	port_vk_texture_destroy(&texture);
}

/* The commands cannot be ended for lack of memory, so only the wait for the picture before them can fail. */
static void free_recorded_texture(void)
{
	struct port_vulkan_texture texture = { .used = 1, .memory = 1 };
	port_vk_draws_given_last = 0;
	port_vk_recording = 1;
	vkEndCommandBuffer = fail_command_end;
	port_vk_texture_destroy(&texture);
	vkEndCommandBuffer = end_ok;
}

static void read_query(void)
{
	port_vk_query_used = port_vk_query_done + 1;
	port_vk_query_number[port_vk_query_done % PORT_VULKAN_QUERIES] = port_vk_numbers[0];
	port_vk_query_serial[port_vk_query_done % PORT_VULKAN_QUERIES] = 5;
	port_vulkan_queries_settle(5);
	port_vk_query_used = port_vk_query_done;
}

static void present_picture(int recording)
{
	struct port_target target = { .physical = 0x10000, .width = 2, .height = 2, .pitch = 8 };
	int copied;
	port_vulkan_images[0] = (struct port_vulkan_image){ .used = 1, .physical = target.physical, .width = 2,
		.height = 2, .pitch = 8 };
	for (int i = 0; i < PORT_VULKAN_WINDOW_COPIES; i++)
		port_vk_window_copies[i] = (struct port_vk_window_copy){ .filled = 1, .number = port_vk_numbers[0] };
	port_vk_current = 1;
	port_vk_recording = recording;
	test_check("a present that failed says so and has no copy for the window",
		!port_vulkan_present(&target, 1, 1, &copied) && !copied);
	port_vk_current = port_vk_recording = port_vulkan_images[0].used = 0;
	memset(port_vk_window_copies, 0, sizeof(port_vk_window_copies));
}

static void present_recorded(void) { present_picture(1); }
static void present_submitted(void) { present_picture(0); }

/* Two failures of one card in the same draw, in each order that the driver can give them. */
static void test_one_loss(void)
{
	static void (*const places[])(void) = { park_target, free_texture, read_query, present_recorded, present_submitted,
		free_recorded_texture };
	static struct
	{
		char const *what, *again;
		int previous;
		VkResult result, later;
		int hangs, processor;   /* earlier hangs, and whether the processor draws */
		int tried;              /* whether the card is asked for again, on a thread */
		int opened_before;      /* milliseconds since the card was opened */
	} const cases[] = {
		{ "one loss when a fifth loss ends recovery", "1", 4, VK_ERROR_DEVICE_LOST, VK_ERROR_DEVICE_LOST },
		{ "one loss with recovery off", "0", 0, VK_ERROR_DEVICE_LOST, VK_ERROR_DEVICE_LOST },
		{ "one loss when the card hangs", "0", 0, VK_TIMEOUT, VK_TIMEOUT },
		{ "a hang after a loss with recovery off changes nothing", "0", 0, VK_ERROR_DEVICE_LOST, VK_TIMEOUT },
		{ "a card that hangs is asked for on a thread", "1", 0, VK_TIMEOUT, VK_TIMEOUT, 0, 0, 1 },
		{ "a card that hangs after its loss is asked for on a thread", "1", 2, VK_ERROR_DEVICE_LOST, VK_TIMEOUT, 0, 0, 1 },
		{ "a hang that ends after the minute of its loss leaves the losses in a row", "1", 2, VK_ERROR_DEVICE_LOST, VK_TIMEOUT,
			0, 0, 1, PORT_VK_LOSS_NEAR - 5000 },
		{ "a card that hangs short of memory is asked for on a thread", "1", 0, VK_ERROR_OUT_OF_HOST_MEMORY, VK_TIMEOUT, 0, 0, 1 },
		{ "a second hang ends recovery", "1", 0, VK_TIMEOUT, VK_TIMEOUT, 1 },
		{ "a second hang ends recovery after a loss too", "1", 0, VK_ERROR_DEVICE_LOST, VK_TIMEOUT, 1 },
		{ "a hang on the processor ends recovery after a loss too", "1", 0, VK_ERROR_DEVICE_LOST, VK_TIMEOUT, 0, 1 }
	};
	/* Each piece of a wait takes a second of the test's clock but counts for a fifth of one.
	   With this limit a hang still falls within a minute of the opening. */
	setenv("HALO2_PORT_VULKAN_WAIT", "2", 1);
	vkGetFenceStatus = fence_status;
	vkDeviceWaitIdle = device_idle;
	vkEndCommandBuffer = end_ok;
	vkCmdPipelineBarrier = test_record_barrier;
	port_vk_numbers[0] = port_vk_submitted = 1;
	for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++)
		for (unsigned k = 0; k < sizeof(places) / sizeof(*places); k++)
		{
			if (places[k] == free_recorded_texture && cases[i].result != VK_TIMEOUT)
				continue;
			setenv("HALO2_PORT_VULKAN_AGAIN", cases[i].again, 1);
			port_vk_lost = port_vk_tries = port_vk_idle_out = after_timeout = 0;
			port_vk_hangs = cases[i].hangs;
			port_vk_processor = cases[i].processor;
			port_vk_carry_state = port_vulkan_state = port_vk_pending[0] = port_vk_given_since_flush = 1;
			port_vk_loss_count[0] = port_vk_loss_count[1] = port_vk_losses_near = cases[i].previous;
			port_vk_opened_at = port_vk_milliseconds() - cases[i].opened_before;
			wait_result = cases[i].result;
			later_result = cases[i].later;
			places[k]();
			test_check(cases[i].what, port_vulkan_state < 0 && port_vk_lost == cases[i].tried &&
				(!port_vk_lost || port_vk_tries == 1) &&
				port_vk_loss_count[0] == cases[i].previous + 1 && port_vk_losses_near == cases[i].previous + 1);
			test_check("the hang is counted once, and nothing is given to or asked of the card after it",
				port_vk_hangs == cases[i].hangs + (later_result == VK_TIMEOUT) && !after_timeout);
			port_vk_leave_all(0);
		}
	port_vk_lost = port_vk_tries = port_vk_hangs = 1;
	port_vk_processor = 0;
	port_vk_broke(VK_TIMEOUT, "the old device was let go");
	test_check("a hang while the card is opened again leaves that try to go on", port_vk_lost && port_vk_hangs == 2);
	port_vk_leave_all(0);
	port_vk_lost = port_vk_tries = 0;
	later_result = VK_SUCCESS;
	unsetenv("HALO2_PORT_VULKAN_AGAIN");
	unsetenv("HALO2_PORT_VULKAN_WAIT");
	vkEndCommandBuffer = NULL;
	port_vk_gone = port_vk_carry_state = port_vk_pending[0] = port_vk_given_since_flush = port_vk_idle_out = 0;
	port_vk_draws_given[0] = port_vk_draws_given_last = port_vk_numbers[0] = port_vk_submitted = 0;
	wait_result = VK_SUCCESS;
}

/* Type 2 is full. Type 3 would be available after giving up the local or cached requirement. */
static void test_eviction_timeout(void)
{
	VkMemoryRequirements requirements = { .size = TEST_ALLOCATION_BYTES, .memoryTypeBits = 12 };
	VkFlags const host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	static struct
	{
		char const *what;
		int read;
		VkFlags extra;
	} const cases[] = {
		{ "no second allocation for an image after eviction times out", 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT },
		{ "no uncached allocation for readback after eviction times out", 1, VK_MEMORY_PROPERTY_HOST_CACHED_BIT }
	};
	vkAllocateMemory = allocate;
	vkGetFenceStatus = fence_status;
	port_vk_kinds_usable = 12;
	port_vk_memory.memoryTypeCount = 4;
	port_vk_memory.memoryTypes[3].propertyFlags = host;
	port_vk_draw_now = port_vk_texture_top = 1;
	for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++)
	{
		VkDeviceMemory memory = 99;
		port_vk_memory.memoryTypes[2].propertyFlags = host | cases[i].extra;
		port_vk_textures[0] = (struct port_vulkan_texture){ .used = 1, .memory = 1 };
		port_vulkan_state = port_vk_given_since_flush = port_vk_pending[0] = 1;
		port_vk_lost = port_vk_hangs = attempted_types = after_timeout = 0;
		wait_result = later_result = VK_TIMEOUT;
		int const got = cases[i].read ? port_vk_allocate_read(&requirements, 1, &memory) :
			port_vk_allocate(&requirements, cases[i].extra, &memory);
		test_check(cases[i].what, port_vk_hung && !got && !memory && attempted_types == 2);
		test_check("no fence poll after the timeout", !after_timeout);
		VkMemoryAllocateInfo piece = port_vk_allocation_info(TEST_ALLOCATION_BYTES);
		piece.memoryTypeIndex = 3;
		test_check("a separate allocation also skips the hung driver", !port_vk_piece(&piece, &memory) && !memory);
		port_vk_leave_all(0);
		port_vk_pending[0] = port_vk_given_since_flush = 0;
	}
	wait_result = later_result = VK_SUCCESS;
}

static void PORT_VKAPI copy_counts(VkCommandBuffer commands, VkQueryPool pool, uint32_t first, uint32_t count,
	VkBuffer buffer, VkDeviceSize offset, VkDeviceSize stride, VkFlags flags) {}

static unsigned queries_asked;
static VkResult PORT_VKAPI ask_for_counts(VkDevice device, VkQueryPool pool, uint32_t first, uint32_t count,
	size_t size, void *bytes, VkDeviceSize stride, VkFlags flags)
{
	queries_asked += count;
	return VK_ERROR_OUT_OF_HOST_MEMORY;
}

/* Both textures need a flush. The first fails before submission and the
   second must never wait for the missing query or return stale bytes. */
static void test_unsubmitted_queries(void)
{
	static struct
	{
		char const *what;
		int end, reset, submit;
	} const failures[] = {
		{ "no visibility result after a refused command buffer", 1, 0, 0 },
		{ "no visibility result after a refused fence reset", 0, 1, 0 },
		{ "no visibility result after a refused submission", 0, 0, 1 }
	};
	uint64_t stale = 123;
	vkCmdCopyQueryPoolResults = copy_counts;
	vkGetQueryPoolResults = ask_for_counts;
	vkCmdPipelineBarrier = test_record_barrier;
	port_vk_draw_now = 1;
	for (unsigned i = 0; i < sizeof(failures) / sizeof(*failures); i++)
		for (int buffer = 0; buffer < 2; buffer++)
		{
			vkEndCommandBuffer = failures[i].end ? fail_command_end : end_ok;
			reset_result = failures[i].reset ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
			submit_result = failures[i].submit ? VK_ERROR_OUT_OF_DEVICE_MEMORY : VK_SUCCESS;
			port_vulkan_state = port_vk_recording = port_vk_query_state = 1;
			port_vk_lost = queries_asked = 0;
			port_vk_query_reset = 1;
			port_vk_query_done = port_vk_query_copied = port_vk_query_used = 0;
			port_vk_query_bytes = buffer ? (unsigned char *)&stale : NULL;
			port_visibility_clear(1);
			port_visibility_enable(1);
			test_check("the draw reserves a visibility query", port_vk_query_reserve(port_visibility_serial()) == 0);
			port_vk_texture_top = 2;
			for (int t = 0; t < 2; t++)
				port_vk_textures[t] = (struct port_vulkan_texture){ .used = 1, .memory = 1 };
			port_vk_textures_release(1);
			test_check(failures[i].what, port_vulkan_state < 0 && !queries_asked && !port_vk_query_done);
		}
	port_vk_query_bytes = NULL;
	port_vk_query_state = 0;
}

static int test_failures_on_card(void)
{
	vkWaitForFences = wait_for_card;
	vkResetFences = test_reset_fences;
	vkQueueSubmit = submit_to_card;
	vkFreeMemory = port_vk_leave_one;
	port_vk_idle_fence = 2;
	port_vk_fences[0] = 1;
	test_one_loss();
	test_eviction_timeout();
	test_unsubmitted_queries();
	return test_done();
}

/* Hold one compiler at each step until the card is abandoned. One more
   returns in time to give its slot back during ordinary shutdown. */
static struct
{
	unsigned hold, release, calls;
} compilers[] = { { 1, 2 }, { 2, 2 }, { 3, 2 }, { 3, 1 } };  /* fragment module, vertex module, pipeline */
static unsigned started, stopped, resume;
static __thread unsigned compiler;

static void compiler_step(void)
{
	if (compiler == 0)
		compiler = __atomic_add_fetch(&started, 1, __ATOMIC_RELAXED);
	if (++compilers[compiler - 1].calls == compilers[compiler - 1].hold)
	{
		__atomic_add_fetch(&stopped, 1, __ATOMIC_RELEASE);
		while (__atomic_load_n(&resume, __ATOMIC_ACQUIRE) < compilers[compiler - 1].release)
			usleep(1000);
	}
}

static VkResult PORT_VKAPI slow_module(VkDevice device, VkShaderModuleCreateInfo const *info,
	void const *allocator, VkShaderModule *module)
{
	compiler_step();
	return create_module(device, info, allocator, module);
}

static VkResult PORT_VKAPI slow_pipeline(VkDevice device, VkPipelineCache code, uint32_t count,
	VkGraphicsPipelineCreateInfo const *info, void const *allocator, VkPipeline *pipeline)
{
	compiler_step();
	*pipeline = 7;
	return VK_SUCCESS;
}

static void *declare_hang(void *unused)
{
	port_vk_broke(VK_TIMEOUT, "a frame did not finish");
	return NULL;
}

static int test_late_compilers(void)
{
	enum { workers = sizeof(compilers) / sizeof(*compilers) };
	struct port_vk_shape_record record = { .shape.light = PORT_LIGHT_VERSION };
	orders = port_vk_light = port_vulkan_state = 1;
	port_vk_instance = (VkInstance)1;
	port_vk_device = (VkDevice)2;
	port_vk_pixel_layout = 3;
	port_vk_passes[PORT_VK_KEPT][PORT_VK_ABSENT] = 4;
	vkCreateShaderModule = slow_module;
	vkCreateGraphicsPipelines = slow_pipeline;
	vkDestroyShaderModule = destroy_module;
	for (int i = 0; i < workers; i++)
	{
		port_vk_shapes_set(i, &record, 0, 0, PORT_VK_SHAPE_WAITS, 0);
		port_vk_shapes[i].asked = 1;
	}
	port_vk_shapes_count = workers;
	port_vk_shapes_start(workers);
	for (int i = 0; i < 5000 && __atomic_load_n(&stopped, __ATOMIC_ACQUIRE) < workers; i++)
		usleep(1000);
	test_check("all compilers entered the driver", __atomic_load_n(&stopped, __ATOMIC_ACQUIRE) == workers);
	/* The window's question can hold this lock. A compiler that returns meanwhile and already
	   sees the hang must not find the driver's destroy calls. */
	pthread_t caller;
	pthread_mutex_lock(&port_vk_room_lock);
	if (__real_pthread_create(&caller, NULL, declare_hang, NULL))
		return 1;
	for (int i = 0; i < 300 && !__atomic_load_n(&modules_destroyed, __ATOMIC_RELAXED); i++, usleep(1000))
		if (port_vk_unresponsive())
			__atomic_store_n(&resume, 1, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&port_vk_room_lock);
	pthread_join(caller, NULL);
	__atomic_store_n(&resume, 1, __ATOMIC_RELEASE);
	while (__atomic_load_n(&port_vk_shapes_alive, __ATOMIC_ACQUIRE) == workers)
		usleep(1000);
	test_check("a compiler that sees the hang destroys nothing on the card", !modules_destroyed);
	int returned = 0;
	for (int i = 0; i < workers; i++)
		returned += port_vk_shapes[i].state != PORT_VK_SHAPE_IN_HAND;
	test_check("a compiler that returns before detachment releases its level slot", returned == 1);
	port_vulkan_again();
	test_check("the processor takes over while compilers are still in the driver", !port_vulkan_on() && port_vk_hung == 2);
	port_vulkan_again();
	test_check("no retry or memory request goes to the abandoned card",
		!port_vk_lost && port_vk_room_fits(1) && port_vk_room_hold(1, 1));
	__atomic_store_n(&resume, 2, __ATOMIC_RELEASE);
	while (__atomic_load_n(&port_vk_shapes_alive, __ATOMIC_ACQUIRE))
		usleep(1000);
	for (int i = 0; i < workers; i++)
	{
		test_check("a compiler makes no further calls on the abandoned device", compilers[i].calls == compilers[i].hold);
		test_check("a late pipeline stays out of the closed list", !port_vk_shapes[i].pipeline);
	}
	return test_done();
}
