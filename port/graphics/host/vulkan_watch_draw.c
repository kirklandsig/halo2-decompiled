/* port/graphics/host/vulkan_watch_draw.c checks pipeline bindings, draws, compute dispatches,
   descriptor sets and queries for the Vulkan watch.
   Start at vkCmdDraw. The commands above it record the drawing state. check_set_reads follows
   the bindings that the pipeline's shaders declare. The descriptor set commands below record
   what each binding holds. */

#include "vulkan_watch.h"

/* ---- pipelines bound and draws ---- */
EXPORT void vkCmdBindPipeline(VkCommandBuffer c, uint32_t point, VkPipeline p)
{
	struct object *o = object_find(PIPELINE, p);
	ENTER_BUFFER(vkCmdBindPipeline);
	if (!o)
	{
		report("a pipeline bound that is gone");
		LEAVE;
		return;
	}
	object_use(o);
	if (point)
		compute_pipeline = o;
	else
	{
		bound.pipeline = o;
		bound.state |= S_PIPELINE;
	}
	real_vkCmdBindPipeline(c, point, p);
	LEAVE;
}

EXPORT void vkCmdBindVertexBuffers(VkCommandBuffer c, uint32_t f, uint32_t n, const VkBuffer *b,
	const VkDeviceSize *at)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = object_find(BUFFER, b[0]);
	if (!o)
		report("a buffer of corners bound that is gone");
	else if (!(o->usage & 0x80))
		report("a buffer of corners bound that was not made for it");
	object_use(o);
	check_in_memory(o);
	pthread_mutex_unlock(&watch_lock);
	if (!o)
		return;
	real_vkCmdBindVertexBuffers(c, f, n, b, at);
}

EXPORT void vkCmdSetViewport(VkCommandBuffer c, uint32_t f, uint32_t n, const VkViewport *v)
{
	float const most = 4096.0f;                /* (what every card takes) */
	if (v->width <= 0 || v->width > most || v->height == 0 || v->height > most || v->x < -2 * most ||
		v->y < -2 * most || v->x + v->width > 2 * most - 1 || v->y + v->height > 2 * most - 1 || v->minDepth < 0 ||
		v->maxDepth > 1)
		report("a viewport past what every card takes");
	bound.state |= S_VIEWPORT;
	real_vkCmdSetViewport(c, f, n, v);
}

EXPORT void vkCmdSetScissor(VkCommandBuffer c, uint32_t f, uint32_t n, const VkRect2D *s)
{
	if (s->offset.x < 0 || s->offset.y < 0)
		report("a scissor below 0");
	bound.state |= S_SCISSOR;
	real_vkCmdSetScissor(c, f, n, s);
}

EXPORT void vkCmdSetBlendConstants(VkCommandBuffer c, const float *b)
{
	bound.state |= S_BLEND;
	real_vkCmdSetBlendConstants(c, b);
}

EXPORT void vkCmdSetStencilCompareMask(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	bound.state |= S_COMPARE;
	real_vkCmdSetStencilCompareMask(c, f, m);
}

EXPORT void vkCmdSetStencilWriteMask(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	bound.state |= S_WRITE;
	real_vkCmdSetStencilWriteMask(c, f, m);
}

EXPORT void vkCmdSetStencilReference(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	bound.state |= S_REFERENCE;
	real_vkCmdSetStencilReference(c, f, m);
}

