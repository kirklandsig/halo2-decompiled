/* port/graphics/vulkan/queries.h: Collects pixel counts for visibility tests and tracks waits for the card by cause.

   Start at port_vk_query_reserve. While a visibility test runs (graphics_visibility.c), each draw command
   gets an occlusion query. It counts pixels that pass the depth and stencil tests and survive the shader.
   port_vk_queries_copy records commands to copy the results when a results buffer is available.
   port_vk_queries_finished gives each count to its test once the card finishes the submission.
   Start at port_vulkan_queries_settle to see what the game waits for when it asks for one test's count. */

/* ---- waits for everything the card was given ----

   Such a wait (port_vk_flush) keeps the game from its next frame while the card draws the last ones. So the notes count
   them, with their time, by what asked. The two tables of names below are in this order.
   PORT_DRAIN_PRESENT counts waits at present with the check enabled. PORT_DRAIN_IMAGE includes
   waits to release a framebuffer. PORT_DRAIN_SYNC counts waits in port_vulkan_sync before a readback. */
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
static int port_vk_wait_number(uint64_t number);

/* what a test's counts, or a texture that is to go, had to wait for: nothing, the one submission that matters, or
   everything the card was given */
enum { PORT_VK_WAITED_NONE, PORT_VK_WAITED_ONE, PORT_VK_WAITED_ALL };
static unsigned long port_vk_query_settles[PORT_VULKAN_SETTLES];
/* The last slot counts textures released while a draw might still read them.
   port_vk_texture_may_still_be_read should always return 0 at release. */
static unsigned long port_vk_texture_lets[PORT_VULKAN_SETTLES + 1];

/* ---- the queries ---- */

/* who reads and writes a buffer in the PC's memory (port_vk_host_buffer) */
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
/* Returns 1 if every pool slot is still in use after reading the finished queries.
   A slot stays in use from reservation until its result is read. */
static int port_vk_queries_full(void)
{
	if (port_vk_query_used - port_vk_query_done >= PORT_VULKAN_QUERIES)
		port_vk_queries_finished();
	return port_vk_query_used - port_vk_query_done >= PORT_VULKAN_QUERIES;
}

struct port_vk_query_span
{
	uint32_t first, count;
};

/* Returns the first contiguous stretch of pool slots for absolute query numbers [start, end). */
PORT_VK_INLINE struct port_vk_query_span port_vk_query_span_of(uint64_t start, uint64_t end)
{
	uint32_t const first = (uint32_t)(start % PORT_VULKAN_QUERIES);
	uint32_t const left = PORT_VULKAN_QUERIES - first;
	return (struct port_vk_query_span){ first, end - start < left ? (uint32_t)(end - start) : left };
}

/* Records the reset that a query needs before it is used again. It covers the queries up to
   PORT_VULKAN_QUERIES_AHEAD past the last one used, which is more than a frame's tests draw.
   It stops before a query whose count is not read yet. No render pass may be open, as a reset
   cannot be inside one */
static void port_vk_queries_reset(void)
{
	uint64_t const reset_limit = port_vk_query_done + PORT_VULKAN_QUERIES;
	uint64_t const wanted = port_vk_query_used + PORT_VULKAN_QUERIES_AHEAD;
	uint64_t const end = wanted < reset_limit ? wanted : reset_limit;
	while (port_vk_query_state > 0 && port_vk_query_reset < end)
	{
		struct port_vk_query_span const span = port_vk_query_span_of(port_vk_query_reset, end);
		vkCmdResetQueryPool(port_vk_commands, port_vk_query_pool, span.first, span.count);
		port_vk_query_reset += span.count;
	}
}

/* Reserves the next query for the test with this serial and returns its pool slot.
   Returns -1 if no test is counting, the pool is unavailable or the pool is full.
   Only devices with precise counts get a pool, so every reserved query uses VK_QUERY_CONTROL_PRECISE_BIT.
   Before recording a test's draw, port_vk_draw_some checks port_vk_queries_full
   and waits for the card if it needs room. */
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

/* the card copies the results of the queries just recorded into the counts'
   memory, once it has drawn them: recorded last, outside a pass and before
   port_vk_host_reads, whose barrier lets the processor read them */
static void port_vk_queries_copy(void)
{
	if (port_vk_query_copied == port_vk_query_used)
		return;
	while (port_vk_query_bytes && port_vk_query_copied != port_vk_query_used)
	{
		struct port_vk_query_span const span = port_vk_query_span_of(port_vk_query_copied, port_vk_query_used);
		vkCmdCopyQueryPoolResults(port_vk_commands, port_vk_query_pool, span.first, span.count, port_vk_query_buffer,
			span.first * sizeof(uint64_t), sizeof(uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
		port_vk_query_copied += span.count;
	}
	port_vk_query_copied = port_vk_query_used;
}

/* each query's pixels to its test, stopping before the query numbered END
   (not a place in the pool): the card has finished them */
static void port_vk_queries_read_to(uint64_t end)
{
	uint64_t results[PORT_VULKAN_QUERIES];
	while (port_vk_query_done != end && port_vk_query_state > 0)
	{
		struct port_vk_query_span const span = port_vk_query_span_of(port_vk_query_done, end);
		unsigned i;
		port_vk_query_done += span.count;
		if (port_vk_query_bytes)
		{
			port_vk_to_read(port_vk_query_memory);
			memcpy(results, port_vk_query_bytes + span.first * sizeof(uint64_t), span.count * sizeof(uint64_t));
		}
		else if (vkGetQueryPoolResults(port_vk_device, port_vk_query_pool, span.first, span.count, sizeof(results), results,
			sizeof(results[0]), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) != VK_SUCCESS)
		{
			port_graphics_note("graphics: the host device gave no occlusion query results: those visibility tests keep the "
				"software path's count");
			continue;
		}
		for (i = 0; i < span.count; i++)
			port_visibility_query_read(port_vk_query_serial[span.first + i], (unsigned long)results[i]);
	}
}

/* Tries to read all outstanding queries into their visibility tests once the card has finished everything. */
static void port_vk_queries_read(void)
{
	port_vk_queries_read_to(port_vk_query_used);
}

/* which submissions the card has finished by now, asked of their fences with
   no wait */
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

/* the queries of the submissions finished by now, read without waiting on a fence */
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

/* Collects the pixel counts for one visibility test. The game normally reads
   them two frames later (visibility_slots_read_results), when the card has
   usually finished most of the work.
   Read finished queries first. If the test still has outstanding queries,
   wait for the submission that contains its last one. A request in the
   same frame can arrive while that query is still being recorded.
   If the submission has not gone to the card yet or the wait fails,
   try to submit and wait for all outstanding work. */
void port_vulkan_queries_settle(unsigned long serial)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0 && port_vk_query_done != port_vk_query_used)
	{
		uint64_t last;
		int how = PORT_VK_WAITED_NONE;
		port_vk_queries_finished();
		/* the test's last query still out */
		for (last = port_vk_query_used; last != port_vk_query_done; last--)
			if (port_vk_query_serial[(last - 1) % PORT_VULKAN_QUERIES] == serial)
				break;
		if (last != port_vk_query_done)
		{
			how = PORT_VK_WAITED_ONE;
			if (port_vk_wait_number(port_vk_query_number[(last - 1) % PORT_VULKAN_QUERIES]))
				port_vk_queries_finished();
			else
			{
				how = PORT_VK_WAITED_ALL;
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

/* Whether the active device supports exact pixel counts.
   The query pool is created separately on first use. */
int port_vulkan_queries_precise(void)
{
	return port_vulkan_state > 0 && port_vk_query_precise;
}
