/* port/graphics/vulkan/lost_card.h: a card that is lost, hangs or runs out of
   memory. When to try again and when to give up. And the backend's
   own end, as the program ends.
   Start at port_vulkan_again, which each present calls to open a lost card again.
   port_vk_broke takes note of a call that failed, port_vk_release lets everything on
   the device go, and port_vulkan_stop is the program's end.
   Part of graphics_vulkan.c.

   Lost. A driver that is updated or started again, a PC that slept, a card that
   hung or was taken away can leave the device lost. Nothing made on it can be
   used again. The call that hears of it says so in the log (port_vk_broke),
   and the software path draws the rest of the frame, which is not shown
   (graphics_present.c). When the game thread completes that present, it
   releases the device (port_vk_release) and, if retries are on, tries to
   open it again (port_vulkan_again). Textures and targets are filled from
   the game's memory again as draws need them. Pipelines can be made ahead
   or at a draw. What only the card held is lost. A full redraw restores a
   target, but one the game drew once and only reads after that has what its
   memory held before the draw.

   Which card, and when. While recovery is active, there is no time limit
   on trying to find a driver. The usual delays are 1, 2, 4 and
   8 seconds, then 15 seconds between tries. Repeated failures to reopen
   the device on the game thread increase the delay to as much as five
   minutes (port_vk_answers_wrong).

   - For the first ten seconds the backend normally tries only the original
     card. This gives a driver update time to finish before a slower card
     takes over. If the original card comes back and proves unreliable,
     the backend tries another card first at the next attempt, even within those ten seconds.
   - After that another card may draw. The backend checks the first card
     after 15 seconds unless it has proved unreliable. After a failed
     check it waits 15 seconds, or a minute once five minutes have passed
     since the loss. On success it tries to save the replacement's images
     to memory and closes it before opening the first card. If the first card fails to
     open or is lost again within a minute, the backend tries another
     card first. Once that card opens, it keeps its place.
   - A software device never takes a lost card's place.
   - The first try is made on the game's thread unless the device hangs.
     After a hang and on later tries, the backend asks on a thread
     of its own where one can be started (port_vk_ask_main). Opening
     and closing a device can take a frame's time or more.

   Short of memory. That is not the end either, as another program may have filled
   the card for a moment. What the images hold goes to the memory where it can.
   If the backend retries, it releases the device and tries to open it again
   at the first present at least two seconds after the failure. Where the
   processor draws, a shortage within a minute of reopening after a loss
   alerts the window's watch if built in (port_window_room_refused).
   The old device is released before reopening, but the program keeps
   some memory, such as the space for the level's shape records.

   Hangs. The backend treats a device that stops answering (port_vk_wait_fences)
   as lost. During recovery it skips further fence waits and leaves the device's
   resources allocated (port_vk_leave_all). A separate thread tries the device
   before the game thread does because any driver call can hang. If the thread
   cannot start, the game thread tries the device directly.
   The backend gives up after the second hang in a run, or the first if
   the processor draws or a worker stays stuck in the driver. At shutdown
   port_vulkan_stop can still wait for a processor device's pending work.

   Given up. After PORT_VK_LOSSES losses in a row, each after the first within
   a minute of reopening, no device is opened again.
   HALO2_PORT_VULKAN_AGAIN=0 gives up at the first loss. */
#define PORT_VK_LOSSES 5
/* (a test's build has shorter seconds) */
#ifndef PORT_VK_AGAIN_SECOND
#define PORT_VK_AGAIN_SECOND 1000
#endif
#define PORT_VK_SHORT_REST (2 * PORT_VK_AGAIN_SECOND)        /* all in milliseconds */
#define PORT_VK_LOSS_NEAR (60 * PORT_VK_AGAIN_SECOND)
#define PORT_VK_SAME_DEVICE (10 * PORT_VK_AGAIN_SECOND)
#define PORT_VK_AGAIN_REST (15 * PORT_VK_AGAIN_SECOND)
#define PORT_VK_AGAIN_LONG (300 * PORT_VK_AGAIN_SECOND)      /* from then on once a minute, with another card drawing */
/* when the device was lost, when it is tried again, when the one that draws was
   opened (port_vk_milliseconds) */
static long long port_vk_lost_at, port_vk_again_at, port_vk_opened_at;
static int port_vk_losses_near;          /* losses in a row, each after the first within a minute of reopening */
static int port_vk_tries;                /* Attempts since the loss. A hang counts as a skipped first attempt. */
static unsigned long port_vk_loss_count[3];      /* devices lost, opened again, tries that failed */
static int port_vk_hangs;                /* devices that hung in this run */
static int port_vk_on_other_card;        /* another card draws than the one the game began with */
static int port_vk_was_on_other_card;    /* and did until the last opening */
static int port_vk_first_card_bad;       /* the first card came back and was no good: another one is taken first */
static long long port_vk_first_lost_at;  /* when the first card was lost */
static int port_vk_software_said;        /* the log has mentioned the 15-second retry interval */

