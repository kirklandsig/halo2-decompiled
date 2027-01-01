/* port/window/window_draw.c: where a frame's picture lies in the window, and the
   frame drawn there by the processor. The backends ask here for the picture's place,
   and draw through port_window_draw where the system or the graphics card does not
   (window_backend.h).

   Start with port_window_fit for the picture's place and port_window_draw for one
   frame. port_window_draw has two ways: port_window_draw_smooth blends the frame's
   pixels, and the loop in port_window_draw itself takes the nearest pixel.

   The picture is the largest of the frame's shape that the window's inside holds, or
   of a shape a third wider with HALO2_PORT_WIDESCREEN=1, with which the game draws for
   a wide screen (port/runtime/console.c). It is centered, with black bars round it.
   HALO2_PORT_WINDOW_FIT=whole uses the largest whole multiple of the frame height
   that fits at the chosen shape. The width rounds to the nearest pixel. If no
   whole multiple fits, the picture uses the largest size that fits.
   HALO2_PORT_WINDOW_FIT=stretch gives the picture the whole inside, whatever its
   shape, with no bars.
   HALO2_PORT_WINDOW_FILTER chooses how to scale the pixels. With nearest, the
   default on a PC, each picture pixel is the frame pixel nearest to it. Linear
   filtering blends pixels even at a whole enlargement. Sharp filtering, the
   default on Android, repeats each pixel by the largest whole factor that fits
   and then blends the result to the picture's size. It repeats pixels
   without blending when both dimensions are whole multiples of the frame's
   dimensions (docs/picture.md, "Sharp or smooth pixels"). */

#include <stdlib.h>
#include <string.h>

#include "window_parts.h"

/* the settings: the wide shape, whole multiples where they fit, the picture stretched over
   the window, and the filter (PORT_WINDOW_NEAREST, _LINEAR or _SHARP) */
static struct
{
	int wide, whole, stretched, filter;
} port_window_view;

/* The filter where the player names none: a phone's display is hardly ever a whole multiple of the frame. */
#ifdef __ANDROID__
static const char *port_window_default_filter(void) { return "sharp"; }
#else
static const char *port_window_default_filter(void) { return "nearest"; }
#endif

void port_window_draw_ask(void)
{
	const char *value = port_window_setting("HALO2_PORT_WINDOW_FIT");
	port_window_view.whole = value && strcmp(value, "whole") == 0;
	port_window_view.stretched = value && strcmp(value, "stretch") == 0;
	if (value && !port_window_view.whole && !port_window_view.stretched && strcmp(value, "any") != 0)
		port_window_note("HALO2_PORT_WINDOW_FIT is not any, whole or stretch; the picture is as large as the window holds");
	port_window_view.wide = port_window_setting_is_on("HALO2_PORT_WIDESCREEN", "the normal picture");
	value = port_window_setting("HALO2_PORT_WINDOW_FILTER");
	if (!value)
		value = port_window_default_filter();
	port_window_view.filter = PORT_WINDOW_NEAREST;
	if (strcmp(value, "linear") == 0)
		port_window_view.filter = PORT_WINDOW_LINEAR;
	else if (strcmp(value, "sharp") == 0)
		port_window_view.filter = PORT_WINDOW_SHARP;
	else if (strcmp(value, "nearest") != 0)
		port_window_note("HALO2_PORT_WINDOW_FILTER is not nearest, linear or sharp; the nearest pixel");
}

/* ---- the picture's place ---- */

/* the shape the frame is shown at: its own (square pixels), or a third
   wider, as a wide television stretches it, 16:9 for the game's 640 x 480 */
static void port_window_shape(unsigned frame_width, unsigned frame_height, unsigned *ratio_x, unsigned *ratio_y)
{
	*ratio_x = port_window_view.wide ? 4 * frame_width : frame_width;
	*ratio_y = port_window_view.wide ? 3 * frame_height : frame_height;
}

/* Scale one dimension by the given ratio and round to the nearest pixel. */
static inline __attribute__((always_inline)) unsigned port_window_scaled_length(unsigned length,
	unsigned numerator, unsigned denominator)
{
	return (unsigned)(((unsigned long long)length * numerator + denominator / 2) / denominator);
}

