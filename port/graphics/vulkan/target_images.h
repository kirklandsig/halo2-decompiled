/* port/graphics/vulkan/target_images.h: Creates color and depth target images and moves pixels between them
   and the game's memory. Start at port_vk_bring_memory for uploads and port_vk_download_memory for reads.
   Each image has a transfer buffer that the processor can access. An upload can also take pixels directly
   from the carry buffer. See port_vk_depth_kind for the choice of depth encoding.
   shared_memory.h chooses the image for a target and handles other targets that share its memory.
   The port_vk_back_kind functions count copies from render targets back to game memory
   and group them by reason for the diagnostic notes.
   Part of graphics_vulkan.c. */

static void port_vk_textures_forget(struct port_vulkan_image const *image);
static void port_vk_stencils_forget(struct port_vulkan_image *depth);
static int port_vk_stencils_join(struct port_vulkan_image *depth);

/* A flush can fail before it waits, for example when ending a command buffer runs out
   of memory. Wait directly on the fences of work already submitted. If the card cannot
   confirm completion, forget its handles without freeing resources it may still use. */
static void port_vk_wait_before_image_destroy(void)
{
	VkFence fences[PORT_VULKAN_SUBMITS + 1];
	uint32_t count;
	VkResult waited;
	/* A previous wait may have failed with the flush's own fence still in use. */
	if ((!port_vk_idle_out && port_vk_flush(PORT_DRAIN_IMAGE)) || port_vk_hung)
		return;
	count = port_vk_append_pending_fences(fences, 0);
	if (port_vk_idle_out)
		fences[count++] = port_vk_idle_fence;
	if (!count)
		return;
	waited = port_vk_wait_fences(count, fences);
	if (waited == VK_ERROR_DEVICE_LOST)
		waited = vkDeviceWaitIdle(port_vk_device);   /* as in port_vk_release */
	if (waited != VK_SUCCESS && waited != VK_ERROR_DEVICE_LOST)
		port_vk_leave_hung();
	else
		port_vk_idle_out = 0;
}

/* Discards the image and frees its resources without copying its pixels back to memory. */
static void port_vk_image_destroy(struct port_vulkan_image *image)
{
	int i;
	if (!image->used)
		return;
	port_vk_wait_before_image_destroy();
	/* Release views held by textures before the image itself. */
	port_vk_textures_forget(image);
	port_vk_stencils_forget(image);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyFramebuffer, image->framebuffer);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyFramebuffer, image->both_framebuffer);
	/* the depth buffer's image goes: so do the framebuffers made with it */
	for (i = 0; image->depth && image->view && i < PORT_VULKAN_IMAGES; i++)
		if (port_vulkan_images[i].used && port_vulkan_images[i].both_framebuffer &&
			port_vulkan_images[i].both_depth_view == image->view)
		{
			PORT_VK_DESTROY_AND_CLEAR(vkDestroyFramebuffer, port_vulkan_images[i].both_framebuffer);
			port_vulkan_images[i].both_depth_view = VK_NULL_HANDLE;
		}
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyImageView, image->view);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyImageView, image->depth_view);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyImage, image->image);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, image->image_memory);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, image->staging);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, image->staging_memory);   /* unmaps it too */
	free(image->shadow);
	memset(image, 0, sizeof(*image));
}

/* Describe a single-level 2D image. Textures can add levels, layers or volume slices. */
PORT_VK_INLINE VkImageCreateInfo port_vk_describe_image(uint32_t format, uint32_t width, uint32_t height, VkFlags usage)
{
	VkImageCreateInfo info = { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
		.format = format, .extent = { width, height, 1 }, .mipLevels = 1, .arrayLayers = 1,
		.samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED };
	return info;
}

/* Allocate memory for this image alone and return 1 if the bind succeeds.
   If the bind fails, the caller frees the allocation along with the image. */