static long long port_vk_milliseconds(void)
{
	return (long long)(port_vk_nanoseconds() / 1000000u);
}

/* A call failed. WHAT says which, RESULT how. The backend goes off.
   A loss, a shortage of memory or a hang can start recovery at present
   (the head of this file says when that is given up). A failure during
   recovery goes to port_vulkan_fail without starting another recovery.
   Always returns 0, for the caller to hand on */
static int port_vk_broke(VkResult result, char const *what)
{
	char const *again = getenv("HALO2_PORT_VULKAN_AGAIN");
	int asked = !(again && !strcmp(again, "0"));
	int const short_of = result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY;
	int const hangs = result == VK_TIMEOUT, first_hang = hangs && !port_vk_hung;
	int const same_loss = port_vulkan_state < 0 && !port_vk_trying;
	if (result == VK_ERROR_DEVICE_LOST)
		port_vk_gone = 1;
	if (first_hang)
	{
		port_vk_hangs++;
		port_vk_leave_hung();
	}
	/* Work handed in after a failed wait fails too. That is the same loss. */
	if (same_loss)
	{
		/* (a try that has begun settles what follows itself) */
		if (!first_hang || !port_vk_lost || port_vk_tries)
			return 0;
		/* The hang takes the place of the failure before it: what follows is as after a hang alone. */
		port_vk_lost = 0;
	}
	if ((result != VK_ERROR_DEVICE_LOST && !short_of && !hangs) || port_vk_lost)
		return port_vulkan_fail(what);
	/* the backend goes off, and the first try is timed */
	port_vk_shapes_no_more();
	port_vulkan_state = -1;
	port_vk_why = what;
	port_vk_lost_at = port_vk_milliseconds();
	port_vk_again_at = port_vk_lost_at + (short_of ? PORT_VK_SHORT_REST : 0);
	if (!same_loss)
	{
		port_vk_losses_near = port_vk_loss_count[1] && port_vk_lost_at - port_vk_opened_at < PORT_VK_LOSS_NEAR ?
			port_vk_losses_near + 1 : 1;
		port_vk_loss_count[0]++;
	}
	port_vk_tries = hangs;           /* (the first try, on this thread, is left out) */
	port_vk_software_said = 0;
	/* the card the game began with is remembered, to be asked for again */
	if (!port_vk_on_other_card)
	{
		/* (it was back for less than a minute after another card drew:
		   try another card first from here on) */
		port_vk_first_card_bad = port_vk_first_card_bad || (port_vk_take == PORT_VK_TAKE_FIRST && port_vk_was_on_other_card &&
			port_vk_lost_at - port_vk_opened_at < PORT_VK_LOSS_NEAR);
		port_vk_card_first = port_vk_card_open;
		port_vk_first_lost_at = port_vk_lost_at;
	}
	if (short_of)
		fprintf(stderr, "graphics: %s ran out of memory (%s: %s): what the game has there goes, and it is opened again\n",
			port_vk_card_called(&port_vk_card_open), port_vulkan_name, what);
	else if (hangs)
		fprintf(stderr, "graphics: %s has not answered for %ld seconds (%s: %s): nothing more is asked of it\n",
			port_vk_card_called(&port_vk_card_open), port_vk_patience(), port_vulkan_name, what);
	else
		fprintf(stderr, "graphics: %s was lost (%s: %s). A driver that was updated or started again does "
			"that, or a PC that slept.\n", port_vk_card_called(&port_vk_card_open), port_vulkan_name, what);
#ifdef PORT_VK_ROOM_WATCH
	if (short_of && port_vk_processor && port_vk_losses_near > 1)
		port_window_room_refused();
#endif
	/* and what follows: given up, or tried again (port_vk_lost) */
	if (hangs && (port_vk_hangs > 1 || port_vk_processor))
		fprintf(stderr, "graphics: the processor draws from here on, which is slow. A new start of the game tries %s again; if "
			"it comes back, install the card's current driver\n",
			port_vk_processor ? "it" : "the card");
	else if (asked && port_vk_losses_near < PORT_VK_LOSSES)
	{
		port_vk_lost = 1;
		fprintf(stderr, "graphics: the processor draws until %s can be opened again\n",
			port_vk_card_open.type == VK_PHYSICAL_DEVICE_TYPE_CPU ? "it" : "the card");
	}
	else if (asked)
		fprintf(stderr, "graphics: that was the %dth time, each within a minute: the processor draws from here on. A new "
			"start of the game tries the card again; if it comes back, install the card's current driver\n", port_vk_losses_near);
	else
		fprintf(stderr, "graphics: the processor draws from here on (HALO2_PORT_VULKAN_AGAIN is 0)\n");
	return 0;
}

