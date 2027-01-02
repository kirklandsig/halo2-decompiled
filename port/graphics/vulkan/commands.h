/* port/graphics/vulkan/commands.h: records drawing commands for submissions.h to send to the card.
   Part of graphics_vulkan.c.

   Start at port_vk_begin to see how a frame gets its command buffer. The backend remembers
   the state already recorded in that buffer. port_vk_pass_on keeps a render pass open
   between draws. port_vk_held_give records a draw after combining consecutive draws that match.

   port_vk_wait_fences limits how long the backend waits unless the user disables the limit.
   port_vk_leave_hung keeps the backend from freeing resources a hung device may still use. */

/* What the last draw set in the command buffer; stencil has the two masks and the reference, and
   numbers_set says that the lighter way's corner numbers are bound. The next
   draw can skip whole groups of settings that have not changed. The state
   survives a change of render pass. Every graphics pipeline takes the viewport and the scissor from the
   commands, but some have the blend color and the stencil's values fixed, so those are set again
   after a change of pipeline. All of it is forgotten when recording begins, and after any other
   command that binds a pipeline or sets the viewport (port_vk_state_forget). */
static struct
{
	int pipeline_set, view_set, blend_set, numbers_set;
	VkPipeline pipeline;
	VkRect2D scissor;
	float blend[4];
	uint32_t stencil[3];
} port_vk_kept_state;

static void port_vk_state_forget(void)
{
	port_vk_kept_state.pipeline_set = 0;
	port_vk_kept_state.view_set = 0;
	port_vk_kept_state.blend_set = 0;
	port_vk_kept_state.numbers_set = 0;
}

/* The waits for the card. Each waits for fences in pieces of 100 ms. A driver that
   notices that its card is stuck reports a lost device, but one that does not could keep the game and
   its window waiting forever. So after HALO2_PORT_VULKAN_WAIT seconds (20 on a card, 120 where the
   processor draws; 0: no limit) a wait gives VK_TIMEOUT, and port_vk_broke takes the device for hung.
   A piece counts as 200 ms at most, so that a PC that slept or a program that was stopped does not use
   up the time. A driver call that never returns cannot be ended from here.

   During a wait on the game's thread, port_stop_begin (graphics_device.c) limits the vertical blanks
   the game gets. It does nothing on the second drawing thread. */
#define PORT_VK_WAIT_PIECE 100000000u    /* nanoseconds */
static uint64_t port_vk_nanoseconds(void);

/* the seconds a wait may take; 0: no limit */
static long port_vk_patience(void)
{
	char const *v = getenv("HALO2_PORT_VULKAN_WAIT");
	return v && *v >= '0' && *v <= '9' ? (long)atoi(v) : port_vk_processor ? 120 : 20;
}

/* Waits until all of these fences are signaled, and then returns VK_SUCCESS. Returns VK_TIMEOUT
   when the limit above has passed, or at once on a device already marked as hung. Any other
   result is the driver's error. */
static VkResult port_vk_wait_fences(uint32_t count, VkFence const *fences)
{
	VkResult result;
	uint64_t at, limit = 0, waited = 0;
	if (port_vk_hung)
		return VK_TIMEOUT;
	port_stop_begin();
	at = port_vk_nanoseconds();
	while ((result = vkWaitForFences(port_vk_device, count, fences, 1, PORT_VK_WAIT_PIECE)) == VK_TIMEOUT)
	{
		uint64_t const now = port_vk_nanoseconds(), piece = now - at;
		waited += piece < 2 * PORT_VK_WAIT_PIECE ? piece : 2 * PORT_VK_WAIT_PIECE;
		at = now;
		if (!limit)
			limit = (uint64_t)port_vk_patience() * 1000000000u;
		if (limit && waited >= limit)
			break;
		/* On the game's thread a requested window takes its waiting events meanwhile.
		   A host device that compiles its programs or draws with the processor
		   can keep one wait for many seconds (port/window/window.h) */
		port_target_window_answer();
	}
	port_stop_end();
	return result;
}

