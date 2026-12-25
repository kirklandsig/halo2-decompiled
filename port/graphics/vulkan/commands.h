/* port/graphics/vulkan/commands.h: waits for the card, the command buffer being recorded, the pass left open, like draws made one */

/* ---- commands ---- */


/* the state last recorded into the command buffer: pipeline, viewport and scissor, blend colour,
   the stencil's masks and reference. A draw records only what changes it, as a driver keeps every
   command (llvmpipe in memory of its own, a dozen a draw). State stays until it is set again,
   across render passes too. Every pipeline here takes the viewport and the scissor from the
   commands, so those stay across pipelines; the blend colour and the stencil's numbers are set
   again after every pipeline, as some have them fixed. Forgotten when a command buffer is begun and
   wherever another command binds a pipeline or sets the viewport (port_vk_state_forget) */
static struct
{
	int pipeline_set, view_set, blend_set;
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
}

/* the waits for the host device, which hold the game's vertical
   blanks back when they are long (port_stop_begin, graphics_device.c).

   None of them is without an end. A driver
   that finds its card stuck says that the device is lost, and the backend
   opens it again; one that finds nothing let the game stand for good, the
   window with it. So every wait is one for fences, in pieces of a tenth of
   a second, and one that has gone on for HALO2_PORT_VULKAN_WAIT seconds (20
   on a card, 120 where the processor draws; 0: no limit) ends with
   VK_TIMEOUT: the device hangs (port_vk_broke). A piece that took longer
   counts as two at most: a PC that slept or a program that was stopped is no
   device that does not answer. (A call that itself never comes back out of
   the driver cannot be ended from here) */
#define PORT_VK_WAIT_PIECE 100000000u    /* nanoseconds */
static int port_vk_hung;                 /* 1: the device hangs; 2: a thread of the port hangs in its driver too */
static uint64_t port_vk_nanoseconds(void);
static long port_vk_patience(void)
{
	char const *v = getenv("HALO2_PORT_VULKAN_WAIT");
	return v && *v >= '0' && *v <= '9' ? (long)atoi(v) : port_vk_processor ? 120 : 20;
}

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
		/* the window takes its waiting events meanwhile: a host device
		   that compiles its programs or draws with the processor can keep
		   one wait for many seconds (port/window/window.h) */
		port_target_window_answer();
	}
	port_stop_end();
	return result;
}

static VkResult port_vk_wait_fence(int at)
{
	return port_vk_wait_fences(1, &port_vk_fences[at]);
}

/* everything the host device was given, and with it these commands (NULL:
   none more); *what is what failed */
static VkResult port_vk_wait_idle(VkCommandBuffer const *commands, char const **what)
{
	VkFence fences[PORT_VULKAN_SUBMITS + 1];
	VkSubmitInfo submit;
	VkResult result;
	uint32_t count = 0;
	int k;
	if (port_vk_hung || !port_vk_idle_fence)
		return port_vk_hung ? VK_TIMEOUT : VK_SUCCESS;
	*what = "a fence could not be reset";
	result = vkResetFences(port_vk_device, 1, &port_vk_idle_fence);
	if (result != VK_SUCCESS)
		return result;
	memset(&submit, 0, sizeof(submit));
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = commands;
	*what = "the host device did not take the commands";
	result = vkQueueSubmit(port_vk_queue, commands ? 1 : 0, commands ? &submit : NULL, port_vk_idle_fence);
	if (result != VK_SUCCESS)
		return result;
	if (commands)
		port_vk_submitted++;
	*what = "the host device did not finish the commands";
	port_vk_idle_out = 1;
	fences[count++] = port_vk_idle_fence;
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k])
			fences[count++] = port_vk_fences[k];
	result = port_vk_wait_fences(count, fences);
	port_vk_idle_out = result != VK_SUCCESS;
	return result;
}

/* A device that hangs is not touched again. Its driver may still work on
   what it was given, and a call that lets go of something waits for that, or
   takes it from under it: so from the moment it is known the calls that let
   go do nothing, and port_vk_release only forgets. What the device had is
   lost to the program, once in its run at most */
static void PORT_VKAPI port_vk_leave_one(VkDevice device, uint64_t handle, void const *with)
{
	(void)device;
	(void)handle;
	(void)with;
}
#define PORT_VK_LET_GO_CALLS(X) \
	X(vkDestroyCommandPool) X(vkDestroyImageView) X(vkDestroyImage) X(vkFreeMemory) X(vkDestroyFramebuffer) X(vkDestroyBuffer) \
	X(vkDestroyPipeline) X(vkDestroyPipelineLayout) X(vkDestroyShaderModule) X(vkDestroySampler) X(vkDestroyDescriptorPool) \
	X(vkDestroyDescriptorSetLayout) X(vkDestroyQueryPool) X(vkDestroyRenderPass) X(vkDestroyFence) \
	X(vkDestroyPipelineCache)
static void port_vk_leave_all(int leave)
{
#define X(name) \
	{ \
		static void *kept; \
		if (leave && !kept) \
		{ \
			memcpy(&kept, &name, sizeof(kept)); \
			name = port_vk_leave_one; \
		} \
		else if (!leave && kept) \
		{ \
			memcpy(&name, &kept, sizeof(kept)); \
			kept = NULL; \
		} \
	}
	PORT_VK_LET_GO_CALLS(X)
#undef X
}