/* Releases the command buffers and clears pending commands, counts and carried data.
   The buffers go first as even unsubmitted commands name what is destroyed next.
   A visibility test still awaiting a count takes the software count or a guess (graphics_visibility.c). */
static void port_vk_release_commands(void)
{
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyCommandPool, port_vk_pool);
	memset(port_vk_command_buffers, 0, sizeof(port_vk_command_buffers));
	memset(port_vk_ahead_buffers, 0, sizeof(port_vk_ahead_buffers));
	port_vk_commands = NULL;
	port_vk_current = 0;
#ifdef PORT_ANDROID_APP
	memset(port_vk_window_fences, 0, sizeof(port_vk_window_fences));
#endif
	port_vk_recording = port_vk_ahead_recording = 0;
	port_vk_given_since_flush = 0;
	memset(port_vk_pending, 0, sizeof(port_vk_pending));
	port_vk_finished = port_vk_submitted;
	port_vk_draws_given_last = port_vk_draw_now;
	port_vk_query_done = port_vk_query_copied = port_vk_query_reset = port_vk_query_used;
	port_vk_held.count = 0;
	port_vk_open_color = port_vk_open_depth = NULL;
	port_vk_state_forget();
	port_vk_carried.count = 0;
	port_vk_carry_busy.count = 0;
	port_vk_carry_all_busy = 0;
}

/* the textures with their blocks of memory, and the targets' images */
static void port_vk_release_images(void)
{
	int i;
	for (i = 0; i < port_vk_texture_top; i++)
		port_vk_texture_destroy(&port_vk_textures[i]);
	port_vk_texture_destroy(&port_vk_nothing);
	for (i = 0; i < PORT_VK_BLOCKS; i++)
		if (port_vk_blocks[i].memory)
			port_vk_block_free(&port_vk_blocks[i]);
	port_vk_block_megabytes = -1;
	port_vk_block_refused = 0;
	port_vk_texture_top = 0;
	memset(port_vk_texture_hints, 0, sizeof(port_vk_texture_hints));
	port_vk_destroy_target_images();
}

/* the shaders, pipelines and sets that draws use, and the rings they are
   written to */
static void port_vk_release_drawing(void)
{
	enum { channel_mask_count = sizeof(port_vk_pipelines) / sizeof(port_vk_pipelines[0]) };
	int i;
	for (i = 0; i < channel_mask_count; i++)
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipeline, port_vk_pipelines[i]);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipelineLayout, port_vk_pipeline_layout);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyShaderModule, port_vk_vertex_shader);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyShaderModule, port_vk_fragment_shader);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, port_vk_vertex_buffer);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_vertex_memory);
	port_vk_vertex_floats = NULL;
	port_vk_vertex_used = 0;
	port_vk_number_count = 0;
	port_vk_drawing = 0;
	for (i = 0; i < port_vk_shader_count; i++)
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyShaderModule, port_vk_shaders[i].module);
	free(port_vk_shaders);
	port_vk_shaders = NULL;
	port_vk_shader_count = 0;
	port_vk_shaders_gone = 0;
	for (i = 0; i < port_vk_pipeline_count; i++)
		if (port_vk_pipeline_table[i].made)
			PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipeline, port_vk_pipeline_table[i].pipeline);
	free(port_vk_pipeline_table);
	port_vk_pipeline_table = NULL;
	port_vk_pipeline_count = 0;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroySampler, port_vk_the_sampler);
	for (i = 0; i < port_vk_sampler_count; i++)
		PORT_VK_DESTROY_AND_CLEAR(vkDestroySampler, port_vk_samplers[i].sampler);
	port_vk_sampler_count = 0;
	/* (the kept sets go with their pools) */
	for (i = 0; i < PORT_VULKAN_SUBMITS; i++)
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyDescriptorPool, port_vk_descriptor_pools[i]);
	memset(port_vk_slot_sets, 0, sizeof(port_vk_slot_sets));
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, port_vk_uniform_buffer);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_uniform_memory);
	port_vk_uniform_bytes = NULL;
	port_vk_uniform_used = 0;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, port_vk_texture_staging);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_texture_staging_memory);
	port_vk_texture_staging_bytes = NULL;
	port_vk_texture_staging_used = 0;
	if (!port_vk_shapes_detached)
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipelineLayout, port_vk_pixel_layout);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyDescriptorSetLayout, port_vk_pixel_set_layout);
	if (!port_vk_shapes_detached)
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyShaderModule, port_vk_pixel_vertex);
	port_vk_pixel_ready = 0;
	port_vk_pixel_drawing = 0;
	/* (how the next device reads its texels is settled again) */
	memset(port_vk_bytes_refused, 0, sizeof(port_vk_bytes_refused));
	port_vk_texture_bytes_mode = -1;
	port_vk_texture_fours_mode = -1;
}