/* A fence covers all earlier submissions too. Their fences may be checked later. */
static void port_vk_submission_finished(int slot)
{
	port_vk_pending[slot] = 0;
	if (port_vk_finished < port_vk_numbers[slot])
		port_vk_finished = port_vk_numbers[slot];
}

/* Wait for one pending submission. Leave the slot pending if the wait fails. */
static int port_vk_wait_submission(int slot, char const *reason)
{
	VkResult waited;
	port_slow_waits_for(reason);
	port_time_enter(PORT_TIME_WAIT);
	waited = port_vk_wait_fences(1, &port_vk_fences[slot]);
	port_time_leave();
	if (waited != VK_SUCCESS)
		return port_vk_broke(waited, "the host device did not finish a frame's commands");
	port_vk_submission_finished(slot);
	port_vk_fence_waits++;
	return 1;
}

/* Append pending frame fences in submission slot order and return the new list length.
   The caller places the separate idle fence before or after them. */
static uint32_t port_vk_append_pending_fences(VkFence *fences, uint32_t count)
{
	int k;
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k])
			fences[count++] = port_vk_fences[k];
	return count;
}

/* Submits the given number of command buffers and waits for the new submission
   and all pending submissions. The caller may pass zero buffers.
   If the fence reset or submission reports VK_ERROR_DEVICE_LOST, return that
   error without waiting. For other failures, including a shortage of memory,
   wait for earlier work. The caller releases the resources it uses unless
   the device hangs.
   Returns the wait error if the wait fails. Otherwise it returns the result of
   resetting the fence or submitting the commands. If either operation fails,
   *what describes that failure even if the wait for earlier work also fails.
   After a successful submission, *what describes a wait failure.
   A device already marked as hung returns VK_TIMEOUT immediately.
   Without an idle fence, a device that is not hung returns VK_SUCCESS immediately.
   Neither immediate return changes *what. */
static VkResult port_vk_wait_idle(uint32_t given, VkCommandBuffer const *commands, char const **what)
{
	VkFence fences[PORT_VULKAN_SUBMITS + 1];
	VkSubmitInfo submit;
	VkResult submit_result, wait_result;
	uint32_t count = 0;
	if (port_vk_hung || !port_vk_idle_fence)
		return port_vk_hung ? VK_TIMEOUT : VK_SUCCESS;
	*what = "a fence could not be reset";
	submit_result = vkResetFences(port_vk_device, 1, &port_vk_idle_fence);
	if (submit_result == VK_SUCCESS)
	{
		memset(&submit, 0, sizeof(submit));
		submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit.commandBufferCount = given;
		submit.pCommandBuffers = commands;
		*what = "the host device did not take the commands";
		submit_result = vkQueueSubmit(port_vk_queue, given ? 1 : 0, given ? &submit : NULL, port_vk_idle_fence);
	}
	if (submit_result == VK_SUCCESS)
	{
		if (given)
			port_vk_submitted++;
		*what = "the host device did not finish the commands";
		port_vk_idle_out = 1;
		fences[count++] = port_vk_idle_fence;
	}
	count = port_vk_append_pending_fences(fences, count);
	if (!count || submit_result == VK_ERROR_DEVICE_LOST)
		return submit_result;
	wait_result = port_vk_wait_fences(count, fences);
	if (submit_result == VK_SUCCESS)
		port_vk_idle_out = wait_result != VK_SUCCESS;
	return wait_result != VK_SUCCESS ? wait_result : submit_result;
}

/* Does nothing in place of a hung device's destroy and free calls. The driver may still be using the
   resources, so releasing them could wait forever or free them while in use. port_vk_leave_all(1) installs
   this substitute and marks the device as hung, port_vk_release forgets the handles, and port_vk_leave_all(0)
   restores the driver's calls and clears the mark. */