static void check_set_reads(struct object *set, uint32_t bindings, uint32_t stage)
{
	int k;
	if (!set)
		return;
	object_use(set);
	for (k = 0; k < 8; k++)
	{
		struct slot *s = &set->slots[k];
		struct object *o;
		if (!(bindings & (1u << k)))
			continue;
		if (!s->type && !s->view && !s->buffer)
		{
			report("a draw reads binding %d of a set, which nothing was written to", k);
			continue;
		}
		if (s->type == 1 || s->type == 10)
		{
			struct object *v = object_still(VIEW, s->view, s->serial),
				*sampler = object_still(SAMPLER, s->sampler, s->sampler_serial);
			if (!v)
			{
				report("a draw reads a view that is gone (binding %d)", k);
				continue;
			}
			o = image_of_view(s->view);
			if (!o)
			{
				report("a draw reads an image that is gone (binding %d)", k);
				continue;
			}
			if (s->type == 1 && s->sampler && !sampler)
				report("a draw reads through a sampler that is gone (binding %d)", k);
			if (sampler && sampler->linear && !(format_uses(o->format, o->linear) & 0x1000))
				report("a draw reads a format through a filter that this card does not filter (%u)", o->format);
			if (!o->written)
				report("a draw reads an image that nothing was written to, or whose content a change of layout gave up");
			object_use(sampler);
			if (o->layout != s->layout)
				report("a draw reads a %s in layout %u as %u", image_name(o), o->layout, s->layout);
			access_check(o, 0x80, s->type == 10 ? 0x10 : 0x20, 0, 0, ~0ull,
				s->type == 10 ? "a shader reads the target" : "a shader reads it");
			if (s->type == 1 && in_pass && pass_now && framebuffer_now)
			{
				int at;
				for (at = 0; at < framebuffer_now->view_count; at++)
					if (image_of_view(framebuffer_now->views[at]) == o)
						report("a draw reads the image it draws into as a texture");
			}
		}
		else
		{
			o = object_still(BUFFER, s->buffer, s->serial);
			if (!o)
			{
				report("a draw reads a buffer that is gone (binding %d)", k);
				continue;
			}
			object_use(o);
			if (stage == 0x800)
				continue;
			access_check(o, stage, 0x20, 0, s->offset, s->range == ~0ull ? o->size : s->offset + s->range,
				"a shader reads it");
		}
	}
}

EXPORT void vkCmdDraw(VkCommandBuffer c, uint32_t n, uint32_t in, uint32_t f, uint32_t fi)
{
	int lacking;
	ENTER_BUFFER(vkCmdDraw);
	if (!in_pass)
		report("a draw outside a pass");
	/* (a set only where the pipeline's shaders declare bindings) */
	lacking = ~bound.state & (S_VIEWPORT | S_SCISSOR | S_PIPELINE |
		(bound.pipeline && bound.pipeline->bindings ? S_SET : 0));
	if (lacking)
		report("a draw with state never set in its command buffer (%x)", lacking);
	if (bound.pipeline)
		check_set_reads(bound.set, bound.pipeline->bindings, 0x88);
	if (pass_now && framebuffer_now)
	{
		if (pass_now->colour >= 0)
			access_check(image_of_view(framebuffer_now->views[pass_now->colour]), 0x400, 0x100, 1, 0, ~0ull, "a draw");
		if (pass_now->deep >= 0 && bound.pipeline && bound.pipeline->depth_or_stencil_test)
			access_check(image_of_view(framebuffer_now->views[pass_now->deep]), 0x300, 0x400, 1, 0, ~0ull,
				"a draw's depth");
	}
	real_vkCmdDraw(c, n, in, f, fi);
	LEAVE;
}

EXPORT void vkCmdDispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z)
{
	int k;
	ENTER_BUFFER(vkCmdDispatch);
	check_outside_pass("a dispatch");
	if (families_played && !family_computes[family_open])
		report("a dispatch on a queue that runs no compute shaders");
	if (x > 65535 || y > 65535 || z > 65535)
		report("a dispatch of over 65535 groups");
	if (!compute_pipeline)
	{
		report("a dispatch with no pipeline bound, or one that is gone");
		LEAVE;
		return;
	}
	object_use(compute_pipeline);
	if (compute_set && compute_pipeline)
	{
		object_use(compute_set);
		for (k = 0; k < 8; k++)
			if ((compute_pipeline->bindings & (1u << k)) && compute_set->slots[k].type == 7)
			{
				struct slot *s = &compute_set->slots[k];
				struct object *o = object_find(BUFFER, s->buffer);
				if (o)
					access_check(o, 0x800, 0x60, 1, s->offset, s->range == ~0ull ? o->size : s->offset + s->range,
						"a compute shader's reads and writes");
			}
	}
	real_vkCmdDispatch(c, x, y, z);
	LEAVE;
}

