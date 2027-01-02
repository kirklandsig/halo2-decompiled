/* port/graphics/host/vulkan_watch_draw.c checks pipeline bindings, draws, compute dispatches,
   descriptor sets and queries for the Vulkan watch.
   Start at check_draw. The commands above it record the drawing state. check_set_reads follows
   the bindings that the pipeline's shaders declare. The descriptor set commands below record
   what each binding holds. */

#include "vulkan_watch.h"
#include "../vulkan/light_numbers.h"

enum { STAGE_VERTEX_FRAGMENT = STAGE_VERTEX_SHADER | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT };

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
	if (point != VK_PIPELINE_BIND_POINT_GRAPHICS)
		compute_pipeline = o;
	else
	{
		bound.pipeline = o;
		bound.state |= S_PIPELINE;
	}
	real_vkCmdBindPipeline(c, point, p);
	LEAVE;
}

/* Return the buffer the command binds, or NULL if it is gone. Use WHAT to report a missing buffer
   or one that does not support USAGE. Mark the buffer as used and check that its memory still exists.
   The caller holds the watch's lock. */
static struct object *bound_buffer(VkBuffer b, VkFlags usage, char const *what)
{
	struct object *o = object_find(BUFFER, b);
	if (!o)
		report("%s bound that is gone", what);
	else if (!(o->usage & usage))
		report("%s bound that was not made for it", what);
	object_use(o);
	check_in_memory(o);
	return o;
}

EXPORT void vkCmdBindVertexBuffers(VkCommandBuffer c, uint32_t f, uint32_t n, const VkBuffer *b,
	const VkDeviceSize *at)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = bound_buffer(b[0], VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, "a buffer of corners");
	if (!f && n)
	{
		bound.vertices = o;
		bound.vertices_at = at[0];
	}
	pthread_mutex_unlock(&watch_lock);
	if (!o)
		return;
	real_vkCmdBindVertexBuffers(c, f, n, b, at);
}

/* the corners' numbers for the draws that follow, each of 32 bits, from the byte AT of the buffer on */
EXPORT void vkCmdBindIndexBuffer(VkCommandBuffer c, VkBuffer b, VkDeviceSize at, uint32_t type)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = bound_buffer(b, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, "an index buffer");
	if (o && (type != VK_INDEX_TYPE_UINT32 || at % sizeof(uint32_t) || at >= o->size))
		report("an index buffer bound past its end, between two numbers or with numbers that are not of 32 bits (%llu, type %u)",
			(unsigned long long)at, type);
	bound.numbers = o;
	bound.numbers_at = at;
	pthread_mutex_unlock(&watch_lock);
	if (!o)
		return;
	real_vkCmdBindIndexBuffer(c, b, at, type);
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
	real_vkCmdSetBlendConstants(c, b);
}

EXPORT void vkCmdSetStencilCompareMask(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	real_vkCmdSetStencilCompareMask(c, f, m);
}

EXPORT void vkCmdSetStencilWriteMask(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	real_vkCmdSetStencilWriteMask(c, f, m);
}

EXPORT void vkCmdSetStencilReference(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	real_vkCmdSetStencilReference(c, f, m);
}

/* Return the exclusive end of the descriptor's byte range, including the rest of the buffer for VK_WHOLE_SIZE. */
static inline __attribute__((always_inline)) uint64_t descriptor_end(struct slot const *s, struct object const *buffer)
{
	return s->range == VK_WHOLE_SIZE ? buffer->size : s->offset + s->range;
}

