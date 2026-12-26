/* Reads a film's file for movie.c, its only user. A header, a list of where each
   frame begins, then the frames: for each sound track a length and a packet,
   then the picture. All numbers have their low byte first. Each is held against
   the file's own length, so a damaged file is refused and one whose end is
   missing plays as far as it is whole. */
#ifndef PORT_LIBRARY_FILM_FILE_H
#define PORT_LIBRARY_FILM_FILE_H

/* The width and the height are the decoder's own limits. A frame's bytes are
   more than the largest picture takes unpacked: the player makes room for the
   largest frame twice, and that sum has to stay far below 4 GB. */
enum {
	film_header_bytes = 44,
	film_most_frames = 1000000,
	film_most_width = 7680,
	film_most_height = 4800,
	film_most_rate = 1000, /* pictures a second */
	film_most_tracks = 256,
	film_most_frame_bytes = 64 * 1024 * 1024
};

/* A sound track's flags: two channels, and which of the two sound decoders it needs. */
enum { film_track_stereo = 0x2000, film_track_cosine = 0x1000 };

struct film_file {
	FILE *pictures, *sounds;          /* the file, open once for each of the player's two threads */
	uint32_t size;                    /* the file's own length */
	uint32_t tag;                     /* the four bytes it begins with */
	uint32_t frames;                  /* as many as the header says */
	uint32_t complete_frames;         /* as many as the file has whole */
	uint32_t width, height;
	uint32_t rate, rate_divisor;      /* rate pictures in rate_divisor seconds */
	uint32_t picture_flags;           /* for the picture's decoder */
	uint32_t tracks;                  /* the sound tracks */
	uint32_t index_at;                /* where the list of frames begins */
	uint32_t track_rate, track_flags; /* the first track's */
	uint32_t largest;                 /* the largest whole frame's bytes */
	const uint32_t *index;            /* where each frame begins and, last, where the last one ends */
};

/* Opens a file by the console's name for it, as the game's own fopen does (compat/). */
FILE *port_fopen(const char *name, const char *mode);