static void PORT_VKAPI port_vk_leave_one(VkDevice device, uint64_t handle, void const *with)
{
	(void)device;
	(void)handle;
	(void)with;
}
#define PORT_VK_LET_GO_CALLS(X) \
	X(vkDestroyCommandPool) X(vkDestroyImageView) X(vkDestroyImage) X(vkFreeMemory) \
	X(vkDestroyFramebuffer) X(vkDestroyBuffer) X(vkDestroyPipeline) X(vkDestroyPipelineLayout) \
	X(vkDestroyShaderModule) X(vkDestroySampler) X(vkDestroyDescriptorPool) X(vkDestroyDescriptorSetLayout) \
	X(vkDestroyQueryPool) X(vkDestroyRenderPass) X(vkDestroyFence) X(vkDestroyPipelineCache)
static void port_vk_leave_all(int leave)
{
	pthread_mutex_lock(&port_vk_room_lock);
#define X(name) \
	{ \
		static void *kept; \
		if (leave && !kept) \
		{ \
			memcpy(&kept, &name, sizeof(kept)); \
			__atomic_store_n(&name, port_vk_leave_one, __ATOMIC_RELEASE); \
		} \
		else if (!leave && kept) \
		{ \
			memcpy(&name, &kept, sizeof(kept)); \
			kept = NULL; \
		} \
	}
	PORT_VK_LET_GO_CALLS(X)
#undef X
	/* The mark comes after the calls. A compiler that sees it takes no lock before it destroys its module. */
	__atomic_store_n(&port_vk_hung, leave, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&port_vk_room_lock);
}

/* Keep a hung device's fences only where the driver draws on this PC's processor.
   It may just be slow, so port_vulkan_stop can wait again until its deadline. */
static struct
{
	VkDevice device;
	VkFence fences[PORT_VULKAN_SUBMITS + 1];
	uint32_t count;
} port_vk_left_at_work;

/* Marks the device as hung and disables calls that destroy or free its resources.
   If the driver draws on the processor, save its pending fences so port_vulkan_stop
   can wait for them at program exit. */
static void port_vk_leave_hung(void)
{
	port_vk_leave_all(1);
	port_vk_left_at_work.device = port_vk_device;
	port_vk_left_at_work.count = 0;
	if (port_vk_processor)
	{
		port_vk_left_at_work.count = port_vk_append_pending_fences(port_vk_left_at_work.fences, 0);
		if (port_vk_idle_out)
			port_vk_left_at_work.fences[port_vk_left_at_work.count++] = port_vk_idle_fence;
	}
	port_vk_idle_out = 0;
}

/* Begins recording into a command buffer that is submitted once. Returns 1 on success. Returns 0
   on a hung device, or if the call fails. port_vk_broke then reports the failure and always gives 0. */
static int port_vk_begin_buffer(VkCommandBuffer commands)
{
	VkCommandBufferBeginInfo info;
	VkResult begun;
	/* A hung device may still be running what it was given, perhaps this buffer's own commands. */
	if (port_vk_hung)
		return 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	begun = vkBeginCommandBuffer(commands, &info);
	return begun == VK_SUCCESS || port_vk_broke(begun, "a command buffer could not be begun");
}

static void port_vk_queries_reset(void);

/* Returns 1 when the frame's command buffer is ready to record commands and 0 on failure.
   If recording is already in progress, it continues. Otherwise this waits for any
   previous use of the buffer to finish before starting a new recording. */
static int port_vk_begin(void)
{
	if (port_vk_recording)
		return 1;
	if (port_vk_pending[port_vk_current] &&
		!port_vk_wait_submission(port_vk_current, "it was still drawing the pictures before"))
		return 0;
	if (!port_vk_begin_buffer(port_vk_commands))
		return 0;
	port_vk_state_forget();
	port_vk_recording = 1;
	port_vk_queries_reset();
	return 1;
}

/* the command buffer that the card runs before the one being recorded
   (port_vk_begin comes first, which has waited for both); NULL when it could
   not be begun */
static VkCommandBuffer port_vk_ahead(void)
{
	VkCommandBuffer const ahead = port_vk_ahead_buffers[port_vk_current];
	if (!port_vk_ahead_recording)
		port_vk_ahead_recording = port_vk_begin_buffer(ahead);
	return port_vk_ahead_recording ? ahead : NULL;
}