/* Check the images, samplers and buffers the bound graphics pipeline reads during a draw. */
static void check_set_reads(struct object *set, uint32_t bindings)
{
	int k;
	if (!set)
		return;
	object_use(set);
	for (k = 0; k < TRACKED_BINDINGS; k++)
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
		if (s->type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER || s->type == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT)
		{
			int const input = s->type == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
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
			if (!input && s->sampler && !sampler)
				report("a draw reads through a sampler that is gone (binding %d)", k);
			if (sampler && sampler->linear &&
				!(format_uses(o->format, o->linear) & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))
				report("a draw reads a format through a filter that this card does not filter (%u)", o->format);
			if (!o->written)
				report("a draw reads an image that nothing was written to, or whose content a change of layout gave up");
			object_use(sampler);
			if (o->layout != s->layout)
				report("a draw reads a %s in layout %u as %u", resource_description(o), o->layout, s->layout);
			access_check(o, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
				input ? VK_ACCESS_INPUT_ATTACHMENT_READ_BIT : VK_ACCESS_SHADER_READ_BIT,
				0, 0, ~0ull, input ? "a shader reads the target" : "a shader reads it");
			if (input)
				check_target_read(o, v->parts);
			if (!input && in_pass && pass_now && framebuffer_now)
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
			access_check(o, STAGE_VERTEX_FRAGMENT, VK_ACCESS_SHADER_READ_BIT, 0, s->offset,
				descriptor_end(s, o), "a shader reads it");
		}
	}
}

/* Checks the pass, drawing state and shader reads. Counts the color attachment as written, and the depth and
   stencil attachment when either test is enabled. The caller holds the watch's lock. */
static void check_draw(void)
{
	int lacking;
	if (!in_pass)
		report("a draw outside a pass");
	/* (a set only where the pipeline's shaders declare bindings) */
	lacking = ~bound.state & (S_VIEWPORT | S_SCISSOR | S_PIPELINE |
		(bound.pipeline && bound.pipeline->bindings ? S_SET : 0));
	if (lacking)
		report("a draw with state never set in its command buffer (%x)", lacking);
	if (bound.pipeline)
		check_set_reads(bound.set, bound.pipeline->bindings);
	if (pass_now && framebuffer_now)
	{
		if (pass_now->color_attachment >= 0)
		{
			struct object *const image = image_of_view(framebuffer_now->views[pass_now->color_attachment]);
			access_check(image, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 1, 0,
				~0ull, "a draw");
			target_drawn(image, VK_IMAGE_ASPECT_COLOR_BIT);
		}
		if (pass_now->depth_stencil_attachment >= 0 && bound.pipeline && bound.pipeline->depth_or_stencil_test)
		{
			struct object *const image = image_of_view(framebuffer_now->views[pass_now->depth_stencil_attachment]);
			access_check(image, STAGE_DEPTH_TESTS, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 1, 0, ~0ull,
				"a draw's depth");
			target_drawn(image, BOTH_PARTS);
		}
	}
}

/* A chip draw reads vertex attributes from the tail of the same part
   that holds binding 5. Check the actual numbers too, before submission. */
static void check_corner_numbers(uint32_t first, uint32_t count)
{
	struct object *v = bound.vertices, *memory;
	struct slot const *s = bound.set ? &bound.set->slots[5] : NULL;
	uint64_t const from = bound.vertices_at + (uint64_t)first * sizeof(uint32_t);
	uint64_t const to = from + (uint64_t)count * sizeof(uint32_t);
	if (!v || bound.vertices_at % sizeof(uint32_t) || to > v->size)
		report("a draw without a complete vertex buffer of corner numbers");
	else if (!s || s->type != VK_DESCRIPTOR_TYPE_STORAGE_BUFFER || s->buffer != v->handle ||
		s->range > own_limits.maxStorageBufferRange || descriptor_end(s, v) > bound.vertices_at)
		report("corner numbers must follow the storage buffer at binding 5");
	else
	{
		access_check(v, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT, 0, from, to,
			"a draw reads its corner numbers as vertices");
		memory = object_still(MEMORY, v->memory, v->memory_serial);
		if (!memory || !memory->mapping || v->bound_at + to > memory->mapped_end)
			report("a draw reads corner numbers outside the mapping");
		else
		{
			uint32_t const *numbers = (uint32_t const *)((unsigned char *)memory->mapping + v->bound_at + from);
			/* The chip shader passes one output vector per stored vector. */
			uint32_t const bytes = bound.pipeline->vertex_outputs * sizeof(float);
			for (uint32_t i = 0; i < count; i++)
				if (!bytes || (numbers[i] & PORT_VK_CORNER_NUMBER) >= s->range / bytes)
				{
					report("corner number past the range of binding 5");
					break;
				}
		}
	}
}