/* the device open now hangs. What it still had to do is remembered where its
   driver draws on this PC's processor: such a one is only slow, and comes to
   the end of it (port_vulkan_stop) */
static struct
{
	VkDevice device;
	VkFence fences[PORT_VULKAN_SUBMITS + 1];
	uint32_t count;
} port_vk_left_at_work;
static void port_vk_leave_hung(void)
{
	int k;
	port_vk_hung = 1;
	port_vk_leave_all(1);
	port_vk_left_at_work.device = port_vk_device;
	port_vk_left_at_work.count = 0;
	for (k = 0; port_vk_processor && k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k])
			port_vk_left_at_work.fences[port_vk_left_at_work.count++] = port_vk_fences[k];
	if (port_vk_processor && port_vk_idle_out)
		port_vk_left_at_work.fences[port_vk_left_at_work.count++] = port_vk_idle_fence;
	port_vk_idle_out = 0;
}

static int port_vk_begin(void)
{
	VkCommandBufferBeginInfo info;
	VkResult begun;
	if (port_vk_recording)
		return 1;
	/* the buffer may still be running from a present two
	   submissions back: it is waited for before it is recorded again */
	if (port_vk_pending[port_vk_current])
	{
		VkResult waited;
		port_slow_waits_for("it was still drawing the pictures before");
		port_time_enter(PORT_TIME_WAIT);
		waited = port_vk_wait_fence(port_vk_current);
		port_time_leave();
		if (waited != VK_SUCCESS)
			return port_vk_broke(waited, "the host device did not finish a frame's commands");
		port_vk_pending[port_vk_current] = 0;
		if (port_vk_finished < port_vk_numbers[port_vk_current])
			port_vk_finished = port_vk_numbers[port_vk_current];
		port_vk_fence_waits++;
	}
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	begun = vkBeginCommandBuffer(port_vk_commands, &info);
	if (begun != VK_SUCCESS)
		return port_vk_broke(begun, "a command buffer could not be begun");
	port_vk_state_forget();
	port_vk_recording = 1;
	return 1;
}

/* draws next to each other with the same state, made as one

   A driver does the same work at the start of every draw command (its state taken in, its constants
   and textures looked up), however few triangles the draw has, and the game gives many small ones
   in a row that differ in their vertices alone. The vertices went through the vertex stage here
   already, so two such draws are one longer list of triangles. So a draw command of the pixel stage
   is held back until the next command. Where that is a draw in the same pass with the same
   pipeline, scissor, blend colour, stencil numbers, constants and textures, whose corners lie in
   the buffer right after the last one's, its triangles are added to the held command. They are
   drawn in the same order, and a blend that reads the pixel under it reads in that order within a
   draw as between two, so no pixel changes. A draw a visibility test counts keeps its own command,
   as its query is around it.

   The held command is given (port_vk_held_give) before every other command: each that is not a draw
   closes the open pass first (port_vk_close_pass), and the two places that draw give it themselves. */
static int port_vk_merging = 1;                /* 0: merge_test.cpp draws the same without */
static struct
{
	uint32_t first, count;                    /* the held command's corners; count 0: none held */
	VkImageView views[PORT_TEXTURE_STAGES];   /* its textures (VK_NULL_HANDLE: none on the stage) */
} port_vk_held;
/* draw commands of the pixel stage given, draws added to the one before,
   and their triangles */
static unsigned long long port_vk_merge_counts[3];

/* for the test (merge_test.cpp): whether like draws are made one; returns
   what it was */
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

/* the held command, if there is one, to the command buffer (no vertex buffer: the vertex shader
   finds its corner by the vertex's number) */
static void port_vk_held_give(void)
{
	if (!port_vk_held.count)
		return;
	vkCmdDraw(port_vk_commands, port_vk_held.count, 1, port_vk_held.first, 0);
	port_vk_held.count = 0;
	port_vk_merge_counts[0]++;
}

/* ends the render pass a draw left open, if any */
static void port_vk_close_pass(void)
{
	if (port_vk_open_framebuffer == VK_NULL_HANDLE)
		return;
	port_vk_held_give();
	vkCmdEndRenderPass(port_vk_commands);
	port_vk_open_framebuffer = VK_NULL_HANDLE;
	port_vk_open_pass = VK_NULL_HANDLE;
}

/* a draw's pass: the one left open when it is the same pass on the same
   framebuffer, else that one closed and this one begun */
static void port_vk_draw_pass(VkRenderPassBeginInfo const *pass)
{
	if (port_vk_open_framebuffer == pass->framebuffer && port_vk_open_pass == pass->renderPass)
		return;
	port_vk_close_pass();
	port_time_pass((uint64_t)pass->framebuffer);
	vkCmdBeginRenderPass(port_vk_commands, pass, VK_SUBPASS_CONTENTS_INLINE);
	port_vk_open_pass = pass->renderPass;
	port_vk_open_framebuffer = pass->framebuffer;
}

/* after the card finished every command given: the pixel stage's room for draws (uniform slots, the
   textures' staging ring) is free again */
static void port_vk_pixel_flushed(void);

/* memory written by one kind of command there for the next */
static void port_vk_memory_barrier(VkFlags source_stage, VkFlags source_access, VkFlags target_stage,
	VkFlags target_access)
{
	VkMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	barrier.srcAccessMask = source_access;
	barrier.dstAccessMask = target_access;
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, source_stage, target_stage, 0, 1, &barrier, 0, NULL, 0, NULL);
}