PORT_VK_INLINE int port_vk_allocate_and_bind_image(VkImage image, VkMemoryRequirements const *requirements,
	VkDeviceMemory *memory)
{
	return port_vk_allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, memory) &&
		vkBindImageMemory(port_vk_device, image, *memory, 0) == VK_SUCCESS;
}

/* Creates the target image and binds its memory. Returns 1 on success.
   On failure, the caller destroys any image and memory created so far. */
static int port_vk_image_with_memory(struct port_vulkan_image *image, uint32_t format)
{
	VkFlags usage = image->depth ? PORT_VK_DEPTH_USES : PORT_VK_COLOR_USES;
	VkMemoryRequirements requirements;
	/* The early depth test and shader blending read their attachments during the pass. */
	if (image->depth ? port_vk_depth_reads : port_vk_blend_reads)
		usage |= VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT;
	VkImageCreateInfo info = port_vk_describe_image(format, image->width, image->height, usage);
	if (!port_vk_image_make(&info, &image->image))
		return 0;
	vkGetImageMemoryRequirements(port_vk_device, image->image, &requirements);
	return port_vk_allocate_and_bind_image(image->image, &requirements, &image->image_memory);
}

/* Describe a 2D view of an image's first level and layer. ASPECTS chooses its color, its depths, its stencils or both of the
   latter. */
PORT_VK_INLINE VkImageViewCreateInfo port_vk_describe_view(VkImage image, uint32_t format, VkFlags aspects)
{
	VkImageViewCreateInfo view = { .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image,
		.viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format,
		.subresourceRange = { .aspectMask = aspects, .levelCount = 1, .layerCount = 1 } };
	return view;
}

/* Creates an image view and returns the result of vkCreateImageView.
   When the processor draws, first wait for pending submissions. Return
   VK_ERROR_DEVICE_LOST if the wait fails.
   The driver holds its lock while it draws. On the first visit to a level,
   waiting for that lock inside the driver can take many seconds. Waiting here
   lets the program answer the window so the desktop does not ask the player
   whether to end the program. */
static VkResult port_vk_create_view(VkImageViewCreateInfo const *info, VkImageView *view)
{
	uint64_t last = 0;
	int k;
	if (port_vk_processor)
	{
		port_vk_finished_look();
		for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
			if (port_vk_pending[k] && port_vk_numbers[k] > last)
				last = port_vk_numbers[k];
		if (!port_vk_wait_number(last))
			return VK_ERROR_DEVICE_LOST;
	}
	return vkCreateImageView(port_vk_device, info, NULL, view);
}

/* Creates the image view and the framebuffer for a pass that draws into this image alone.
   If the early depth test reads the depth buffer, it also creates a view of the depths alone.
   Returns 1 if it creates all the views and the framebuffer. */
static int port_vk_image_attachment(struct port_vulkan_image *image, uint32_t format)
{
	VkFlags const aspects = image->depth ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT :
		VK_IMAGE_ASPECT_COLOR_BIT;
	VkImageViewCreateInfo view = port_vk_describe_view(image->image, format, aspects);
	VkFramebufferCreateInfo framebuffer;
	if (port_vk_create_view(&view, &image->view) != VK_SUCCESS)
		return 0;
	if (image->depth && port_vk_depth_reads)
	{
		view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
		if (port_vk_create_view(&view, &image->depth_view) != VK_SUCCESS)
			return 0;
	}
	memset(&framebuffer, 0, sizeof(framebuffer));
	framebuffer.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	framebuffer.renderPass = image->depth ? port_vk_passes[PORT_VK_ABSENT][PORT_VK_KEPT] :
		port_vk_passes[PORT_VK_KEPT][PORT_VK_ABSENT];
	framebuffer.attachmentCount = 1;
	framebuffer.pAttachments = &image->view;
	framebuffer.width = image->width;
	framebuffer.height = image->height;
	framebuffer.layers = 1;
	return vkCreateFramebuffer(port_vk_device, &framebuffer, NULL, &image->framebuffer) == VK_SUCCESS;
}

