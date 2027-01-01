/* Test the Windows and Linux picture filters against the same independent
   rule, for linear and sharp. The nearest filter has checks of its own.
   Fill the input with make_noise_frame, set the first four fields of a
   filter_frame and call prepare_filter_frame once per picture. Then compare
   each displayed channel with filtered_byte. Include window_backend.h before
   this, for the filters' names. */

/* Mix the position and seed down to one byte, also used for row padding
   in the identical-frame test. */
static unsigned char noise_byte(unsigned h)
{
	h ^= h >> 13;
	h *= 0x5bd1e995u;
	h ^= h >> 15;
	return (unsigned char)h;
}

/* Hash each pixel's position and channel so a misplaced sample gives
   a conspicuously different color, even one pixel away. */
static void make_noise_frame(unsigned char *frame, unsigned width, unsigned height, unsigned pitch, unsigned seed)
{
	unsigned x, y, c;
	for (y = 0; y < height; y++)
		for (x = 0; x < width; x++)
		{
			unsigned char *p = frame + y * pitch + x * 4;
			for (c = 0; c < 3; c++)
			{
				unsigned h = (x * 73856093u) ^ (y * 19349663u) ^ ((c + 1) * 83492791u) ^ (seed * 2654435761u);
				p[c] = noise_byte(h);
			}
			p[3] = 0x5a;
		}
}

struct filter_frame
{
	const unsigned char *pixels;
	unsigned width, height, pitch;
	unsigned across, down; /* displayed picture */
	int rounded; /* sample places are rounded to 1/256 pixel (filter_place) */
	unsigned factor_x, factor_y;
};

/* Prepare the expected blend once per picture. Sharp repeats each pixel
   by the largest whole factor that fits each axis, at least once. */
static void prepare_filter_frame(struct filter_frame *frame, unsigned across, unsigned down, int filter, int rounded)
{
	frame->across = across;
	frame->down = down;
	frame->rounded = rounded;
	frame->factor_x = filter == PORT_WINDOW_SHARP && across >= frame->width ? across / frame->width : 1;
	frame->factor_y = filter == PORT_WINDOW_SHARP && down >= frame->height ? down / frame->height : 1;
}

/* Read channel c of the magnified frame at column i and row j, clamping to
   the nearest edge. The magnified frame is the frame with each pixel repeated
   factor_x times across and factor_y times down. */
static inline __attribute__((always_inline)) double magnified_byte(const struct filter_frame *frame, int i, int j, int c)
{
	int last_i = (int)(frame->width * frame->factor_x) - 1;
	int last_j = (int)(frame->height * frame->factor_y) - 1;
	i = i < 0 ? 0 : i > last_i ? last_i : i;
	j = j < 0 ? 0 : j > last_j ? last_j : j;
	return frame->pixels[(unsigned)j / frame->factor_y * frame->pitch + (unsigned)i / frame->factor_x * 4 + (unsigned)c];
}

/* Gives the place in the magnified frame of the center of picture pixel at,
   along one axis. magnified and count are the sizes of the magnified frame and
   of the picture along that axis. A half is taken off, so whole numbers are the
   centers of magnified pixels.
   With rounded set, the place is rounded to a 256th of a magnified pixel,
   halves up, as in the window's own drawing. For the library renderer the test
   uses unrounded coordinates (window_test_picture.h). */
static inline __attribute__((always_inline)) double filter_place(unsigned at, unsigned magnified, unsigned count, int rounded)
{
	double place = (at + 0.5) * magnified / count;
	if (rounded)
		place = (double)(unsigned long long)(place * 256 + 0.5) / 256;
	return place - 0.5;
}

/* Blend the four pixels around the mapped center to get channel c at (x, y). */
static inline __attribute__((always_inline)) double filtered_byte(const struct filter_frame *frame, unsigned x, unsigned y, int c)
{
	double u = filter_place(x, frame->width * frame->factor_x, frame->across, frame->rounded);
	double v = filter_place(y, frame->height * frame->factor_y, frame->down, frame->rounded);
	double fu, fv, top, bottom;
	int i, j;
	/* Shift before truncating to round down even when u or v is
	   between -0.5 and 0 at the top or left edge. */
	i = (int)(u + 1.0) - 1;
	j = (int)(v + 1.0) - 1;
	fu = u - i;
	fv = v - j;
	top = (1 - fu) * magnified_byte(frame, i, j, c) +
		fu * magnified_byte(frame, i + 1, j, c);
	bottom = (1 - fu) * magnified_byte(frame, i, j + 1, c) +
		fu * magnified_byte(frame, i + 1, j + 1, c);
	return (1 - fv) * top + fv * bottom;
}
