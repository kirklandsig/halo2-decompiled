/* port/graphics/host/vulkan_watch_order.c checks what a shader reads of the images its own pass draws into.
   Start at check_target_read. Such a read is an input attachment, and two things can put it after an earlier write:

   - the order drawn (VK_EXT_rasterization_order_attachment_access), for what draws wrote. The device's features, the
     subpass and the pipeline that reads all have to ask for it, each for the color and the depth apart;
   - a barrier inside the pass, which the subpass allows by a dependency on itself. The port puts one before
     a draw that reads a part cleared since the last barrier, as a driver may count only draws in the order drawn.
     That is the port's own rule: the specification may ask for less. */

#include "vulkan_watch.h"

/* The bits that ask for the stencil in the order drawn: in a subpass's flags, and in the flags of a pipeline's depth and
   stencil state. vulkan_api.h has only those of the color and the depth. */
enum { STENCIL_ORDER_OF_SUBPASS = 0x40, STENCIL_ORDER_OF_PIPELINE = 0x2 };

/* Returns the parts of its images that a subpass with these flags may read in the order drawn. */
static VkFlags parts_of_subpass(VkFlags flags)
{
	return (flags & VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_COLOR_ACCESS_BIT_EXT ?
		VK_IMAGE_ASPECT_COLOR_BIT : 0) |
		(flags & VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
		(flags & STENCIL_ORDER_OF_SUBPASS ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
}

/* Returns the parts that a device opened with these settings can read in the order drawn. */
VkFlags order_parts_asked(VkDeviceCreateInfo const *info)
{
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT const *next;
	for (next = info->pNext; next; next = next->pNext)
		if (next->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT)
			return (next->rasterizationOrderColorAttachmentAccess ? VK_IMAGE_ASPECT_COLOR_BIT : 0) |
				(next->rasterizationOrderDepthAttachmentAccess ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
				(next->rasterizationOrderStencilAttachmentAccess ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
	return 0;
}

/* Reports parts that are read in the order drawn on a device that was not opened with that. */
static void check_order_parts(VkFlags parts, char const *what)
{
	if (parts && !order_on)
		report("%s reads its target in the order drawn, an extension the device was not opened with", what);
	else if (parts & ~order_parts)
		report("%s reads a part of its targets in the order drawn that the device was not opened for (%x of %x)", what,
			parts, order_parts);
}

/* Checks and records how a new pass's shaders read its images: in the order drawn, in a layout for both the drawing and
   the reading, and with which barriers inside the pass. */
void pass_reads_record(struct object *pass, VkRenderPassCreateInfo const *info)
{
	VkSubpassDescription const *const s = info->pSubpasses;
	uint32_t k;
	pass->order_parts = parts_of_subpass(s->flags);
	check_order_parts(pass->order_parts, "a pass");
	for (k = 0; k < s->inputAttachmentCount; k++)
	{
		VkAttachmentReference const *const input = &s->pInputAttachments[k];
		if (input->attachment >= ATTACHMENTS)
			continue;
		pass->inputs |= 1u << input->attachment;
		if (((int)input->attachment == pass->color_attachment ||
			(int)input->attachment == pass->depth_stencil_attachment) &&
			(input->layout != VK_IMAGE_LAYOUT_GENERAL || pass->subpass_layouts[input->attachment] != input->layout))
			report("a pass reads an image that it draws into in a layout that is not for both (%u and %u)", input->layout,
				pass->subpass_layouts[input->attachment]);
	}
	for (k = 0; k < info->dependencyCount; k++)
		if (info->pDependencies[k].srcSubpass == info->pDependencies[k].dstSubpass)
		{
			pass->self = info->pDependencies[k];
			pass->has_self = 1;
			if (!(pass->self.dependencyFlags & VK_DEPENDENCY_BY_REGION_BIT))
				report("a subpass's dependency on itself that is not pixel by pixel (by region)");
		}
}

/* Checks and records which parts of its targets a new pipeline reads in the order drawn. Records also whether it writes
   the color and the depth. Its stencil writes are not recorded. */
void pipeline_reads_record(struct object *pipeline, VkGraphicsPipelineCreateInfo const *info)
{
	VkPipelineColorBlendStateCreateInfo const *const blend = info->pColorBlendState;
	VkPipelineDepthStencilStateCreateInfo const *const depth = info->pDepthStencilState;
	struct object const *const pass = object_find(PASS, info->renderPass);
	if (blend && (blend->flags & VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT))
		pipeline->order_parts |= VK_IMAGE_ASPECT_COLOR_BIT;
	if (depth && (depth->flags &
		VK_PIPELINE_DEPTH_STENCIL_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT))
		pipeline->order_parts |= VK_IMAGE_ASPECT_DEPTH_BIT;
	if (depth && (depth->flags & STENCIL_ORDER_OF_PIPELINE))
		pipeline->order_parts |= VK_IMAGE_ASPECT_STENCIL_BIT;
	check_order_parts(pipeline->order_parts, "a pipeline");
	if (pass && (pipeline->order_parts & ~pass->order_parts))
		report("a pipeline reads a part of its targets in the order drawn that its subpass was not made for (%x of %x)",
			pipeline->order_parts, pass->order_parts);
	if (blend && blend->attachmentCount && blend->pAttachments->colorWriteMask)
		pipeline->writes |= VK_IMAGE_ASPECT_COLOR_BIT;
	if (depth && depth->depthTestEnable && depth->depthWriteEnable)
		pipeline->writes |= VK_IMAGE_ASPECT_DEPTH_BIT;
}

/* Empties the record of what was written of an image, if that was in an earlier pass. */
static void forget_earlier_pass_writes(struct object *image)
{
	if (image->written_pass == pass_number)
		return;
	image->written_pass = pass_number;
	image->cleared = image->drawn = 0;
}

/* Records that a clear inside the open pass wrote these parts of its image. */
void target_cleared(struct object *image, VkFlags parts)
{
	if (!image)
		return;
	forget_earlier_pass_writes(image);
	image->cleared |= parts;
}

/* Records what a draw with the bound pipeline wrote of an image of the open pass. PARTS: those the image has. */
void target_drawn(struct object *image, VkFlags parts)
{
	if (!image || !bound.pipeline)
		return;
	forget_earlier_pass_writes(image);
	image->drawn |= parts & bound.pipeline->writes;
}

/* Return 1 if one of the first ATTACHMENTS views in the current framebuffer refers to this image, or 0 otherwise.
   check_target_read treats a match as a possible target of the current draw. */
static int is_target(struct object const *image)
{
	int k;
	for (k = 0; framebuffer_now && k < framebuffer_now->view_count && k < ATTACHMENTS; k++)
		if (image_of_view(framebuffer_now->views[k]) == image)
			return 1;
	return 0;
}

/* Checks that what the pass has written of these parts of an image is there for the bound pipeline's shader to read. The
   draw at hand counts too, as its later triangles read what its earlier ones wrote. */
void check_target_read(struct object *image, VkFlags parts)
{
	VkFlags drawn;
	if (!in_pass || !bound.pipeline)
		return;
	forget_earlier_pass_writes(image);
	drawn = (image->drawn | (is_target(image) ? bound.pipeline->writes : 0)) & parts;
	if (image->cleared & parts)
		report("a shader reads the %s that a clear in the same pass wrote, with no barrier after the clear",
			resource_description(image));
	if (drawn & ~bound.pipeline->order_parts)
		report("a shader reads the %s that its own pass draws into, and its pipeline does not ask for the order drawn",
			resource_description(image));
}

/* Returns the parts of a pass's images whose writes such a barrier brings to the shaders that read them. The watch
   counts a depth clear in both stages of the depth test. */
static VkFlags parts_brought(VkFlags src, VkFlags dst, VkMemoryBarrier const *barrier)
{
	if (!(dst & VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT) || !(barrier->dstAccessMask & VK_ACCESS_INPUT_ATTACHMENT_READ_BIT))
		return 0;
	return ((src & VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT) &&
		(barrier->srcAccessMask & VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT) ? VK_IMAGE_ASPECT_COLOR_BIT : 0) |
		((src & STAGE_DEPTH_TESTS) == STAGE_DEPTH_TESTS &&
		(barrier->srcAccessMask & VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT) ? BOTH_PARTS : 0);
}

/* Checks a barrier inside a pass against the subpass's dependency on itself, and records what it brings to the shaders.
   OTHERS: how many barriers of buffers and images come with it. The port has none there. */
void barrier_in_pass(VkFlags src, VkFlags dst, VkFlags flags, uint32_t count, VkMemoryBarrier const *barriers,
	uint32_t others)
{
	VkSubpassDependency const *const self = pass_now && pass_now->has_self ? &pass_now->self : NULL;
	VkFlags brought = 0;
	uint32_t k;
	if (!self)
	{
		report("a barrier inside a pass whose subpass has no dependency on itself");
		return;
	}
	for (k = 0; k < count; k++)
	{
		if ((barriers[k].srcAccessMask & ~self->srcAccessMask) || (barriers[k].dstAccessMask & ~self->dstAccessMask))
			report("a barrier inside a pass of accesses that the subpass's dependency on itself has not");
		brought |= parts_brought(src, dst, &barriers[k]);
	}
	if ((src & ~self->srcStageMask) || (dst & ~self->dstStageMask) || flags != self->dependencyFlags || others)
		report("a barrier inside a pass that is not as the subpass's dependency on itself allows");
	for (k = 0; framebuffer_now && k < (uint32_t)framebuffer_now->view_count && k < ATTACHMENTS; k++)
	{
		struct object *const image = image_of_view(framebuffer_now->views[k]);
		if (!image)
			continue;
		forget_earlier_pass_writes(image);
		image->cleared &= ~brought;
		image->drawn &= ~brought;
	}
}