/* Releases the buffers, queries and compute pipelines of the visibility tests, of
   the conversions on the card (card_words.h, pixel_order.h), of the carried bytes
   and of the copies for the window */
static void port_vk_release_buffers(void)
{
	int i;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyQueryPool, port_vk_query_pool);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, port_vk_query_buffer);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_query_memory);
	port_vk_query_bytes = NULL;
	port_vk_query_state = 0;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipeline, port_vk_order_pipeline);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyShaderModule, port_vk_order_module);
	port_vk_order_state = 0;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipeline, port_vk_words_pipeline);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipelineLayout, port_vk_words_layout);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyDescriptorPool, port_vk_words_pool);
	port_vk_words_set = VK_NULL_HANDLE;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyDescriptorSetLayout, port_vk_words_set_layout);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyShaderModule, port_vk_words_module);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, port_vk_words_buffer);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_words_memory);
	port_vk_words_size = 0;
	port_vk_words_state = 0;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, port_vk_carry);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_carry_memory);
	port_vk_carry_bytes = NULL;
	port_vk_carry_state = 0;
	for (i = 0; i < PORT_VULKAN_WINDOW_COPIES; i++)
	{
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, port_vk_window_copies[i].buffer);
		PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_window_copies[i].memory);
		memset(&port_vk_window_copies[i], 0, sizeof(port_vk_window_copies[i]));
	}
}

/* Releases the render passes, fences, reserved memory and device.
   If the device hangs, the backend drops its handles without freeing
   the resources or destroying the device. */
static void port_vk_release_device(void)
{
	int i;
	for (i = 0; i < PORT_VK_STARTS * PORT_VK_STARTS; i++)
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyRenderPass, port_vk_passes[i / PORT_VK_STARTS][i % PORT_VK_STARTS]);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyRenderPass, port_vk_stencil_pass);
	port_vk_depth_format = 0;
	port_vk_depth_float = 0;
	port_vk_told_by_hand = 0;
	for (i = 0; i < PORT_VULKAN_SUBMITS; i++)
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyFence, port_vk_fences[i]);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyFence, port_vk_idle_fence);
	port_vk_idle_out = 0;
	/* (the program may end while the game's thread has the window's question
	   with the driver: port_vulkan_room, which also answers without a device) */
	pthread_mutex_lock(&port_vk_room_lock);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_room_held);
	if (!port_vk_hung)
		vkDestroyDevice(port_vk_device, NULL);
	port_vk_device = NULL;
	pthread_mutex_unlock(&port_vk_room_lock);
	port_vk_queue = NULL;
	port_vk_gone = 0;
}

/* Releases the device and its resources once work finishes or the device
   is lost. If it hangs, the backend clears its handles but leaves the
   device, its resources and its instance allocated.
   Resets the backend's device state. The settings, counts for the notes,
   program memory and loader stay. The next device reads the settings for
   texture images and their memory blocks again.
   Any handle may be 0 because a failed startup also ends here. */
static void port_vk_release(void)
{
	if (port_vk_device)
	{
		char const *what;
		VkResult waited;
		/* the shapes' threads first: they make pipelines with the passes and
		   layouts below */
		port_vk_shapes_stop();
		port_vk_code_close();
		port_vk_level_done = 0;          /* (the level's shapes again on the next device) */
		/* Never reset the fence of a flush whose wait failed. */
		if (port_vk_idle_out)
			port_vk_wait_pending();
		waited = port_vk_wait_idle(0, NULL, &what);
		if (waited == VK_TIMEOUT && !port_vk_hung)
			port_vk_leave_hung();
		/* (a lost device takes nothing more, but what it had may take a
		   moment yet to end: this wait does, the specification says) */
		else if (waited == VK_ERROR_DEVICE_LOST)
		{
			waited = vkDeviceWaitIdle(port_vk_device);
			if (waited != VK_SUCCESS && waited != VK_ERROR_DEVICE_LOST)
				port_vk_leave_hung();
		}
		else if (waited != VK_SUCCESS)
			port_vk_wait_pending();
		port_vk_window_release();
		port_vk_release_commands();
		port_vk_release_images();
		port_vk_release_drawing();
		port_vk_release_buffers();
		/* A detached compiler can still read the device and passes.
		   No new device can open in this case. */
		if (!port_vk_shapes_detached)
			port_vk_release_device();
	}
	if (port_vk_instance && !port_vk_hung)
		vkDestroyInstance(port_vk_instance, NULL);
	port_vk_instance = NULL;
	port_vk_physical = NULL;
	/* (with a thread still in the driver the calls stay as they are, and no
	   device is opened again) */
	if (port_vk_hung == 1)
		port_vk_leave_all(0);
}

