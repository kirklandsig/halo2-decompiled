/* Included by vulkan_test.c. Run python3 -B port/graphics/host/vulkan_test.py.

   Each draw sees the picture the game asked for, even if the next draw changes it.
   The card can finish late without losing the bytes or objects it still needs.
   An unchanged cached texture needs no new upload. A later draw can retry
   a missing texture. A replacement card gets its pictures from game memory.
   Everything the device made goes back exactly once.

   Steps follow texture_cache_level_begin_load and texture_cache_block_delete,
   fixup_group_is_busy, texture_cache_empty_everything and the menu's read of
   its own back buffer. A lock and its write are one step. After a busy check
   the page can hold another bitmap or vertex data. A change of level can
   follow only a present. The game thread waits for queued calls before
   changing their inputs (graphics_calls_after.c). The card can still be busy.

   The test supplies texture staging space before the first step. It never
   tries to create a uniform buffer. */
#include "../graphics_second.h"

enum action
{
	draw, smaller, opaque, write_pixels, replace_bitmap, vertices, level,
	paint, paint_small, read_and_paint, present, finish, lose,
	fail_image, fail_memory, fail_bind, fail_view, fail_end, fail_wait,
	evict, evict_end, evict_wait, target_image, target_memory, target_view, target_frame, target_buffer,
	no_carry, unsupported, reset_frame, reset_flush, reset_close, actions
};
static char const *const description[] = {
	"draw", "smaller", "opaque", "lock and write", "replace bitmap", "reuse for vertices", "next level",
	"paint", "paint small", "read and paint", "present", "finish oldest", "lose and reopen",
	"no image", "no memory", "bind fails", "no view", "end fails", "wait fails",
	"evict", "evict with a failed end", "evict with a failed wait", "no target image", "no target memory",
	"no target view", "no framebuffer", "no transfer buffer", "no carry buffer", "unsupported depth",
	"frame reset fails", "flush reset fails", "reset fails during recovery"
};

enum { depth_limit = 8, bytes_a_row = 64, rows = 2, bytes = rows * bytes_a_row, handles = 96 };
struct path { int length; unsigned char steps[depth_limit]; };
static struct path path;
static int threaded, parts;
static enum action fault;
static VkResult reset_error;
static VkFence expected_reset;
static BYTE *pixels, wanted[rows];
static DWORD physical;
static struct D3DTexture bitmap;
static void require(int good, char const *rule)
{
	if (good)
		return;
	fprintf(stderr, "FAIL vulkan %s (thread %d, ring parts %d)", rule, threaded, parts);
	if (reset_error)
		fprintf(stderr, " reset error %d", reset_error);
	for (int i = 0; i < path.length; i++)
	{
		if (path.steps[i] == reset_close)
			fprintf(stderr, " / %s", i && path.steps[i - 1] == draw ? "flush wait fails" : "lose card");
		fprintf(stderr, " / %s", description[path.steps[i]]);
	}
	fprintf(stderr, " / shutdown\n");
	exit(1);
}

/* The real watch can forward submissions to a driver. Here each row is a solid
   gray and the card runs only copies, reads and solid writes. Handles can
   repeat after the card closes. Keep the memory binding until the object goes. */
struct object
{
	int live, parent, opaque, submitted;
	VkDeviceSize offset;
	BYTE data[bytes];
};
static struct object objects[handles];
static int last;
static int make(int parent)
{
	require(++last < handles, "room for handles");
	objects[last] = (struct object){ .live = 1, .parent = parent };
	return last;
}

static void PORT_VKAPI drop(VkDevice device, uint64_t id, void const *allocator)
{
	require(id <= last && objects[id].live, "only a live object can go");
	for (int i = 1; i <= last; i++)
		require(!objects[i].live || objects[i].parent != id, "release the child first");
	objects[id].live = 0;
}

