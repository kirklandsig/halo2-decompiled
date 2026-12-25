/* port/graphics/vulkan/queries.h: the visibility tests' pixel counts */

/* ---- the visibility tests' queries ----

   While a visibility test counts (graphics_visibility.c), each draw command
   has an occlusion query around it; the query's result is the pixels of that
   part of the draw that passed the depth and stencil tests (and were not
   discarded by the shader's alpha test). The results are read when the
   host device has finished the commands (port_vk_flush), and go to the
   test the query counted for. */

/* a wait for everything the host device was given (port_vk_flush) keeps
   the game from making its next frame while the host device draws the last
   ones, so the notes count these waits by what asked, with their time: the
   present (with the check), a ring used up, the visibility tests' queries,
   an image copied back to the memory, an image's own staging still being
   copied, the bytes carried between images that share memory, an image or
   its framebuffer let go, a texture let go, a buffer made larger, a frame
   read back (port_vulkan_sync), the end */
enum
{
	PORT_DRAIN_PRESENT, PORT_DRAIN_RING, PORT_DRAIN_QUERIES, PORT_DRAIN_COPY_BACK, PORT_DRAIN_STAGING, PORT_DRAIN_CARRIED,
	PORT_DRAIN_IMAGE, PORT_DRAIN_TEXTURE, PORT_DRAIN_BUFFER, PORT_DRAIN_SYNC, PORT_DRAIN_END, PORT_DRAINS
};
static char const *const port_vk_drain_names[PORT_DRAINS] = {
	"the present", "a ring used up", "visibility tests", "an image copied back", "an image's staging", "carried bytes",
	"an image let go", "a texture let go", "a buffer made larger", "a frame read back", "the end"
};
/* the same for the log's lines about slow frames (graphics_slow.c), for a
   player who knows nothing of the device */
static char const *const port_vk_drain_words[PORT_DRAINS] = {
	"the finished picture was asked for", "its room for triangles and textures was used up", "a count of seen pixels",
	"a picture the game reads", "a picture still on its way to it", "a picture's bytes used in another shape",
	"a picture given up", "a texture given up", "a larger buffer", "the picture for the check", "the end"
};
static unsigned long port_vk_drain_count[PORT_DRAINS];
static uint64_t port_vk_drain_ns[PORT_DRAINS];
static int port_vk_flush(int why);

enum { PORT_VK_FOR_CARD, PORT_VK_FOR_BOTH, PORT_VK_FOR_PROCESSOR };
static int port_vk_host_buffer(VkDeviceSize size, VkFlags usage, int use, VkBuffer *buffer, VkDeviceMemory *memory,
	unsigned char **bytes);
static void port_vk_to_read(VkDeviceMemory memory);

/* the pool, made when a test first counts; 0 when the host device refuses
   it (the draws of a test are then the software path's) */