int port_vulkan_lost(void)
{
	return port_vk_lost;
}

void port_vulkan_loss_counts(unsigned long counts[3])
{
	int i;
	for (i = 0; i < 3; i++)
		counts[i] = port_vk_loss_count[i];
}

/* ---- the first card asked for beside the game ----

   One question at a time, on a thread that ends with its answer: which of
   the cards the question allows can be opened (0 none, PORT_VK_TAKE_OTHER,
   PORT_VK_TAKE_FIRST). An instance of its own is asked, as the loader reads
   its drivers when one is made; the backend's own things are not touched. */
enum { PORT_VK_ASK_IDLE, PORT_VK_ASK_RUNNING, PORT_VK_ASK_ANSWERED };
static struct
{
	pthread_t thread;
	int state;
	int order[2];                        /* what is asked for, in this order (0: nothing more) */
	struct port_vk_card first;
	int answer;
	char const *why;                     /* failure of the instance or first choice */
} port_vk_ask;
/* The program may end on a thread that is not the game's (the window's close,
   the time limit's), and the game goes on drawing meanwhile: from the end's
   beginning on no new question is put. A probe already running can still
   open a device. Of the two threads one alone joins the question's (this
   lock held, which nobody holds
   for longer than a thread takes to begin or to end) */
static pthread_mutex_t port_vk_ask_lock = PTHREAD_MUTEX_INITIALIZER;
static int port_vk_ending;

/* Try to open the card with its first queue family that can draw, of the first 16, and close it again. Return 1 if it opened.
   Only startup (port_vulkan_pick) looks for a queue that can compute too. */
static int port_vk_ask_card(VkPhysicalDevice physical)
{
	VkQueueFamilyProperties families[16];
	uint32_t const family_room = sizeof(families) / sizeof(families[0]);
	VkDeviceQueueCreateInfo queue_info;
	VkDeviceCreateInfo device_info;
	VkDevice device = NULL;
	uint32_t count = 0, family;
	vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, NULL);
	if (count > family_room)
		count = family_room;
	vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families);
	for (family = 0; family < count; family++)
		if ((families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[family].queueCount)
			break;
	if (family == count)
		return 0;
	port_vk_request_queue(family, &queue_info, &device_info);
	if (vkCreateDevice(physical, &device_info, NULL, &device) != VK_SUCCESS)
		return 0;
	vkDestroyDevice(device, NULL);
	return 1;
}

static int port_vk_ask_open(VkInstance instance, int take, char const **why)
{
	unsigned passed = 0;
	for (;;)
	{
		VkPhysicalDevice physical;
		struct port_vk_card card;
		char const *none;
		int left, place = port_vk_choose(instance, take, &port_vk_ask.first, passed, &physical, &card, &left, &none);
		if (place < 0)
		{
			if (!passed)
				*why = none;
			return 0;
		}
		if (port_vk_ask_card(physical))
			return 1;
		*why = "the Vulkan device could not be opened";
		passed |= 1u << place;
	}
}

static void *port_vk_ask_main(void *unused)
{
	VkInstance instance = NULL;
	int i, version_11;
	(void)unused;
	port_vk_ask.answer = 0;
	port_vk_ask.why = "no Vulkan instance";
	if (port_vk_instance_make(&instance, &version_11) == VK_SUCCESS)
	{
		for (i = 0; i < 2 && port_vk_ask.order[i] && !port_vk_ask.answer; i++)
		{
			char const *why;
			if (port_vk_ask_open(instance, port_vk_ask.order[i], &why))
				port_vk_ask.answer = port_vk_ask.order[i];
			else if (!i)
				port_vk_ask.why = why;
		}
		vkDestroyInstance(instance, NULL);
	}
	__atomic_store_n(&port_vk_ask.state, PORT_VK_ASK_ANSWERED, __ATOMIC_RELEASE);
	return NULL;
}

/* Starts a thread to see which card can be opened. While another card draws it tries only the first.
   After a loss it allows another card after a wait, or tries another card first without that wait
   if the first came back no good. Returns 0 if the thread cannot start.
   At shutdown it returns 1 without starting a thread. */