/* Makes and maps the buffer the pixels pass through. Returns 1 on success.
   It holds a color target's pixels in rows of pitch bytes each; or a depth buffer's depths, then its
   stencils (port_vk_copy_regions) */
static int port_vk_image_staging(struct port_vulkan_image *image)
{
	VkDeviceSize const size = image->depth ? (VkDeviceSize)image->width * image->height * (sizeof(uint32_t) + 1) :
		(VkDeviceSize)image->pitch * image->height;
	return port_vk_host_buffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		PORT_VK_FOR_PROCESSOR, &image->staging, &image->staging_memory, &image->staging_bytes);
}

/* Creates an empty target image and returns 1 on success. In check mode it also
   allocates a copy of the game's pixels for comparison (shadow).
   Returns 0 if the format is unavailable or any creation or allocation fails.
   The caller then destroys whatever was made. */
static int port_vk_image_create(struct port_vulkan_image *image, struct port_target const *target)
{
	uint32_t const format = target->depth ? port_vk_depth_format : VK_FORMAT_B8G8R8A8_UNORM;
	memset(image, 0, sizeof(*image));
	image->used = 1;
	image->depth = target->depth;
	image->swizzled = target->swizzled;
	if (!format)
		return 0;
	image->physical = target->physical;
	image->width = target->width;
	image->height = target->height;
	image->pitch = target->pitch;
	image->layout = VK_IMAGE_LAYOUT_UNDEFINED;
	image->changes = ++port_vk_change_clock;   /* a new image */
	/* the image needs its pixels before first use unless a full clear replaces them */
	image->memory_newer = 1;
	if (!port_vk_image_with_memory(image, format) || !port_vk_image_attachment(image, format) ||
		!port_vk_image_staging(image))
		return 0;
	if (port_vulkan_check)
		image->shadow = malloc((size_t)target->pitch * target->height);
	return !port_vulkan_check || image->shadow;
}

/* a copy of the whole color image from or to a buffer with rows of pitch / 4 texels */
static void port_vk_copy_region(struct port_vulkan_image const *image, VkBufferImageCopy *region)
{
	memset(region, 0, sizeof(*region));
	region->bufferRowLength = image->pitch / 4;
	region->bufferImageHeight = image->height;
	region->imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region->imageSubresource.layerCount = 1;
	region->imageExtent.width = image->width;
	region->imageExtent.height = image->height;
	region->imageExtent.depth = 1;
}

/* The stencil bytes start after the tightly packed depth words, regardless of the target's pitch. */
PORT_VK_INLINE VkDeviceSize port_vk_stencil_offset(struct port_vulkan_image const *image)
{
	return (VkDeviceSize)image->width * image->height * sizeof(uint32_t);
}

/* the regions of a whole copy, and how many: one for a color image; two for
   the depth buffer, its depths (4 bytes each: the 24-bit depth in the low
   bits, or the float) and then its stencils (a byte each), width texels a row */
static uint32_t port_vk_copy_regions(struct port_vulkan_image const *image, VkBufferImageCopy region[2])
{
	port_vk_copy_region(image, &region[0]);
	if (!image->depth)
		return 1;
	region[0].bufferRowLength = image->width;
	region[0].imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
	region[1] = region[0];
	region[1].bufferOffset = port_vk_stencil_offset(image);
	region[1].imageSubresource.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
	return 2;
}

/* Converts a depth to the fraction the shaders use (graphics_shader.h).
   A floating-point buffer divides by a power of two. A fixed-point buffer
   divides by the largest depth and rounds the result to a float. */
float port_vulkan_depth_fraction(DWORD depth, int float_depth)
{
	depth &= PORT_DEPTH_MAX;
	return float_depth ? (float)depth * PORT_DEPTH_STEP : (float)((double)depth / PORT_DEPTH_MAX);
}

/* Round a floating-point buffer's fraction to the nearest 24-bit depth.
   Clamp to the word's range and map NaN to zero. */