static int port_vk_queries_ready(void)
{
	VkQueryPoolCreateInfo info;
	/* (a card that does not count exactly says only whether any pixel
	   passed: the game reads how many) */
	if (port_vk_query_state == 0 && !port_vk_query_precise)
	{
		port_vk_query_state = -1;
		port_graphics_note("graphics: the host device does not count a visibility test's pixels exactly: its draws are the "
			"software path's");
	}
	if (port_vk_query_state == 0)
	{
		memset(&info, 0, sizeof(info));
		info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
		info.queryType = VK_QUERY_TYPE_OCCLUSION;
		info.queryCount = PORT_VULKAN_QUERIES;
		port_vk_query_state = vkCreateQueryPool(port_vk_device, &info, NULL, &port_vk_query_pool) == VK_SUCCESS ? 1 : -1;
		if (port_vk_query_state < 0)
			port_graphics_note("graphics: the host device made no occlusion queries: a visibility test's draws are the "
				"software path's");
		else if (!port_vk_host_buffer(PORT_VULKAN_QUERIES * sizeof(uint64_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
			PORT_VK_FOR_PROCESSOR, &port_vk_query_buffer, &port_vk_query_memory, &port_vk_query_bytes))
			port_vk_query_bytes = NULL;
	}
	return port_vk_query_state > 0;
}

static void port_vk_queries_finished(void);
/* whether every query of the pool holds a count not read yet, the
   finished ones read first */
static int port_vk_queries_full(void)
{
	if (port_vk_query_used - port_vk_query_done >= PORT_VULKAN_QUERIES)
		port_vk_queries_finished();
	return port_vk_query_used - port_vk_query_done >= PORT_VULKAN_QUERIES;
}

/* the queries after the last one used are reset in the commands being recorded,
   outside a pass: as many as a frame may use, and no further than the counts
   are read */
static void port_vk_queries_reset(void)
{
	uint64_t const free = port_vk_query_done + PORT_VULKAN_QUERIES, wanted = port_vk_query_used + PORT_VULKAN_QUERIES_AHEAD;
	uint64_t const end = wanted < free ? wanted : free;
	while (port_vk_query_state > 0 && port_vk_query_reset < end)
	{
		uint32_t const first = (uint32_t)(port_vk_query_reset % PORT_VULKAN_QUERIES);
		uint32_t const some = end - port_vk_query_reset < PORT_VULKAN_QUERIES - first ?
			(uint32_t)(end - port_vk_query_reset) : PORT_VULKAN_QUERIES - first;
		vkCmdResetQueryPool(port_vk_commands, port_vk_query_pool, first, some);
		port_vk_query_reset += some;
	}
}

/* the next query, for the test with this serial; -1 when none counts or the
   pool is used up (the caller has the host device finish first) */
static int port_vk_query_reserve(unsigned long serial)
{
	int query;
	if (!serial || port_vk_query_state <= 0 || port_vk_queries_full())
		return -1;
	if (port_vk_query_used == port_vk_query_reset)
	{
		port_vk_close_pass();
		port_vk_queries_reset();
	}
	query = (int)(port_vk_query_used++ % PORT_VULKAN_QUERIES);
	port_vk_query_serial[query] = serial;
	port_vk_query_number[query] = port_vk_submitted + 1;
	port_visibility_query_made(serial);
	return query;
}

/* before the recorded commands are ended: the results of the
   queries in them copied into the counts' memory, by the host device after
   it has drawn them (outside a pass) */
static void port_vk_queries_copy(void)
{
	VkMemoryBarrier barrier;
	if (port_vk_query_copied == port_vk_query_used)
		return;
	while (port_vk_query_bytes && port_vk_query_copied != port_vk_query_used)
	{
		unsigned first = (unsigned)(port_vk_query_copied % PORT_VULKAN_QUERIES), some;
		some = port_vk_query_used - port_vk_query_copied < PORT_VULKAN_QUERIES - first ?
			(unsigned)(port_vk_query_used - port_vk_query_copied) : PORT_VULKAN_QUERIES - first;
		vkCmdCopyQueryPoolResults(port_vk_commands, port_vk_query_pool, first, some, port_vk_query_buffer,
			first * sizeof(uint64_t), sizeof(uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
		port_vk_query_copied += some;
	}
	port_vk_query_copied = port_vk_query_used;
	if (!port_vk_query_bytes)
		return;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0,
		NULL, 0, NULL);
}

/* the queries not read yet up to END (a number, not a place in the pool),
   once the host device has finished them: each one's pixels to its test */
static void port_vk_queries_read_to(uint64_t end)
{
	uint64_t results[PORT_VULKAN_QUERIES];
	while (port_vk_query_done != end && port_vk_query_state > 0)
	{
		/* as far as the pool goes on in one piece */
		unsigned first = (unsigned)(port_vk_query_done % PORT_VULKAN_QUERIES), i, some;
		some = end - port_vk_query_done < PORT_VULKAN_QUERIES - first ? (unsigned)(end - port_vk_query_done) :
			PORT_VULKAN_QUERIES - first;
		port_vk_query_done += some;
		if (port_vk_query_bytes)
		{
			port_vk_to_read(port_vk_query_memory);
			memcpy(results, port_vk_query_bytes + first * sizeof(uint64_t), some * sizeof(uint64_t));
		}
		else if (vkGetQueryPoolResults(port_vk_device, port_vk_query_pool, first, some, sizeof(results), results,
			sizeof(results[0]), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) != VK_SUCCESS)
		{
			port_graphics_note("graphics: the host device gave no occlusion query results: those visibility tests keep the "
				"software path's count");
			continue;
		}
		for (i = 0; i < some; i++)
			port_visibility_query_read(port_vk_query_serial[first + i], (unsigned long)results[i]);
	}
}

/* every query recorded, once the host device has finished everything */
static void port_vk_queries_read(void)
{
	port_vk_queries_read_to(port_vk_query_used);
}

/* the submissions the host device has finished by now, asked
   of their fences with no wait */
static void port_vk_finished_look(void)
{
	int k;
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k] && vkGetFenceStatus(port_vk_device, port_vk_fences[k]) == VK_SUCCESS)
		{
			port_vk_pending[k] = 0;
			if (port_vk_finished < port_vk_numbers[k])
				port_vk_finished = port_vk_numbers[k];
		}
}