static int port_vk_ask_begin(void)
{
	int const others = port_vk_first_card_bad || port_vk_milliseconds() - port_vk_first_lost_at >= PORT_VK_SAME_DEVICE;
	int begun = 1;
	pthread_mutex_lock(&port_vk_ask_lock);
	if (port_vk_ending)
	{
		pthread_mutex_unlock(&port_vk_ask_lock);
		return 1;
	}
	port_vk_ask.first = port_vk_card_first;
	port_vk_ask.order[0] = port_vk_lost && port_vk_first_card_bad ? PORT_VK_TAKE_OTHER : PORT_VK_TAKE_FIRST;
	port_vk_ask.order[1] = !port_vk_lost || !others ? 0 : port_vk_first_card_bad ? PORT_VK_TAKE_FIRST : PORT_VK_TAKE_OTHER;
	port_vk_ask.state = PORT_VK_ASK_RUNNING;
	if (pthread_create(&port_vk_ask.thread, NULL, port_vk_ask_main, NULL) != 0)
	{
		port_vk_ask.state = PORT_VK_ASK_IDLE;
		begun = 0;
	}
	pthread_mutex_unlock(&port_vk_ask_lock);
	return begun;
}

/* Join the probe thread and clear its state if it has answered. Return 1 if the caller can read the answer. */
static int port_vk_join_if_answered(void)
{
	int answered;
	pthread_mutex_lock(&port_vk_ask_lock);
	answered = __atomic_load_n(&port_vk_ask.state, __ATOMIC_ACQUIRE) == PORT_VK_ASK_ANSWERED;
	if (answered)
	{
		pthread_join(port_vk_ask.thread, NULL);
		port_vk_ask.state = PORT_VK_ASK_IDLE;
	}
	pthread_mutex_unlock(&port_vk_ask_lock);
	return answered;
}

/* At the program's end, wait for a running probe with up to 400 sleeps
   of five milliseconds each. A driver may hang in it. */
static void port_vk_ask_end(void)
{
	int i;
	pthread_mutex_lock(&port_vk_ask_lock);
	__atomic_store_n(&port_vk_ending, 1, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&port_vk_ask_lock);
	for (i = 0; __atomic_load_n(&port_vk_ask.state, __ATOMIC_ACQUIRE) == PORT_VK_ASK_RUNNING && i < PORT_VK_STOP_POLLS; i++)
		nanosleep(&port_vk_stop_interval, NULL);
	/* (one that is still in the driver is left there: nothing joins it, and
	   its answer is nobody's) */
	port_vk_join_if_answered();
}

int port_vulkan_on_other_card(void)
{
	return port_vk_on_other_card;
}

/* Counts failed attempts to reopen a device on the game thread since the
   last successful opening. The initial direct attempt and an attempt
   to switch back from a working replacement do not count. A hang skips
   the initial direct attempt.
   Each attempt stops the picture, so repeated failures double the delay
   up to five minutes. */
static int port_vk_answers_wrong;

/* when to ask next after a try that failed, and what the log says of it */
static void port_vk_again_later(long long now, char const *why)
{
	port_vk_loss_count[2]++;
	port_vk_again_at = now + (port_vk_tries < 5 ?
		(long long)PORT_VK_AGAIN_SECOND << (port_vk_tries - 1) : PORT_VK_AGAIN_REST);
	if (port_vk_answers_wrong > 1)
	{
		long long const rest = (long long)PORT_VK_AGAIN_REST << (port_vk_answers_wrong > 6 ? 5 : port_vk_answers_wrong - 1);
		port_vk_again_at = now + (rest < PORT_VK_AGAIN_LONG ? rest : PORT_VK_AGAIN_LONG);
	}
	if (port_vk_tries == 1)
		fprintf(stderr, "graphics: %s cannot be opened yet (%s): it is tried again every few seconds\n",
			port_vk_card_called(&port_vk_card_first), why);
	else if (!port_vk_software_said && now - port_vk_first_lost_at >= PORT_VK_SAME_DEVICE)
	{
		port_vk_software_said = 1;
		fprintf(stderr, "graphics: %s cannot be opened yet after %.0f s (%s): the processor goes on drawing, and it is "
			"asked for every 15 seconds\n", port_vk_card_called(&port_vk_card_first), (double)(now - port_vk_first_lost_at) / 1000.0,
			why);
	}
}

/* Ends the work of a replacement card that still draws, before the first one is opened again.
   Try to finish its commands, read its counts and save its images and carried bytes to memory.
   From here on the device counts as lost, so an opening that fails is tried again */
static void port_vk_leave_other_card(void)
{
	port_vk_flush(PORT_DRAIN_END);
	if (port_vulkan_state > 0)
		port_vk_images_to_memory(0, 0xffffffffu, PORT_DOWNLOAD_RETIRED, 0, NULL);
	if (port_vulkan_state > 0)
		port_vk_carry_access(0, 0xffffffffu);
	port_vk_lost = 1;
	port_vk_tries = 0;
	port_vk_software_said = 0;
	port_vk_lost_at = port_vk_milliseconds();
}