void port_window_fit(unsigned frame_width, unsigned frame_height, unsigned area_width, unsigned area_height,
	struct port_window_picture *picture)
{
	unsigned ratio_x, ratio_y, width = 0, height = 0;
	picture->area_width = area_width;
	picture->area_height = area_height;
	picture->x = picture->y = picture->width = picture->height = 0;
	if (!frame_width || !frame_height || !area_width || !area_height)
		return;
	if (port_window_view.stretched)
	{
		picture->width = area_width;
		picture->height = area_height;
		return;
	}
	port_window_shape(frame_width, frame_height, &ratio_x, &ratio_y);
	if (port_window_view.whole)
	{
		/* the frame's height times the largest whole factor whose picture
		   fits. When even the unscaled picture does not fit, any size */
		unsigned factor = area_height / frame_height;
		while (factor >= 1 && port_window_scaled_length(frame_height * factor, ratio_x, ratio_y) > area_width)
			factor--;
		if (factor >= 1)
		{
			height = frame_height * factor;
			width = port_window_scaled_length(height, ratio_x, ratio_y);
		}
	}
	if (!height)
	{
		if ((unsigned long long)area_width * ratio_y <= (unsigned long long)area_height * ratio_x)
		{
			/* the area is no wider than the shape: any bars above and below */
			width = area_width;
			height = port_window_scaled_length(area_width, ratio_y, ratio_x);
		}
		else
		{
			/* wider: bars at the sides */
			height = area_height;
			width = port_window_scaled_length(area_height, ratio_x, ratio_y);
		}
	}
	if (width < 1)
		width = 1;
	if (height < 1)
		height = 1;
	if (width > area_width)
		width = area_width;
	if (height > area_height)
		height = area_height;
	picture->x = (area_width - width) / 2;
	picture->y = (area_height - height) / 2;
	picture->width = width;
	picture->height = height;
}

void port_window_natural_size(unsigned frame_width, unsigned frame_height, unsigned scale, unsigned *width,
	unsigned *height)
{
	unsigned ratio_x, ratio_y;
	port_window_shape(frame_width, frame_height, &ratio_x, &ratio_y);
	*height = frame_height * scale;
	*width = port_window_scaled_length(*height, ratio_x, ratio_y);
}

/* ---- the filter ---- */

const char *port_window_filter_name(void)
{
	return port_window_view.filter == PORT_WINDOW_SHARP ? "sharp" :
		port_window_view.filter == PORT_WINDOW_LINEAR ? "linear" : "nearest";
}

int port_window_smoothing(unsigned frame_width, unsigned frame_height, unsigned picture_width,
	unsigned picture_height, unsigned *factor_x, unsigned *factor_y)
{
	unsigned whole_x, whole_y;
	*factor_x = *factor_y = 1;
	if (!frame_width || !frame_height || !picture_width || !picture_height || port_window_view.filter == PORT_WINDOW_NEAREST)
		return PORT_WINDOW_NEAREST;
	if (port_window_view.filter == PORT_WINDOW_LINEAR)
		return picture_width == frame_width && picture_height == frame_height ? PORT_WINDOW_NEAREST :
			PORT_WINDOW_LINEAR;
	/* sharp: the largest whole factor each way that the picture holds (1
	   where the picture is smaller than the frame) */
	whole_x = picture_width / frame_width;
	whole_y = picture_height / frame_height;
	if (!whole_x)
		whole_x = 1;
	if (!whole_y)
		whole_y = 1;
	if (whole_x * frame_width == picture_width && whole_y * frame_height == picture_height)
		return PORT_WINDOW_NEAREST;
	if (whole_x == 1 && whole_y == 1)
		return PORT_WINDOW_LINEAR;
	*factor_x = whole_x;
	*factor_y = whole_y;
	return PORT_WINDOW_SHARP;
}

/* ---- a pixel of the window ---- */

/* the fourth byte; a word with nothing else in it is a black pixel */
#define PORT_WINDOW_OPAQUE 0xff000000u
/* a frame pixel as the window's: blue, green and red as they are, the fourth
   byte opaque. It is read as one word whose lowest byte comes first in memory,
   as on every system the port runs on, so the compiler can do several at a
   time */
static inline unsigned port_window_pixel(const unsigned char *p)
{
	unsigned word;
	memcpy(&word, p, 4);
	return word | PORT_WINDOW_OPAQUE;
}

/* COUNT black pixels, for the bars */
static void port_window_black(unsigned *to, unsigned count)
{
	unsigned x;
	for (x = 0; x < count; x++)
		to[x] = PORT_WINDOW_OPAQUE;
}

