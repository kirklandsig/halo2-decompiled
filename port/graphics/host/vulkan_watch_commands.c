/* port/graphics/host/vulkan_watch_commands.c: the recorded commands that change no picture of their own accord:
   passes, barriers, clears and copies; and the state a command buffer keeps. */

#include "vulkan_watch.h"

struct bound_state bound;
struct object *compute_pipeline, *compute_set;

/* an object goes: the command buffer's state does not name it any more (a
   draw after it finds its pipeline never set) */
void state_forget(struct object *o)
{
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

/* ---- passes ---- */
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
		int const colour = s->colorAttachmentCount && s->pColorAttachments[0].attachment == k;
		int const deep = s->pDepthStencilAttachment && s->pDepthStencilAttachment->attachment == k;
		VkFlags const uses = format_uses(at->format, 0);
		if (at->loadOp == 0 && at->initialLayout == 0)
			report("a pass keeps what an image in no layout holds");
		if ((colour && !(uses & 0x80)) || (deep && !(uses & 0x200)))
			report("a pass draws into a format this card does not draw into (%u)", at->format);
		if (at->finalLayout == 0 || at->finalLayout == 8)
			report("a pass leaves an image in no layout");
	}
	if ((s->flags & 0x70) && !order_on)
		report("a pass reads its target in the order drawn, an extension the device was not opened with");
	for (k = 0; k < i->dependencyCount; k++)
	{
		check_accesses(deps[k].srcStageMask, deps[k].srcAccessMask, "a pass's order with what is before");
		check_accesses(deps[k].dstStageMask, deps[k].dstAccessMask, "a pass's order with what is after");
	}
	o = object_make(PASS, *p);
	o->attachment_count = (int)i->attachmentCount;
	for (k = 0; k < i->attachmentCount && k < 3; k++)
		o->attachments[k] = i->pAttachments[k];
	o->colour = s->colorAttachmentCount ? (int)s->pColorAttachments[0].attachment : -1;
	o->deep = s->pDepthStencilAttachment ? (int)s->pDepthStencilAttachment->attachment : -1;
	if (o->colour >= 0)
		o->inside[o->colour] = s->pColorAttachments[0].layout;
	if (o->deep >= 0)
		o->inside[o->deep] = s->pDepthStencilAttachment->layout;
	o->input_count = (int)s->inputAttachmentCount;
	for (k = 0; k < i->dependencyCount; k++)
	{
		if (deps[k].srcSubpass == ~0u)
			o->in = deps[k], o->has_in = 1;
		else if (deps[k].dstSubpass == ~0u)
			o->out = deps[k], o->has_out = 1;
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyRenderPass(VkDevice d, VkRenderPass p, const void *a)
{
	object_drop(PASS, p);
	real_vkDestroyRenderPass(d, p, a);
}

EXPORT VkResult vkCreateFramebuffer(VkDevice d, const VkFramebufferCreateInfo *i, const void *a, VkFramebuffer *f)
{
	VkResult r;
	struct object *o;
	uint32_t k;
	struct object *pass;
	int openings_to_refuse = 0;
	FAIL_IF_ASKED(vkCreateFramebuffer);
	pthread_mutex_lock(&watch_lock);
	openings_to_refuse = !check_there(PASS, i->renderPass, "a framebuffer made");
	for (k = 0; k < i->attachmentCount; k++)
	{
		struct object *v = object_find(VIEW, i->pAttachments[k]);
		if (!v || !object_still(IMAGE, v->of, v->of_serial))
		{
			report("a framebuffer made: %s that is gone", v ? "a view of an image" : "a view");
			openings_to_refuse = 1;
		}
	}
	pthread_mutex_unlock(&watch_lock);
	if (openings_to_refuse)
		return -3;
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
	for (k = 0; k < i->attachmentCount && k < 3; k++)
	{
		struct object *v = object_find(VIEW, i->pAttachments[k]), *image = v ? object_find(IMAGE, v->of) : NULL;
		o->views[k] = i->pAttachments[k];
		o->view_serials[k] = v ? v->serial : 0;
		if (image && pass && (int)k < pass->attachment_count)
		{
			if (image->format != pass->attachments[k].format)
				report("a framebuffer's image is not of its pass's format");
			if (((int)k == pass->colour && !(image->usage & 0x10)) ||
				((int)k == pass->deep && !(image->usage & 0x20)) ||
				(pass->input_count && (int)k == pass->colour && !(image->usage & 0x80)))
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

struct object *image_of_view(uint64_t view)
{
	struct object *v = object_find(VIEW, view);
	object_use(v);
	return v ? object_still(IMAGE, v->of, v->of_serial) : NULL;
}

EXPORT void vkCmdPipelineBarrier(VkCommandBuffer c, VkFlags src, VkFlags dst, VkFlags flags, uint32_t mn,
	const void *mp, uint32_t bn,
	const void *bp, uint32_t in, const VkImageMemoryBarrier *ip)
{
	VkMemoryBarrier const *m = mp;
	buffer_barrier const *b = bp;
	uint32_t k;
	struct object *o;
	int openings_to_refuse = 0;
	ENTER_BUFFER(vkCmdPipelineBarrier);
	check_outside_pass("a barrier");
	for (k = 0; k < mn; k++)
	{
		check_accesses(src, m[k].srcAccessMask, "a barrier's source");
		check_accesses(dst, m[k].dstAccessMask, "a barrier's destination");
	}
	for (k = 0; k < bn; k++)
	{
		check_accesses(src, b[k].src, "a barrier's source");
		check_accesses(dst, b[k].dst, "a barrier's destination");
		openings_to_refuse |= !check_there(BUFFER, b[k].buffer, "a barrier");
	}
	for (k = 0; k < in; k++)
	{
		VkImageSubresourceRange const *range = &ip[k].subresourceRange;
		check_accesses(src, ip[k].srcAccessMask, "a barrier's source");
		check_accesses(dst, ip[k].dstAccessMask, "a barrier's destination");
		if (!(o = object_find(IMAGE, ip[k].image)))
		{
			report("a barrier: an image that is gone");
			openings_to_refuse = 1;
			continue;
		}
		check_in_memory(o);
		if (range->baseMipLevel || range->baseArrayLayer ||
			(range->levelCount != ~0u && range->levelCount < o->levels) ||
			(range->layerCount != ~0u && range->layerCount < o->layers))
			report("a barrier of a part of an image (its layouts are followed whole)");
		if (o->depth ? (range->aspectMask & 6) != 6 : range->aspectMask != 1)
			report(o->depth ? "a barrier of one part alone of a depth and stencil image" :
				"a barrier of a part its image has not");
		if (ip[k].newLayout == 0 || ip[k].newLayout == 8)
			report("a barrier to no layout");
		if ((ip[k].newLayout == 2 && !(o->usage & 0x10)) ||
			((ip[k].newLayout == 3 || ip[k].newLayout == 4) && !(o->usage & 0x20)) ||
			(ip[k].newLayout == 5 && !(o->usage & 0x84)) || (ip[k].newLayout == 6 && !(o->usage & 0x1)) ||
			(ip[k].newLayout == 7 && !(o->usage & 0x2)))
			report("a barrier to layout %u of an image that was not made for it (uses %x)", ip[k].newLayout, o->usage);
		/* a change from no layout gives up what the image held */
		if (ip[k].oldLayout == 0 && ip[k].newLayout != 0)
			o->written = 0;
	}
	if (openings_to_refuse)
	{
		LEAVE;
		return;
	}
	for (o = objects_followed; o; o = o->next_followed)
	{
		int named = 0;
		if (!o->count)
			continue;
		for (k = 0; o->kind == IMAGE && k < in; k++)
			named |= ip[k].image == o->handle;
		if (named)
			continue;       /* below, with its accesses */
		access_order(o, src, 0, dst, 0, 0);
		for (k = 0; k < mn; k++)
			access_order(o, src, m[k].srcAccessMask, dst, m[k].dstAccessMask, 1);
		for (k = 0; k < bn; k++)
			if (o->kind == BUFFER && b[k].buffer == o->handle)
				access_order(o, src, b[k].src, dst, b[k].dst, 1);
	}
	for (k = 0; k < in; k++)
	{
		o = object_find(IMAGE, ip[k].image);
		if (!o)
			continue;
		object_use(o);
		if (ip[k].oldLayout != 0 && ip[k].oldLayout != o->layout)
			report("a barrier from layout %u where the %s is in %u", ip[k].oldLayout, image_name(o), o->layout);
		if (ip[k].oldLayout != ip[k].newLayout)
			image_change_layout(o, src, ip[k].srcAccessMask, dst, ip[k].dstAccessMask, ip[k].newLayout,
				"a layout change");
		else
			access_order(o, src, ip[k].srcAccessMask, dst, ip[k].dstAccessMask, 1);
	}
	real_vkCmdPipelineBarrier(c, src, dst, flags, mn, mp, bn, bp, in, ip);
	LEAVE;
}

EXPORT void vkCmdBeginRenderPass(VkCommandBuffer c, const VkRenderPassBeginInfo *b, uint32_t contents)
{
	int k;
	ENTER_BUFFER(vkCmdBeginRenderPass);
	check_outside_pass("a pass");
	pass_now = object_find(PASS, b->renderPass);
	framebuffer_now = object_find(FRAMEBUFFER, b->framebuffer);
	{
		/* (not passed on with something gone: the host's driver would draw
		   into memory it has given back) */
		int openings_to_refuse = !pass_now || !framebuffer_now;
		if (openings_to_refuse)
			report("a pass begun: a %s that is gone", pass_now ? "framebuffer" : "pass");
		for (k = 0; framebuffer_now && k < framebuffer_now->view_count && k < 3; k++)
		{
			struct object *v = object_still(VIEW, framebuffer_now->views[k], framebuffer_now->view_serials[k]);
			if (!v || !object_still(IMAGE, v->of, v->of_serial))
			{
				report("a pass begun: its framebuffer's %s is gone", v ? "image" : "view");
				openings_to_refuse = 1;
			}
		}
		if (openings_to_refuse)
		{
			pass_now = framebuffer_now = NULL;
			LEAVE;
			return;
		}
	}
	pass_number++;
	object_use(pass_now);
	object_use(framebuffer_now);
	if (framebuffer_now && (b->renderArea.offset.x < 0 || b->renderArea.offset.y < 0 ||
		(uint32_t)b->renderArea.offset.x + b->renderArea.extent.width > framebuffer_now->width ||
		(uint32_t)b->renderArea.offset.y + b->renderArea.extent.height > framebuffer_now->height))
		report("a pass's area outside its framebuffer");
	for (k = 0; pass_now && framebuffer_now && k < pass_now->attachment_count; k++)
	{
		struct object *o = image_of_view(framebuffer_now->views[k]);
		VkAttachmentDescription const *at = &pass_now->attachments[k];
		VkSubpassDependency d = { ~0u, 0, 0x1, 0x10000, 0, 0x10 | 0x80 | 0x100 | 0x200 | 0x400, 0 };
		if (!o)
			continue;
		object_use(o);
		if (o->layout != at->initialLayout && at->initialLayout)
			report("a pass that starts from layout %u where the %s is in %u", at->initialLayout, image_name(o),
				o->layout);
		if (!at->initialLayout)
			o->written = 0;                  /* (given up) */
		if (pass_now->has_in)
			d = pass_now->in;
		if (at->initialLayout != pass_now->inside[k])
			image_change_layout(o, d.srcStageMask, d.srcAccessMask, d.dstStageMask, d.dstAccessMask,
				pass_now->inside[k], "the pass's own layout change at its start");
		else if (pass_now->has_in)
			access_order(o, d.srcStageMask, d.srcAccessMask, d.dstStageMask, d.dstAccessMask, 1);
		in_pass = 1;
		if (k == pass_now->colour)
			access_check(o, 0x400, at->loadOp ? 0x100 : 0x80, at->loadOp != 0, 0, ~0ull, "a pass's load");
		else
			access_check(o, 0x100, at->loadOp ? 0x400 : 0x200, at->loadOp != 0, 0, ~0ull, "a pass's load");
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
	for (k = 0; pass_now && framebuffer_now && k < pass_now->attachment_count; k++)
	{
		struct object *o = image_of_view(framebuffer_now->views[k]);
		VkAttachmentDescription const *at = &pass_now->attachments[k];
		VkSubpassDependency d = { 0, ~0u, 0x10000, 0x2000, 0x10 | 0x80 | 0x100 | 0x200 | 0x400, 0, 0 };
		if (!o)
			continue;
		access_check(o, k == pass_now->colour ? 0x400 : 0x200, k == pass_now->colour ? 0x100 : 0x400, 1, 0, ~0ull,
			"a pass's store");
		if (pass_now->has_out)
			d = pass_now->out;
		if (at->finalLayout != pass_now->inside[k])
			image_change_layout(o, d.srcStageMask, d.srcAccessMask, d.dstStageMask, d.dstAccessMask, at->finalLayout,
				"the pass's own layout change at its end");
		else if (pass_now->has_out)
			access_order(o, d.srcStageMask, d.srcAccessMask, d.dstStageMask, d.dstAccessMask, 1);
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
		if (r[k].rect.offset.x < 0 || r[k].rect.offset.y < 0 || !r[k].rect.extent.width || !r[k].rect.extent.height ||
			(uint32_t)r[k].rect.offset.x + r[k].rect.extent.width > framebuffer_now->width ||
			(uint32_t)r[k].rect.offset.y + r[k].rect.extent.height > framebuffer_now->height)
			report("a clear outside the pass's area or of no size");
	for (k = 0; pass_now && framebuffer_now && k < n; k++)
	{
		if ((a[k].aspectMask & 1) && pass_now->colour >= 0)
			access_check(image_of_view(framebuffer_now->views[pass_now->colour]), 0x400, 0x100, 1, 0, ~0ull, "a clear");
		if ((a[k].aspectMask & 6) && pass_now->deep >= 0)
			access_check(image_of_view(framebuffer_now->views[pass_now->deep]), 0x300, 0x400, 1, 0, ~0ull, "a clear");
		if (((a[k].aspectMask & 6) && pass_now->deep < 0) || ((a[k].aspectMask & 1) && pass_now->colour < 0))
			report("a clear of a part the pass does not have");
	}
	real_vkCmdClearAttachments(c, n, a, rn, r);
	LEAVE;
}

/* ---- copies ---- */
static void check_copy_region(struct object *b, struct object *i, VkBufferImageCopy const *r, uint64_t *start,
	uint64_t *end)
{
	uint32_t texel = !i ? 4 : i->format == 109 || i->format == 108 ? 16 : r->imageSubresource.aspectMask == 4 ? 1 : 4;
	uint32_t row = r->bufferRowLength ? r->bufferRowLength : r->imageExtent.width;
	uint32_t rows = r->bufferImageHeight ? r->bufferImageHeight : r->imageExtent.height;
	uint32_t layers = r->imageSubresource.layerCount;
	uint32_t w, h;
	if (i && (i->depth ? r->imageSubresource.aspectMask != 2 && r->imageSubresource.aspectMask != 4 :
		r->imageSubresource.aspectMask != 1))
		report(i->depth ? "a copy of both parts of a depth and stencil image at once, or of neither" :
			"a copy of a part its image has not");
	*start = r->bufferOffset;
	*end = r->bufferOffset + ((uint64_t)row * rows * (layers - 1) + (uint64_t)row * (r->imageExtent.height - 1) +
		r->imageExtent.width) * texel;
	if (r->bufferOffset % (texel < 4 ? 4 : texel))
		report("a copy at a place in its buffer that is no multiple of the pixel's %u bytes", texel < 4 ? 4 : texel);
	if (b && *end > b->size)
		report("a copy past its buffer's end");
	if (!i)
		return;
	w = i->width >> r->imageSubresource.mipLevel;
	h = i->height >> r->imageSubresource.mipLevel;
	w = w ? w : 1;
	h = h ? h : 1;
	if (r->imageSubresource.mipLevel >= i->levels || r->imageSubresource.baseArrayLayer + layers > i->layers ||
		(uint32_t)r->imageOffset.x + r->imageExtent.width > w || (uint32_t)r->imageOffset.y + r->imageExtent.height > h ||
		r->imageOffset.x < 0 || r->imageOffset.y < 0)
		report("a copy past its image's edge (%s)", image_name(i));
}

EXPORT void vkCmdCopyBufferToImage(VkCommandBuffer c, VkBuffer b, VkImage i, uint32_t layout, uint32_t n,
	const VkBufferImageCopy *r)
{
	struct object *bo = object_find(BUFFER, b), *io = object_find(IMAGE, i);
	uint32_t k;
	uint64_t s, e;
	ENTER_BUFFER(vkCmdCopyBufferToImage);
	check_outside_pass("a copy");
	if (!bo || !io)
	{
		report("a copy: a%s that is gone", bo ? "n image" : " buffer");
		LEAVE;
		return;
	}
	if (!(bo->usage & 0x1) || !(io->usage & 0x2))
		report("a copy from a buffer or into an image that was not made for it");
	if (layout != 7 && layout != 1)
		report("a copy into an image in a layout that is not for it (%u)", layout);
	for (k = 0; k < n; k++)
	{
		check_copy_region(bo, io, &r[k], &s, &e);
		access_check(bo, 0x1000, 0x800, 0, s, e, "a fill reads it");
	}
	if (io && io->layout != layout)
		report("a copy into an image in another layout");
	access_check(io, 0x1000, 0x1000, 1, 0, ~0ull, "a fill");
	real_vkCmdCopyBufferToImage(c, b, i, layout, n, r);
	LEAVE;
}

EXPORT void vkCmdCopyImageToBuffer(VkCommandBuffer c, VkImage i, uint32_t layout, VkBuffer b, uint32_t n,
	const VkBufferImageCopy *r)
{
	struct object *bo = object_find(BUFFER, b), *io = object_find(IMAGE, i);
	uint32_t k;
	uint64_t s, e;
	ENTER_BUFFER(vkCmdCopyImageToBuffer);
	check_outside_pass("a copy");
	if (!bo || !io)
	{
		report("a copy: a%s that is gone", bo ? "n image" : " buffer");
		LEAVE;
		return;
	}
	if (!(bo->usage & 0x2) || !(io->usage & 0x1))
		report("a copy into a buffer or out of an image that was not made for it");
	if (layout != 6 && layout != 1)
		report("a copy out of an image in a layout that is not for it (%u)", layout);
	if (!io->written)
		report("a copy out of an image that nothing was written to, or whose content a change of layout gave up");
	if (io && io->layout != layout)
		report("a copy out of an image in another layout");
	access_check(io, 0x1000, 0x800, 0, 0, ~0ull, "a copy out of it");
	for (k = 0; k < n; k++)
	{
		check_copy_region(bo, io, &r[k], &s, &e);
		access_check(bo, 0x1000, 0x1000, 1, s, e, "a copy into it");
	}
	real_vkCmdCopyImageToBuffer(c, i, layout, b, n, r);
	LEAVE;
}

EXPORT void vkCmdCopyImage(VkCommandBuffer c, VkImage a, uint32_t la, VkImage b, uint32_t lb, uint32_t n,
	const VkImageCopy *r)
{
	struct object *ao = object_find(IMAGE, a), *bo = object_find(IMAGE, b);
	ENTER_BUFFER(vkCmdCopyImage);
	check_outside_pass("a copy");
	if (!ao || !bo)
	{
		report("a copy: an image that is gone");
		LEAVE;
		return;
	}
	if (!(ao->usage & 0x1) || !(bo->usage & 0x2))
		report("a copy between images that were not made for it");
	if (!ao->written)
		report("a copy out of an image that nothing was written to, or whose content a change of layout gave up");
	if (ao->format != bo->format && (ao->depth || bo->depth))
		report("a copy between a depth image and one of another format");
	if ((ao && ao->layout != la) || (bo && bo->layout != lb))
		report("a copy between images in other layouts");
	access_check(ao, 0x1000, 0x800, 0, 0, ~0ull, "a copy out of it");
	access_check(bo, 0x1000, 0x1000, 1, 0, ~0ull, "a copy into it");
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
	if (!(ao->usage & 0x1) || !(bo->usage & 0x2))
		report("a copy between buffers that were not made for it");
	for (k = 0; k < n; k++)
	{
		access_check(ao, 0x1000, 0x800, 0, r[k].srcOffset, r[k].srcOffset + r[k].size, "a copy out of it");
		access_check(bo, 0x1000, 0x1000, 1, r[k].dstOffset, r[k].dstOffset + r[k].size, "a copy into it");
		if ((ao && r[k].srcOffset + r[k].size > ao->size) || (bo && r[k].dstOffset + r[k].size > bo->size))
			report("a buffer copy past an end");
	}
	real_vkCmdCopyBuffer(c, a, b, n, r);
	LEAVE;
}