EXPORT void vkCmdPushConstants(VkCommandBuffer c, VkPipelineLayout l, VkFlags s, uint32_t o, uint32_t n,
	const void *p)
{
	if (o + n > 128)
		report("over 128 bytes of push constants");
	real_vkCmdPushConstants(c, l, s, o, n, p);
}

/* ---- descriptor sets ---- */
EXPORT VkResult vkCreateSampler(VkDevice d, const VkSamplerCreateInfo *i, const void *a, VkSampler *s)
{
	VkResult r;
	FAIL_IF_ASKED(vkCreateSampler);
	if (i->anisotropyEnable)
	{
		check_feature(F_ANISOTROPY, "a sampler that reads along a slant");
		if (i->maxAnisotropy > own_limits.maxSamplerAnisotropy && own_limits.maxSamplerAnisotropy != 0.0f)
			report("a sampler of more reads along a slant than this card makes");
	}
	r = real_vkCreateSampler(d, i, a, s);
	if (!r)
	{
		pthread_mutex_lock(&watch_lock);
		object_make(SAMPLER, *s)->linear = i->magFilter == 1 || i->minFilter == 1;
		if (++samplers_live == (own_limits.maxSamplerAllocationCount ? own_limits.maxSamplerAllocationCount : 4000) +
			1ul)
			report("more samplers at once than this card makes (%lu)", samplers_live - 1);
		pthread_mutex_unlock(&watch_lock);
	}
	return r;
}

EXPORT void vkDestroySampler(VkDevice d, VkSampler s, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	if (s && object_find(SAMPLER, s))
		samplers_live--;
	object_drop(SAMPLER, s);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroySampler(d, s, a);
}

EXPORT VkResult vkCreateDescriptorPool(VkDevice d, const VkDescriptorPoolCreateInfo *i, const void *a,
	VkDescriptorPool *p)
{
	VkResult r;
	FAIL_IF_ASKED(vkCreateDescriptorPool);
	r = real_vkCreateDescriptorPool(d, i, a, p);
	if (!r)
	{
		/* the room it was made with: so many sets, so many descriptors of
		   each type. The software driver gives sets past it; a card says no,
		   and by Vulkan 1.0 alone what happens then is not defined at all */
		struct object *o;
		uint32_t k;
		pthread_mutex_lock(&watch_lock);
		o = object_make(POOL, *p);
		o->held_most[11] = i->maxSets;
		for (k = 0; k < i->poolSizeCount; k++)
			if (i->pPoolSizes[k].type <= 10)
				o->held_most[i->pPoolSizes[k].type] += i->pPoolSizes[k].descriptorCount;
		pthread_mutex_unlock(&watch_lock);
	}
	return r;
}

static void pool_empty(VkDescriptorPool p, char const *what)
{
	int i;
	for (i = 0; i < 65536; i++)
	{
		struct object **at = &object_table[i];
		while (*at)
		{
			struct object *o = *at;
			if (o->kind == SET && o->pool == p)
			{
				struct object *const of = object_find(POOL, p);
				uint32_t type;
				for (type = 0; of && type < 12; type++)
					of->held[type] -= of->held[type] < o->held[type] ? of->held[type] : o->held[type];
				if (o->used > submission_finished)
					report("%s while commands use its sets", what);
				if (bound.set == o)
					bound.set = NULL;
				if (compute_set == o)
					compute_set = NULL;
				*at = o->next;
				free(o);
			}
			else
				at = &o->next;
		}
	}
}

EXPORT void vkDestroyDescriptorPool(VkDevice d, VkDescriptorPool p, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	pool_empty(p, "a set pool destroyed");
	object_drop(POOL, p);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyDescriptorPool(d, p, a);
}

EXPORT VkResult vkResetDescriptorPool(VkDevice d, VkDescriptorPool p, VkFlags f)
{
	FAIL_IF_ASKED(vkResetDescriptorPool);
	pthread_mutex_lock(&watch_lock);
	pool_empty(p, "a set pool emptied");
	pthread_mutex_unlock(&watch_lock);
	return real_vkResetDescriptorPool(d, p, f);
}