/* the queries of the submissions finished by now, read */
static void port_vk_queries_finished(void)
{
	uint64_t end = port_vk_query_done;
	if (end == port_vk_query_used)
		return;
	port_vk_finished_look();
	while (end != port_vk_query_used && port_vk_query_number[end % PORT_VULKAN_QUERIES] <= port_vk_finished)
		end++;
	port_vk_queries_read_to(end);
}

void port_vulkan_queries_look(void)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
		port_vk_queries_finished();
	pthread_mutex_unlock(&port_vulkan_lock);
}

static int port_vk_wait_number(uint64_t number);

/* An image's view. Where the processor draws, the driver holds its one lock
   while it draws what it was given, and this call waits for that lock inside
   the driver. The first time a level is seen that is many seconds, in which
   nobody answers for the window, and a desktop asks the player whether to end
   the program. So that wait is made here first, where the window is answered */
static VkResult port_vk_create_view(VkImageViewCreateInfo const *info, VkImageView *view)
{
	uint64_t last = 0;
	int k;
	if (port_vk_processor)
	{
		port_vk_finished_look();
		for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
			if (port_vk_pending[k] && port_vk_numbers[k] > last)
				last = port_vk_numbers[k];
		if (!port_vk_wait_number(last))
			return VK_ERROR_DEVICE_LOST;
	}
	return vkCreateImageView(port_vk_device, info, NULL, view);
}

/* the counts of one test, with no longer a wait than they need. The game reads a count two frames
   after its test (visibility_slots_read_results), and the device's own frames are never more than
   two submissions apart: by then the test's commands are finished, and only their results have not
   been taken. So first what is finished is read; then, if one of the test's queries is still out,
   the submission that holds it is waited for alone; and only a query still being recorded (a count
   asked for in the frame of its test) needs everything given. Every answer is the test's own count. */
static unsigned long port_vk_query_settles[PORT_VULKAN_SETTLES];
static unsigned long port_vk_texture_lets[PORT_VULKAN_SETTLES + 1];   /* for the notes: textures let go (port_vk_texture_settle) */

void port_vulkan_queries_settle(unsigned long serial)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0 && port_vk_query_done != port_vk_query_used)
	{
		uint64_t last;
		int how = 0;
		port_vk_queries_finished();
		/* the test's last query still out */
		for (last = port_vk_query_used; last != port_vk_query_done; last--)
			if (port_vk_query_serial[(last - 1) % PORT_VULKAN_QUERIES] == serial)
				break;
		if (last != port_vk_query_done)
		{
			how = 1;
			if (port_vk_wait_number(port_vk_query_number[(last - 1) % PORT_VULKAN_QUERIES]))
				port_vk_queries_finished();
			else
			{
				how = 2;
				port_vk_flush(PORT_DRAIN_QUERIES);
			}
		}
		port_vk_query_settles[how]++;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_waits_of(struct port_vulkan_waits *out)
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(out->settles, port_vk_query_settles, sizeof(out->settles));
	memcpy(out->lets, port_vk_texture_lets, sizeof(out->lets));
	for (i = 0; i < PORT_DRAINS && i < PORT_VULKAN_DRAINS; i++)
	{
		out->names[i] = port_vk_drain_names[i];
		out->drains[i] = port_vk_drain_count[i];
		out->milliseconds[i] = (unsigned long)(port_vk_drain_ns[i] / 1000000u);
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

int port_vulkan_queries_precise(void)
{
	return port_vulkan_state > 0 && port_vk_query_precise;
}