DWORD port_vulkan_depth_word(float fraction)
{
	double steps;
	if (!(fraction > 0.0f))
		return 0;
	if (fraction >= 1.0f)
		return PORT_DEPTH_MAX;
	steps = (double)fraction / PORT_DEPTH_STEP + 0.5;
	return steps >= (double)PORT_DEPTH_MAX ? PORT_DEPTH_MAX : (DWORD)steps;
}

/* Match port_light_depth and the w corners in light_corners.h. Words 0 and 1
   share the nearest depth. The largest word and everything beyond it share 0. */
float port_vulkan_depth_over(DWORD depth)
{
	depth &= PORT_DEPTH_MAX;
	return depth == PORT_DEPTH_MAX ? 0.0f : depth ? 1.0f / (float)depth : 1.0f;
}

/* port_vk_depth_held converts a 24-bit depth without its stencil to the value the image stores.
   It returns a fraction or, when over_w is set, a reciprocal. A clear also uses it for a fixed-point buffer.
   port_vk_depth_word_held converts a floating-point buffer's value back to a 24-bit depth.
   In reciprocal form, depths 0 and 1 both become 1.0. Reading that value back gives depth 1. */
static float port_vk_depth_held(struct port_vulkan_image const *image, DWORD depth)
{
	return image->over_w ? port_vulkan_depth_over(depth) : port_vulkan_depth_fraction(depth, port_vk_depth_float);
}

static DWORD port_vk_depth_word_held(struct port_vulkan_image const *image, float held)
{
	return port_vulkan_depth_word(!image->over_w ? held : held > 0.0f ? PORT_DEPTH_STEP / held : 1.0f);
}

/* Chooses whether the lighter path stores depths as fractions or reciprocals, and adjusts any pending clear.
   The encoding can change only when an upload or a full depth clear replaces every depth.
   Otherwise the draw's shader converts to the image's existing encoding. */
static void port_vk_depth_kind(struct port_vulkan_image *image, int over_w)
{
	VkRect2D const *cleared = &image->cleared.rect;
	int const whole = image->clear_waits && (image->clear.aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) &&
		cleared->extent.width == image->width && cleared->extent.height == image->height;
	if (!port_vk_light || !port_vk_depth_float || image->over_w == over_w || !(image->memory_newer || whole))
		return;
	image->over_w = over_w;
	if (image->clear_waits)
		image->clear.clearValue.depthStencil.depth = port_vk_depth_held(image, image->clear_depth);
}

/* the depth buffer's words (rows of line_stride bytes) to its two parts
   in the buffer, and back */
static void port_vk_depth_to_staging(struct port_vulkan_image *image, unsigned char const *rows, size_t line_stride)
{
	uint32_t *depths = (uint32_t *)image->staging_bytes;
	unsigned char *stencils = image->staging_bytes + (size_t)port_vk_stencil_offset(image);
	DWORD row, column;
	for (row = 0; row < image->height; row++)
	{
		DWORD const *words = (DWORD const *)(rows + (size_t)row * line_stride);
		for (column = 0; column < image->width; column++)
		{
			size_t at = (size_t)row * image->width + column;
			if (port_vk_depth_float)
			{
				float f = port_vk_depth_held(image, words[column] >> 8);
				memcpy(&depths[at], &f, 4);
			}
			else
				depths[at] = words[column] >> 8;
			stencils[at] = (unsigned char)words[column];
		}
	}
}

static void port_vk_depth_from_staging(struct port_vulkan_image const *image, unsigned char *rows, size_t line_stride)
{
	uint32_t const *depths = (uint32_t const *)image->staging_bytes;
	unsigned char const *stencils = image->staging_bytes + (size_t)port_vk_stencil_offset(image);
	DWORD row, column;
	for (row = 0; row < image->height; row++)
	{
		DWORD *words = (DWORD *)(rows + (size_t)row * line_stride);
		for (column = 0; column < image->width; column++)
		{
			size_t at = (size_t)row * image->width + column;
			DWORD depth;
			if (port_vk_depth_float)
			{
				float f;
				memcpy(&f, &depths[at], 4);
				depth = port_vk_depth_word_held(image, f);
			}
			else
				depth = depths[at] & PORT_DEPTH_MAX;
			words[column] = PORT_DEPTH_WORD(depth, stencils[at]);
		}
	}
}

