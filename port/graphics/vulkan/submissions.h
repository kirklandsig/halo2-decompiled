/* port/graphics/vulkan/submissions.h: commands given to the card, with a wait and without; an image's change of layout.
   Start at port_vk_give to submit without waiting or port_vk_flush to wait for all outstanding work.
   port_vk_layout records a barrier when a target changes layout or stays in the transfer destination layout.
   Part of graphics_vulkan.c. */

/* the last command in the frame's buffer: what its copies wrote is there for
   the processor to read once the fence or the wait is over (a wait alone
   does not promise it: the copies back, the window's frames, the carried
   bytes) */
static void port_vk_host_reads(void)
{
	port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
}

/* Ends the command buffers for one submission and lists them in submission order.
   The frame's buffer is ended first but comes after any buffer that goes ahead.
   Returns the number of buffers, or 0 if one could not be ended. */
static uint32_t port_vk_commands_end(VkCommandBuffer buffers[2])
{
	uint32_t count = 0;
	VkResult ended;
	port_vk_close_pass();
	port_vk_queries_copy();
	port_vk_host_reads();
	port_vk_recording = 0;
	ended = vkEndCommandBuffer(port_vk_commands);
	if (ended == VK_SUCCESS && port_vk_ahead_recording)
	{
		buffers[count++] = port_vk_ahead_buffers[port_vk_current];
		port_vk_ahead_recording = 0;
		ended = vkEndCommandBuffer(buffers[0]);
	}
	if (ended != VK_SUCCESS)
		return (uint32_t)port_vk_broke(ended, "a command buffer could not be ended");
	buffers[count++] = port_vk_commands;
	return count;
}

/* A flush can fail before it waits, for example when ending a command buffer runs out
   of memory. Wait directly on the fences of work already submitted. If the card cannot
   confirm completion, forget its handles without freeing resources it may still use. */
static void port_vk_wait_pending(void)
{
	VkFence fences[PORT_VULKAN_SUBMITS + 1];
	uint32_t count;
	VkResult waited;
	if (port_vk_hung)
		return;
	count = port_vk_append_pending_fences(fences, 0);
	if (port_vk_idle_out)
		fences[count++] = port_vk_idle_fence;
	if (!count)
		return;
	waited = port_vk_wait_fences(count, fences);
	if (waited == VK_ERROR_DEVICE_LOST)
		waited = vkDeviceWaitIdle(port_vk_device);   /* as in port_vk_release */
	if (waited == VK_TIMEOUT)
		port_vk_broke(waited, "the host device did not finish the commands");
	else if (waited != VK_SUCCESS && waited != VK_ERROR_DEVICE_LOST)
		port_vk_leave_hung();
	else
		port_vk_idle_out = 0;
}

/* Submits the recorded commands and waits for all outstanding work, including
   commands submitted without a wait at present or when a ring filled up.
   Returns 1 when every ring is free to reuse, even if there was nothing to
   submit or wait for. Returns 0 on failure. why selects the PORT_DRAIN_
   counter. Failed attempts can count without adding to port_vk_drain_ns. */
static int port_vk_flush(int why)
{
	char const *what;
	VkResult result;
	VkCommandBuffer buffers[2];
	uint32_t given = 0;
	uint64_t from;
	int i;
	/* A failed wait can leave the flush fence in use until cleanup. */
	if (port_vk_hung || port_vk_idle_out)
		return 0;
	if (!port_vk_recording && !port_vk_given_since_flush)
	{
		port_vk_pixel_flushed();
		port_vk_queries_read();
		return 1;
	}
	/* the wait's time, by the part that asked (graphics_time.c) */
	from = port_time_clock();
	port_vk_drain_count[why]++;
	port_slow_waits_for(port_vk_drain_words[why]);
	port_time_enter(PORT_TIME_WAIT);
	if (port_vk_recording && !(given = port_vk_commands_end(buffers)))
	{
		port_time_leave();
		return 0;
	}
	result = port_vk_wait_idle(given, buffers, &what);
	if (result != VK_SUCCESS)
	{
		port_time_leave();
		return port_vk_broke(result, what);
	}
	port_time_leave();
	port_vk_drain_ns[why] += port_time_clock() - from;
	port_vk_finished = port_vk_submitted;
	port_vk_draws_given_last = port_vk_draw_now;
	port_vk_given_since_flush = 0;
	for (i = 0; i < PORT_VULKAN_SUBMITS; i++)
		port_vk_pending[i] = 0;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
		port_vulkan_images[i].staging_busy = 0;
	port_vk_carry_busy.count = 0;
	port_vk_carry_all_busy = 0;
	port_vk_corners_given();
	port_vk_pixel_flushed();
	port_vk_queries_read();
	return 1;
}

static int port_vk_give(int present);

/* Makes room when a ring runs out of space for corners, uniform slots or texture uploads.
   With separate parts and a command buffer being recorded, it submits the commands with their
   fence without waiting. The next commands use the other buffer and its part of each ring.
   With a shared part or no recording in progress, port_vk_flush waits for all outstanding work.
   Returns 1 on success and 0 on failure. */
static int port_vk_ring_turn(void)
{
	if (!port_vk_parts || !port_vk_recording)
		return port_vk_flush(PORT_DRAIN_RING);
	port_vk_carry_count[PORT_CARRY_TURNS]++;
	return port_vk_give(0);
}