EXPORT void vkCmdDraw(VkCommandBuffer c, uint32_t count, uint32_t instances, uint32_t first, uint32_t first_instance)
{
	ENTER_BUFFER(vkCmdDraw);
	check_draw();
	if (bound.pipeline && bound.pipeline->corner_numbers)
		check_corner_numbers(first, count);
	real_vkCmdDraw(c, count, instances, first, first_instance);
	LEAVE;
}

EXPORT void vkCmdDrawIndexed(VkCommandBuffer c, uint32_t count, uint32_t instances, uint32_t first, int32_t add,
	uint32_t first_instance)
{
	uint64_t const from = bound.numbers_at + (uint64_t)first * sizeof(uint32_t);
	uint64_t const to = from + (uint64_t)count * sizeof(uint32_t);
	ENTER_BUFFER(vkCmdDrawIndexed);
	check_draw();
	if (bound.pipeline && bound.pipeline->corner_numbers)
		report("a draw with corner numbers as both indices and vertices");
	if (card_played == MALI_OLD)
		report("a draw by numbers, whose end this chip leaves out");
	if (!bound.numbers)
		report("a draw by numbers with no index buffer bound in its command buffer");
	else if (to > bound.numbers->size)
		report("a draw by numbers past the end of the index buffer");
	else
		access_check(bound.numbers, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_INDEX_READ_BIT, 0, from, to,
			"a draw reads its corners' numbers");
	real_vkCmdDrawIndexed(c, count, instances, first, add, first_instance);
	LEAVE;
}

EXPORT void vkCmdDispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z)
{
	int k;
	ENTER_BUFFER(vkCmdDispatch);
	check_outside_pass("a dispatch");
	if (families_played && !family_computes[family_open])
		report("a dispatch on a queue that runs no compute shaders");
	if (x > LEAST_GROUPS_PER_DIMENSION || y > LEAST_GROUPS_PER_DIMENSION || z > LEAST_GROUPS_PER_DIMENSION)
		report("a dispatch of over 65535 groups");
	if (!compute_pipeline)
	{
		report("a dispatch with no pipeline bound, or one that is gone");
		LEAVE;
		return;
	}
	object_use(compute_pipeline);
	if (compute_set)
	{
		object_use(compute_set);
		for (k = 0; k < TRACKED_BINDINGS; k++)
			if ((compute_pipeline->bindings & (1u << k)) &&
				compute_set->slots[k].type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER)
			{
				struct slot *s = &compute_set->slots[k];
				struct object *o = object_find(BUFFER, s->buffer);
				if (o)
					access_check(o, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
						VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, 1, s->offset,
						descriptor_end(s, o), "a compute shader's reads and writes");
			}
	}
	real_vkCmdDispatch(c, x, y, z);
	LEAVE;
}

EXPORT void vkCmdPushConstants(VkCommandBuffer c, VkPipelineLayout l, VkFlags s, uint32_t o, uint32_t n,
	const void *p)
{
	if (o + n > LEAST_PUSH_CONSTANT_BYTES)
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
		uint32_t limit;
		pthread_mutex_lock(&watch_lock);
		object_make(SAMPLER, *s)->linear = i->magFilter == VK_FILTER_LINEAR || i->minFilter == VK_FILTER_LINEAR ||
			i->mipmapMode == VK_SAMPLER_MIPMAP_MODE_LINEAR;
		limit = own_limits.maxSamplerAllocationCount;
		if (++samplers_live == (limit ? limit : LEAST_SAMPLERS) + 1ul)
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
		   each type. The watch refuses requests past these limits even
		   if the driver would grant them. Vulkan 1.0 without maintenance1 forbids such requests. */
		struct object *o;
		uint32_t k;
		pthread_mutex_lock(&watch_lock);
		o = object_make(POOL, *p);
		o->held_most[SET_COUNT_INDEX] = i->maxSets;
		for (k = 0; k < i->poolSizeCount; k++)
			if (i->pPoolSizes[k].type <= VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT)
				o->held_most[i->pPoolSizes[k].type] += i->pPoolSizes[k].descriptorCount;
		pthread_mutex_unlock(&watch_lock);
	}
	return r;
}