/* Draws in a row with the same state become one draw command. A driver does the same work at the
   start of every command, however few triangles it has, and the game makes many small draws that
   differ in their vertices alone.

   So a draw of the pixel stage is held back. If the next one has the same state, and its corners
   follow in the buffer (port_vk_held_takes, like_draws.h), its triangles are added to the held
   command. No pixel changes: the triangles keep their order, and pixels blend in that order within a
   draw as they do between two. A draw that a visibility test counts keeps a command of its own, as
   its query is around it.

   The held command is recorded (port_vk_held_give) before the pass is closed, and before any other
   draw or clear inside the pass. */
static int port_vk_merging = 1;                /* 0: merge_test.cpp draws the same without */
static struct
{
	/* FIRST gives the first corner number in own mode. In shared it
	   gives the position in the index buffer and in chip the position
	   in the stream of corner numbers. COUNT is zero until a draw is held
	   and then counts its corners. */
	uint32_t first, count;
	VkImageView views[PORT_TEXTURE_STAGES];   /* its textures (VK_NULL_HANDLE: none on the stage) */
	VkSampler samplers[PORT_TEXTURE_STAGES];
} port_vk_held;
/* draw commands of the pixel stage given, draws added to the one before,
   and their triangles */
static unsigned long long port_vk_merge_counts[3];

/* Enables draw merging when merging is nonzero and disables it otherwise.
   Returns the previous setting so merge_test.cpp can restore it. */
int port_vulkan_merge_choose(int merging)
{
	int const before = port_vk_merging;
	port_vk_merging = merging;
	return before;
}

void port_vulkan_merge_counts(unsigned long long counts[3])
{
	int i;
	for (i = 0; i < 3; i++)
		counts[i] = port_vk_merge_counts[i];
}

/* Only shared corners use the index buffer. In chip mode the same numbers
   are ordinary vertex attributes, one per corner in triangle order. */
static void port_vk_held_give(void)
{
	if (!port_vk_held.count)
		return;
	if (port_vk_corner_mode == PORT_VK_SHARED)
		vkCmdDrawIndexed(port_vk_commands, port_vk_held.count, 1, port_vk_held.first, 0, 0);
	else
		vkCmdDraw(port_vk_commands, port_vk_held.count, 1, port_vk_held.first, 0);
	port_vk_held.count = 0;
	port_vk_merge_counts[0]++;
}

/* ends the render pass a draw or clear left open, if any */
static void port_vk_close_pass(void)
{
	if (!port_vk_open_color && !port_vk_open_depth)
		return;
	port_vk_held_give();
	vkCmdEndRenderPass(port_vk_commands);
	port_vk_open_color = port_vk_open_depth = NULL;
	port_vk_open_cleared = 0;
}

/* whether a rectangle lies within a target of this size */
static int port_vk_rect_within(VkRect2D const *rect, uint32_t width, uint32_t height)
{
	return (uint32_t)rect->offset.x + rect->extent.width <= width &&
		(uint32_t)rect->offset.y + rect->extent.height <= height;
}

/* Does the pending clear cover the entire image and all its aspects? */
static int port_vk_clears_all(struct port_vulkan_image const *image)
{
	VkFlags const all = image->depth ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
	return image->clear.aspectMask == all && image->cleared.rect.extent.width == image->width &&
		image->cleared.rect.extent.height == image->height;
}

/* Opens a render pass on the color image, the depth buffer or both, keeping the current pass if they match.
   An absent attachment is NULL. Each image must already be in its attachment layout.
   A pending full clear replaces the initial load. A partial clear runs immediately after it. */
