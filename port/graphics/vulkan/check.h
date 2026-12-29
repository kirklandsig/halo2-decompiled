/* port/graphics/vulkan/check.h compares the card's available color and depth images with the software
   path's pixels in memory when a drawn frame is presented and HALO2_PORT_GRAPHICS_CHECK is on.
   It counts one-step differences separately because the card's blend unit can round a color
   byte the other way. Part of graphics_vulkan.c.

   Start at port_vk_check_frame to see how the backend reads back an image.
   port_vk_check_pixels finds the differences. port_vk_compared_tell counts images that
   differ and reports selected examples. */

/* a pixel that differs: the image's word and the memory's */
struct port_vk_difference
{
	DWORD column, row, drawn, kept;
};

/* The kinds of a depth difference of more than one step, by the first matching mark below.
   A mark is a bit that the software path sets in port_close_map for a value close to a test's
   threshold (PORT_CLOSE_ in graphics_raster.h). It can set a mark before the test runs.
   Any draw in the frame can leave a mark at this pixel. Keep the order of the counts
   starting at PORT_VKP_APART_ALPHA in pixel_counts.h. */
enum
{
	PORT_VK_BY_ALPHA,        /* the alpha test was within a step of its reference */
	PORT_VK_BY_NEAR_PLANE, PORT_VK_BY_FAR_PLANE,
	PORT_VK_BY_DEPTH,        /* the incoming and stored depths are a step apart */
	PORT_VK_BY_ALPHA_FOUR,   /* the alpha test was within four steps */
	PORT_VK_BY_NOTHING,
	PORT_VK_BY_KINDS
};

/* Both the first matching mark and the totals starting at PORT_VKP_MARK_ALPHA use this order. */
static unsigned char const port_vk_depth_marks[PORT_VK_BY_NOTHING] = {
	[PORT_VK_BY_ALPHA] = PORT_CLOSE_ALPHA,
	[PORT_VK_BY_NEAR_PLANE] = PORT_CLOSE_CLIP,
	[PORT_VK_BY_FAR_PLANE] = PORT_CLOSE_FAR,
	[PORT_VK_BY_DEPTH] = PORT_CLOSE_DEPTH,
	[PORT_VK_BY_ALPHA_FOUR] = PORT_CLOSE_ALPHA_FOUR
};

/* what the comparison of an image with the memory found */
struct port_vk_compared
{
	unsigned long pixels;                /* those that differ */
	struct port_vk_difference first, most;   /* first differing pixel and, if steps is positive, the largest difference */
	int steps;                           /* largest color byte or depth difference, zero if only stencils differ */
	int far;                             /* some are more than a step apart, or have another stencil */
	/* the depth buffer's: the depths more than a step apart, those by kind, and the other stencils */
	unsigned long depths_far, far_by[PORT_VK_BY_KINDS], stencils;
};

/* how far apart two colours are in the byte that differs most */
static int port_vk_bytes_apart(DWORD one, DWORD other)
{
	int shift, most = 0;
	for (shift = 0; shift < 32; shift += 8)
	{
		int const apart = abs((int)(one >> shift & 0xff) - (int)(other >> shift & 0xff));
		if (apart > most)
			most = apart;
	}
	return most;
}

/* Returns the software path's flags for tests close to their thresholds and for blending
   at this pixel (PORT_CLOSE_ in graphics_raster.h). Returns 0 outside the map. */
static unsigned port_vk_close_calls(DWORD column, DWORD row)
{
	return port_close_map && row < PORT_CLOSE_SIDE && column < PORT_CLOSE_SIDE ?
		port_close_map[(size_t)row * PORT_CLOSE_SIDE + column] : 0;
}

/* Keep the first pixel at the largest positive difference, leaving stencil-only ties to port_vk_compared_tell. */
PORT_VK_INLINE void port_vk_keep_largest(struct port_vk_compared *found, struct port_vk_difference const *pixel, int apart)
{
	if (apart > found->steps)
	{
		found->steps = apart;
		found->most = *pixel;
	}
}

/* a pixel of the colour image that differs, counted by how far */
static void port_vk_colour_differs(struct port_vk_compared *found, struct port_vk_difference const *pixel)
{
	int const apart = port_vk_bytes_apart(pixel->drawn, pixel->kept);
	found->far |= apart > 1;
	port_vk_pixel_count[apart <= 1 ? PORT_VKP_NEAR : apart <= 4 ? PORT_VKP_SMALL : PORT_VKP_FAR]++;
	if (apart <= 4 && (port_vk_close_calls(pixel->column, pixel->row) & PORT_CLOSE_BLEND))
		port_vk_pixel_count[apart <= 1 ? PORT_VKP_NEAR_BLENDED : PORT_VKP_SMALL_BLENDED]++;
	port_vk_keep_largest(found, pixel, apart);
}

