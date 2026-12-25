/* port/graphics/host/vulkan_watch_submit.c: what is given to the card: the queue, the fences, the command
   buffers, and the end of what they held. */

#include "vulkan_watch.h"

void check_outside_pass(char const *what) { if (in_pass) report("%s inside a pass", what); }

void enter_commands(char const *name)
{
	if (pthread_mutex_trylock(&commands_lock))
	{
		report("two threads at once: %s", name);
		pthread_mutex_lock(&commands_lock);
	}
	pthread_mutex_lock(&watch_lock);
}

/* a command of the buffer that goes ahead is outside the frame's pass */
void enter_buffer(char const *name, VkCommandBuffer c)
{
	enter_commands(name);
	into_buffer_ahead = c != frame_commands;
	if (into_buffer_ahead)
	{
		pass_of_frame = in_pass;
		in_pass = 0;
	}
}

void leave_commands(void)
{
	if (into_buffer_ahead)
		in_pass = pass_of_frame;
	into_buffer_ahead = 0;
	pthread_mutex_unlock(&watch_lock);
	pthread_mutex_unlock(&commands_lock);
}

/* ---- submissions ---- */
static struct { VkQueue queue; VkCommandBuffer commands[2]; uint32_t count; VkFence fence; } held_back[16];
static int status_asked;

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
		s.sType = 4;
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
		/* what was held back is never drawn, what was given ends (the host's
		   own device is not lost), and what was being recorded is over */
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

EXPORT VkResult vkQueueSubmit(VkQueue q, uint32_t n, const VkSubmitInfo *s, VkFence fence)
{
	VkResult r = 0;
	uint32_t const buffers = n ? s->commandBufferCount : 0;
	uint32_t k;
	struct object *f;
	int refused;
	check_driver_data("vkQueueSubmit");
	FAIL_IF_ASKED(vkQueueSubmit);
	drawing_thread = pthread_self();
	has_drawn = 1;
	if (n && ++device_submits == submission_asked("WATCH_LOST"))
		device_lose();
	FAIL_IF_LOST();
	ENTER(vkQueueSubmit);
	if (n && device_submits == submission_asked("WATCH_HANG"))
	{
		device_hangs = 1;
		device_hangs_from = milliseconds();
	}
	refused = !check_there(FENCE, fence, "a submission");
	if (n > 1 || buffers > 2 || (n && !buffers))
		report("a submission of more than two command buffers (not followed)");
	for (k = 0; k < buffers && k < 2; k++)
	{
		if (!check_there(COMMANDS, (uintptr_t)s->pCommandBuffers[k], "a submission"))
		{
			refused = 1;
			continue;
		}
		f = object_find(COMMANDS, (uintptr_t)s->pCommandBuffers[k]);
		if (f->flags != 2)
		{
			report("a command buffer given that was not ended");
			refused = 1;
		}
		if (f->pending && f->submission > submission_finished)
			report("a command buffer given while its last commands are out");
		if ((s->pCommandBuffers[k] == frame_commands) != (k == buffers - 1))
		{
			report("the command buffers of a submission in another order than they were made for");
			refused = 1;
		}
	}
	if (refused)
	{
		/* (the host's driver is not given it) */
		LEAVE;
		return -3;
	}
	f = fence ? object_find(FENCE, fence) : NULL;
	if (f)
	{
		if (f->pending)
			report("a fence given twice");
		f->pending = 1;
		f->submission = n ? submission_recorded : submission_recorded - 1;       /* (none: all that was given) */
	}
	for (k = 0; k < buffers && k < 2; k++)
	{
		f = object_find(COMMANDS, (uintptr_t)s->pCommandBuffers[k]);
		f->pending = 1;
		f->submission = submission_recorded;
	}
	if (n)
	{
		submission_recorded++;
		submissions_made++;
	}
	if (device_hangs)
		;                                    /* (never given to the host's own) */
	else if (option_lazy)
	{
		if (held_back_count == 16)
			submissions_let_go();
		held_back[held_back_count].queue = q;
		for (k = 0; k < buffers && k < 2; k++)
			held_back[held_back_count].commands[k] = s->pCommandBuffers[k];
		held_back[held_back_count].count = k;
		held_back[held_back_count++].fence = fence;
	}
	else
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
	if (!r)
		object_make(FENCE, *f);
	return r;
}

