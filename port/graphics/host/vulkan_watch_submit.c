/* port/graphics/host/vulkan_watch_submit.c checks command buffers and fences
   and tracks which submissions have finished. Start at vkQueueSubmit to see how
   the watch checks and numbers a submission. WATCH_LAZY delays sending submissions
   to the driver.

   When the driver reports success, the watch retires work through the fence
   it checked or through every fence in a wait, even a wait for any one of them.
   A simulated wait can succeed after WATCH_HANG_MS without retiring any work.

   submission_recorded is the number being recorded. Numbers above submission_finished
   and below submission_recorded are still in flight. */

#include "vulkan_watch.h"

enum
{
	NOT_READY = 1,                       /* VK_NOT_READY: a fence whose work is not over */
	SUBMISSION_BUFFERS = 2,
	HELD_BACK_MOST = 16, ASKED_MOST = 40 /* WATCH_LAZY: the most submissions held back, and the most fence checks before they go */
};

void check_outside_pass(char const *what)
{
	if (in_pass)
		report("%s inside a pass", what);
}

/* Take commands_lock and then watch_lock for the call NAME. leave_commands releases both.
   Only one thread at a time may record commands and give them to the card. If another thread
   is doing so, report the call and wait for that thread. */
void enter_commands(char const *name)
{
	if (pthread_mutex_trylock(&commands_lock))
	{
		report("two threads at once: %s", name);
		pthread_mutex_lock(&commands_lock);
	}
	pthread_mutex_lock(&watch_lock);
}

static int frame_in_pass;   /* The frame pass flag saved while recording the other buffer. */

/* Locks command recording and sets up the watch for a command in this buffer.
   The card runs the second buffer we record before the frame's buffer, so the watch hides
   the frame's open render pass until leave_commands restores it. */
void enter_buffer(char const *name, VkCommandBuffer c)
{
	enter_commands(name);
	into_buffer_ahead = c != frame_commands;
	if (into_buffer_ahead)
	{
		frame_in_pass = in_pass;
		in_pass = 0;
	}
}

void leave_commands(void)
{
	if (into_buffer_ahead)
		in_pass = frame_in_pass;
	into_buffer_ahead = 0;
	pthread_mutex_unlock(&watch_lock);
	pthread_mutex_unlock(&commands_lock);
}

/* ---- submissions ---- */

/* WATCH_LAZY queues submissions here until a wait, another submission to a full queue or more than
   ASKED_MOST fence status checks. The checks count across all fences. */
static struct
{
	VkQueue queue;
	VkCommandBuffer commands[SUBMISSION_BUFFERS];
	uint32_t count;
	VkFence fence;
} held_back[HELD_BACK_MOST];
int held_back_count;
static int status_asked;

/* Send all queued submissions in order. WATCH_NODRAW skips the real driver.
   Return the last error, or 0. */
VkResult submissions_let_go(void)
{
	int i, n = held_back_count;
	VkResult r = 0;
	held_back_count = 0;
	status_asked = 0;
	for (i = 0; i < n; i++)
	{
		VkSubmitInfo s;
		VkResult one;
		memset(&s, 0, sizeof(s));
		s.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		s.commandBufferCount = held_back[i].count;
		s.pCommandBuffers = held_back[i].commands;
		one = real_vkQueueSubmit(held_back[i].queue, held_back[i].count != 0, &s, held_back[i].fence);
		if (one)
			r = one;
	}
	return r;
}

EXPORT VkResult vkDeviceWaitIdle(VkDevice d)
{
	VkResult r;
	FAIL_IF_ASKED(vkDeviceWaitIdle);
	if (device_hangs)
	{
		wait_that_hangs("vkDeviceWaitIdle", UINT64_MAX);
		return 0;
	}
	ENTER(vkDeviceWaitIdle);
	if (device_is_lost)
	{
		/* Only the simulated device is lost. Discard queued work, wait for the
		   real device and retire the unfinished recording too. */
		held_back_count = 0;
		real_vkDeviceWaitIdle(d);
		submissions_end(submission_recorded);
		submission_recorded++;
		calls_failed++;
		LEAVE;
		return VK_ERROR_DEVICE_LOST;
	}
	submissions_let_go();
	r = real_vkDeviceWaitIdle(d);
	submissions_end(submission_recorded - 1);
	LEAVE;
	return r;
}

/* Follow at most two command buffers from the first submission. With no submissions, s may be NULL. */
static uint32_t followed_buffers(uint32_t n, VkSubmitInfo const *s)
{
	uint32_t const count = n ? s->commandBufferCount : 0;
	return count < SUBMISSION_BUFFERS ? count : SUBMISSION_BUFFERS;
}