static uint32_t film_word(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int film_read(FILE *file, uint32_t offset, void *out, size_t count)
{
	return fseek(file, (long)offset, SEEK_SET) == 0 && fread(out, 1, count, file) == count;
}

static void film_file_close(struct film_file *file)
{
	if (file->pictures)
		fclose(file->pictures);
	if (file->sounds)
		fclose(file->sounds);
	file->pictures = file->sounds = NULL;
}

/* The list's length in the file, and the room it takes in memory. */
static size_t film_file_index_bytes(const struct film_file *file)
{
	return ((size_t)file->frames + 1) * 4;
}

/* Behind the header, revision k has one word more. Then come three tables of a
   word for each sound track: its decoded size, its rate and flags, its number.
   Only the first track's rate and flags are read. WHY says what is wrong. */
static int film_read_header(struct film_file *file, const char **why)
{
	uint8_t header[film_header_bytes], track[4];
	uint32_t revision, extra;
	long size;
	*why = "the file is not a film of a kind the port plays";
	if (fseek(file->pictures, 0, SEEK_END) != 0 || (size = ftell(file->pictures)) < film_header_bytes ||
		!film_read(file->pictures, 0, header, film_header_bytes))
		return 0;
	file->size = (uint32_t)size;
	file->tag = film_word(header);
	revision = file->tag >> 24;
	if (header[0] != 'B' || header[1] != 'I' || header[2] != 'K' || !revision || !strchr("bfghik", (int)revision))
		return 0;
	*why = "the file is damaged: its header does not fit it";
	file->frames = film_word(header + 8);
	file->width = film_word(header + 20);
	file->height = film_word(header + 24);
	file->rate = film_word(header + 28);
	file->rate_divisor = film_word(header + 32);
	file->picture_flags = film_word(header + 36);
	file->tracks = film_word(header + 40);
	extra = revision == 'k' ? 4 : 0;
	if (!file->frames || file->frames > film_most_frames || !file->width || file->width > film_most_width ||
		!file->height || file->height > film_most_height || !file->rate || !file->rate_divisor ||
		file->rate / file->rate_divisor > film_most_rate || file->rate_divisor / file->rate > 1 ||
		file->tracks > film_most_tracks)
		return 0;
	file->index_at = film_header_bytes + extra + file->tracks * 12;
	if ((uint64_t)file->index_at + film_file_index_bytes(file) > file->size)
		return 0;
	if (file->tracks) {
		if (!film_read(file->pictures, film_header_bytes + extra + file->tracks * 4, track, 4))
			return 0;
		file->track_rate = (uint32_t)track[0] | ((uint32_t)track[1] << 8);
		file->track_flags = (uint32_t)track[2] | ((uint32_t)track[3] << 8);
		if (!file->track_rate)
			return 0;
	}
	return 1;
}

static int film_file_open(struct film_file *file, const char *name, const char **why)
{
	memset(file, 0, sizeof(*file));
	errno = 0;
	file->pictures = port_fopen(name, "rb");
	if (!file->pictures) {
		*why = errno == ENOENT || errno == ENOTDIR ? "the file is not there" : "the file cannot be opened";
		return 0;
	}
	*why = "the file cannot be opened";
	file->sounds = port_fopen(name, "rb");
	if (file->sounds && film_read_header(file, why))
		return 1;
	film_file_close(file);
	return 0;
}

/* Reads the list of frames into BUFFER (film_file_index_bytes long), which the
   film keeps. The lowest bit of a place is a mark of the format's, not a part of it. */
static int film_file_read_index(struct film_file *file, uint32_t *buffer, const char **why)
{
	uint32_t count = file->frames + 1, i;
	uint32_t index_end = file->index_at + film_file_index_bytes(file);
	*why = "the file is damaged: its list of pictures cannot be read";
	if (!film_read(file->pictures, file->index_at, buffer, film_file_index_bytes(file)))
		return 0;
	file->complete_frames = file->largest = 0;
	for (i = 0; i < count; ++i) {
		uint32_t offset = film_word((const uint8_t *)&buffer[i]) & ~1u;
		*why = "the file is damaged: its list of pictures is out of order";
		if (i ? offset <= buffer[i - 1] : offset < index_end)
			return 0;
		buffer[i] = offset;
		if (i && offset <= file->size) {
			uint32_t bytes = offset - buffer[i - 1];
			*why = "the file is damaged: a picture in its list is larger than any can be";
			if (bytes > film_most_frame_bytes)
				return 0;
			file->complete_frames = i;
			if (bytes > file->largest)
				file->largest = bytes;
		}
	}
	*why = "the file is cut off before its first picture";
	if (!file->complete_frames)
		return 0;
	file->index = buffer;
	return 1;
}

/* A frame's picture, inside the buffer that the frame was read into. */
struct film_parts {
	const uint8_t *picture;
	uint32_t picture_bytes;
};

/* Reads a whole frame and finds its picture behind the sound packets. 0 when the
   file does not have the frame whole or its lengths do not fit it. */
static int film_file_frame(const struct film_file *file, uint32_t frame, uint8_t *buffer, struct film_parts *parts)
{
	uint32_t bytes, at = 0, track;
	if (frame >= file->complete_frames)
		return 0;
	bytes = file->index[frame + 1] - file->index[frame];
	if (!film_read(file->pictures, file->index[frame], buffer, bytes))
		return 0;
	for (track = 0; track < file->tracks; ++track) {
		uint32_t size;
		if (bytes - at < 4)
			return 0;
		size = film_word(buffer + at);
		at += 4;
		if (size > bytes - at)
			return 0;
		at += size;
	}
	parts->picture = buffer + at;
	parts->picture_bytes = bytes - at;
	return 1;
}

/* Reads the frame's packet of the first sound track, as film_file_frame does the
   picture. A packet too short for the word with its decoded size is no sound:
   BYTES is 0 then. */
static int film_file_sound(const struct film_file *file, uint32_t frame, uint8_t *buffer, uint32_t *bytes)
{
	uint8_t word[4];
	uint32_t size, frame_bytes;
	*bytes = 0;
	if (frame >= file->complete_frames || !file->tracks)
		return 0;
	frame_bytes = file->index[frame + 1] - file->index[frame];
	if (frame_bytes < 4 || !film_read(file->sounds, file->index[frame], word, 4))
		return 0;
	size = film_word(word);
	if (size > frame_bytes - 4)
		return 0;
	if (size < 4)
		return 1;
	if (!film_read(file->sounds, file->index[frame] + 4, buffer, size))
		return 0;
	*bytes = size;
	return 1;
}

#endif