/* Counts depth differences of more than one step and stencil differences separately.
   The low byte holds the stencil. */
static void port_vk_depth_differs(struct port_vk_compared *found, struct port_vk_difference const *pixel)
{
	int const apart = abs((int)(pixel->drawn >> 8) - (int)(pixel->kept >> 8));
	int const stencil = (pixel->drawn & 0xff) != (pixel->kept & 0xff);
	if (apart > 1)
	{
		unsigned const calls = port_vk_close_calls(pixel->column, pixel->row);
		int kind;
		for (kind = 0; kind < PORT_VK_BY_NOTHING; kind++)
			if (calls & port_vk_depth_marks[kind])
				break;
		found->depths_far++;
		found->far_by[kind]++;
		port_vk_pixel_count[PORT_VKP_APART_ALPHA + kind]++;
	}
	found->stencils += (unsigned long)stencil;
	found->far |= apart > 1 || stencil;
	port_vk_keep_largest(found, pixel, apart);
}

/* Compares the image's pixels in drawn with video memory and records the differences in found.
   The row strides in bytes are line for drawn and image->pitch for memory. */
static void port_vk_check_pixels(struct port_vulkan_image const *image, unsigned char const *drawn, size_t line,
	struct port_vk_compared *found)
{
	unsigned char const *memory = port_video_pointer(image->physical);
	struct port_vk_difference pixel;
	memset(found, 0, sizeof(*found));
	for (pixel.row = 0; pixel.row < image->height; pixel.row++)
	{
		DWORD const *drawn_row = (DWORD const *)(drawn + (size_t)pixel.row * line);
		DWORD const *kept = (DWORD const *)(memory + (size_t)pixel.row * image->pitch);
		if (memcmp(drawn_row, kept, (size_t)image->width * 4) == 0)
			continue;
		for (pixel.column = 0; pixel.column < image->width; pixel.column++)
		{
			pixel.drawn = drawn_row[pixel.column];
			pixel.kept = kept[pixel.column];
			if (pixel.drawn == pixel.kept)
				continue;
			if (!found->pixels++)
				found->first = pixel;
			if (image->depth)
				port_vk_depth_differs(found, &pixel);
			else
				port_vk_colour_differs(found, &pixel);
		}
	}
}

enum { PORT_VK_CHECK_LINES = 8, PORT_VK_CHECK_INTERVAL = 25 };

/* Counts the comparison of one image under the worst difference it found, and writes a line to
   stderr for the first eight of each kind. For images more than one step apart or with other
   stencils, every 25th gets a line after that. Does nothing if no pixel differs. */
