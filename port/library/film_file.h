/* Reads Bink films for movie.c. The header and track tables precede the
   frame index. Each frame holds a length and packet for each sound track,
   then the picture. Numbers are little-endian.
   Start at film_file_open, which checks the header and that the file has
   room for the whole index. film_file_read_index then checks the index and
   that at least one frame is complete. During playback film_file_frame and
   film_file_sound check packet lengths as they read each frame.
   The film is a file in the folder of the player's copy, or a place in
   the image of the disc (port/runtime/disc_files.h). */
#ifndef PORT_LIBRARY_FILM_FILE_H
#define PORT_LIBRARY_FILM_FILE_H

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "../runtime/disc_files.h"

/* Width and height follow the decoder's limits. The frame size limit applies
   to the whole frame on disk. The player needs two buffers that large,
   with room to spare in a 32-bit address space. */
enum {
	film_header_bytes = 44,
	film_track_entry_bytes = 4,
	film_track_tables = 3,
	film_most_frames = 1000000,
	film_most_width = 7680,
	film_most_height = 4800,
	film_most_rate = 1000, /* pictures a second */
	film_most_whole_seconds_per_picture = 1, /* Integer division accepts periods under two seconds. */
	film_most_tracks = 256,
	film_most_frame_bytes = 64 * 1024 * 1024
};

/* A set stereo bit selects two channels, otherwise one.
   A set cosine bit selects binkaudio_dct, otherwise binkaudio_rdft. */
enum { film_track_stereo = 0x2000, film_track_cosine = 0x1000 };