static void pool_empty(VkDescriptorPool p, char const *what)
{
	int i;
	for (i = 0; i < OBJECT_BUCKETS; i++)
	{
		struct object **at = &object_table[i];
		while (*at)
		{
			struct object *o = *at;
			if (o->kind == SET && o->pool == p)
			{
				struct object *const pool = object_find(POOL, p);
				uint32_t type;
				for (type = 0; pool && type < POOL_COUNTS; type++)
					pool->held[type] -= pool->held[type] < o->held[type] ? pool->held[type] : o->held[type];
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
		uint32_t wanted[POOL_COUNTS] = { 0 }, type;
		int full = 0;
		pthread_mutex_lock(&watch_lock);
		pool = object_find(POOL, i->descriptorPool);
		if (!pool)
			report("sets asked of a pool that is gone");
		for (k = 0; k < i->descriptorSetCount; k++)
		{
			wanted[SET_COUNT_INDEX]++;
			if (!(layout = object_find(LAYOUT, i->pSetLayouts[k])))
				report("a set asked for with a layout that is gone");
			for (type = 0; layout && type < SET_COUNT_INDEX; type++)
				wanted[type] += layout->held[type];
		}
		for (type = 0; pool && type < POOL_COUNTS; type++)
			if (wanted[type] && pool->held[type] + wanted[type] > pool->held_most[type])
			{
				report(type == SET_COUNT_INDEX ? "a set asked of a pool that has no room for one more (made for %u)" :
					"a set asked of a pool that has no room for its descriptors (made for %u of that type)",
					pool->held_most[type]);
				full = 1;
				break;
			}
		pthread_mutex_unlock(&watch_lock);
		if (!pool)
			return REFUSED;
		if (full)
			return VK_ERROR_OUT_OF_POOL_MEMORY;
	}
	r = real_vkAllocateDescriptorSets(d, i, s);
	pthread_mutex_lock(&watch_lock);
	for (k = 0; !r && k < i->descriptorSetCount; k++)
	{
		struct object *const o = object_make(SET, s[k]), *const pool = object_find(POOL, i->descriptorPool);
		struct object *const layout = object_find(LAYOUT, i->pSetLayouts[k]);
		uint32_t type;
		o->pool = i->descriptorPool;
		o->held[SET_COUNT_INDEX] = 1;
		for (type = 0; layout && type < SET_COUNT_INDEX; type++)
			o->held[type] = layout->held[type];
		for (type = 0; pool && type < POOL_COUNTS; type++)
			pool->held[type] += o->held[type];
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

/* Check the image's use and layout. Return 0 if a required view or image is gone
   or if a sampler or combined image sampler descriptor names a missing sampler
   with a nonzero handle. Otherwise return 1.
   Usage and layout errors alone do not change the result. */
static int check_image_descriptor(uint32_t type, VkDescriptorImageInfo const *info)
{
	struct object *view = object_find(VIEW, info->imageView);
	int refused = 0;
	struct object *image = view && type != VK_DESCRIPTOR_TYPE_SAMPLER ?
		object_still(IMAGE, view->image_handle, view->image_serial) : NULL;
	if (type != VK_DESCRIPTOR_TYPE_SAMPLER && !image)
	{
		report("a set written with %s that is gone", view ? "a view of an image" : "a view");
		refused = 1;
	}
	else if (image)
	{
		uint32_t const layout = info->imageLayout;
		if (!(image->usage & (type == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT ?
			VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT : VK_IMAGE_USAGE_SAMPLED_BIT)))
			report("a set written with an image that was not made to be read so (uses %x)", image->usage);
		if (layout != VK_IMAGE_LAYOUT_GENERAL && layout != LAYOUT_DEPTH_READ_ONLY &&
			layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
			report("a set written with an image to be read in a layout that is not for reading (%u)", layout);
	}
	if (type <= VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER && !check_there(SAMPLER, info->sampler, "a set written"))
		refused = 1;
	return !refused;
}

/* Check the buffer's use and byte range. Return 1 if the buffer still exists and 0 if it is gone.
   Usage and range errors alone do not change the result. */
static int check_buffer_descriptor(uint32_t type, VkDescriptorBufferInfo const *info)
{
	struct object *buffer = object_find(BUFFER, info->buffer);
	if (!buffer)
	{
		report("a set written with a buffer that is gone");
		return 0;
	}
	if (!(buffer->usage & (type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER || type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC ?
		VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT : VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)))
		report("a set written with a buffer that was not made to be read so (uses %x)", buffer->usage);
	if (info->offset >= buffer->size || (info->range != VK_WHOLE_SIZE && info->range > buffer->size - info->offset))
		report("a set written with a part of a buffer past its end");
	return 1;
}

/* Check each destination set and the first descriptor of each supported write.
   Return 0 to refuse the whole update if a checked object is gone, otherwise 1.
   Errors in usage, layout or byte range alone do not prevent the update. */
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
		if (w[k].pImageInfo && (w[k].descriptorType <= VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE ||
			w[k].descriptorType == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT))
			refused |= !check_image_descriptor(w[k].descriptorType, w[k].pImageInfo);
		else if (w[k].pBufferInfo && w[k].descriptorType >= VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER &&
			w[k].descriptorType <= VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)
			refused |= !check_buffer_descriptor(w[k].descriptorType, w[k].pBufferInfo);
	}
	return !refused;
}

/* Record the binding and its objects' serial numbers so a later draw can detect reused handles. */
static void record_descriptor_write(VkWriteDescriptorSet const *write)
{
	struct object *set = object_find(SET, write->dstSet);
	struct slot *s;
	if (!set || write->dstBinding >= TRACKED_BINDINGS)
		return;
	if (set->used > submission_finished)
		report("a set written while commands use it");
	s = &set->slots[write->dstBinding];
	s->type = write->descriptorType;
	if (write->pImageInfo && (s->type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ||
		s->type == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT))
	{
		VkDescriptorImageInfo const *info = write->pImageInfo;
		struct object *named = object_find(VIEW, info->imageView);
		s->view = info->imageView;
		s->layout = info->imageLayout;
		s->serial = named ? named->serial : 0;
		s->sampler = s->type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ? info->sampler : 0;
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
		if (s->offset % SET_BUFFER_ALIGNMENT)
			report("a %s buffer's place in a set is no multiple of 256 (what a card may ask)",
				s->type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ? "uniform" : "storage");
		if (s->type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER && s->range > LEAST_UNIFORM_BUFFER_BYTES)
			report("a uniform buffer over 16384 bytes");
		if (s->type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER && s->range != VK_WHOLE_SIZE &&
			s->range > LEAST_STORAGE_BUFFER_BYTES)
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
	if (point != VK_PIPELINE_BIND_POINT_GRAPHICS)
		compute_set = o;
	else
	{
		uint32_t k, filled = 0;
		bound.set = o;
		bound.state |= S_SET;
		for (k = 0; o && k < TRACKED_BINDINGS; k++)
			filled += o->slots[k].type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER &&
				object_still(VIEW, o->slots[k].view, o->slots[k].serial);
		if (o && filled < o->held[VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER])
			report("a set bound with a texture's place empty (Mesa 22's software driver ends the program at one)");
	}
	if (dn)
	{
		uint32_t k;
		for (k = 0; k < dn; k++)
			if (dp[k] % SET_BUFFER_ALIGNMENT)
				report("a buffer's place given with a set is no multiple of 256 (what a card may ask)");
	}
	real_vkCmdBindDescriptorSets(c, point, l, f, n, s, dn, dp);
	LEAVE;
}

/* ---- queries ---- */
enum { VK_QUERY_RESULT_WITH_AVAILABILITY_BIT = 4 };
enum { QUERY_RESET = 1, QUERY_BEGUN, QUERY_ENDED };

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

/* Return the pool if the whole range fits. Report a missing pool or invalid range and return NULL otherwise. */
static struct object *checked_query_pool(VkQueryPool q, uint32_t first, uint32_t count)
{
	struct object *pool = object_find(QUERIES, q);
	if (pool && (uint64_t)first + count <= pool->size)
		return pool;
	report(pool ? "a query past its pool's count" : "a query of a pool that is gone");
	return NULL;
}

EXPORT void vkCmdResetQueryPool(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n)
{
	struct object *o;
	uint32_t k;
	ENTER_BUFFER(vkCmdResetQueryPool);
	check_outside_pass("a query's reset");
	o = checked_query_pool(q, f, n);
	if (!o)
	{
		LEAVE;
		return;
	}
	object_use(o);
	for (k = 0; k < n && f + k < TRACKED_QUERIES; k++)
		o->query[f + k] = QUERY_RESET;
	real_vkCmdResetQueryPool(c, q, f, n);
	LEAVE;
}

EXPORT void vkCmdBeginQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k, VkFlags f)
{
	struct object *o;
	ENTER_BUFFER(vkCmdBeginQuery);
	o = checked_query_pool(q, k, 1);
	if (!o)
	{
		LEAVE;
		return;
	}
	if (f & VK_QUERY_CONTROL_PRECISE_BIT)
		check_feature(F_PRECISE, "an exact count of pixels");
	object_use(o);
	/* WATCH_LEAST lacks precise queries, so report even a query begun without the precise bit. */
	if (option_least)
		report("a count of pixels asked of a card that has no exact one");
	if (!in_pass)
		report("a query begun outside a pass");
	if (k < TRACKED_QUERIES)
	{
		if (o->query[k] != QUERY_RESET)
			report("a query begun that was not taken back first");
		o->query[k] = QUERY_BEGUN;
	}
	real_vkCmdBeginQuery(c, q, k, f);
	LEAVE;
}

EXPORT void vkCmdEndQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k)
{
	struct object *o;
	ENTER_BUFFER(vkCmdEndQuery);
	o = checked_query_pool(q, k, 1);
	if (!o)
	{
		LEAVE;
		return;
	}
	object_use(o);
	if (!in_pass)
		report("a query ended outside a pass");
	if (k < TRACKED_QUERIES)
	{
		if (o->query[k] != QUERY_BEGUN)
			report("a query ended that was not begun");
		o->query[k] = QUERY_ENDED;
	}
	real_vkCmdEndQuery(c, q, k);
	LEAVE;
}

VkResult own_counts(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p, VkDeviceSize stride,
	VkFlags flags)
{
	/* WATCH_NODRAW returns zero for every query because no pixels pass.
	   If the caller requests availability, set the word after each count to 1. */
	uint32_t k, wide = flags & VK_QUERY_RESULT_64_BIT ? 8 : 4;
	memset(p, 0, size);
	for (k = 0; k < n && (flags & VK_QUERY_RESULT_WITH_AVAILABILITY_BIT); k++)
		*((unsigned char *)p + (size_t)(k * stride) + wide) = 1;
	return 0;
}

EXPORT VkResult vkGetQueryPoolResults(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p,
	VkDeviceSize stride, VkFlags flags)
{
	FAIL_IF_ASKED(vkGetQueryPoolResults);
	FAIL_IF_LOST();
	if (flags & VK_QUERY_RESULT_WAIT_BIT)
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
	struct object *o, *into;
	ENTER_BUFFER(vkCmdCopyQueryPoolResults);
	o = object_find(QUERIES, q);
	into = object_find(BUFFER, b);
	check_outside_pass("a query's copy");
	/* Make the checks of checked_query_pool here, with one for the destination between them.
	   A missing destination takes precedence over an invalid query range. */
	if (!o || !into || (uint64_t)f + n > o->size)
	{
		report(!o ? "a query of a pool that is gone" : !into ? "a copy: a buffer that is gone" :
			"a query past its pool's count");
		LEAVE;
		return;
	}
	if (!(into->usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT))
		report("a query's copy into a buffer that was not made for it");
	object_use(o);
	access_check(into, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 1, at, at + stride * n,
		"a query's copy into it");
	real_vkCmdCopyQueryPoolResults(c, q, f, n, b, at, stride, flags);
	LEAVE;
}