static void port_vk_compared_tell(struct port_vulkan_image const *image, struct port_vk_compared const *found)
{
	unsigned long const frame = port_graphics.swaps + 1, column = found->first.column, row = found->first.row;
	/* If only stencils differ, all depths tie at zero steps. Report a real pixel from that tie. */
	struct port_vk_difference const *most = found->steps ? &found->most : &found->first;
	unsigned long *different = image->depth ? &port_target_counts.depth_different :
		&port_target_counts.frames_different;
	if (!found->pixels)
		return;
	/* About one pixel in ten thousand. The summary calls these blended, but the count
	   includes every one-step difference, regardless of PORT_CLOSE_BLEND. */
	if (!found->far && !image->depth && found->pixels <= (unsigned long)image->width * image->height / 10000 + 1)
	{
		if (port_target_counts.frames_one_step_off++ < PORT_VK_CHECK_LINES)
			fprintf(stderr, "graphics: check: frame %lu: %lu pixels of the colour image are one step from the "
				"device's memory in a byte, first at %lu, %lu\n", frame, found->pixels, column, row);
		return;
	}
	/* the same in more pixels */
	if (!found->far && !image->depth)
	{
		if (port_vk_pixel_count[PORT_VKP_FRAMES_ONE_STEP]++ < PORT_VK_CHECK_LINES)
			fprintf(stderr, "graphics: check: frame %lu: %lu pixels of the colour image are one step from the "
				"device's memory in a byte at most (the pixel stage's filtered and weighed colours), first at "
				"%lu, %lu\n", frame, found->pixels, column, row);
		return;
	}
	/* depths a step apart at most */
	if (!found->far)
	{
		if (port_vk_pixel_count[PORT_VKP_DEPTH_ONE_STEP]++ < PORT_VK_CHECK_LINES)
			fprintf(stderr, "graphics: check: frame %lu: %lu depths of the depth and stencil image are one step "
				"from the device's memory at most, the stencils the same (the depth from 1/w), first at %lu, %lu\n",
				frame, found->pixels, column, row);
		return;
	}
	if ((*different)++ >= PORT_VK_CHECK_LINES && *different % PORT_VK_CHECK_INTERVAL)
		return;
	fprintf(stderr, "graphics: check: frame %lu: the %s image differs from the device's memory in %lu pixels, "
		"first at %lu, %lu: %08lx against %08lx", frame, image->depth ? "depth and stencil" : "colour", found->pixels,
		column, row, (unsigned long)found->first.drawn, (unsigned long)found->first.kept);
	if (!image->depth)
		fprintf(stderr, "; most apart (%d steps in a byte)", found->steps);
	else
		fprintf(stderr, "; %lu depths more than a step apart (%lu where the alpha test was within a step of its "
			"reference, %lu at the near plane's test, %lu at the far plane, %lu at a depth test a step apart, "
			"%lu where the alpha test was within four steps, %lu none of these), %lu stencils apart; most "
			"apart (%d depth steps)", found->depths_far, found->far_by[PORT_VK_BY_ALPHA],
			found->far_by[PORT_VK_BY_NEAR_PLANE], found->far_by[PORT_VK_BY_FAR_PLANE], found->far_by[PORT_VK_BY_DEPTH],
			found->far_by[PORT_VK_BY_ALPHA_FOUR], found->far_by[PORT_VK_BY_NOTHING], found->stencils, found->steps);
	fprintf(stderr, " at %lu, %lu: %08lx against %08lx\n", (unsigned long)most->column,
		(unsigned long)most->row, (unsigned long)most->drawn, (unsigned long)most->kept);
}

/* Clears the frame's marks as each image check finishes. The color check clears the blend marks first.
   The depth check counts the pixels with each remaining mark before clearing the map.
   A common mark tells us little about why one pixel differs. */
static void port_vk_close_calls_done(struct port_vulkan_image const *image)
{
	DWORD row, column;
	int m;
	if (!port_close_map)
		return;
	for (row = 0; row < image->height && row < PORT_CLOSE_SIDE; row++)
		for (column = 0; column < image->width && column < PORT_CLOSE_SIDE; column++)
		{
			unsigned char *calls = &port_close_map[(size_t)row * PORT_CLOSE_SIDE + column];
			if (!image->depth)
				*calls &= (unsigned char)~PORT_CLOSE_BLEND;
			for (m = 0; image->depth && *calls && m < PORT_VK_BY_NOTHING; m++)
				port_vk_pixel_count[PORT_VKP_MARK_ALPHA + m] += (*calls & port_vk_depth_marks[m]) != 0;
		}
	if (image->depth)
		memset(port_close_map, 0, (size_t)PORT_CLOSE_SIDE * PORT_CLOSE_SIDE);
}

/* the check at a presented frame: the image, read back, against the
   memory, byte for byte */
static void port_vk_check_frame(struct port_vulkan_image *image)
{
	struct port_vk_compared found;
	unsigned char *words = NULL;
	if (!port_vk_to_staging(image, PORT_DRAIN_PRESENT))
		return;
	if (image->depth)
	{
		/* the depth buffer's two parts as the device's words */
		words = malloc((size_t)image->width * 4 * image->height);
		if (!words)
			return;
		port_vk_depth_from_staging(image, words, (size_t)image->width * 4);
		port_target_counts.depth_checked++;
		port_vk_check_pixels(image, words, (size_t)image->width * 4, &found);
	}
	else
	{
		port_target_counts.frames_checked++;
		port_vk_check_pixels(image, image->staging_bytes, image->pitch, &found);
	}
	port_vk_compared_tell(image, &found);
	free(words);
	port_vk_close_calls_done(image);
	/* a line now and then, for a run that is stopped from outside */
	if (!image->depth && (port_target_counts.frames_checked == 1 || port_target_counts.frames_checked % 600 == 0))
		fprintf(stderr, "graphics: check: %lu frames compared with the device's memory byte for byte, %lu different, "
			"%lu one step apart in a few blended pixels, %lu one step apart at most in more\n",
			port_target_counts.frames_checked, port_target_counts.frames_different, port_target_counts.frames_one_step_off,
			port_vk_pixel_count[PORT_VKP_FRAMES_ONE_STEP]);
}