static void port_vk_pass_on(struct port_vulkan_image *color, struct port_vulkan_image *depth)
{
	struct port_vulkan_image *const images[2] = { color, depth }, *const drawn = color ? color : depth;
	int starts[2] = { PORT_VK_ABSENT, PORT_VK_ABSENT }, i;
	VkRenderPassBeginInfo pass;
	VkClearValue clears[2];
	if (port_vk_open_color == color && port_vk_open_depth == depth)
		return;
	/* The color image sets the pass size. Clear a larger depth rectangle in a depth-only pass first. */
	if (color && depth && depth->clear_waits &&
		!port_vk_rect_within(&depth->cleared.rect, color->width, color->height))
		port_vk_pass_on(NULL, depth);
	port_vk_close_pass();
	memset(&pass, 0, sizeof(pass));
	for (i = 0; i < 2; i++)
		if (images[i])
		{
			starts[i] = images[i]->clear_waits && port_vk_clears_all(images[i]) ? PORT_VK_CLEARED : PORT_VK_KEPT;
			clears[pass.clearValueCount++] = images[i]->clear.clearValue;
		}
	pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	/* A full stencil clear discards the separate copy and clears the depth image's stencil (clears.h). */
	pass.renderPass = color && color->stencil_bytes ? port_vk_stencil_pass : port_vk_passes[starts[0]][starts[1]];
	pass.framebuffer = color && depth ? color->both_framebuffer : drawn->framebuffer;
	pass.renderArea.extent.width = drawn->width;
	pass.renderArea.extent.height = drawn->height;
	pass.pClearValues = clears;
	port_time_pass((uint64_t)pass.framebuffer);
	vkCmdBeginRenderPass(port_vk_commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
	for (i = 0; i < 2; i++)
		if (images[i] && images[i]->clear_waits)
		{
			if (starts[i] != PORT_VK_CLEARED)
				vkCmdClearAttachments(port_vk_commands, 1, &images[i]->clear, 1, &images[i]->cleared);
			port_vk_open_cleared |= images[i]->clear.aspectMask;
			images[i]->clear_waits = 0;
		}
	port_vk_open_color = color;
	port_vk_open_depth = depth;
}

/* Opens or keeps a render pass on a single color or depth image.
   The image must already be in its attachment layout. */
static void port_vk_pass_alone(struct port_vulkan_image *image)
{
	port_vk_pass_on(image->depth ? NULL : image, image->depth ? image : NULL);
}

/* Records a barrier that makes what the source stage wrote into memory visible to these accesses of the target stage.
   DEPENDENCY: VK_DEPENDENCY_BY_REGION_BIT inside a pass, where each pixel waits for itself alone, else 0. */
static void port_vk_memory_barrier_with(VkFlags dependency, VkFlags source_stage, VkFlags source_access,
	VkFlags target_stage, VkFlags target_access)
{
	VkMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	barrier.srcAccessMask = source_access;
	barrier.dstAccessMask = target_access;
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, source_stage, target_stage, dependency, 1, &barrier, 0, NULL, 0, NULL);
}

/* Records such a barrier outside a pass. */
static void port_vk_memory_barrier(VkFlags source_stage, VkFlags source_access, VkFlags target_stage,
	VkFlags target_access)
{
	port_vk_memory_barrier_with(0, source_stage, source_access, target_stage, target_access);
}

/* Records a barrier inside the open pass, so that the shaders of the draws that follow find what its clears wrote. PARTS
   (VK_IMAGE_ASPECT_) are the parts of the pass's images that those shaders read. Does nothing if no clear has written one
   of them since the last barrier: one serves until the next clear. The caller has given the command held back.
   The order drawn, in which a shader reads its own targets, is there for the pixels of draws. A driver may not count a
   clear as one of them, so the barrier leaves no doubt. */
static void port_vk_clears_before_reads(VkFlags parts)
{
	if (!(port_vk_open_cleared & parts))
		return;
	port_vk_memory_barrier_with(VK_DEPENDENCY_BY_REGION_BIT, PORT_VK_PASS_STAGES, PORT_VK_PASS_WRITES,
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_INPUT_ATTACHMENT_READ_BIT);
	port_vk_open_cleared = 0;
}

/* the uniform slots and the textures' staging ring from their start again: after a full wait, and when
   the other command buffer takes over with its own part of them (draw_rings.h) */
static void port_vk_pixel_flushed(void);