/* ---- blended drawing ---- */

/* one picture pixel along an axis: the two frame pixels it is blended
   from (their numbers along the axis) and the second one's weight in
   256ths (0: the first alone) */
struct port_window_tap
{
	unsigned first, second, weight;
};

/* Finds the two frame pixels to blend and their weights for each of COUNT picture pixels along one axis.

   The sharp filter repeats each of SIZE frame pixels FACTOR times. For linear filtering FACTOR is 1.
   Picture pixel i has its center at (i + 1/2) * SIZE * FACTOR / COUNT in the magnified frame.
   There pixel j comes from frame pixel j / FACTOR and has its center at j + 1/2.
   The distance between the picture center and the first of the two neighboring centers gives the
   second pixel's weight in 256ths. Beyond the outermost centers only the edge pixel contributes.

   The sums need 64 bits when the picture and the magnified frame each span 16,384 pixels. */
static void port_window_taps(unsigned size, unsigned factor, unsigned count, struct port_window_tap *taps)
{
	unsigned long long magnified = (unsigned long long)size * factor;
	unsigned i;
	for (i = 0; i < count; i++)
	{
		long long at = (long long)(((2ull * i + 1) * magnified * 256 + count) / (2ull * count)) - 128;
		unsigned long long first = at < 0 ? 0 : (unsigned long long)at >> 8;
		unsigned weight = at < 0 ? 0 : (unsigned)(at & 255);
		unsigned long long second = first + 1;
		if (first >= magnified - 1)
		{
			first = second = magnified - 1;
			weight = 0;
		}
		taps[i].first = (unsigned)(first / factor);
		taps[i].second = (unsigned)(second / factor);
		taps[i].weight = taps[i].first == taps[i].second ? 0 : weight;
	}
}

/* Keep the taps for one axis until the frame size, repetition factor or picture size changes. */
struct port_window_tap_table
{
	struct port_window_tap *taps;
	unsigned room;
	unsigned size, factor, count;
};

static struct
{
	struct port_window_tap_table columns, rows;
	/* two of the frame's rows, blended across to the picture's width, and which rows they are
	   (within one drawing). Each has two words a picture pixel: blue and red in the low and
	   the high half of the first, green in the second, all at 256 times their value (0 to
	   65280). So blue and red are blended in one go, as neither half can reach the other */
	unsigned *lines[2];
	unsigned line_room, line_row[2];
} port_window_smooth;

/* an axis's taps, made again when a size or the factor differs from the cached one.
   NULL when there is no memory for them */
static const struct port_window_tap *port_window_smooth_taps(struct port_window_tap_table *table,
	unsigned size, unsigned factor, unsigned count)
{
	if (table->taps && table->size == size && table->factor == factor && table->count == count)
		return table->taps;
	if (count > table->room)
	{
		struct port_window_tap *more = realloc(table->taps, count * sizeof(*more));
		if (!more)
			return NULL;
		table->taps = more;
		table->room = count;
	}
	port_window_taps(size, factor, count, table->taps);
	table->size = size;
	table->factor = factor;
	table->count = count;
	return table->taps;
}

/* Returns the frame's row ROW, blended to the picture's width ACROSS. If one of the two lines
   already holds that row, it is returned as it is. Otherwise one of them is filled now, but
   never the line with the row KEEP, which the drawing still needs. The taps of the columns
   must be made before this call. */
static const unsigned *port_window_smooth_line(const unsigned char *pixels, unsigned pitch, unsigned row,
	unsigned keep, unsigned across)
{
	const struct port_window_tap *columns = port_window_smooth.columns.taps;
	const unsigned char *from = pixels + (size_t)row * pitch;
	unsigned *line;
	unsigned slot, x;
	if (port_window_smooth.line_row[0] == row)
		return port_window_smooth.lines[0];
	if (port_window_smooth.line_row[1] == row)
		return port_window_smooth.lines[1];
	slot = port_window_smooth.line_row[0] == keep ? 1 : 0;
	line = port_window_smooth.lines[slot];
	for (x = 0; x < across; x++)
	{
		const unsigned char *a = from + 4 * columns[x].first;
		const unsigned weight = columns[x].weight;
		const unsigned first_br = (unsigned)a[0] | (unsigned)a[2] << 16;
		if (!weight)
		{
			line[2 * x] = first_br << 8;
			line[2 * x + 1] = (unsigned)a[1] << 8;
		}
		else
		{
			const unsigned char *b = from + 4 * columns[x].second;
			const unsigned second_br = (unsigned)b[0] | (unsigned)b[2] << 16;
			line[2 * x] = first_br * (256 - weight) + second_br * weight;
			line[2 * x + 1] = (unsigned)a[1] * (256 - weight) + (unsigned)b[1] * weight;
		}
	}
	port_window_smooth.line_row[slot] = row;
	return line;
}