EXPORT void vkDestroyFence(VkDevice d, VkFence f, const void *a)
{
	object_drop(FENCE, f);
	real_vkDestroyFence(d, f, a);
}

EXPORT VkResult vkResetFences(VkDevice d, uint32_t n, const VkFence *f)
{
	uint32_t i;
	FAIL_IF_ASKED(vkResetFences);
	pthread_mutex_lock(&watch_lock);
	for (i = 0; i < n; i++)
		if (!check_there(FENCE, f[i], "a fence taken back"))
		{
			pthread_mutex_unlock(&watch_lock);
			return -3;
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
		return VK_TIMEOUT;
	}
	pthread_mutex_lock(&watch_lock);
	for (i = 0; i < n; i++)
		if (!check_there(FENCE, f[i], "a wait"))
		{
			pthread_mutex_unlock(&watch_lock);
			return -3;
		}
	pthread_mutex_unlock(&watch_lock);
	call_slow("vkWaitForFences");
	pthread_mutex_lock(&watch_lock);
	submissions_let_go();
	pthread_mutex_unlock(&watch_lock);
	r = real_vkWaitForFences(d, n, f, all, t);
	pthread_mutex_lock(&watch_lock);
	for (i = 0; !r && i < n; i++)
	{
		struct object *o = object_find(FENCE, f[i]);
		if (o && o->pending)
			submissions_end(o->submission);
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT VkResult vkGetFenceStatus(VkDevice d, VkFence f)
{
	VkResult r;
	struct object *o;
	FAIL_IF_ASKED(vkGetFenceStatus);
	FAIL_IF_LOST();
	if (device_hangs)
		return 1;
	pthread_mutex_lock(&watch_lock);
	if (!check_there(FENCE, f, "a fence asked"))
	{
		pthread_mutex_unlock(&watch_lock);
		return -3;
	}
	if (held_back_count && ++status_asked > 40)
		submissions_let_go();
	r = real_vkGetFenceStatus(d, f);
	o = object_find(FENCE, f);
	if (!r && o && o->pending)
		submissions_end(o->submission);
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
	if (submission_recorded > submission_finished + 1)
		report("the command pool destroyed while commands are out");
	/* what was being recorded in it goes with it, and was never given */
	submissions_end(submission_recorded);
	submission_recorded++;
	real_vkDestroyCommandPool(d, p, a);
}

EXPORT VkResult vkAllocateCommandBuffers(VkDevice d, const VkCommandBufferAllocateInfo *i, VkCommandBuffer *c)
{
	VkResult r;
	uint32_t k;
	FAIL_IF_ASKED(vkAllocateCommandBuffers);
	r = real_vkAllocateCommandBuffers(d, i, c);
	for (k = 0; !r && k < i->commandBufferCount; k++)
		object_make(COMMANDS, (uintptr_t)c[k]);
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
		return -3;
	}
	if (o->submission > submission_finished)
		report("a command buffer begun while its commands are out");
	o->flags = 1;
	o = frame_commands ? object_find(COMMANDS, (uintptr_t)frame_commands) : NULL;
	if (!o || o->flags != 1 || frame_commands == c)
	{
		frame_commands = c;
		memset(&bound, 0, sizeof(bound));
		compute_pipeline = compute_set = NULL;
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
	/* a buffer copies went into is the processor's to read once these are
	   finished: only if a barrier gave the copy to it */
	for (o = objects_followed; o; o = o->next_followed)
		for (i = 0; o->kind == BUFFER && i < o->count; i++)
			if (o->list[i].write && (o->list[i].stage & 0x1000) &&
				!(o->list[i].avail && (o->list[i].seen_stage & 0x4000) &&
				(o->list[i].seen_access & 0x2000)))
				report("no order: buffer, the processor's read (host) after %s", o->list[i].what);
	if ((o = object_find(COMMANDS, (uintptr_t)c)))
	{
		if (o->flags != 1)
			report("a command buffer ended that was not begun");
		o->flags = 2;
	}
	LEAVE;
	return real_vkEndCommandBuffer(c);
}