/* Submits the recorded commands with their buffer's fence without waiting.
   Returns 1 on success, including when there are no commands to submit. Returns 0 if the backend has
   gone off, even with no commands: the picture is lost.
   After a submission the next commands go into the other buffer.
   If present is set, the submission counts as a frame presented without a wait. */
static int port_vk_submit(int present, uint64_t acquired, uint64_t ready)
{
	VkCommandBuffer buffers[2];
	VkSubmitInfo submit;
	VkResult result;
	memset(&submit, 0, sizeof(submit));
	if (port_vulkan_state < 0)
		return 0;
	if (!port_vk_recording)
		return 1;
	if (!(submit.commandBufferCount = port_vk_commands_end(buffers)))
		return 0;
#ifdef PORT_ANDROID_APP
	/* The previous use finished before recording began. A reset fence
	   might never signal if the queue refuses the new work. */
	port_vk_window_fences[port_vk_current] = 0;
#endif
	result = vkResetFences(port_vk_device, 1, &port_vk_fences[port_vk_current]);
	if (result != VK_SUCCESS)
		return port_vk_broke(result, "a fence could not be reset");
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.pCommandBuffers = buffers;
	VkFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
	if (acquired)
	{
		submit.waitSemaphoreCount = submit.signalSemaphoreCount = 1;
		submit.pWaitSemaphores = &acquired;
		submit.pWaitDstStageMask = &stage;
		submit.pSignalSemaphores = &ready;
	}
	result = vkQueueSubmit(port_vk_queue, 1, &submit, port_vk_fences[port_vk_current]);
	if (result != VK_SUCCESS)
		return port_vk_broke(result, "the host device did not take the commands");
#ifdef PORT_ANDROID_APP
	port_vk_window_fences[port_vk_current] = port_vk_fences[port_vk_current];
#endif
	port_vk_pending[port_vk_current] = 1;
	port_vk_numbers[port_vk_current] = ++port_vk_submitted;
	port_vk_draws_given[port_vk_current] = port_vk_draws_given_last = port_vk_draw_now;
	port_vk_given_since_flush = 1;
	if (present)
		port_vk_submits_unwaited++;
	port_vk_current = (port_vk_current + 1) % PORT_VULKAN_SUBMITS;
	port_vk_commands = port_vk_command_buffers[port_vk_current];
	if (port_vk_parts)
	{
		/* this buffer's part of every ring, from its start. The host
		   device has finished what it last held before anything is written
		   there (port_vk_begin) */
		port_vk_corners_given();
		port_vk_pixel_flushed();
	}
	return 1;
}

static int port_vk_give(int present)
{
	return port_vk_submit(present, 0, 0);
}

#ifdef PORT_ANDROID_APP
static int port_vk_window_submit(uint64_t acquired, uint64_t ready)
{
	return port_vk_submit(1, acquired, ready);
}
#endif

/* Returns the stages of the card that work with an image in this layout, and gives in *ACCESS the ways they read or write it. A
   new image, whose layout is still undefined, has nothing to wait for: the top of the pipeline and no access. */
PORT_VK_INLINE VkFlags port_vk_layout_stage(uint32_t layout, VkFlags *access)
{
	switch (layout)
	{
	case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
		*access = VK_ACCESS_TRANSFER_WRITE_BIT;
		return VK_PIPELINE_STAGE_TRANSFER_BIT;
	case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
		*access = VK_ACCESS_TRANSFER_READ_BIT;
		return VK_PIPELINE_STAGE_TRANSFER_BIT;
	case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
		*access = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
		*access = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
		return VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
		/* a texture, or a render target that the pixel stage reads as one */
		*access = VK_ACCESS_SHADER_READ_BIT;
		return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	default:
		*access = 0;
		return VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
	}
}

/* Describes the barrier that moves IMAGE from one layout to another, and gives the stages of the card that it stands between.
   The caller fills in which part of the image it is about (subresourceRange). */
PORT_VK_INLINE VkImageMemoryBarrier port_vk_layout_barrier(VkImage image, uint32_t from, uint32_t to, VkFlags *source_stage,
	VkFlags *target_stage)
{
	VkImageMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	*source_stage = port_vk_layout_stage(from, &barrier.srcAccessMask);
	*target_stage = port_vk_layout_stage(to, &barrier.dstAccessMask);
	barrier.oldLayout = from;
	barrier.newLayout = to;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	return barrier;
}

/* moves the image to the layout the next command needs, keeping its
   pixels (a new image has none to keep) */
static void port_vk_layout(struct port_vulkan_image *image, uint32_t layout)
{
	VkImageMemoryBarrier barrier;
	VkFlags source_stage, target_stage;
	/* (two copies into an image one after another need their order too) */
	if (image->layout == layout && layout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
		return;
	/* a clear that waits for the image's next pass comes before whatever
	   else is done with the image */
	if (image->clear_waits)
		port_vk_pass_alone(image);
	/* every layout but these two may be written in */
	if (layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL && layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
		image->changes = ++port_vk_change_clock;
	barrier = port_vk_layout_barrier(image->image, image->layout, layout, &source_stage, &target_stage);
	barrier.subresourceRange.aspectMask = image->depth ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT :
		VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.layerCount = 1;
	port_vk_close_pass();
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, source_stage, target_stage, 0, 0, NULL, 0, NULL, 1, &barrier);
	image->layout = layout;
}