/* room for the two lines of a picture so wide; 0 when it cannot be had */
static int port_window_smooth_room(unsigned across)
{
	int i;
	if (across <= port_window_smooth.line_room)
		return 1;
	for (i = 0; i < 2; i++)
	{
		unsigned *line = realloc(port_window_smooth.lines[i], (size_t)across * 2 * sizeof(unsigned));
		if (!line)
			return 0;
		port_window_smooth.lines[i] = line;
	}
	port_window_smooth.line_room = across;
	return 1;
}

/* Blends two lines into one picture row and rounds each color to a byte.
   WEIGHT is the lower line's share in 256ths. Zero selects the upper line alone.

   The horizontal blend leaves eight fractional bits per color. Add 128 to
   round each color, using 0x00800080 to round blue and red together.
   A second blend adds eight more fractional bits, so add 32768 before
   shifting right by 16. */
static void port_window_smooth_row(unsigned *to, const unsigned *upper, const unsigned *lower, unsigned weight,
	unsigned across)
{
	const unsigned other = 256 - weight;
	unsigned x;
	if (!weight)
		for (x = 0; x < across; x++)
		{
			const unsigned br = upper[2 * x] + 0x00800080u;
			to[x] = (br >> 8 & 0xffu) | (br >> 8 & 0xff0000u) | ((upper[2 * x + 1] + 128) & 0xff00u) | PORT_WINDOW_OPAQUE;
		}
	else
		for (x = 0; x < across; x++)
		{
			const unsigned up = upper[2 * x], down = lower[2 * x];
			const unsigned blue = ((up & 0xffffu) * other + (down & 0xffffu) * weight + 32768) >> 16;
			const unsigned red = ((up >> 16) * other + (down >> 16) * weight + 32768) >> 16;
			const unsigned green = (upper[2 * x + 1] * other + lower[2 * x + 1] * weight + 32768) >> 16;
			to[x] = blue | green << 8 | red << 16 | PORT_WINDOW_OPAQUE;
		}
}

/* the picture blended into the area (port_window_smoothing's linear or sharp, with its
   factors), the bars black: each picture row from the two frame rows its tap names. 0 when
   there is no memory for the tables. The caller then tries the nearest pixel.
   If it needs a column table and cannot allocate it, it draws black. */
static int port_window_draw_smooth(unsigned char *area, size_t area_pitch, const unsigned char *pixels,
	unsigned width, unsigned height, unsigned pitch, const struct port_window_picture *picture, unsigned factor_x,
	unsigned factor_y)
{
	const unsigned area_width = picture->area_width, area_height = picture->area_height;
	const unsigned left = picture->x, top = picture->y, across = picture->width, down = picture->height;
	const struct port_window_tap *columns, *rows;
	unsigned y;
	columns = port_window_smooth_taps(&port_window_smooth.columns, width, factor_x, across);
	rows = port_window_smooth_taps(&port_window_smooth.rows, height, factor_y, down);
	if (!columns || !rows || !port_window_smooth_room(across))
		return 0;
	/* a new frame: no line holds a row of it yet */
	port_window_smooth.line_row[0] = port_window_smooth.line_row[1] = ~0u;
	for (y = 0; y < area_height; y++)
	{
		unsigned *row = (unsigned *)(area + y * area_pitch);
		const struct port_window_tap *tap;
		const unsigned *upper, *lower;
		if (y < top || y >= top + down)
		{
			port_window_black(row, area_width);
			continue;
		}
		tap = &rows[y - top];
		upper = port_window_smooth_line(pixels, pitch, tap->first, tap->second, across);
		lower = tap->weight ? port_window_smooth_line(pixels, pitch, tap->second, tap->first, across) : NULL;
		port_window_black(row, left);
		port_window_smooth_row(row + left, upper, lower, tap->weight, across);
		port_window_black(row + left + across, area_width - left - across);
	}
	return 1;
}