struct film_file {
	struct port_disc_file pictures, sounds; /* the file, open once for each of the player's two threads */
	uint32_t size;                    /* file length in bytes, capped at UINT32_MAX */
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

/* FILM_OPTIONAL marks a call that the program may lack. film_has(call) is true if the program has it.
   ELF tests can link the player without the device and the optional runtime calls.
   They still need the disc file calls.
   Windows requires all these calls at link time, so film_has is always true there. */
#ifdef __ELF__
#define FILM_OPTIONAL __attribute__((weak))
#define film_has(call) ((call) != NULL)
#else
#define FILM_OPTIONAL
#define film_has(call) 1
#endif

/* The host's path for the console's name of a file (port/runtime/host_paths.h). A program without the runtime gives the
   host's own names. */
extern int port_host_path(const char *console_path, char *host_path, size_t size) FILM_OPTIONAL;

/* Opens a film by the game's name for it. Returns 0, or -1 with errno set. */
static int film_open_name(const char *name, struct port_disc_file *file)
{
	char path[4096];
	if (!film_has(port_host_path))
		return port_disc_open(name, file);
	return port_host_path(name, path, sizeof(path)) != 0 ? -1 : port_disc_open(path, file);
}

static uint32_t film_word(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Reads a part of the film. Returns 1, or 0 with errno as the read left it. It is cleared first, so it is 0 if the file
   ends before the part does, unless a signal interrupted the read. */
static int film_read(const struct port_disc_file *file, uint32_t offset, void *out, size_t count)
{
	errno = 0;
	return port_disc_read(file, offset, out, count) == (long)count;
}

static void film_file_close(struct film_file *file)
{
	port_disc_close(&file->pictures);
	port_disc_close(&file->sounds);
}

/* The list's length in the file, and the room it takes in memory. */
static size_t film_file_index_bytes(const struct film_file *file)
{
	return ((size_t)file->frames + 1) * 4;
}

/* Reads and checks the film header, locates the frame index and reads the first sound track's rate and flags, if any.
   Revision k adds a word before the track tables of decoded sizes, rates and flags, and track numbers.
   Returns 0 on failure and sets *why to the reason, and errno as film_read does. */
static int film_read_header(struct film_file *file, const char **why)
{
	uint8_t header[film_header_bytes], track[film_track_entry_bytes];
	uint32_t revision, extra, table_bytes;
	errno = 0;
	*why = "the file is not a film of a kind the port plays";
	if (file->pictures.size < film_header_bytes || !film_read(&file->pictures, 0, header, film_header_bytes))
		return 0;
	file->size = file->pictures.size > UINT32_MAX ? UINT32_MAX : (uint32_t)file->pictures.size;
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
		file->rate / file->rate_divisor > film_most_rate ||
		file->rate_divisor / file->rate > film_most_whole_seconds_per_picture ||
		file->tracks > film_most_tracks)
		return 0;
	table_bytes = file->tracks * film_track_entry_bytes;
	file->index_at = film_header_bytes + extra + film_track_tables * table_bytes;
	if ((uint64_t)file->index_at + film_file_index_bytes(file) > file->size)
		return 0;
	if (file->tracks) {
		if (!film_read(&file->pictures, film_header_bytes + extra + table_bytes, track, sizeof(track)))
			return 0;
		file->track_rate = (uint32_t)track[0] | ((uint32_t)track[1] << 8);
		file->track_flags = (uint32_t)track[2] | ((uint32_t)track[3] << 8);
		if (!file->track_rate)
			return 0;
	}
	return 1;
}

/* Opens separate handles for the picture and sound threads and reads the header.
   Returns 1 on success. The caller can then allocate the index and call film_file_read_index.
   On failure this function closes both handles, sets *why and errno and returns 0. */
static int film_file_open(struct film_file *file, const char *name, const char **why)
{
	int error;
	memset(file, 0, sizeof(*file));
	file->pictures.descriptor = file->sounds.descriptor = -1;
	if (film_open_name(name, &file->pictures) != 0) {
		*why = errno == ENOENT || errno == ENOTDIR ? "the file is not there" : "the file cannot be opened";
		return 0;
	}
	*why = "the file cannot be opened";
	if (film_open_name(name, &file->sounds) == 0 && film_read_header(file, why))
		return 1;
	error = errno;
	film_file_close(file);
	errno = error;
	return 0;
}

/* Opens the film anew for one of the two threads, whose handle may be dead after its disk was away. Returns 1, or 0 with
   errno set. */
static int film_file_again(const char *name, struct port_disc_file *file)
{
	port_disc_close(file);
	return film_open_name(name, file) == 0;
}

/* Reads the frame index into buffer and counts the complete frames.
   Returns 1 if the index passes all checks and at least one frame is complete.
   The rest of the film may be cut off. On failure, returns 0 and sets *why.
   The caller keeps film_file_index_bytes(file) bytes for the film's lifetime, including the final end offset.
   The reader clears the low flag bit before comparing offsets. */
static int film_file_read_index(struct film_file *file, uint32_t *buffer, const char **why)
{
	uint32_t count = file->frames + 1, i;
	uint32_t index_end = file->index_at + film_file_index_bytes(file);
	*why = "the file is damaged: its list of pictures cannot be read";
	if (!film_read(&file->pictures, file->index_at, buffer, film_file_index_bytes(file)))
		return 0;
	file->complete_frames = file->largest = 0;
	for (i = 0; i < count; ++i) {
		uint32_t offset = film_word((const uint8_t *)&buffer[i]) & ~1u;
		*why = "the file is damaged: its list of pictures is out of order";
		if (i ? offset <= buffer[i - 1] : offset < index_end)
			return 0;
		buffer[i] = offset;
		/* Offset i ends frame i - 1. A truncated file can still have a full index. */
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

/* Read zero-based frame into buffer and point parts->picture past its sound
   packets. The buffer must hold file->largest bytes. Return 0 if the frame
   is unavailable, the read fails or a packet extends past the frame, with
   errno as film_read sets it. */
static int film_file_frame(const struct film_file *file, uint32_t frame, uint8_t *buffer, struct film_parts *parts)
{
	uint32_t bytes, at = 0, track;
	errno = 0;
	if (frame >= file->complete_frames)
		return 0;
	bytes = file->index[frame + 1] - file->index[frame];
	if (!film_read(&file->pictures, file->index[frame], buffer, bytes))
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

/* Reads the first sound track's packet into buffer, including its decoded size word.
   Returns 1 with the length in *bytes, or zero bytes if the packet is too short to hold that word.
   Returns 0 for a missing frame or track, a bad length or a failed read, with errno as film_read sets it. */
static int film_file_sound(const struct film_file *file, uint32_t frame, uint8_t *buffer, uint32_t *bytes)
{
	uint8_t word[4];
	uint32_t size, frame_bytes;
	*bytes = 0;
	errno = 0;
	if (frame >= file->complete_frames || !file->tracks)
		return 0;
	frame_bytes = file->index[frame + 1] - file->index[frame];
	if (frame_bytes < 4 || !film_read(&file->sounds, file->index[frame], word, 4))
		return 0;
	size = film_word(word);
	if (size > frame_bytes - 4)
		return 0;
	if (size < 4)
		return 1;
	if (!film_read(&file->sounds, file->index[frame] + 4, buffer, size))
		return 0;
	*bytes = size;
	return 1;
}

#endif