/* the memory's pixels in rows, as the image holds them: the memory itself, or
   a swizzled target's pixels put in rows of width * 4 bytes, in a buffer that
   the next call uses again; NULL when there is no room for that */
static unsigned char *port_vk_rows;
static size_t port_vk_rows_room;

static unsigned char const *port_vk_memory_rows(struct port_vulkan_image const *image)
{
	DWORD const *memory = (DWORD const *)port_video_pointer(image->physical);
	size_t bytes = (size_t)image->width * image->height * 4;
	DWORD *rows, x, y;
	if (!image->swizzled)
		return (unsigned char const *)memory;
	if (port_vk_rows_room < bytes)
	{
		unsigned char *more = realloc(port_vk_rows, bytes);
		if (!more)
			return NULL;
		port_vk_rows = more;
		port_vk_rows_room = bytes;
	}
	rows = (DWORD *)port_vk_rows;
	for (y = 0; y < image->height; y++)
		for (x = 0; x < image->width; x++)
			rows[(size_t)y * image->width + x] = memory[port_swizzle(x, y, image->width, image->height)];
	return port_vk_rows;
}

/* rows of a swizzled target (width * 4 bytes each) to its
   memory, in bitmap_get_swizzled_offsets's order */
static void port_vk_rows_to_memory(struct port_vulkan_image const *image, unsigned char const *rows)
{
	DWORD *memory = (DWORD *)port_video_pointer(image->physical);
	DWORD const *words = (DWORD const *)rows;
	DWORD x, y;
	port_raster_wait(PORT_STEP_BACKEND);
	for (y = 0; y < image->height; y++)
		for (x = 0; x < image->width; x++)
			memory[port_swizzle(x, y, image->width, image->height)] = words[(size_t)y * image->width + x];
	port_memory_changes();
}

PORT_VK_INLINE DWORD port_vk_image_end(struct port_vulkan_image const *image);
static int port_vk_carriable(struct port_vulkan_image const *image);
static int port_vk_upload_carried(struct port_vulkan_image *image);
static int port_vk_swizzled_carriable(struct port_vulkan_image const *image);
static int port_vk_order_ready(struct port_vulkan_image const *image);
static int port_vk_swizzled_fill(struct port_vulkan_image *image);
static int port_vk_carry_settle(DWORD start, DWORD end, int outside);

/* Record the staging buffer copies and keep the buffer busy until the card finishes reading it. */
PORT_VK_INLINE void port_vk_upload_regions(struct port_vulkan_image *image, uint32_t count,
	VkBufferImageCopy const *regions)
{
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyBufferToImage(port_vk_commands, image->staging, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		count, regions);
	image->staging_busy = 1;
	port_target_counts.uploads++;
}

/* Records an upload of the whole image and returns 1 on success.
   If the carry buffer holds newer pixels, use it directly when possible.
   Otherwise bring those pixels back to game memory before filling the staging buffer. */