EXPORT VkResult vkAllocateDescriptorSets(VkDevice d, const VkDescriptorSetAllocateInfo *i, VkDescriptorSet *s)
{
	VkResult r;
	uint32_t k;
	FAIL_IF_ASKED(vkAllocateDescriptorSets);
	{
		/* the pool has room for them: sets, and descriptors of each type */
		struct object *pool, *layout;
		uint32_t wanted[12] = { 0 }, type;
		int full = 0;
		pthread_mutex_lock(&watch_lock);
		pool = object_find(POOL, i->descriptorPool);
		if (!pool)
			report("sets asked of a pool that is gone");
		for (k = 0; k < i->descriptorSetCount; k++)
		{
			wanted[11]++;
			if (!(layout = object_find(LAYOUT, i->pSetLayouts[k])))
				report("a set asked for with a layout that is gone");
			for (type = 0; layout && type < 11; type++)
				wanted[type] += layout->held[type];
		}
		for (type = 0; pool && type < 12; type++)
			if (wanted[type] && pool->held[type] + wanted[type] > pool->held_most[type])
			{
				if (!full)
					report(type == 11 ? "a set asked of a pool that has no room for one more (made for %u)" :
						"a set asked of a pool that has no room for its descriptors (made for %u of that type)",
						pool->held_most[type]);
				full = 1;
			}
		pthread_mutex_unlock(&watch_lock);
		if (!pool)
			return -3;
		if (full)
			return -1000069000;          /* the pool is out of memory, as a card says */
	}
	r = real_vkAllocateDescriptorSets(d, i, s);
	pthread_mutex_lock(&watch_lock);
	for (k = 0; !r && k < i->descriptorSetCount; k++)
	{
		struct object *const o = object_make(SET, s[k]), *const pool = object_find(POOL, i->descriptorPool);
		struct object *const layout = object_find(LAYOUT, i->pSetLayouts[k]);
		uint32_t type;
		o->pool = i->descriptorPool;
		o->held[11] = 1;
		for (type = 0; layout && type < 11; type++)
			o->held[type] = layout->held[type];
		for (type = 0; pool && type < 12; type++)
			pool->held[type] += o->held[type];
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

/* Check the image's use and layout and return 0 if the view, image or sampler is gone. */
static int check_image_descriptor(uint32_t type, VkDescriptorImageInfo const *info)
{
	struct object *view = object_find(VIEW, info->imageView);
	int refused = 0;
	if (type != 0 && (!view || !object_still(IMAGE, view->of, view->of_serial)))
	{
		report("a set written with %s that is gone", view ? "a view of an image" : "a view");
		refused = 1;
	}
	else if (type != 0)
	{
		struct object *image = object_find(IMAGE, view->of);
		uint32_t const layout = info->imageLayout;
		if (!(image->usage & (type == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT ?
			VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT : VK_IMAGE_USAGE_SAMPLED_BIT)))
			report("a set written with an image that was not made to be read so (uses %x)", image->usage);
		if (layout != 1 && layout != 4 && layout != 5)
			report("a set written with an image to be read in a layout that is not for reading (%u)", layout);
	}
	if (type <= 1 && !check_there(SAMPLER, info->sampler, "a set written"))
		refused = 1;
	return !refused;
}

/* Check the buffer's use and byte range and return 0 if the buffer is gone. */
static int check_buffer_descriptor(uint32_t type, VkDescriptorBufferInfo const *info)
{
	struct object *buffer = object_find(BUFFER, info->buffer);
	if (!buffer)
	{
		report("a set written with a buffer that is gone");
		return 0;
	}
	if (!(buffer->usage & (type == 6 || type == 8 ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT : VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)))
		report("a set written with a buffer that was not made to be read so (uses %x)", buffer->usage);
	if (info->offset >= buffer->size || (info->range != ~(VkDeviceSize)0 && info->range > buffer->size - info->offset))
		report("a set written with a part of a buffer past its end");
	return 1;
}

/* Check every write and refuse the whole update if any set or resource is gone. */
static int check_descriptor_writes(uint32_t n, VkWriteDescriptorSet const *w)
{
	uint32_t k;
	int refused = 0;
	for (k = 0; k < n; k++)
	{
		if (!object_find(SET, w[k].dstSet))
		{
			report("a set written that is gone");
			refused = 1;
		}
		if (w[k].pImageInfo && (w[k].descriptorType <= 2 || w[k].descriptorType == 10))
			refused |= !check_image_descriptor(w[k].descriptorType, w[k].pImageInfo);
		else if (w[k].pBufferInfo && w[k].descriptorType >= 6 && w[k].descriptorType <= 9)
			refused |= !check_buffer_descriptor(w[k].descriptorType, w[k].pBufferInfo);
	}
	return !refused;
}

/* Record the binding and its objects' serial numbers so a later draw can detect reused handles. */
static void record_descriptor_write(VkWriteDescriptorSet const *write)
{
	struct object *set = object_find(SET, write->dstSet);
	struct slot *s;
	if (!set || write->dstBinding >= 8)
		return;
	if (set->used > submission_finished)
		report("a set written while commands use it");
	s = &set->slots[write->dstBinding];
	s->type = write->descriptorType;
	if (write->pImageInfo && (s->type == 1 || s->type == 10))
	{
		VkDescriptorImageInfo const *info = write->pImageInfo;
		struct object *named = object_find(VIEW, info->imageView);
		s->view = info->imageView;
		s->layout = info->imageLayout;
		s->serial = named ? named->serial : 0;
		s->sampler = s->type == 1 ? info->sampler : 0;
		named = s->sampler ? object_find(SAMPLER, s->sampler) : NULL;
		s->sampler_serial = named ? named->serial : 0;
	}
	else if (write->pBufferInfo)
	{
		VkDescriptorBufferInfo const *info = write->pBufferInfo;
		struct object *buffer = object_find(BUFFER, info->buffer);
		s->buffer = info->buffer;
		s->serial = buffer ? buffer->serial : 0;
		s->offset = info->offset;
		s->range = info->range;
		if (s->offset % 256)
			report("a %s buffer's place in a set is no multiple of 256 (what a card may ask)",
				s->type == 6 ? "uniform" : "storage");
		if (s->type == 6 && s->range > 16384)
			report("a uniform buffer over 16384 bytes");
		if (s->type == 7 && s->range != ~0ull && s->range > 134217728)
			report("a storage buffer over 128 MB");
	}
}

/* Check all descriptor writes before recording any of them and forwarding the update to the driver. */
EXPORT void vkUpdateDescriptorSets(VkDevice d, uint32_t n, const VkWriteDescriptorSet *w, uint32_t cn, const void *cp)
{
	uint32_t k;
	pthread_mutex_lock(&watch_lock);
	if (!check_descriptor_writes(n, w))
	{
		pthread_mutex_unlock(&watch_lock);
		return;
	}
	for (k = 0; k < n; k++)
		record_descriptor_write(&w[k]);
	pthread_mutex_unlock(&watch_lock);
	real_vkUpdateDescriptorSets(d, n, w, cn, cp);
}

EXPORT void vkCmdBindDescriptorSets(VkCommandBuffer c, uint32_t point, VkPipelineLayout l, uint32_t f, uint32_t n,
	const VkDescriptorSet *s, uint32_t dn, const uint32_t *dp)
{
	struct object *o = object_find(SET, s[0]);
	ENTER_BUFFER(vkCmdBindDescriptorSets);
	if (!o)
		report("a set bound that is gone");
	object_use(o);
	if (point)
		compute_set = o;
	else
	{
		uint32_t k, filled = 0;
		bound.set = o;
		bound.state |= S_SET;
		for (k = 0; o && k < 8; k++)
			filled += o->slots[k].type == 1 && object_still(VIEW, o->slots[k].view, o->slots[k].serial);
		if (o && filled < o->held[1])
			report("a set bound with a texture's place empty (Mesa 22's software driver ends the program at one)");
	}
	if (dn)
	{
		uint32_t k;
		for (k = 0; k < dn; k++)
			if (dp[k] % 256)
				report("a buffer's place given with a set is no multiple of 256 (what a card may ask)");
	}
	real_vkCmdBindDescriptorSets(c, point, l, f, n, s, dn, dp);
	LEAVE;
}

/* ---- queries ---- */
EXPORT VkResult vkCreateQueryPool(VkDevice d, const VkQueryPoolCreateInfo *i, const void *a, VkQueryPool *q)
{
	VkResult r;
	FAIL_IF_ASKED(vkCreateQueryPool);
	r = real_vkCreateQueryPool(d, i, a, q);
	pthread_mutex_lock(&watch_lock);
	if (!r)
		object_make(QUERIES, *q)->size = i->queryCount;
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyQueryPool(VkDevice d, VkQueryPool q, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(QUERIES, q);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyQueryPool(d, q, a);
}

EXPORT void vkCmdResetQueryPool(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n)
{
	struct object *o = object_find(QUERIES, q);
	uint32_t k;
	ENTER_BUFFER(vkCmdResetQueryPool);
	check_outside_pass("a query's reset");
	if (!o || (uint64_t)f + n > o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		LEAVE;
		return;
	}
	object_use(o);
	for (k = 0; o && k < n && f + k < 4096; k++)
		o->query[f + k] = 1;
	real_vkCmdResetQueryPool(c, q, f, n);
	LEAVE;
}

EXPORT void vkCmdBeginQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k, VkFlags f)
{
	struct object *o = object_find(QUERIES, q);
	ENTER_BUFFER(vkCmdBeginQuery);
	if (!o || k >= o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		LEAVE;
		return;
	}
	if (f & 1)
		check_feature(F_PRECISE, "an exact count of pixels");
	object_use(o);
	/* (its count would say only whether any pixel passed) */
	if (option_least)
		report("a count of pixels asked of a card that has no exact one");
	if (!in_pass)
		report("a query begun outside a pass");
	if (o && k < 4096)
	{
		if (o->query[k] != 1)
			report("a query begun that was not taken back first");
		o->query[k] = 2;
	}
	real_vkCmdBeginQuery(c, q, k, f);
	LEAVE;
}

EXPORT void vkCmdEndQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k)
{
	struct object *o = object_find(QUERIES, q);
	ENTER_BUFFER(vkCmdEndQuery);
	if (!o || k >= o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		LEAVE;
		return;
	}
	object_use(o);
	if (!in_pass)
		report("a query ended outside a pass");
	if (o && k < 4096)
	{
		if (o->query[k] != 2)
			report("a query ended that was not begun");
		o->query[k] = 3;
	}
	real_vkCmdEndQuery(c, q, k);
	LEAVE;
}

VkResult own_counts(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p, VkDeviceSize stride,
	VkFlags flags)
{
	/* (nothing passed; the word after a count, when asked for, says that it is there) */
	uint32_t k, wide = flags & 1 ? 8 : 4;
	memset(p, 0, size);
	for (k = 0; k < n && flags & 4; k++)
		*((unsigned char *)p + (size_t)(k * stride) + wide) = 1;
	return 0;
}

EXPORT VkResult vkGetQueryPoolResults(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p,
	VkDeviceSize stride, VkFlags flags)
{
	FAIL_IF_ASKED(vkGetQueryPoolResults);
	FAIL_IF_LOST();
	if (flags & 2)
	{
		pthread_mutex_lock(&watch_lock);
		submissions_let_go();
		pthread_mutex_unlock(&watch_lock);
	}
	return real_vkGetQueryPoolResults(d, q, f, n, size, p, stride, flags);
}

EXPORT void vkCmdCopyQueryPoolResults(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n, VkBuffer b,
	VkDeviceSize at, VkDeviceSize stride, VkFlags flags)
{
	struct object *o = object_find(QUERIES, q), *into = object_find(BUFFER, b);
	ENTER_BUFFER(vkCmdCopyQueryPoolResults);
	check_outside_pass("a query's copy");
	if (!o || !into || (uint64_t)f + n > o->size)
	{
		report(!o ? "a query of a pool that is gone" : !into ? "a copy: a buffer that is gone" :
			"a query past its pool's count");
		LEAVE;
		return;
	}
	if (!(into->usage & 0x2))
		report("a query's copy into a buffer that was not made for it");
	object_use(o);
	access_check(object_find(BUFFER, b), 0x1000, 0x1000, 1, at, at + stride * n, "a query's copy into it");
	real_vkCmdCopyQueryPoolResults(c, q, f, n, b, at, stride, flags);
	LEAVE;
}