/* Restores Vulkan drawing after a successful opening and records the recovery.
   TAKE identifies the first card or a replacement. BACK means a replacement
   was drawing until now. If a replacement draws, the backend checks the
   first card again after PORT_VK_AGAIN_REST unless port_vk_first_card_bad
   tells it to keep the replacement. */
static void port_vk_opened_again(int take, int back, long long now)
{
	port_vk_was_on_other_card = port_vk_on_other_card;
	port_vk_on_other_card = take == PORT_VK_TAKE_OTHER;
	port_vk_lost = 0;
	port_vk_answers_wrong = 0;
	port_vk_opened_at = now;
	port_vk_again_at = now + PORT_VK_AGAIN_REST;
	port_vk_loss_count[1]++;
	/* Start a new memory epoch. Missing textures are filled as draws need them
	   (graphics_target.h's port_memory_changes). */
	port_memory_changes();
	port_vulkan_state = 1;
	if (port_vk_on_other_card)
		fprintf(stderr, "graphics: another graphics card draws (%s) after %.1f s, at try %d%s\n", port_vulkan_name,
			(double)(now - port_vk_lost_at) / 1000.0, port_vk_tries, port_vk_first_card_bad ? "" :
			": the first one is asked for every 15 seconds and draws again once it is there");
	else if (back)
		fprintf(stderr, "graphics: the first graphics card is there again and draws (%s), after %.1f s\n", port_vulkan_name,
			(double)(now - port_vk_first_lost_at) / 1000.0);
	else
		fprintf(stderr, "graphics: %s is open again (%s) after %.1f s, at try %d\n",
			port_vk_card_called(&port_vk_card_open), port_vulkan_name, (double)(now - port_vk_lost_at) / 1000.0, port_vk_tries);
}

/* Releases what a failed opening left, and settles when the next try is made and which card comes first. Another card,
   where there is one, comes first from here on in two cases. The first card failed while a replacement had been drawing
   (BACK), or it failed at a later try, ten seconds or more after its loss. With BACK the next try comes at once. */
static void port_vk_not_opened(int take, int back, long long now)
{
	port_vk_release();
	if (back)
	{
		port_vk_first_card_bad = 1;
		port_vk_on_other_card = 0;
	}
	else if (take == PORT_VK_TAKE_FIRST && port_vk_tries > 1 && now - port_vk_first_lost_at >= PORT_VK_SAME_DEVICE)
		port_vk_first_card_bad = 1;
	/* (the initial direct try has no probe answer before it) */
	port_vk_answers_wrong += !back && port_vk_tries > 1;
	port_vk_again_later(now, port_vk_why);
	if (back)
		port_vk_again_at = now;
}

/* The device made again, on the game's thread between two frames: the card the
   game began with, or another one (TAKE). Also when that first card is back while
   another one draws: then what the other one holds is saved first */