static int port_vk_upload(struct port_vulkan_image *image)
{
	VkBufferImageCopy region[2];
	uint32_t regions;
	unsigned char const *memory;
	port_raster_wait(PORT_STEP_BACKEND);

	if (port_vk_carried.count && port_vk_ranges_overlap(&port_vk_carried, image->physical, port_vk_image_end(image)))
	{
		if (port_vk_carriable(image) && port_vk_carry_state > 0)
			return port_vk_upload_carried(image);
		if (port_vk_swizzled_carriable(image) && port_vk_carry_state > 0 && port_vk_order_ready(image))
			return port_vk_swizzled_fill(image);
		if (!port_vk_carry_settle(image->physical, port_vk_image_end(image), 0))
			return 0;
	}
	memory = port_vk_memory_rows(image);
	if (!memory || (image->staging_busy && !port_vk_flush(PORT_DRAIN_STAGING)))
		return 0;
	if (image->depth)
		port_vk_depth_to_staging(image, memory, image->pitch);
	else
		memcpy(image->staging_bytes, memory, (size_t)image->pitch * image->height);
	port_vk_written(image->staging_memory);
	if (image->shadow)
		memcpy(image->shadow, memory, (size_t)image->pitch * image->height);
	if (!port_vk_begin())
		return 0;
	regions = port_vk_copy_regions(image, region);
	port_vk_upload_regions(image, regions, region);
	image->memory_newer = 0;
	image->stencils_apart = 0;
	return 1;
}

/* the memory compared with the copies kept of it, in the order of
   port_vulkan_memory_compare_counts: the textures' compares and their bytes;
   the targets', of them the depth buffer's, the target compares that found a change,
   and the targets' bytes */
enum
{
	PORT_COMPARED_TEXTURES, PORT_COMPARED_TEXTURE_BYTES, PORT_COMPARED_TARGETS, PORT_COMPARED_DEPTHS, PORT_COMPARED_CHANGED,
	PORT_COMPARED_TARGET_BYTES, PORT_COMPARED_COUNTS
};
static unsigned long long port_vk_memory_compares[PORT_COMPARED_COUNTS];

/* In check mode, uploads the game's changes to the target since the last comparison with its shadow.
   Returns 1 if nothing changed or the upload is recorded.
   Only the rectangle enclosing the changed color pixels goes to the image, so the rest keeps what Vulkan drew.
   Any depth or stencil change needs a full upload. */
static int port_vk_upload_changes(struct port_vulkan_image *image)
{
	unsigned char const *memory;
	DWORD row, top = image->height, bottom = 0, left = image->width, right = 0;
	VkBufferImageCopy region;
	port_raster_wait(PORT_STEP_BACKEND);
	memory = port_vk_memory_rows(image);
	if (!memory)
		return 0;
	port_vk_memory_compares[PORT_COMPARED_TARGETS]++;
	/* the depth buffer goes whole when anything in it changed */
	if (image->depth)
	{
		port_vk_memory_compares[PORT_COMPARED_DEPTHS]++;
		port_vk_memory_compares[PORT_COMPARED_TARGET_BYTES] += (size_t)image->pitch * image->height;
		if (!memcmp(memory, image->shadow, (size_t)image->pitch * image->height))
			return 1;
		port_vk_memory_compares[PORT_COMPARED_CHANGED]++;
		return port_vk_upload(image);
	}
	port_vk_memory_compares[PORT_COMPARED_TARGET_BYTES] += (size_t)image->width * 4 * image->height;
	/* the rectangle round everything that changed */
	for (row = 0; row < image->height; row++)
	{
		DWORD const *now = (DWORD const *)(memory + (size_t)row * image->pitch);
		DWORD const *then = (DWORD const *)(image->shadow + (size_t)row * image->pitch);
		DWORD first, last;
		if (memcmp(now, then, (size_t)image->width * 4) == 0)
			continue;
		for (first = 0; now[first] == then[first]; first++)
		{
		}
		for (last = image->width - 1; now[last] == then[last]; last--)
		{
		}
		if (top > row)
			top = row;
		bottom = row;
		if (first < left)
			left = first;
		if (last > right)
			right = last;
	}
	if (top == image->height)
		return 1;
	port_vk_memory_compares[PORT_COMPARED_CHANGED]++;
	if (image->staging_busy && !port_vk_flush(PORT_DRAIN_STAGING))
		return 0;
	for (row = top; row <= bottom; row++)
	{
		size_t at = (size_t)row * image->pitch + (size_t)left * 4, bytes = (size_t)(right - left + 1) * 4;
		memcpy(image->staging_bytes + at, memory + at, bytes);
		memcpy(image->shadow + at, memory + at, bytes);
	}
	port_vk_written(image->staging_memory);
	if (!port_vk_begin())
		return 0;
	port_vk_copy_region(image, &region);
	region.bufferOffset = (VkDeviceSize)top * image->pitch + (VkDeviceSize)left * 4;
	region.bufferImageHeight = 0;
	region.imageOffset.x = (int32_t)left;
	region.imageOffset.y = (int32_t)top;
	region.imageExtent.width = right - left + 1;
	region.imageExtent.height = bottom - top + 1;
	port_vk_upload_regions(image, 1, &region);
	return 1;
}