/* ---- drawing by the nearest pixel ---- */

/* Returns the byte offset in a frame row for each picture column. Reuses the
   offsets while both widths stay the same. Returns NULL if allocation fails.
   For a frame up to 8,192 pixels wide and a picture up to 16,384 pixels wide,
   the calculations fit in 32 bits. This function does not limit the picture
   width. */
static const unsigned *port_window_columns(unsigned frame_width, unsigned picture_width)
{
	static unsigned *columns;
	static unsigned room, made_frame, made_picture;
	unsigned i;
	if (columns && made_frame == frame_width && made_picture == picture_width)
		return columns;
	if (picture_width > room)
	{
		unsigned *more = realloc(columns, picture_width * sizeof(unsigned));
		if (!more)
			return NULL;
		columns = more;
		room = picture_width;
	}
	for (i = 0; i < picture_width; i++)
		columns[i] = 4 * (((2 * i + 1) * frame_width) / (2 * picture_width));
	made_frame = frame_width;
	made_picture = picture_width;
	return columns;
}

/* a row of the frame with each pixel FACTOR times. 1 to 4 are written out (4: a
   whole scale for 640 x 480 on a 4K display), in about two thirds of the
   general loop's time */
static void port_window_repeat(unsigned *to, const unsigned char *from, unsigned width, unsigned factor)
{
	unsigned x, k;
	if (factor == 1)
		for (x = 0; x < width; x++)
			to[x] = port_window_pixel(from + 4 * x);
	else if (factor == 2)
		for (x = 0; x < width; x++)
			to[2 * x] = to[2 * x + 1] = port_window_pixel(from + 4 * x);
	else if (factor == 3)
		for (x = 0; x < width; x++)
			to[3 * x] = to[3 * x + 1] = to[3 * x + 2] = port_window_pixel(from + 4 * x);
	else if (factor == 4)
		for (x = 0; x < width; x++)
			to[4 * x] = to[4 * x + 1] = to[4 * x + 2] = to[4 * x + 3] = port_window_pixel(from + 4 * x);
	else
		for (x = 0; x < width; x++)
		{
			const unsigned pixel = port_window_pixel(from + 4 * x);
			for (k = 0; k < factor; k++)
				*to++ = pixel;
		}
}

void port_window_draw(unsigned char *area, size_t area_pitch, const unsigned char *pixels, unsigned width,
	unsigned height, unsigned pitch, const struct port_window_picture *picture)
{
	/* the picture's numbers in locals: the compiler could otherwise take the stores below to
	   change them */
	const unsigned area_width = picture->area_width, area_height = picture->area_height;
	const unsigned left = picture->x, top = picture->y, across = picture->width, down = picture->height;
	/* a whole factor across, as at the window's first size with the normal shape:
	   each frame pixel is repeated. Otherwise the table of columns names them */
	const unsigned factor = width && across % width == 0 ? across / width : 0;
	const unsigned *columns;
	unsigned y, x, last = 0, factor_x, factor_y;
	int have_previous_row = 0;
	if (port_window_smoothing(width, height, across, down, &factor_x, &factor_y) != PORT_WINDOW_NEAREST &&
		port_window_draw_smooth(area, area_pitch, pixels, width, height, pitch, picture, factor_x, factor_y))
		return;
	columns = factor ? NULL : port_window_columns(width, across);
	for (y = 0; y < area_height; y++)
	{
		unsigned *row = (unsigned *)(area + y * area_pitch);
		const unsigned char *from;
		unsigned source;
		if (y < top || y >= top + down || (!factor && !columns))
		{
			port_window_black(row, area_width);
			continue;
		}
		/* the frame's row nearest this row's center. The same as the last one: that is copied */
		source = ((2 * (y - top) + 1) * height) / (2 * down);
		if (have_previous_row && source == last)
		{
			memcpy(row, area + (y - 1) * area_pitch, (size_t)area_width * 4);
			continue;
		}
		have_previous_row = 1;
		last = source;
		from = pixels + (size_t)source * pitch;
		port_window_black(row, left);
		if (factor)
			port_window_repeat(row + left, from, width, factor);
		else
			for (x = 0; x < across; x++)
				row[left + x] = port_window_pixel(from + columns[x]);
		port_window_black(row + left + across, area_width - left - across);
	}
}