/* Checks that a submission's fence and command buffers still exist, recording has ended and the frame's buffer comes
   last. Returns 1 if the driver must not get it. */
static int submission_refused(uint32_t n, VkSubmitInfo const *s, VkFence fence)
{
	uint32_t const buffers = followed_buffers(n, s);
	uint32_t k;
	int refused = !check_there(FENCE, fence, "a submission");
	if (n > 1 || (n && (s->commandBufferCount > SUBMISSION_BUFFERS || !buffers)))
		report("a submission of no command buffer or of more than two (not followed)");
	for (k = 0; k < buffers; k++)
	{
		struct object *o;
		if (!check_there(COMMANDS, (uintptr_t)s->pCommandBuffers[k], "a submission"))
		{
			refused = 1;
			continue;
		}
		o = object_find(COMMANDS, (uintptr_t)s->pCommandBuffers[k]);
		if (o->flags != COMMANDS_ENDED)
		{
			report("a command buffer given that was not ended");
			refused = 1;
		}
		if (o->pending && o->submission > submission_finished)
			report("a command buffer given while its last commands are out");
		if ((s->pCommandBuffers[k] == frame_commands) != (k == s->commandBufferCount - 1))
		{
			report("the command buffers of a submission in another order than they were made for");
			refused = 1;
		}
	}
	return refused;
}

/* Marks the fence and command buffers pending under the current submission number and moves on to the next
   number, even if WATCH_LAZY delays the submission. A call that brings only a fence keeps the number. */
static void submission_out(uint32_t n, VkSubmitInfo const *s, VkFence fence)
{
	uint32_t const buffers = followed_buffers(n, s);
	struct object *o = fence ? object_find(FENCE, fence) : NULL;
	uint32_t k;
	if (o)
	{
		if (o->pending)
			report("a fence given twice");
		o->pending = 1;
		/* With no new work, the fence covers everything submitted so far. */
		o->submission = n ? submission_recorded : submission_recorded - 1;
	}
	for (k = 0; k < buffers; k++)
	{
		o = object_find(COMMANDS, (uintptr_t)s->pCommandBuffers[k]);
		o->pending = 1;
		o->submission = submission_recorded;
	}
	if (n)
	{
		submission_recorded++;
		submissions_made++;
	}
}

/* Keeps a submission back for submissions_let_go (WATCH_LAZY). */
static void submission_hold_back(VkQueue q, uint32_t n, VkSubmitInfo const *s, VkFence fence)
{
	uint32_t const buffers = followed_buffers(n, s);
	uint32_t k;
	if (held_back_count == HELD_BACK_MOST)
		submissions_let_go();
	held_back[held_back_count].queue = q;
	for (k = 0; k < buffers; k++)
		held_back[held_back_count].commands[k] = s->pCommandBuffers[k];
	held_back[held_back_count].count = k;
	held_back[held_back_count++].fence = fence;
}

/* Checks a submission, records it and gives it to the driver.
   A requested failure, a lost device or a refused submission stops the call before recording.
   A hang or WATCH_NODRAW prevents delivery to the driver. WATCH_LAZY delays delivery. */
EXPORT VkResult vkQueueSubmit(VkQueue q, uint32_t n, const VkSubmitInfo *s, VkFence fence)
{
	VkResult r = 0;
	check_driver_data("vkQueueSubmit");
	FAIL_IF_ASKED(vkQueueSubmit);
	drawing_thread = pthread_self();
	has_submitted = 1;
	if (n && ++device_submits == submission_asked("WATCH_LOST"))
		device_lose();
	FAIL_IF_LOST();
	ENTER(vkQueueSubmit);
	if (n && device_submits == submission_asked("WATCH_HANG"))
	{
		device_hangs = 1;
		device_hangs_from = milliseconds();
	}
	if (submission_refused(n, s, fence))
	{
		LEAVE;
		return REFUSED;
	}
	submission_out(n, s, fence);
	/* (one that hangs is never given to the host's own) */
	if (!device_hangs && option_lazy)
		submission_hold_back(q, n, s, fence);
	else if (!device_hangs)
		r = real_vkQueueSubmit(q, n, s, fence);
	if (submissions_made % 256 == 0)
		write_log();
	LEAVE;
	return r;
}

