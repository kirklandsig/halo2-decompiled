/* port/graphics/host/vulkan_watch_commands.c checks passes, barriers, clears and copies as the
   backend records them. It stops commands that would send the host driver a handle to a destroyed object.
   Start with vkCmdPipelineBarrier to follow a command from its checks to the driver.
   For a render pass, follow the attachment layouts and dependencies from vkCreateRenderPass
   through vkCmdBeginRenderPass and vkCmdEndRenderPass. */

#include "vulkan_watch.h"

/* attachment accesses for the implicit pass dependencies */
#define ATTACHMENT_ACCESSES (VK_ACCESS_INPUT_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | \
	VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | \
	VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)

struct bound_state bound;
struct object *compute_pipeline, *compute_set;

/* Clears references to a destroyed pipeline, vertex or index buffer, pass or framebuffer from the drawing state.
   If the bound pipeline goes, another must be bound before the next draw. If the bound index buffer goes, another must
   be bound before the next indexed draw (vkCmdDrawIndexed). */
void state_forget(struct object *o)
{
	if (bound.vertices == o)
		bound.vertices = NULL;
	if (bound.numbers == o)
		bound.numbers = NULL;
	if (bound.pipeline == o)
	{
		bound.pipeline = NULL;
		bound.state &= ~S_PIPELINE;
	}
	if (compute_pipeline == o)
		compute_pipeline = NULL;
	if (pass_now == o)
		pass_now = NULL;
	if (framebuffer_now == o)
		framebuffer_now = NULL;
}

/* Check that the pixel or byte range fits without overflowing the sum.
   A negative length passed as unsigned appears as a large positive length. */
static int pixels_within(int32_t from, uint32_t length, uint32_t all)
{
	return from >= 0 && (uint64_t)from + length <= all;
}

static int bytes_within(VkDeviceSize from, VkDeviceSize length, VkDeviceSize all)
{
	return length <= all && from <= all - length;
}

/* ---- passes ---- */

/* Check a new pass and record what its start and end do to its images. The watch follows only the first subpass, with its
   first color attachment and its depth and stencil attachment. */