/* Brings the image up to date with game memory before the backend uses it
   and when it presents the frame. Returns 1 if no upload is needed or the
   upload is recorded. In check mode, compare memory with the shadow to
   find changes when a full upload is not already due. */
static int port_vk_bring_memory(struct port_vulkan_image *image)
{
	int done;
	/* (nothing to bring, as at nearly every draw: no look at the clock) */
	if (!image->memory_newer && !image->shadow)
		return 1;
	port_time_enter(PORT_TIME_MEMORY);
	done = image->memory_newer ? port_vk_upload(image) : port_vk_upload_changes(image);
	port_time_leave();
	return done;
}

/* Copies the image's pixels to its transfer buffer and waits for the card. Returns 1 when the processor can
   read them there and 0 on failure. why is the PORT_DRAIN_ reason that the wait is counted under */
static int port_vk_to_staging(struct port_vulkan_image *image, int why)
{
	VkBufferImageCopy region[2];
	uint32_t regions;
	if (!port_vk_stencils_join(image) || !port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	regions = port_vk_copy_regions(image, region);
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->staging,
		regions, region);
	if (!port_vk_flush(why))
		return 0;
	port_vk_to_read(image->staging_memory);
	return 1;
}

/* Copies the image's pixels to rows of line_stride bytes each. Returns 1 on success and 0 when the copy from
   the card failed. The image's width * 4 bytes of every row are written, the rest of a row is left alone */
static int port_vk_download(struct port_vulkan_image *image, unsigned char *rows, size_t line_stride)
{
	DWORD row;
	port_raster_wait(PORT_STEP_BACKEND);
	port_time_enter(PORT_TIME_MEMORY);
	if (!port_vk_to_staging(image, PORT_DRAIN_COPY_BACK))
	{
		port_time_leave();
		return 0;
	}
	if (image->depth)
		port_vk_depth_from_staging(image, rows, line_stride);
	else
		for (row = 0; row < image->height; row++)
			memcpy(rows + row * line_stride, image->staging_bytes + (size_t)row * image->pitch, (size_t)image->width * 4);
	/* (the rows may be the memory's own: port_vk_download_memory) */
	port_memory_changes();
	port_time_leave();
	return 1;
}

/* Copies the image's pixels to the game's memory. Returns 1 on success and 0 when the copy from the card
   failed. They go there in the memory's rows, or a swizzled target's in bitmap_get_swizzled_offsets's order */
static int port_vk_download_memory(struct port_vulkan_image *image)
{
	int done = 0;
	if (!image->swizzled)
		return port_vk_download(image, port_video_pointer(image->physical), image->pitch);
	port_time_enter(PORT_TIME_MEMORY);
	if (port_vk_to_staging(image, PORT_DRAIN_COPY_BACK))
	{
		port_vk_rows_to_memory(image, image->staging_bytes);
		done = 1;
	}
	port_time_leave();
	return done;
}

/* Discard every target image on device release or shutdown. The caller holds the backend lock. */
static void port_vk_destroy_target_images(void)
{
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
		port_vk_image_destroy(&port_vulkan_images[i]);
}