EXPORT VkResult vkQueueWaitIdle(VkQueue q)
{
	VkResult r;
	FAIL_IF_ASKED(vkQueueWaitIdle);
	FAIL_IF_LOST();
	if (device_hangs)
	{
		wait_that_hangs("vkQueueWaitIdle", UINT64_MAX);
		return 0;
	}
	ENTER(vkQueueWaitIdle);
	r = submissions_let_go();
	if (!r)
		r = real_vkQueueWaitIdle(q);
	submissions_end(submission_recorded - 1);
	LEAVE;
	return r;
}

EXPORT VkResult vkCreateFence(VkDevice d, const VkFenceCreateInfo *i, const void *a, VkFence *f)
{
	VkResult r;
	FAIL_IF_ASKED(vkCreateFence);
	r = real_vkCreateFence(d, i, a, f);
	pthread_mutex_lock(&watch_lock);
	if (!r)
		object_make(FENCE, *f);
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyFence(VkDevice d, VkFence f, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(FENCE, f);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyFence(d, f, a);
}

/* Return 0 at the first missing fence and report the operation. The caller holds watch_lock. */
static int check_fences(uint32_t n, const VkFence *f, char const *operation)
{
	uint32_t i;
	for (i = 0; i < n; i++)
		if (!check_there(FENCE, f[i], operation))
			return 0;
	return 1;
}

EXPORT VkResult vkResetFences(VkDevice d, uint32_t n, const VkFence *f)
{
	uint32_t i;
	FAIL_IF_ASKED(vkResetFences);
	pthread_mutex_lock(&watch_lock);
	if (!check_fences(n, f, "a fence taken back"))
	{
		pthread_mutex_unlock(&watch_lock);
		return REFUSED;
	}
	for (i = 0; i < n; i++)
	{
		struct object *o = object_find(FENCE, f[i]);
		if (o && o->pending && o->submission > submission_finished)
			report("a fence taken back while its submission is out");
		if (o)
			o->pending = 0;
	}
	pthread_mutex_unlock(&watch_lock);
	return real_vkResetFences(d, n, f);
}

/* With watch_lock held, retire work through the submission covered by this fence, if pending. */
static void retire_fence_submission(VkFence fence)
{
	struct object *o = object_find(FENCE, fence);
	if (o && o->pending)
		submissions_end(o->submission);
}

/* Wait for the fences and retire their submissions when the driver returns success.
   The watch then treats every listed fence as finished, even when the caller asks
   to wait for any one of them. After WATCH_HANG_MS expires, a simulated wait
   returns success without retiring submissions. */
EXPORT VkResult vkWaitForFences(VkDevice d, uint32_t n, const VkFence *f, VkBool32 all, uint64_t t)
{
	VkResult r;
	uint32_t i;
	check_driver_data("vkWaitForFences");
	FAIL_IF_ASKED(vkWaitForFences);
	FAIL_IF_LOST();
	if (device_hangs)
	{
		if (!device_silent())
			return 0;
		wait_that_hangs("vkWaitForFences", t);
		device_given_up = 1;
		waits_unanswered++;
		return VK_TIMEOUT;
	}
	pthread_mutex_lock(&watch_lock);
	if (!check_fences(n, f, "a wait"))
	{
		pthread_mutex_unlock(&watch_lock);
		return REFUSED;
	}
	pthread_mutex_unlock(&watch_lock);
	call_slow("vkWaitForFences");
	pthread_mutex_lock(&watch_lock);
	submissions_let_go();
	pthread_mutex_unlock(&watch_lock);
	/* With WATCH_HANG set, wait until the host's driver is done, however often its wait times out.
	   Such a run can give the backend a short limit on its waits (HALO2_PORT_VULKAN_WAIT). A driver that draws
	   on the processor can take longer for a frame on a busy PC, and only the simulated hang may use the limit up. */
	do
		r = real_vkWaitForFences(d, n, f, all, t);
	while (r == VK_TIMEOUT && getenv("WATCH_HANG"));
	pthread_mutex_lock(&watch_lock);
	if (r == VK_SUCCESS)
		for (i = 0; i < n; i++)
			retire_fence_submission(f[i]);
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT VkResult vkGetFenceStatus(VkDevice d, VkFence f)
{
	VkResult r;
	FAIL_IF_ASKED(vkGetFenceStatus);
	FAIL_IF_LOST();
	if (device_hangs)
		return NOT_READY;
	pthread_mutex_lock(&watch_lock);
	if (!check_there(FENCE, f, "a fence asked"))
	{
		pthread_mutex_unlock(&watch_lock);
		return REFUSED;
	}
	if (held_back_count && ++status_asked > ASKED_MOST)
		submissions_let_go();
	r = real_vkGetFenceStatus(d, f);
	if (r == VK_SUCCESS)
		retire_fence_submission(f);
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT VkResult vkCreateCommandPool(VkDevice d, const VkCommandPoolCreateInfo *i, const void *a, VkCommandPool *p)
{
	VkCommandPoolCreateInfo info = *i;
	FAIL_IF_ASKED(vkCreateCommandPool);
	if (families_played)
	{
		if ((int)info.queueFamilyIndex != family_open)
			report("a command pool of another family than the device's queue");
		info.queueFamilyIndex = 0;
	}
	return real_vkCreateCommandPool(d, &info, a, p);
}

EXPORT void vkDestroyCommandPool(VkDevice d, VkCommandPool p, const void *a)
{
	struct object *o, *next;
	int i;
	pthread_mutex_lock(&watch_lock);
	if (submission_recorded > submission_finished + 1)
		report("the command pool destroyed while commands are out");
	/* its command buffers go with it, and what was being recorded in them was never given */
	submissions_end(submission_recorded);
	submission_recorded++;
	for (i = 0; i < OBJECT_BUCKETS; i++)
		for (o = object_table[i]; o; o = next)
		{
			next = o->next;
			if (o->kind == COMMANDS && o->pool == p)
				object_drop(COMMANDS, o->handle);
		}
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyCommandPool(d, p, a);
}

EXPORT VkResult vkAllocateCommandBuffers(VkDevice d, const VkCommandBufferAllocateInfo *i, VkCommandBuffer *c)
{
	VkResult r;
	uint32_t k;
	FAIL_IF_ASKED(vkAllocateCommandBuffers);
	r = real_vkAllocateCommandBuffers(d, i, c);
	pthread_mutex_lock(&watch_lock);
	for (k = 0; !r && k < i->commandBufferCount; k++)
		object_make(COMMANDS, (uintptr_t)c[k])->pool = i->commandPool;
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT VkResult vkBeginCommandBuffer(VkCommandBuffer c, const VkCommandBufferBeginInfo *i)
{
	struct object *o;
	FAIL_IF_ASKED(vkBeginCommandBuffer);
	ENTER(vkBeginCommandBuffer);
	o = object_find(COMMANDS, (uintptr_t)c);
	if (!o)
	{
		report("a command buffer begun that is gone");
		LEAVE;
		return REFUSED;
	}
	if (o->submission > submission_finished)
		report("a command buffer begun while its commands are out");
	o->flags = COMMANDS_BEGUN;
	/* Unless another buffer is already recording the frame, this is the
	   frame's buffer. A second buffer runs first and leaves the frame's state intact. */
	o = frame_commands ? object_find(COMMANDS, (uintptr_t)frame_commands) : NULL;
	if (!o || o->flags != COMMANDS_BEGUN || frame_commands == c)
	{
		frame_commands = c;
		memset(&bound, 0, sizeof(bound));
		compute_pipeline = compute_set = NULL;
		/* (the commands before may have been dropped in the middle of a pass, as when a card is lost) */
		in_pass = 0;
		pass_now = framebuffer_now = NULL;
	}
	LEAVE;
	return real_vkBeginCommandBuffer(c, i);
}

EXPORT VkResult vkEndCommandBuffer(VkCommandBuffer c)
{
	struct object *o;
	int i;
	FAIL_IF_ASKED(vkEndCommandBuffer);
	ENTER(vkEndCommandBuffer);
	check_outside_pass("the commands' end");
	/* Check that a barrier makes each transfer write to a buffer visible
	   to the host before it reads the buffer. */
	for (o = objects_followed; o; o = o->next_followed)
		for (i = 0; o->kind == BUFFER && i < o->count; i++)
			if (o->list[i].write && (o->list[i].stage & VK_PIPELINE_STAGE_TRANSFER_BIT) &&
				!(o->list[i].avail && (o->list[i].seen_stage & VK_PIPELINE_STAGE_HOST_BIT) &&
				(o->list[i].seen_access & VK_ACCESS_HOST_READ_BIT)))
				report("no order: buffer, the processor's read (host) after %s", o->list[i].what);
	if ((o = object_find(COMMANDS, (uintptr_t)c)))
	{
		if (o->flags != COMMANDS_BEGUN)
			report("a command buffer ended that was not begun");
		o->flags = COMMANDS_ENDED;
	}
	LEAVE;
	return real_vkEndCommandBuffer(c);
}