EXPORT VkResult vkCreateRenderPass(VkDevice d, const VkRenderPassCreateInfo *i, const void *a, VkRenderPass *p)
{
	VkResult r;
	struct object *o;
	uint32_t k;
	VkSubpassDependency const *deps = i->pDependencies;
	VkSubpassDescription const *s = i->pSubpasses;
	FAIL_IF_ASKED(vkCreateRenderPass);
	r = real_vkCreateRenderPass(d, i, a, p);
	if (r)
		return r;
	pthread_mutex_lock(&watch_lock);
	for (k = 0; k < i->attachmentCount; k++)
	{
		VkAttachmentDescription const *at = &i->pAttachments[k];
		int const is_color = s->colorAttachmentCount && s->pColorAttachments[0].attachment == k;
		int const depth_stencil = s->pDepthStencilAttachment && s->pDepthStencilAttachment->attachment == k;
		VkFlags const uses = format_uses(at->format, 0);
		if (at->loadOp == VK_ATTACHMENT_LOAD_OP_LOAD && at->initialLayout == VK_IMAGE_LAYOUT_UNDEFINED)
			report("a pass keeps what an image in no layout holds");
		if ((is_color && !(uses & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT)) ||
			(depth_stencil && !(uses & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)))
			report("a pass draws into a format this card does not draw into (%u)", at->format);
		if (at->finalLayout == VK_IMAGE_LAYOUT_UNDEFINED || at->finalLayout == LAYOUT_PREINITIALIZED)
			report("a pass leaves an image in no layout");
	}
	for (k = 0; k < i->dependencyCount; k++)
	{
		check_accesses(deps[k].srcStageMask, deps[k].srcAccessMask, "a pass's order with what is before");
		check_accesses(deps[k].dstStageMask, deps[k].dstAccessMask, "a pass's order with what is after");
	}

	/* Save the attachment layouts and external dependencies for the start and end of the pass. */
	o = object_make(PASS, *p);
	o->attachment_count = (int)i->attachmentCount;
	for (k = 0; k < i->attachmentCount && k < ATTACHMENTS; k++)
		o->attachments[k] = i->pAttachments[k];
	o->color_attachment = s->colorAttachmentCount ? (int)s->pColorAttachments[0].attachment : -1;
	o->depth_stencil_attachment = s->pDepthStencilAttachment ? (int)s->pDepthStencilAttachment->attachment : -1;
	if (o->color_attachment >= 0)
		o->subpass_layouts[o->color_attachment] = s->pColorAttachments[0].layout;
	if (o->depth_stencil_attachment >= 0)
		o->subpass_layouts[o->depth_stencil_attachment] = s->pDepthStencilAttachment->layout;
	pass_reads_record(o, i);
	for (k = 0; k < i->dependencyCount; k++)
	{
		if (deps[k].srcSubpass == VK_SUBPASS_EXTERNAL)
		{
			o->in = deps[k];
			o->has_in = 1;
		}
		else if (deps[k].dstSubpass == VK_SUBPASS_EXTERNAL)
		{
			o->out = deps[k];
			o->has_out = 1;
		}
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyRenderPass(VkDevice d, VkRenderPass p, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(PASS, p);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyRenderPass(d, p, a);
}

EXPORT VkResult vkCreateFramebuffer(VkDevice d, const VkFramebufferCreateInfo *i, const void *a, VkFramebuffer *f)
{
	VkResult r;
	struct object *o;
	uint32_t k;
	struct object *pass;
	int gone;
	FAIL_IF_ASKED(vkCreateFramebuffer);
	pthread_mutex_lock(&watch_lock);
	gone = !check_there(PASS, i->renderPass, "a framebuffer made");
	for (k = 0; k < i->attachmentCount; k++)
	{
		struct object *v = object_find(VIEW, i->pAttachments[k]);
		if (!v || !object_still(IMAGE, v->image_handle, v->image_serial))
		{
			report("a framebuffer made: %s that is gone", v ? "a view of an image" : "a view");
			gone = 1;
		}
	}
	pthread_mutex_unlock(&watch_lock);
	if (gone)
		return REFUSED;
	r = real_vkCreateFramebuffer(d, i, a, f);
	if (r)
		return r;
	pthread_mutex_lock(&watch_lock);
	o = object_make(FRAMEBUFFER, *f);
	o->width = i->width;
	o->height = i->height;
	o->view_count = (int)i->attachmentCount;
	pass = object_find(PASS, i->renderPass);
	if (pass && pass->attachment_count != (int)i->attachmentCount)
		report("a framebuffer of another count of images than its pass has");
	for (k = 0; k < i->attachmentCount && k < ATTACHMENTS; k++)
	{
		struct object *v = object_find(VIEW, i->pAttachments[k]), *image = v ? object_find(IMAGE, v->image_handle) : NULL;
		o->views[k] = i->pAttachments[k];
		o->view_serials[k] = v ? v->serial : 0;
		if (image && pass && (int)k < pass->attachment_count)
		{
			if (image->format != pass->attachments[k].format)
				report("a framebuffer's image is not of its pass's format");
			if (((int)k == pass->color_attachment && !(image->usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) ||
				((int)k == pass->depth_stencil_attachment && !(image->usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) ||
				((pass->inputs >> k & 1) && !(image->usage & VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT)))
				report("a framebuffer's image was not made for what its pass does with it (uses %x)", image->usage);
		}
		if (image && (image->width < i->width || image->height < i->height))
			report("a framebuffer larger than its image");
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyFramebuffer(VkDevice d, VkFramebuffer f, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(FRAMEBUFFER, f);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyFramebuffer(d, f, a);
}

/* Mark the view as used and return its original image, or NULL if either is gone. */
struct object *image_of_view(uint64_t view)
{
	struct object *v = object_find(VIEW, view);
	object_use(v);
	return v ? object_still(IMAGE, v->image_handle, v->image_serial) : NULL;
}

/* ---- barriers ---- */

struct pipeline_barriers
{
	uint32_t memory_count, buffer_count, image_count;
	VkMemoryBarrier const *memory;
	buffer_barrier const *buffers;
	VkImageMemoryBarrier const *images;
};

/* Check that the image was made for the layout the barrier gives it. */
static void check_barrier_layout(struct object const *image, uint32_t layout)
{
	if (layout == VK_IMAGE_LAYOUT_UNDEFINED || layout == LAYOUT_PREINITIALIZED)
		report("a barrier to no layout");
	if ((layout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && !(image->usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) ||
		((layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL || layout == LAYOUT_DEPTH_READ_ONLY) &&
			!(image->usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) ||
		(layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
			!(image->usage & (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT))) ||
		(layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL && !(image->usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) ||
		(layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && !(image->usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT)))
		report("a barrier to layout %u of an image that was not made for it (uses %x)", layout, image->usage);
}

/* Check one image barrier. Return 1 if the image still exists and 0 if it is gone.
   Other errors do not stop the command. A change from an undefined layout discards
   the image's contents before we check the next barrier. */
static int check_image_barrier(VkFlags src, VkFlags dst, VkImageMemoryBarrier const *barrier)
{
	VkImageSubresourceRange const *range = &barrier->subresourceRange;
	struct object *image;
	check_accesses(src, barrier->srcAccessMask, "a barrier's source");
	check_accesses(dst, barrier->dstAccessMask, "a barrier's destination");
	if (!(image = object_find(IMAGE, barrier->image)))
	{
		report("a barrier: an image that is gone");
		return 0;
	}
	check_in_memory(image);
	if (range->baseMipLevel || range->baseArrayLayer ||
		(range->levelCount != ~0u && range->levelCount < image->levels) ||       /* (~0: all that remain) */
		(range->layerCount != ~0u && range->layerCount < image->layers))
		report("a barrier of a part of an image (its layouts are followed whole)");
	if (image->depth ? (range->aspectMask & BOTH_PARTS) != BOTH_PARTS : range->aspectMask != VK_IMAGE_ASPECT_COLOR_BIT)
		report(image->depth ? "a barrier of one part alone of a depth and stencil image" :
			"a barrier of a part its image has not");
	check_barrier_layout(image, barrier->newLayout);
	if (barrier->oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && barrier->newLayout != VK_IMAGE_LAYOUT_UNDEFINED)
		image->written = 0;
	return 1;
}

/* Check every barrier against its stages. Return 1 if no buffer or image is gone
   and 0 otherwise. Other errors do not stop the command. */
static int check_barriers(VkFlags src, VkFlags dst, struct pipeline_barriers const *barriers)
{
	uint32_t k;
	int gone = 0;
	for (k = 0; k < barriers->memory_count; k++)
	{
		check_accesses(src, barriers->memory[k].srcAccessMask, "a barrier's source");
		check_accesses(dst, barriers->memory[k].dstAccessMask, "a barrier's destination");
	}
	for (k = 0; k < barriers->buffer_count; k++)
	{
		check_accesses(src, barriers->buffers[k].src, "a barrier's source");
		check_accesses(dst, barriers->buffers[k].dst, "a barrier's destination");
		gone |= !check_there(BUFFER, barriers->buffers[k].buffer, "a barrier");
	}
	for (k = 0; k < barriers->image_count; k++)
		gone |= !check_image_barrier(src, dst, &barriers->images[k]);
	return !gone;
}

/* Apply execution order and memory barriers to earlier accesses, skipping images with their own barriers. */
static void apply_memory_barriers(VkFlags src, VkFlags dst, struct pipeline_barriers const *barriers)
{
	struct object *o;
	uint32_t k;
	for (k = 0; k < barriers->buffer_count; k++)
		object_use(object_find(BUFFER, barriers->buffers[k].buffer));
	for (o = objects_followed; o; o = o->next_followed)
	{
		int named = 0;
		if (!o->count)
			continue;
		for (k = 0; o->kind == IMAGE && k < barriers->image_count; k++)
			named |= barriers->images[k].image == o->handle;
		if (named)
			continue;
		access_order(o, src, 0, dst, 0, 0);
		for (k = 0; k < barriers->memory_count; k++)
			access_order(o, src, barriers->memory[k].srcAccessMask, dst, barriers->memory[k].dstAccessMask, 1);
		for (k = 0; k < barriers->buffer_count; k++)
			if (o->kind == BUFFER && barriers->buffers[k].buffer == o->handle)
				access_order(o, src, barriers->buffers[k].src, dst, barriers->buffers[k].dst, 1);
	}
}

/* Apply one image's access masks and any change of layout. */
static void apply_image_barrier(VkFlags src, VkFlags dst, VkImageMemoryBarrier const *barrier)
{
	struct object *image = object_find(IMAGE, barrier->image);
	if (!image)
		return;
	object_use(image);
	if (barrier->oldLayout != VK_IMAGE_LAYOUT_UNDEFINED && barrier->oldLayout != image->layout)
		report("a barrier from layout %u where the %s is in %u", barrier->oldLayout, resource_description(image), image->layout);
	if (barrier->oldLayout != barrier->newLayout)
		image_change_layout(image, src, barrier->srcAccessMask, dst, barrier->dstAccessMask, barrier->newLayout,
			"a layout change");
	else
		access_order(image, src, barrier->srcAccessMask, dst, barrier->dstAccessMask, 1);
}

/* Check the barriers and apply their effects before passing the command to the driver. */
EXPORT void vkCmdPipelineBarrier(VkCommandBuffer c, VkFlags src, VkFlags dst, VkFlags flags, uint32_t mn,
	const void *mp, uint32_t bn, const void *bp, uint32_t in, const VkImageMemoryBarrier *ip)
{
	struct pipeline_barriers const barriers = { mn, bn, in, mp, bp, ip };
	uint32_t k;
	ENTER_BUFFER(vkCmdPipelineBarrier);
	if (in_pass)
		barrier_in_pass(src, dst, flags, mn, mp, bn + in);
	if (!check_barriers(src, dst, &barriers))
	{
		LEAVE;
		return;
	}
	apply_memory_barriers(src, dst, &barriers);
	for (k = 0; k < in; k++)
		apply_image_barrier(src, dst, &ip[k]);
	real_vkCmdPipelineBarrier(c, src, dst, flags, mn, mp, bn, bp, in, ip);
	LEAVE;
}

/* ---- a pass's start and end, and clears inside it ---- */

/* Apply the pass dependency to an attachment. An implicit dependency only orders a layout change. */
static inline __attribute__((always_inline)) void apply_attachment_dependency(struct object *image,
	uint32_t from, uint32_t to, VkSubpassDependency const *specified, VkSubpassDependency const *implicit, char const *what)
{
	VkSubpassDependency const *d = specified ? specified : implicit;
	if (from != to)
		image_change_layout(image, d->srcStageMask, d->srcAccessMask, d->dstStageMask, d->dstAccessMask, to, what);
	else if (specified)
		access_order(image, d->srcStageMask, d->srcAccessMask, d->dstStageMask, d->dstAccessMask, 1);
}

EXPORT void vkCmdBeginRenderPass(VkCommandBuffer c, const VkRenderPassBeginInfo *b, uint32_t contents)
{
	int k, gone;
	ENTER_BUFFER(vkCmdBeginRenderPass);
	check_outside_pass("a pass");
	pass_now = object_find(PASS, b->renderPass);
	framebuffer_now = object_find(FRAMEBUFFER, b->framebuffer);
	gone = !pass_now || !framebuffer_now;
	if (gone)
		report("a pass begun: a %s that is gone", pass_now ? "framebuffer" : "pass");
	for (k = 0; framebuffer_now && k < framebuffer_now->view_count && k < ATTACHMENTS; k++)
	{
		struct object *v = object_still(VIEW, framebuffer_now->views[k], framebuffer_now->view_serials[k]);
		if (!v || !object_still(IMAGE, v->image_handle, v->image_serial))
		{
			report("a pass begun: its framebuffer's %s is gone", v ? "image" : "view");
			gone = 1;
		}
	}
	if (gone)
	{
		pass_now = framebuffer_now = NULL;
		LEAVE;
		return;
	}
	pass_number++;
	object_use(pass_now);
	object_use(framebuffer_now);
	if (!pixels_within(b->renderArea.offset.x, b->renderArea.extent.width, framebuffer_now->width) ||
		!pixels_within(b->renderArea.offset.y, b->renderArea.extent.height, framebuffer_now->height))
		report("a pass's area outside its framebuffer");
	/* each of its images: the pass's own change of layout, then what it loads or clears */
	for (k = 0; pass_now && framebuffer_now && k < pass_now->attachment_count; k++)
	{
		struct object *o = image_of_view(framebuffer_now->views[k]);
		VkAttachmentDescription const *at = &pass_now->attachments[k];
		VkSubpassDependency const implicit = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
			STAGE_ALL_COMMANDS, 0, ATTACHMENT_ACCESSES, 0 };
		if (!o)
			continue;
		object_use(o);
		if (o->layout != at->initialLayout && at->initialLayout)
			report("a pass that starts from layout %u where the %s is in %u", at->initialLayout, resource_description(o),
				o->layout);
		if (!at->initialLayout)
			o->written = 0;                  /* (what it held is given up) */
		apply_attachment_dependency(o, at->initialLayout, pass_now->subpass_layouts[k],
			pass_now->has_in ? &pass_now->in : NULL, &implicit, "the pass's own layout change at its start");

		/* The load belongs to this pass. The next attachment's initial layout change is outside it. */
		in_pass = 1;
		if (k == pass_now->color_attachment)
			access_check(o, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, at->loadOp != VK_ATTACHMENT_LOAD_OP_LOAD ?
				VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
				at->loadOp != VK_ATTACHMENT_LOAD_OP_LOAD, 0, ~0ull, "a pass's load");
		else
			access_check(o, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, at->loadOp != VK_ATTACHMENT_LOAD_OP_LOAD ?
				VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT : VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
				at->loadOp != VK_ATTACHMENT_LOAD_OP_LOAD, 0, ~0ull, "a pass's load");
		in_pass = 0;
	}
	in_pass = 1;
	real_vkCmdBeginRenderPass(c, b, contents);
	LEAVE;
}

EXPORT void vkCmdEndRenderPass(VkCommandBuffer c)
{
	int k;
	ENTER_BUFFER(vkCmdEndRenderPass);
	if (!in_pass)
		report("a pass ended outside one");
	/* each of its images: what it stores, then the pass's own change of layout */
	for (k = 0; pass_now && framebuffer_now && k < pass_now->attachment_count; k++)
	{
		struct object *o = image_of_view(framebuffer_now->views[k]);
		VkAttachmentDescription const *at = &pass_now->attachments[k];
		VkSubpassDependency const implicit = { 0, VK_SUBPASS_EXTERNAL, STAGE_ALL_COMMANDS,
			STAGE_BOTTOM_OF_PIPE, ATTACHMENT_ACCESSES, 0, 0 };
		if (!o)
			continue;
		access_check(o, k == pass_now->color_attachment ? VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT :
			VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
			k == pass_now->color_attachment ? VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT :
			VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 1, 0, ~0ull, "a pass's store");
		apply_attachment_dependency(o, pass_now->subpass_layouts[k], at->finalLayout,
			pass_now->has_out ? &pass_now->out : NULL, &implicit, "the pass's own layout change at its end");
	}
	in_pass = 0;
	real_vkCmdEndRenderPass(c);
	LEAVE;
}

EXPORT void vkCmdClearAttachments(VkCommandBuffer c, uint32_t n, const VkClearAttachment *a, uint32_t rn,
	const VkClearRect *r)
{
	uint32_t k;
	ENTER_BUFFER(vkCmdClearAttachments);
	if (!in_pass)
		report("a clear outside a pass");
	for (k = 0; framebuffer_now && k < rn; k++)
	{
		if (!r[k].rect.extent.width || !r[k].rect.extent.height ||
			!pixels_within(r[k].rect.offset.x, r[k].rect.extent.width, framebuffer_now->width) ||
			!pixels_within(r[k].rect.offset.y, r[k].rect.extent.height, framebuffer_now->height))
			report("a clear outside the pass's area or of no size");
	}
	for (k = 0; pass_now && framebuffer_now && k < n; k++)
	{
		if ((a[k].aspectMask & VK_IMAGE_ASPECT_COLOR_BIT) && pass_now->color_attachment >= 0)
		{
			struct object *const image = image_of_view(framebuffer_now->views[pass_now->color_attachment]);
			access_check(image, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 1, 0,
				~0ull, "a clear");
			target_cleared(image, VK_IMAGE_ASPECT_COLOR_BIT);
		}
		if ((a[k].aspectMask & BOTH_PARTS) && pass_now->depth_stencil_attachment >= 0)
		{
			struct object *const image = image_of_view(framebuffer_now->views[pass_now->depth_stencil_attachment]);
			access_check(image, STAGE_DEPTH_TESTS, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 1, 0, ~0ull, "a clear");
			target_cleared(image, a[k].aspectMask & BOTH_PARTS);
		}
		if (((a[k].aspectMask & BOTH_PARTS) && pass_now->depth_stencil_attachment < 0) ||
			((a[k].aspectMask & VK_IMAGE_ASPECT_COLOR_BIT) && pass_now->color_attachment < 0))
			report("a clear of a part the pass does not have");
	}
	real_vkCmdClearAttachments(c, n, a, rn, r);
	LEAVE;
}

/* ---- copies ---- */

/* Check the copy's mip level, array layers and horizontal and vertical bounds.
   The check skips the depth of a 3D image. */
static void check_copy_in_image(struct object *i, VkImageSubresourceLayers const *part, VkOffset3D const *from,
	VkExtent3D const *extent)
{
	uint32_t w = i->width >> part->mipLevel, h = i->height >> part->mipLevel;
	w = w ? w : 1;
	h = h ? h : 1;
	if (part->mipLevel >= i->levels || part->baseArrayLayer + part->layerCount > i->layers ||
		!pixels_within(from->x, extent->width, w) || !pixels_within(from->y, extent->height, h))
		report("a copy past its image's edge (%s)", resource_description(i));
}

/* Return the buffer range [start, end), including gaps between rows, array layers or volume slices. */
static void check_copy_region(struct object *b, struct object *i, VkBufferImageCopy const *r, uint64_t *start,
	uint64_t *end)
{
	uint32_t texel = i->format == VK_FORMAT_R32G32B32A32_SFLOAT || i->format == VK_FORMAT_R32G32B32A32_SINT ? 16 :
		r->imageSubresource.aspectMask == VK_IMAGE_ASPECT_STENCIL_BIT || i->format == VK_FORMAT_R8_UNORM ? 1 : 4;
	uint32_t const alignment = texel < 4 ? 4 : texel;
	uint32_t row = r->bufferRowLength ? r->bufferRowLength : r->imageExtent.width;
	uint32_t rows = r->bufferImageHeight ? r->bufferImageHeight : r->imageExtent.height;
	uint64_t const slices = (uint64_t)r->imageSubresource.layerCount * r->imageExtent.depth;
	if (i->depth ? r->imageSubresource.aspectMask != VK_IMAGE_ASPECT_DEPTH_BIT &&
		r->imageSubresource.aspectMask != VK_IMAGE_ASPECT_STENCIL_BIT :
		r->imageSubresource.aspectMask != VK_IMAGE_ASPECT_COLOR_BIT)
		report(i->depth ? "a copy of both parts of a depth and stencil image at once, or of neither" :
			"a copy of a part its image has not");
	*start = r->bufferOffset;
	*end = r->bufferOffset + ((uint64_t)row * rows * (slices - 1) + (uint64_t)row * (r->imageExtent.height - 1) +
		r->imageExtent.width) * texel;
	if (r->bufferOffset % alignment)
		report("a copy at a place in its buffer that is no multiple of the pixel's %u bytes", alignment);
	if (*end > b->size)
		report("a copy past its buffer's end");
	check_copy_in_image(i, &r->imageSubresource, &r->imageOffset, &r->imageExtent);
}

/* Find both ends of a buffer-image copy. Report the first missing object and return 0 if either is gone. */
static int find_copy_objects(VkBuffer b, VkImage i, struct object **buffer, struct object **image)
{
	*buffer = object_find(BUFFER, b);
	*image = object_find(IMAGE, i);
	if (*buffer && *image)
		return 1;
	report("a copy: %s that is gone", *buffer ? "an image" : "a buffer");
	return 0;
}

EXPORT void vkCmdCopyBufferToImage(VkCommandBuffer c, VkBuffer b, VkImage i, uint32_t layout, uint32_t n,
	const VkBufferImageCopy *r)
{
	struct object *bo, *io;
	uint32_t k;
	uint64_t s, e;
	ENTER_BUFFER(vkCmdCopyBufferToImage);
	check_outside_pass("a copy");
	if (!find_copy_objects(b, i, &bo, &io))
	{
		LEAVE;
		return;
	}
	if (!(bo->usage & VK_BUFFER_USAGE_TRANSFER_SRC_BIT) || !(io->usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
		report("a copy from a buffer or into an image that was not made for it");
	if (layout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && layout != VK_IMAGE_LAYOUT_GENERAL)
		report("a copy into an image in a layout that is not for it (%u)", layout);
	for (k = 0; k < n; k++)
	{
		check_copy_region(bo, io, &r[k], &s, &e);
		access_check(bo, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0, s, e, "a fill reads it");
	}
	if (io->layout != layout)
		report("a copy into an image in another layout");
	access_check(io, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 1, 0, ~0ull, "a fill");
	real_vkCmdCopyBufferToImage(c, b, i, layout, n, r);
	LEAVE;
}

/* Report a copy from an image with no recorded write since creation or the last discard.
   A write to any part counts for the whole image. */
static void check_copy_source_written(struct object const *image)
{
	if (!image->written)
		report("a copy out of an image that nothing was written to, or whose content a change of layout gave up");
}

EXPORT void vkCmdCopyImageToBuffer(VkCommandBuffer c, VkImage i, uint32_t layout, VkBuffer b, uint32_t n,
	const VkBufferImageCopy *r)
{
	struct object *bo, *io;
	uint32_t k;
	uint64_t s, e;
	ENTER_BUFFER(vkCmdCopyImageToBuffer);
	check_outside_pass("a copy");
	if (!find_copy_objects(b, i, &bo, &io))
	{
		LEAVE;
		return;
	}
	if (!(bo->usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT) || !(io->usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT))
		report("a copy into a buffer or out of an image that was not made for it");
	if (layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL && layout != VK_IMAGE_LAYOUT_GENERAL)
		report("a copy out of an image in a layout that is not for it (%u)", layout);
	check_copy_source_written(io);
	if (io->layout != layout)
		report("a copy out of an image in another layout");
	access_check(io, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0, 0, ~0ull, "a copy out of it");
	for (k = 0; k < n; k++)
	{
		check_copy_region(bo, io, &r[k], &s, &e);
		access_check(bo, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 1, s, e, "a copy into it");
	}
	real_vkCmdCopyImageToBuffer(c, i, layout, b, n, r);
	LEAVE;
}

EXPORT void vkCmdCopyImage(VkCommandBuffer c, VkImage a, uint32_t la, VkImage b, uint32_t lb, uint32_t n,
	const VkImageCopy *r)
{
	struct object *ao = object_find(IMAGE, a), *bo = object_find(IMAGE, b);
	uint32_t k;
	ENTER_BUFFER(vkCmdCopyImage);
	check_outside_pass("a copy");
	if (!ao || !bo)
	{
		report("a copy: an image that is gone");
		LEAVE;
		return;
	}
	if (!(ao->usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) || !(bo->usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
		report("a copy between images that were not made for it");
	check_copy_source_written(ao);
	if (ao->format != bo->format && (ao->depth || bo->depth))
		report("a copy between a depth image and one of another format");
	if (ao->layout != la || bo->layout != lb)
		report("a copy between images in other layouts");
	for (k = 0; k < n; k++)
	{
		check_copy_in_image(ao, &r[k].srcSubresource, &r[k].srcOffset, &r[k].extent);
		check_copy_in_image(bo, &r[k].dstSubresource, &r[k].dstOffset, &r[k].extent);
	}
	access_check(ao, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0, 0, ~0ull, "a copy out of it");
	access_check(bo, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 1, 0, ~0ull, "a copy into it");
	real_vkCmdCopyImage(c, a, la, b, lb, n, r);
	LEAVE;
}

EXPORT void vkCmdCopyBuffer(VkCommandBuffer c, VkBuffer a, VkBuffer b, uint32_t n, const VkBufferCopy *r)
{
	struct object *ao = object_find(BUFFER, a), *bo = object_find(BUFFER, b);
	uint32_t k;
	ENTER_BUFFER(vkCmdCopyBuffer);
	check_outside_pass("a copy");
	if (!ao || !bo)
	{
		report("a copy: a buffer that is gone");
		LEAVE;
		return;
	}
	if (!(ao->usage & VK_BUFFER_USAGE_TRANSFER_SRC_BIT) || !(bo->usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT))
		report("a copy between buffers that were not made for it");
	for (k = 0; k < n; k++)
	{
		access_check(ao, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0, r[k].srcOffset,
			r[k].srcOffset + r[k].size, "a copy out of it");
		access_check(bo, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 1, r[k].dstOffset,
			r[k].dstOffset + r[k].size, "a copy into it");
		if (!bytes_within(r[k].srcOffset, r[k].size, ao->size) || !bytes_within(r[k].dstOffset, r[k].size, bo->size))
			report("a buffer copy past an end");
	}
	real_vkCmdCopyBuffer(c, a, b, n, r);
	LEAVE;
}