void port_vulkan_forget_all(void)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
		port_vk_destroy_target_images();
	port_vk_carried.count = 0;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* ---- the copies back to the memory, by kind, for the notes ----

   A texture read of a render target's memory, a clear of some channels, or another target over the
   memory may ask for one (port_vulkan_back_kinds_text). The first eight kinds seen are kept, each with
   its count, and the copies of any later kind are counted together */
struct port_vk_back_kind
{
	int what;                            /* PORT_DOWNLOAD_TEXTURE, PORT_DOWNLOAD_CLEAR or PORT_DOWNLOAD_RETIRED */
	DWORD target_width, target_height, target_pitch;
	int target_depth, target_swizzled;
	/* a texture read: the texture's place within the target's memory and
	   its shape; a clear: the channels' mask in format */
	DWORD offset, format, width, height, pitch, levels;
	int linear, swizzled, cube, volume, palette;
	/* an image parked for another target: that target's place (offset, from
	   the image's start), shape (width, height, pitch) and kind */
	int other_depth, other_swizzled;
	unsigned long count;
};
#define PORT_VK_BACK_KINDS 8
static struct port_vk_back_kind port_vk_back_kinds[PORT_VK_BACK_KINDS];
static unsigned long port_vk_back_kinds_other;

/* Count a matching kind, store a new one or add to the overflow count when the table is full. */
static void port_vk_back_kind_add(struct port_vk_back_kind *added)
{
	struct port_vk_back_kind kind = *added;
	int i;
	for (i = 0; i < PORT_VK_BACK_KINDS; i++)
	{
		struct port_vk_back_kind *entry = &port_vk_back_kinds[i];
		if (!entry->count)
		{
			kind.count = 1;
			*entry = kind;
			return;
		}
		kind.count = entry->count;
		if (!memcmp(entry, &kind, sizeof(kind)))
		{
			entry->count++;
			return;
		}
	}
	port_vk_back_kinds_other++;
}

/* Start a copy report with the reason and the target whose pixels need to go back to memory. */
PORT_VK_INLINE void port_vk_back_kind_init(struct port_vk_back_kind *kind,
	struct port_vulkan_image const *image, int what)
{
	memset(kind, 0, sizeof(*kind));
	kind->what = what;
	kind->target_width = image->width;
	kind->target_height = image->height;
	kind->target_pitch = image->pitch;
	kind->target_depth = image->depth;
	kind->target_swizzled = image->swizzled;
}

/* Counts a copy of the image's pixels back to memory by its kind, for the notes.
   what is the PORT_DOWNLOAD_ reason. A texture read passes its sampler in s.
   A clear passes NULL and the mask of the bytes it writes, which goes into format. */
static void port_vk_back_kind_count(int what, struct port_vulkan_image const *held, struct port_sampler const *s,
	DWORD mask)
{
	struct port_vk_back_kind kind;
	port_vk_back_kind_init(&kind, held, what);
	if (s)
	{
		kind.offset = s->physical - held->physical;
		kind.format = s->format;
		kind.width = s->width;
		kind.height = s->height;
		kind.pitch = s->pitch;
		kind.levels = s->mip_reads && s->mip_levels ? s->mip_levels : 1;
		kind.linear = s->linear;
		kind.swizzled = s->swizzled;
		kind.cube = s->cube;
		kind.volume = s->volume;
		kind.palette = s->palette != NULL;
	}
	else
		kind.format = mask;
	port_vk_back_kind_add(&kind);
}

/* Records a copy back to memory for the notes when another target overlaps the image's memory. */
static void port_vk_back_kind_retired(struct port_vulkan_image const *image, struct port_target const *target)
{
	struct port_vk_back_kind kind;
	port_vk_back_kind_init(&kind, image, PORT_DOWNLOAD_RETIRED);
	kind.offset = target->physical - image->physical;
	kind.width = target->width;
	kind.height = target->height;
	kind.pitch = target->pitch;
	kind.other_depth = target->depth;
	kind.other_swizzled = target->swizzled;
	port_vk_back_kind_add(&kind);
}