static VkResult PORT_VKAPI new_image(VkDevice device, VkImageCreateInfo const *info, void const *a, VkImage *id)
{
	if (fault == fail_image || fault == target_image)
	{
		*id = handles;
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	*id = make(0);
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI new_view(VkDevice device, VkImageViewCreateInfo const *info, void const *a, VkImageView *id)
{
	if (fault == fail_view || fault == target_view)
	{
		*id = handles;
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	*id = make(info->image);
	objects[*id].opaque = info->components.a == VK_COMPONENT_SWIZZLE_ONE;
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI new_framebuffer(VkDevice device, VkFramebufferCreateInfo const *info, void const *a,
	VkFramebuffer *id)
{
	if (fault == target_frame)
	{
		*id = handles;
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	*id = make(*info->pAttachments);
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI make_buffer(VkDevice device, VkBufferCreateInfo const *info, void const *a, VkBuffer *id)
{
	if (fault == target_buffer || (fault == no_carry && info->size == PORT_VULKAN_CARRY_BYTES))
	{
		*id = handles;
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	*id = make(0);
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI new_memory(VkDevice device, VkMemoryAllocateInfo const *info, void const *a, VkDeviceMemory *id)
{
	if (fault == fail_memory || fault == target_memory)
	{
		*id = handles;
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	*id = make(0);
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI bind_memory(VkDevice device, uint64_t id, VkDeviceMemory memory, VkDeviceSize at)
{
	if (fault == fail_bind)
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	require(memory <= last && objects[memory].live, "a binding needs live memory");
	for (int i = 1; i <= last; i++)
		require(!objects[i].live || objects[i].parent != memory || objects[i].offset != at,
			"two images cannot take the same place in a block");
	objects[id].offset = at;
	objects[id].parent = memory;
	return VK_SUCCESS;
}

static BYTE staging[PORT_VULKAN_SUBMITS * PORT_VULKAN_STAGING_BYTES], carry[PORT_VULKAN_CARRY_BYTES];
static VkResult PORT_VKAPI map_memory(VkDevice device, VkDeviceMemory id, VkDeviceSize at, VkDeviceSize size,
	VkFlags flags, void **mapped)
{
	*mapped = port_vk_carry && objects[port_vk_carry].parent == id ? carry : objects[id].data;
	return VK_SUCCESS;
}

/* Each copy reads at completion. Save a second copy of host-written staging
   bytes at recording to detect changes that persist until completion.
   The carry buffer can have earlier commands writing its source. */
enum operation { upload, download, copy_image, sample, fill };
struct command
{
	enum operation op;
	int src, dst, offset, size;
	BYTE saved[bytes];
};
struct recording
{
	int count;
	struct command commands[6 * depth_limit];
};
static struct recording streams[1 + 2 * PORT_VULKAN_SUBMITS];
static struct batch
{
	int fence, first, second;
} queue[PORT_VULKAN_SUBMITS + 1];
static int pending;

static struct command *record(VkCommandBuffer buffer, enum operation op, int src, int dst, int offset, int height)
{
	struct recording *stream = &streams[(uintptr_t)buffer];
	require(stream->count < 6 * depth_limit && height <= rows, "room for commands");
	struct command *c = &stream->commands[stream->count++];
	*c = (struct command){ op, src, dst, offset, height * bytes_a_row };
	return c;
}

static BYTE *buffer_bytes(int id, int at)
{
	if (id == port_vk_texture_staging)
		return staging + at;
	if (id == port_vk_carry)
		return carry + at;
	return objects[objects[id].parent].data + at;
}

static void PORT_VKAPI to_image(VkCommandBuffer buffer, VkBuffer from, VkImage to, uint32_t layout, uint32_t n,
	VkBufferImageCopy const *region)
{
	struct command *c = record(buffer, upload, from, to, region->bufferOffset, region->imageExtent.height);
	memcpy(c->saved, buffer_bytes(from, c->offset), c->size);
}

static void PORT_VKAPI from_image(VkCommandBuffer buffer, VkImage from, uint32_t layout, VkBuffer to, uint32_t n,
	VkBufferImageCopy const *region)
{
	record(buffer, download, from, to, region->bufferOffset, region->imageExtent.height);
}

static void PORT_VKAPI between_images(VkCommandBuffer buffer, VkImage from, uint32_t old, VkImage to, uint32_t layout,
	uint32_t n, VkImageCopy const *region)
{
	record(buffer, copy_image, from, to, 0, region->extent.height);
}

/* Lost work can be discarded once the device is idle. Its objects must last until then too. */
static void execute(int index, int lost)
{
	struct recording *stream = &streams[index];
	for (int i = 0; i < stream->count; i++)
	{
		struct command *c = &stream->commands[i];
		struct object *src = &objects[c->src], *dst = &objects[c->dst];
		require(src->live && dst->live, "commands keep their objects until completion");
		if (lost)
			continue;
		switch (c->op)
		{
		case upload:
		{
			BYTE *from = buffer_bytes(c->src, c->offset);
			require(c->src == port_vk_carry || !memcmp(c->saved, from, c->size), "staging bytes survive");
			memcpy(dst->data, from, c->size);
			break;
		}
		case download:
			memcpy(buffer_bytes(c->dst, c->offset), src->data, c->size);
			break;
		case copy_image:
			memcpy(dst->data, src->data, c->size);
			break;
		case sample:
			for (int b = 0; b < c->size; b++)
			{
				BYTE value = src->opaque && b % 4 == 3 ? 255 : objects[src->parent].data[b];
				require(value == c->saved[b], "the draw sees its own pixels");
			}
			break;
		case fill:
			memcpy(dst->data, c->saved, c->size);
			break;
		}
	}
	stream->count = 0;
}

/* Retire the oldest submission, checking its objects even on a lost card. */
static void complete(int lost)
{
	execute(queue[0].first, lost);
	execute(queue[0].second, lost);
	memmove(queue, queue + 1, --pending * sizeof(*queue));
}

static VkResult PORT_VKAPI status(VkDevice device, VkFence fence)
{
	for (int i = 0; i < pending; i++)
		if (queue[i].fence == fence)
			return 1;
	return VK_SUCCESS;
}

static void PORT_VKAPI drop_fence(VkDevice device, VkFence fence, void const *a)
{
	require(!status(device, fence), "a pending fence must survive");
	drop(device, fence, a);
}

static VkResult PORT_VKAPI reset(VkDevice device, uint32_t n, VkFence const *fences)
{
	require(n == 1 && *fences <= last && objects[*fences].live, "reset one live fence");
	require(status(device, *fences) == VK_SUCCESS, "a fence still in use cannot be reset");
	if (reset_result)
		require(*fences == expected_reset, "the requested fence is reset");
	/* Even a previously signaled fence cannot stand for work the card refused. */
	objects[*fences].submitted = 0;
	VkResult result = test_reset_fences(device, n, fences);
	reset_result = VK_SUCCESS;
	return result;
}

static VkResult PORT_VKAPI submit(VkQueue q, uint32_t n, VkSubmitInfo const *info, VkFence fence)
{
	require(fence && fence == reset_fence, "only a successful reset permits submission");
	reset_fence = 0;
	if (port_vk_gone)
		return VK_ERROR_DEVICE_LOST;
	objects[fence].submitted = 1;
	require(pending < PORT_VULKAN_SUBMITS + 1, "room for submissions");
	struct batch *batch = &queue[pending++];
	batch->fence = fence;
	batch->first = n ? (uintptr_t)info->pCommandBuffers[0] : 0;
	batch->second = n && info->commandBufferCount == 2 ? (uintptr_t)info->pCommandBuffers[1] : 0;
	return VK_SUCCESS;
}

static int lose_at_wait;
static VkResult readback_error;

static VkResult PORT_VKAPI wait_for(VkDevice device, uint32_t n, VkFence const *fences, VkBool32 all, uint64_t ns)
{
	require(n && all && ns && ns <= PORT_VK_WAIT_PIECE, "a picture waits in bounded pieces");
	for (unsigned i = 0; i < n; i++)
		require(fences[i] <= last && objects[fences[i]].live && objects[fences[i]].submitted,
			"only submitted work can signal a fence");
	if (lose_at_wait && !--lose_at_wait)
		return readback_error;
	if (fault == fail_wait)
	{
		fault = actions;
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	for (unsigned i = 0; i < n; i++)
		while (status(device, fences[i]))
			complete(0);
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI begin_commands(VkCommandBuffer buffer, VkCommandBufferBeginInfo const *info)
{
	require(!streams[(uintptr_t)buffer].count, "a recording survives until completion");
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI end_commands(VkCommandBuffer buffer)
{
	if (fault != fail_end)
		return VK_SUCCESS;
	fault = actions;
	return fail_command_end(buffer);
}

/* A lost card cannot return its newer target pixels. Game memory, including
   changes since the last upload, is the source for the replacement. */
static VkResult PORT_VKAPI idle(VkDevice device)
{
	while (pending)
		complete(1);
	return VK_ERROR_DEVICE_LOST;
}

static void install_card(void)
{
	vkCreateImage = new_image;
	vkCreateImageView = new_view;
	vkCreateFramebuffer = new_framebuffer;
	vkCreateBuffer = make_buffer;
	vkAllocateMemory = new_memory;
	vkGetImageMemoryRequirements = vkGetBufferMemoryRequirements = image_requirements;
	vkBindImageMemory = vkBindBufferMemory = bind_memory;
	vkMapMemory = map_memory;
	vkCmdPipelineBarrier = test_record_barrier;
	vkCmdCopyBufferToImage = to_image;
	vkCmdCopyImageToBuffer = from_image;
	vkCmdCopyImage = between_images;
	vkGetFenceStatus = status;
	vkResetFences = reset;
	vkQueueSubmit = submit;
	vkWaitForFences = wait_for;
	vkDeviceWaitIdle = idle;
	vkBeginCommandBuffer = begin_commands;
	vkEndCommandBuffer = end_commands;
	vkDestroyDevice = test_probe_close;
	vkDestroyImageView = vkDestroyImage = vkDestroyFramebuffer = vkDestroyBuffer = drop;
	vkDestroyFence = drop_fence;
	vkDestroyPipeline = vkFreeMemory = drop;
	port_vk_memory.memoryTypeCount = 4;
	port_vk_memory.memoryTypes[3].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
	port_vk_kinds_usable = 1u << 3;
}

static struct port_vk_shape_record shape;
static void open_card(void)
{
	port_vulkan_state = 1;
	port_vk_shapes_end = 0;
	port_vk_device = (VkDevice)1;
	port_vk_parts = parts;
	port_vk_block_megabytes = parts;
	port_vk_idle_fence = make(0);
	for (int i = 0; i < PORT_VULKAN_SUBMITS; i++)
	{
		port_vk_command_buffers[i] = (VkCommandBuffer)(uintptr_t)(1 + i);
		port_vk_ahead_buffers[i] = (VkCommandBuffer)(uintptr_t)(1 + i + PORT_VULKAN_SUBMITS);
		port_vk_fences[i] = make(0);
	}
	port_vk_commands = port_vk_command_buffers[0];
	port_vk_texture_staging = make(0);
	port_vk_texture_staging_bytes = staging;
	port_vk_carry_state = 0;
	/* One finished shape can be taken by a draw or survive to the next level. */
	port_vk_pipeline_table = calloc(1, sizeof(*port_vk_pipeline_table));
	port_vk_shaders = calloc(1, sizeof(*port_vk_shaders));
	port_vk_shader_count = 1;
	port_vk_shapes_set(0, &shape, port_vk_key_hash(&shape, sizeof(shape)), 1, PORT_VK_SHAPE_MADE, make(0));
	port_vk_shapes_count = 1;
}

/* The thread that shows the picture can be asking the driver for room as the program ends on another one. */
static int room_drivers;
void PORT_WINDOW_CALL __wrap_port_window_room_driver(port_window_room_call call)
{
	room_drivers++;
}

static void close_card(int lost)
{
	const int drivers = room_drivers;
	if (lost)
		port_vk_broke(VK_ERROR_DEVICE_LOST, "test loss");
	else if (port_vulkan_state > 0)
		port_vk_flush(PORT_DRAIN_END);
	port_vk_release();
	require(room_drivers == drivers, "the window keeps its call to the driver, which answers without a card too");
	require(!port_vk_idle_out && !port_vk_given_since_flush && !port_vk_gone, "a new card inherits no waits");
	for (int i = 0; i < PORT_VULKAN_SUBMITS; i++)
		require(!port_vk_pending[i], "no picture waits on the old card");
	require(!pending && !port_vk_texture_total && !port_vk_texture_top, "the card finishes and gives everything back");
	for (int i = 1; i <= last; i++)
		require(!objects[i].live, "no object remains");
	for (int i = 1; i <= 2 * PORT_VULKAN_SUBMITS; i++)
		streams[i].count = 0;
	last = 0;
}

/* The expected pixels live outside both the game and the driver. A smaller
   target changes only the first row. */
static void write_rows(BYTE *out, int height, int change)
{
	for (int i = 0; i < height; i++)
	{
		if (change)
			wanted[i] ^= 0x44;
		memset(out + bytes_a_row * i, wanted[i], bytes_a_row);
	}
}

static void use_texture(enum action step)
{
	int height = step == smaller ? 1 : rows;
	struct port_sampler s = { .on = 1, .bits = pixels, .physical = physical, .linear = 1,
		.width = bytes_a_row / 4, .pitch = bytes_a_row, .height = height, .size = height * bytes_a_row,
		.format = step == opaque ? 0x1e : 0x12, .kind = step == opaque ? PORT_TEXEL_XRGB8888 : PORT_TEXEL_ARGB8888 };
	uint64_t uploads = port_vk_pixel_count[PORT_VKP_UPLOADS];
	int cached = 0;
	BYTE expected[bytes];
	write_rows(expected, height, 0);
	for (int i = 0; i < port_vk_texture_top; i++)
	{
		struct port_vulkan_texture const *old = &port_vk_textures[i];
		if (old->used && old->bits == pixels && old->format == s.format && old->height == height &&
			old->kept && old->kept_size == s.size && !memcmp(old->kept, expected, s.size))
			cached = 1;
	}
	struct port_vulkan_texture *t = port_vk_texture_of(&s, port_vk_draw_now, step == read_and_paint ? physical : 0);
	if (!t && fault != actions)
		return;
	require(t && port_vk_begin(), "the texture is available on a healthy card");
	require(!cached || uploads == port_vk_pixel_count[PORT_VKP_UPLOADS], "unchanged bytes need no second upload");
	if (!port_vk_pipeline_count)
	{
		int i = port_vk_pipeline_entry(&shape.pipeline, port_vk_key_hash(&shape.pipeline, sizeof(shape.pipeline)));
		struct port_vulkan_pipeline *entry = &port_vk_pipeline_table[i];
		entry->made = port_vk_shapes_take(&shape, &entry->pipeline);
		require(entry->made, "the draw can take the finished shape");
		port_vk_shaders[0].pipelines++;
	}
	port_vk_pipeline_used(0);
	struct command *c = record(port_vk_commands, sample, t->view, port_vk_pipeline_table[0].pipeline, 0, height);
	memcpy(c->saved, expected, s.size);
	if (step == opaque)
		for (unsigned i = 3; i < s.size; i += 4)
			c->saved[i] = 255;
}

static void paint_rows(int height)
{
	struct port_target target = { .width = bytes_a_row / 4, .pitch = bytes_a_row, .height = height, .physical = physical };
	struct port_vulkan_image *image = port_vk_image_of(&target, 1);
	require(image && port_vk_bring_memory(image) && port_vk_begin(), "the target is available");
	port_vk_layout(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	struct command *c = record(port_vk_commands, fill, image->framebuffer, image->image, 0, height);
	write_rows(c->saved, height, 1);
	image->image_newer = 1;
}

PORT_GFX_CALL(D3DResource_IsBusy);
PORT_GFX_CALL(D3DDevice_IsBusy);
PORT_GFX_CALL(D3DTexture_Register);
PORT_GFX_CALL(D3DTexture_LockRect);
PORT_GFX_CALL(D3DTexture_UnlockRect);

static void run_draw(void const *call)
{
	enum action step = *(enum action const *)call;
	if (step == present)
	{
		require(port_vk_give(1), "the driver accepts the picture");
		port_vk_present_counted(1);
		return;
	}
	port_vk_draw_now++;
	if (step != paint && step != paint_small)
		use_texture(step);
	if (step == paint || step == paint_small || step == read_and_paint)
		paint_rows(step == paint_small ? 1 : rows);
}

/* An unsupported depth target stops here. After a shortage, reopen the card and paint the target. */
static void refuse_target(enum action step)
{
	struct port_target target = { .physical = physical, .width = 16, .height = rows, .pitch = bytes_a_row };
	fault = step;
	target.depth = step == unsupported;
	require(!port_vk_image_of(&target, 1) && port_vk_lost == !target.depth,
		"a shortage permits another try and an unsupported format does not");
	if (target.depth)
		return;
	fault = actions;
	close_card(0);
	open_card();
	port_vk_opened_again(PORT_VK_TAKE_FIRST, 0, port_vk_milliseconds());
	paint_rows(rows);
}

/* A replacement starts from the pixels still in game memory. */
static void reopen_card(void)
{
	require(port_vk_lost, "the card can reopen");
	open_card();
	port_vk_opened_again(PORT_VK_TAKE_FIRST, 0, port_vk_milliseconds());
	require(!port_vk_lost && port_vulkan_state > 0, "the replacement can draw");
	for (int i = 0; i < rows; i++)
		wanted[i] = pixels[i * bytes_a_row];
}

/* Fail the next reset, then take the same way back as after an ordinary loss.
   An older picture can still be using the other half of the ring. */
static void refuse_reset(enum action step)
{
	int current = port_vk_current, earlier = pending;
	uint64_t number = port_vk_submitted;
	int previous[PORT_VULKAN_SUBMITS];
	memcpy(previous, port_vk_pending, sizeof(previous));
	/* During recovery the last flush may itself still be out. */
	if (step == reset_close && port_vk_recording)
	{
		fault = fail_wait;
		require(!port_vk_flush(PORT_DRAIN_END) && port_vk_idle_out, "the failed wait leaves the flush pending");
	}
	reset_result = reset_error;
	expected_reset = step == reset_frame ? port_vk_fences[current] : port_vk_idle_fence;
	if (step == reset_close)
		close_card(!port_vk_lost);
	else
	{
		int given = step == reset_frame ? port_vk_give(1) : port_vk_flush(PORT_DRAIN_END);
		require(!given && port_vk_lost && port_vulkan_state < 0 && port_vk_gone == (reset_error == VK_ERROR_DEVICE_LOST),
			"a refused reset stops drawing and allows recovery");
		require(!reset_result && port_vk_current == current && port_vk_submitted == number &&
			!port_vk_idle_out && !port_vk_wait_number(number + 1), "the refused picture has no submission");
		if (step == reset_frame || reset_error == VK_ERROR_DEVICE_LOST)
			require(pending == earlier && !memcmp(previous, port_vk_pending, sizeof(previous)),
				"the reset leaves older pictures protected");
		else
			require(!pending, "a failed flush waits for earlier pictures");
		close_card(0);
	}
	require(!reset_result, "the driver saw the requested reset");
	reopen_card();
}

static void run_step(enum action step)
{
	if (step <= opaque || (step >= paint && step <= present))
	{
		if (threaded)
		{
			*(enum action *)port_second_call(run_draw, sizeof(step)) = step;
			port_second_go();
		}
		else
			run_draw(&step);
		return;
	}
	if (threaded)
		port_second_wait();
	switch (step)
	{
	case reset_frame:
	case reset_flush:
	case reset_close:
		refuse_reset(step);
		break;
	case write_pixels:
	{
		D3DLOCKED_RECT lock;
		port_D3DTexture_LockRect(&bitmap, 0, &lock, NULL, 0);
		require((uintptr_t)lock.pBits == (uintptr_t)pixels && lock.Pitch == bytes_a_row, "the lock finds the page");
		BYTE expected[bytes];
		write_rows(expected, rows, 0);
		require(!memcmp(expected, pixels, bytes), "a lock sees the last draw");
		write_rows(pixels, rows, 1);
		port_D3DTexture_UnlockRect(&bitmap, 0);
		break;
	}
	case vertices:
	{
		struct D3DResource vertex = { .Data = physical };
		port_D3DResource_IsBusy(&vertex);
		write_rows(pixels, 1, 1);
		break;
	}
	case level:
		port_D3DDevice_IsBusy();
		port_vk_memory_handed_on(pixels, PORT_VIDEO_PAGE, 0);
		port_vk_shapes_level_off(1);
		port_vk_refusals_forget();
		port_vk_aside_settle();
		port_D3DTexture_Register(&bitmap, pixels);
		write_rows(pixels, rows, 1);
		break;
	case replace_bitmap:
		port_D3DResource_IsBusy((struct D3DResource *)&bitmap);
		/* render_target_release returns the loan before the next bitmap. */
		if (port_vk_image_at(physical))
			port_vk_memory_handed_on(pixels, PORT_VIDEO_PAGE, 0);
		port_D3DTexture_Register(&bitmap, pixels);
		write_rows(pixels, rows, 1);
		break;
	case finish:
		complete(0);
		break;
	case evict:
	case evict_end:
	case evict_wait:
		/* The last texture eviction pass in port_vk_allocate. */
		port_vk_draw_now++;
		fault = step == evict_end ? fail_end : step == evict_wait ? fail_wait : actions;
		port_vk_textures_release(1);
		fault = actions;
		break;
	case lose:
		close_card(1);
		reopen_card();
		break;
	case no_carry:
		fault = step;
		paint_rows(1);
		require(port_vk_carry_state < 0, "a failed carry buffer uses the fallback");
		fault = actions;
		break;
	case unsupported:
	case target_image:
	case target_memory:
	case target_view:
	case target_frame:
	case target_buffer:
		refuse_target(step);
		break;
	default:
		fault = step;
		if (step <= fail_view)
		{
			run_draw(&(enum action){draw});
			fault = actions;
		}
		break;
	}
}

/* A state includes the unfinished commands, the bytes on both sides and
   the backend's decisions for the next draw. Include the simulated time and
   hash saved texture bytes in place of their heap address. For the comparison
   epoch, keep only whether it is current. */
static uint64_t state_key(void)
{
	uint64_t h = PORT_HASH64;
#define ADD(x) h = port_hash64(h, &(x), sizeof(x))
	ADD(wanted);
	h = port_hash64(h, pixels, bytes);
	h = port_hash64(h, carry + physical, bytes);
	ADD(port_vk_draw_now);
	ADD(port_vk_draws_given_last);
	ADD(port_vk_draws_given);
	ADD(port_vk_draws_shown);
	ADD(port_vk_second);
	ADD(port_vk_shown);
	ADD(port_vk_pending);
	ADD(port_vk_recording);
	ADD(port_vk_ahead_recording);
	ADD(port_vk_given_since_flush);
	ADD(port_vk_block_refused);
	ADD(port_vk_carry_state);
	ADD(port_vk_pipeline_count);
	ADD(port_vk_shapes_count);
	ADD(port_vk_shapes[0].state);
	ADD(port_vk_losses_near);
	ADD(port_vk_pipeline_table[0].number);
	ADD(port_vk_numbers);
	ADD(port_vk_current);
	ADD(port_vk_finished);
	ADD(port_vk_submitted);
	ADD(port_vk_texture_staging_used);
	ADD(port_vk_carried.count);
	ADD(port_vk_carry_busy.count);
	for (int i = 0; i < port_vk_carried.count; i++)
		ADD(port_vk_carried.at[i]);
	for (int i = 0; i < port_vk_carry_busy.count; i++)
		ADD(port_vk_carry_busy.at[i]);
	for (int i = 0; i < PORT_VULKAN_IMAGES && port_vulkan_images[i].used; i++)
		ADD(port_vulkan_images[i]);
	for (int i = 0; i < port_vk_texture_top; i++)
	{
		struct port_vulkan_texture t = port_vk_textures[i];
		h = port_hash64(h, t.kept, t.kept_size);
		t.kept = NULL;
		t.compared_epoch = t.compared_epoch == port_memory_epoch;
		ADD(t);
	}
	ADD(port_vk_compared_pages[physical / PORT_VK_PAGE / 64]);
	h = port_hash64(h, objects + 1, last * sizeof(*objects));
	h = port_hash64(h, queue, pending * sizeof(*queue));
	for (int i = 1; i <= 2 * PORT_VULKAN_SUBMITS; i++)
	{
		ADD(streams[i].count);
		h = port_hash64(h, streams[i].commands, streams[i].count * sizeof(struct command));
	}
#undef ADD
	return h;
}

static int can_finish, can_evict, can_fail_target, can_fail_carry;
static uint64_t replay(void)
{
	port_vk_lost = 0;
	port_vk_finished = port_vk_submitted = port_vk_draw_now = port_vk_draws_given_last = 0;
	memset(port_vk_draws_given, 0, sizeof(port_vk_draws_given));
	memset(port_vk_draws_second, 0, sizeof(port_vk_draws_second));
	memset(port_vk_draws_shown, 0, sizeof(port_vk_draws_shown));
	memset(port_vk_numbers, 0, sizeof(port_vk_numbers));
	port_vk_change_clock = port_vulkan_clock = port_vk_second = port_vk_shown = 0;
	port_vk_losses_near = 0;
	memset(port_vk_loss_count, 0, sizeof(port_vk_loss_count));
	port_vk_compared_pages[physical / PORT_VK_PAGE / 64] = 0;
	memset(carry + physical, 0, bytes);
	wanted[0] = 0x11;
	wanted[1] = 0x22;
	write_rows(pixels, rows, 0);
	fault = actions;
	open_card();
	for (int i = 0; i < path.length; i++)
		run_step(path.steps[i]);
	if (threaded)
		port_second_wait();
	can_finish = pending != 0;
	can_evict = port_vk_texture_top > 0;
	struct port_vulkan_image *image = port_vk_image_at(physical);
	can_fail_target = !image;
	can_fail_carry = !port_vk_carry_state && image && image->image_newer && image->height == rows;
	uint64_t key = state_key();
	close_card(0);
	return key;
}

#define STEP(a) (1u << (a))
/* Breadth first within each family. Rebuild each prefix on a fresh device
   so a real shutdown, including any final wait, checks every prefix too.
   The last step and the resulting state limit which calls can come next. */
static void search(unsigned steps, int limit)
{
	enum { room = 1 << 17 };
	static struct path paths[room];
	static unsigned allowed[room];
	static uint64_t seen[room * 2];
	int count = 1, tried = 0;
	memset(seen, 0, sizeof(seen));
	unsigned evictions = STEP(evict) | STEP(evict_end) | STEP(evict_wait);
	unsigned targets = STEP(target_image) | STEP(target_memory) | STEP(target_view) | STEP(target_frame) |
		STEP(target_buffer) | STEP(unsupported);
	allowed[0] = steps & ~(STEP(finish) | STEP(no_carry) | evictions);
	for (int i = 0; i < count; i++)
	{
		int previous = paths[i].length ? paths[i].steps[paths[i].length - 1] : actions;
		for (int a = 0; a < actions; a++)
		{
			if (!(allowed[i] & STEP(a)) ||
				((a == present || a == reset_frame) &&
					!(previous <= opaque || (previous >= paint && previous <= read_and_paint))) ||
				((a == reset_flush || a == reset_close) && previous != draw && previous != present) ||
				((a == lose || a == level) && previous != present))
				continue;
			path = paths[i];
			path.steps[path.length++] = a;
			uint64_t key = replay();
			tried++;
			if (path.length == limit || a == unsupported || a == fail_end || a == fail_wait ||
				a == evict_end || a == evict_wait)
				continue;
			key = port_hash64(key, &a, sizeof(a)) | 1;
			unsigned slot = key % (2 * room);
			while (seen[slot] && seen[slot] != key)
				slot = (slot + 1) % (2 * room);
			if (!seen[slot])
			{
				seen[slot] = key;
				require(count < room, "room for the search");
				allowed[count] = steps;
				if (!can_finish)
					allowed[count] &= ~STEP(finish);
				if (!can_evict)
					allowed[count] &= ~evictions;
				if (!can_fail_target)
					allowed[count] &= ~targets;
				if (!can_fail_carry)
					allowed[count] &= ~STEP(no_carry);
				paths[count++] = path;
			}
		}
	}
	require(tried && path.length == limit, "orders reach the requested depth");
	printf("PASS vulkan %d orders through %d steps, %d states expanded (thread %d, parts %d%s)\n",
		tried, limit, count, threaded, parts, !reset_error ? "" :
		reset_error == VK_ERROR_DEVICE_LOST ? ", lost at reset" : ", no memory at reset");
}

static int shown;
int PORT_WINDOW_CALL __wrap_port_window_wanted(void) { return port_graphics.back_buffer != NULL; }
int PORT_WINDOW_CALL __wrap_port_window_present(void const *data, unsigned width, unsigned height, unsigned pitch,
	unsigned format)
{
	require(*(BYTE const *)data == wanted[0], "the window receives the drawn pixels");
	shown++;
	return 1;
}

/* With no room for a window copy, lose the card during the wait for the
   draw or the wait for the download. A numbered capture reads first. */
static int test_readback(int wait)
{
	struct port_resource back = { 0 };
	BYTE out[bytes];
	install_card();
	open_card();
	pixels = port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE);
	require(pixels != NULL, "a page for the back buffer");
	physical = back.header.container.Data = port_video_physical(pixels);
	port_linear_layout(0x12, bytes_a_row / 4, rows, &back.header.container.Format, &back.header.container.Size);
	port_graphics.exists = 1;
	port_graphics.back_buffer = &back;
	memset(pixels, 0x11, bytes);
	test_check("before the first draw the memory is current",
		port_backend_read_back_buffer(out, bytes) == bytes && !memcmp(out, pixels, bytes));
	paint_rows(rows);
	fault = target_buffer;
	lose_at_wait = wait;
	readback_error = wait == 1 ? VK_ERROR_DEVICE_LOST : VK_ERROR_OUT_OF_HOST_MEMORY;
	port_target_present();
	test_check("only a failed read loses the card", port_vk_loss_count[0] == !!wait && !lose_at_wait);
	test_check("only a complete frame reaches the window", shown == !wait);
	test_check("no incomplete frame reaches the file", !wait || !port_target_counts.frames_written);
	test_check("a lost frame is counted once", port_frames_kept_back() == !!wait);
	close_card(0);
	port_video_free(pixels);
	return test_done();
}

static int test_orders(void)
{
	unsigned frames = STEP(draw) | STEP(write_pixels) | STEP(present) | STEP(finish);
	install_card();
	pixels = port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE);
	require(pixels != NULL, "a page of video memory");
	physical = port_video_physical(pixels);
	bitmap.Common = PORT_COMMON_TYPE_TEXTURE | 1;
	port_linear_layout(0x12, bytes_a_row / 4, rows, &bitmap.Format, &bitmap.Size);
	port_D3DTexture_Register(&bitmap, pixels);
	port_vk_level_records = calloc(1, sizeof(*port_vk_level_records));
	for (parts = 0; parts <= 1; parts++)
	{
		unsigned resets = STEP(draw) | STEP(present) | STEP(finish) |
			STEP(reset_frame) | STEP(reset_flush) | STEP(reset_close);
		reset_error = VK_ERROR_OUT_OF_HOST_MEMORY;
		search(resets, 7);
		reset_error = VK_ERROR_DEVICE_LOST;
		search(resets, 7);
		reset_error = VK_SUCCESS;
		search(frames | STEP(lose) | STEP(smaller), 8);
		search(frames | STEP(evict) | STEP(evict_end) | STEP(evict_wait) | STEP(lose), 6);
		search(frames | STEP(smaller) | STEP(opaque) | STEP(vertices) | STEP(replace_bitmap) | STEP(level), 6);
		search(frames | STEP(paint) | STEP(paint_small) | STEP(read_and_paint) | STEP(smaller) | STEP(level) | STEP(lose) | STEP(no_carry), 5);
		search(frames | STEP(fail_image) | STEP(fail_memory) | STEP(fail_bind) | STEP(fail_view) |
			STEP(fail_end) | STEP(fail_wait) | STEP(lose), 4);
		search(STEP(draw) | STEP(present) | STEP(target_image) | STEP(target_memory) |
			STEP(target_view) | STEP(target_frame) | STEP(target_buffer) | STEP(unsupported), 4);
	}
	threaded = port_second_ready();
	require(threaded, "the second thread starts");
	parts = 1;
	search(frames | STEP(smaller) | STEP(replace_bitmap) | STEP(paint) | STEP(read_and_paint), 5);
	search(frames | STEP(lose) | STEP(level) | STEP(vertices) | STEP(evict), 6);
	port_second_end();
	free(port_vk_level_records);
	free(port_vk_aside);
	port_video_free(pixels);
	return test_done();
}
