/* port/graphics/vulkan/check.h: both paths compared at a presented frame (HALO2_PORT_GRAPHICS_CHECK). The software path
   has drawn everything into the memory too, so the image and the memory must be the same. A difference of one step is
   counted and told apart from a larger one: where the card blends by its own unit, a blended byte may be rounded the
   other way (README.md, "The Vulkan backend"). */

/* a pixel that differs: the image's word and the memory's */
struct port_vk_difference
{
	DWORD column, row, drawn, kept;
};

/* why a depth is more than a step off, by what the software path noted of the pixel (port_vk_close_calls); in the order
   of the notes' counts from PORT_VKP_FAR_ALPHA on (pixel_counts.h) */
enum
{
	PORT_VK_BY_ALPHA,        /* the alpha test was within a step of its reference */
	PORT_VK_BY_NEAR_PLANE, PORT_VK_BY_FAR_PLANE,
	PORT_VK_BY_DEPTH,        /* a depth test between depths a step apart */
	PORT_VK_BY_ALPHA_FOUR,   /* the alpha test was within four steps */
	PORT_VK_BY_NOTHING,
	PORT_VK_BY_KINDS
};

/* what the comparison of an image with the memory found */
struct port_vk_compared
{
	unsigned long pixels;                /* those that differ */
	struct port_vk_difference first, most;   /* the first of them, and the one that is most apart */
	int steps;                           /* how far apart that one is, in a byte or in depth */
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

/* what the software path noted of a pixel in this frame: the tests it decided on values next to the other side, and
   whether it blended (PORT_CLOSE_, graphics_raster.h) */
static unsigned port_vk_close_calls(DWORD column, DWORD row)
{
	return port_close_map && row < PORT_CLOSE_SIDE && column < PORT_CLOSE_SIDE ?
		port_close_map[(size_t)row * PORT_CLOSE_SIDE + column] : 0;
}

/* a pixel of the colour image that differs, counted by how far */
static void port_vk_colour_differs(struct port_vk_compared *found, struct port_vk_difference const *pixel)
{
	int const apart = port_vk_bytes_apart(pixel->drawn, pixel->kept);
	found->far |= apart > 1;
	if (apart > found->steps)
	{
		found->steps = apart;
		found->most = *pixel;
	}
	port_vk_pixel_count[apart <= 1 ? PORT_VKP_NEAR : apart <= 4 ? PORT_VKP_SMALL : PORT_VKP_FAR]++;
	if (apart <= 4 && (port_vk_close_calls(pixel->column, pixel->row) & PORT_CLOSE_BLEND))
		port_vk_pixel_count[apart <= 1 ? PORT_VKP_NEAR_BLENDED : PORT_VKP_SMALL_BLENDED]++;
}

/* a word of the depth buffer that differs (the 24-bit depth above the stencil byte), counted by why */
static void port_vk_depth_differs(struct port_vk_compared *found, struct port_vk_difference const *pixel)
{
	int const apart = abs((int)(pixel->drawn >> 8) - (int)(pixel->kept >> 8));
	int const stencil = (pixel->drawn & 0xff) != (pixel->kept & 0xff);
	if (apart > 1)
	{
		unsigned const calls = port_vk_close_calls(pixel->column, pixel->row);
		int const kind = (calls & PORT_CLOSE_ALPHA) ? PORT_VK_BY_ALPHA :
			(calls & PORT_CLOSE_CLIP) ? PORT_VK_BY_NEAR_PLANE :
			(calls & PORT_CLOSE_FAR) ? PORT_VK_BY_FAR_PLANE :
			(calls & PORT_CLOSE_DEPTH) ? PORT_VK_BY_DEPTH :
			(calls & PORT_CLOSE_ALPHA_FOUR) ? PORT_VK_BY_ALPHA_FOUR : PORT_VK_BY_NOTHING;
		found->depths_far++;
		found->far_by[kind]++;
		port_vk_pixel_count[PORT_VKP_FAR_ALPHA + kind]++;
	}
	found->stencils += (unsigned long)stencil;
	found->far |= apart > 1 || stencil;
	if (apart > found->steps)
	{
		found->steps = apart;
		found->most = *pixel;
	}
}

/* every pixel of an image (rows of LINE bytes) against the memory */
static void port_vk_check_pixels(struct port_vulkan_image const *image, unsigned char const *drawn, size_t line,
	struct port_vk_compared *found)
{
	unsigned char const *memory = port_video_pointer(image->physical);
	struct port_vk_difference pixel;
	memset(found, 0, sizeof(*found));
	for (pixel.row = 0; pixel.row < image->height; pixel.row++)
	{
		DWORD const *ours = (DWORD const *)(drawn + (size_t)pixel.row * line);
		DWORD const *kept = (DWORD const *)(memory + (size_t)pixel.row * image->pitch);
		if (memcmp(ours, kept, (size_t)image->width * 4) == 0)
			continue;
		for (pixel.column = 0; pixel.column < image->width; pixel.column++)
		{
			pixel.drawn = ours[pixel.column];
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

/* a frame's comparison counted by the worst that was found, and the first few of each kind told */
static void port_vk_compared_tell(struct port_vulkan_image const *image, struct port_vk_compared const *found)
{
	unsigned long const frame = port_graphics.swaps + 1, column = found->first.column, row = found->first.row;
	unsigned long *different = image->depth ? &port_target_counts.depth_different :
		&port_target_counts.frames_different;
	if (!found->pixels)
		return;
	/* colours a step apart at most, in a few pixels: about one in ten thousand */
	if (!found->far && !image->depth && found->pixels <= (unsigned long)image->width * image->height / 10000 + 1)
	{
		if (port_target_counts.frames_near++ < 8)
			fprintf(stderr, "graphics: check: frame %lu: %lu pixels of the colour image are one step from the "
				"device's memory in a byte (blended colours), first at %lu, %lu\n", frame, found->pixels, column, row);
		return;
	}
	/* the same in more pixels */
	if (!found->far && !image->depth)
	{
		if (port_vk_pixel_count[PORT_VKP_FRAMES_ONE_STEP]++ < 8)
			fprintf(stderr, "graphics: check: frame %lu: %lu pixels of the colour image are one step from the "
				"device's memory in a byte at most (the pixel stage's filtered and weighed colours), first at "
				"%lu, %lu\n", frame, found->pixels, column, row);
		return;
	}
	/* depths a step apart at most */
	if (!found->far)
	{
		if (port_vk_pixel_count[PORT_VKP_DEPTH_ONE_STEP]++ < 8)
			fprintf(stderr, "graphics: check: frame %lu: %lu depths of the depth and stencil image are one step "
				"from the device's memory at most, the stencils the same (the depth from 1/w), first at %lu, %lu\n",
				frame, found->pixels, column, row);
		return;
	}
	/* more than a step: the first few such frames are told, then one now and then */
	if ((*different)++ >= 8 && *different % 25)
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
	fprintf(stderr, " at %lu, %lu: %08lx against %08lx\n", (unsigned long)found->most.column,
		(unsigned long)found->most.row, (unsigned long)found->most.drawn, (unsigned long)found->most.kept);
}

/* The software path's notes are a frame's, and go once both images are checked: the blend marks after the colour image,
   which is checked first, all others after the depth buffer. How many pixels had each of those is counted, as a mark
   that many pixels have says little of one pixel */
static void port_vk_close_calls_done(struct port_vulkan_image const *image)
{
	/* in the order of the counts from PORT_VKP_MARK_ALPHA on */
	static unsigned char const marks[5] = { PORT_CLOSE_ALPHA, PORT_CLOSE_CLIP, PORT_CLOSE_FAR, PORT_CLOSE_DEPTH,
		PORT_CLOSE_ALPHA_FOUR };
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
			for (m = 0; image->depth && *calls && m < 5; m++)
				port_vk_pixel_count[PORT_VKP_MARK_ALPHA + m] += (*calls & marks[m]) != 0;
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
			port_target_counts.frames_checked, port_target_counts.frames_different, port_target_counts.frames_near,
			port_vk_pixel_count[PORT_VKP_FRAMES_ONE_STEP]);
}