static void port_vk_open_again(int take)
{
	int const back = !port_vk_lost;      /* switching back from a working replacement card */
	/* (opening a device takes a while: the blanks of a stop) */
	port_stop_begin();
	/* what the software path was given meanwhile is in the memory before
	   an image or a texture is made from it */
	port_raster_wait(PORT_STEP_BACKEND);
	pthread_mutex_lock(&port_vulkan_lock);
	/* (the program's end had the lock before: what it let go stays so) */
	if (!__atomic_load_n(&port_vk_ending, __ATOMIC_ACQUIRE))
	{
		if (back)
			port_vk_leave_other_card();
		/* the old device goes, the new one is opened */
		port_vk_tries++;
		port_vk_release();
		port_vk_take = take;
		if (!port_vk_hung && port_vulkan_start())
			port_vk_opened_again(take, back, port_vk_milliseconds());
		else
			port_vk_not_opened(take, back, port_vk_milliseconds());
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	port_stop_end();
}

/* Releases resources when Vulkan shuts down and tries to restore drawing
   after a device loss. The game thread calls this in port_present_complete
   (graphics_present.c). For a direct swap that is part of the present.
   For a queued swap it waits until the reader gives back the device.
   When a retry is due, the game thread opens the device directly or asks
   a worker to check which card can open. The game thread acts on the
   answer at a later present. While a replacement draws, it checks for
   the original card unless port_vk_first_card_bad is set. */
void port_vulkan_again(void)
{
	long long const now = port_vk_lost || port_vk_on_other_card ? port_vk_milliseconds() : 0;
	int state, answer;
	if (__atomic_load_n(&port_vk_ending, __ATOMIC_ACQUIRE))
		return;                          /* (the program ends on another thread) */
	/* off for good: what it had of the device goes (often it went off because
	   the memory was full). A device that hangs is forgotten before another
	   one is asked for */
	if ((!port_vk_lost || port_vk_hung) && port_vulkan_state < 0 && port_vk_instance)
	{
		port_stop_begin();
		pthread_mutex_lock(&port_vulkan_lock);
		port_vk_release();
		pthread_mutex_unlock(&port_vulkan_lock);
		port_stop_end();
		return;
	}
	if (port_vk_hung && (port_vk_lost || port_vk_on_other_card))
	{
		port_vk_lost = port_vk_on_other_card = 0;
		fprintf(stderr, "graphics: the card's driver keeps a thread of the port as well: the processor draws from here on\n");
	}
	/* nothing to ask for: the first card draws, another keeps its place,
	   or none will draw any more. */
	if (!port_vk_lost && (!port_vk_on_other_card || port_vk_first_card_bad || port_vulkan_state <= 0))
		return;
	if (port_vk_lost && !port_vk_tries)
	{
		if (now < port_vk_again_at)
			return;                      /* (short of memory: a moment later) */
		/* Try a replacement first if one was drawing or the first card
		   proved unreliable. Otherwise try the first card. */
		port_vk_open_again(port_vk_on_other_card || port_vk_first_card_bad ? PORT_VK_TAKE_OTHER : PORT_VK_TAKE_FIRST);
		return;
	}
	state = __atomic_load_n(&port_vk_ask.state, __ATOMIC_ACQUIRE);
	if (state == PORT_VK_ASK_IDLE && now >= port_vk_again_at && !port_vk_ask_begin() && port_vk_lost)
		port_vk_open_again(port_vk_ask.order[0]);        /* (no thread to ask on) */
	if (state != PORT_VK_ASK_ANSWERED || !port_vk_join_if_answered())
		return;
	answer = port_vk_ask.answer;
	if (!port_vk_lost)
	{
		/* another card draws meanwhile */
		if (answer == PORT_VK_TAKE_FIRST)
			port_vk_open_again(answer);
		else
			port_vk_again_at = now + (now - port_vk_first_lost_at < PORT_VK_AGAIN_LONG ? 1 : 4) * PORT_VK_AGAIN_REST;
	}
	else if (answer)
		port_vk_open_again(answer);
	else
	{
		port_vk_tries++;
		port_vk_again_later(now, port_vk_ask.why);
	}
}

/* The program's end. Try to finish the work and release the device.

   A closed window ends the program on a thread of its own while the game's goes on
   drawing. Without the backend's lock the program would end with threads inside the
   driver and commands out, while the driver's own exit-time functions run, and
   without the window's it would free the picture that the window reads. The
   locks share a deadline on the steady clock, two seconds away on a card.

   If the display is lost, the window's library can end the program on the
   thread showing the picture. For a Vulkan copy that thread either holds
   the window lock itself or shows the picture for the reader, which holds
   the lock until the picture comes back. Neither can wait for that lock.

   A driver that draws on this PC's processor gets up to ten seconds. On a slow or busy PC
   it can take longer than two to compile one draw's shaders. Taking its data away meanwhile
   can crash the compiler. The same deadline applies to pending work on a processor device
   that was given up. */
#define PORT_VK_END_SECONDS 10
static void port_vulkan_stop(void)
{
	struct timespec until, now;
	int const take_window_lock = !port_vk_window_held && !port_second_showing;
	long const asked = port_vk_patience();
	port_vk_ask_end();
	clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_sec += !port_vk_processor ? 2 : asked <= 0 || asked > PORT_VK_END_SECONDS ? PORT_VK_END_SECONDS :
		asked < 2 ? 2 : asked;
	if (take_window_lock && pthread_mutex_clocklock(&port_vk_window_lock, CLOCK_MONOTONIC, &until) != 0)
		return;
	if (pthread_mutex_clocklock(&port_vulkan_lock, CLOCK_MONOTONIC, &until) != 0)
	{
		if (take_window_lock)
			pthread_mutex_unlock(&port_vk_window_lock);
		return;
	}
	while (port_vk_left_at_work.count && vkWaitForFences(port_vk_left_at_work.device, port_vk_left_at_work.count,
		port_vk_left_at_work.fences, 1, PORT_VK_WAIT_PIECE) == VK_TIMEOUT)
	{
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (now.tv_sec > until.tv_sec || (now.tv_sec == until.tv_sec && now.tv_nsec >= until.tv_nsec))
			break;
	}
	port_vk_left_at_work.count = 0;
	/* Try to finish any outstanding commands and stop the pipeline workers
	   before the driver's own exit-time functions run. */
	if (port_vulkan_state < 0 && port_vk_instance)
		port_vk_release();
	if (port_vulkan_state > 0)
	{
		port_vk_flush(PORT_DRAIN_END);
		port_vk_release();
		port_vulkan_state = -1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	if (take_window_lock)
		pthread_mutex_unlock(&port_vk_window_lock);
}
