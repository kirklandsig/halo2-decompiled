/* Read a film for movie.c. Check the header and index against the
   actual file length so a truncated film can play its complete frames.
   Each frame holds a length-prefixed packet per track, then the picture.
   All lengths and offsets are little-endian byte counts. */
#ifndef PORT_LIBRARY_MOVIE_FILE_H
#define PORT_LIBRARY_MOVIE_FILE_H

/* The decoder sets the width and height limits. */
enum {
    film_most_frames = 1000000, film_most_width = 7680, film_most_height = 4800, film_most_tracks = 256,
    film_header_bytes = 44, film_most_rate = 1000 /* pictures a second */
};

enum { film_track_stereo = 0x2000, film_track_cosine = 0x1000 };

/* Separate handles let the game and feeder threads seek independently.
   The index includes the end offset, so adjacent entries bound a frame.
   Keep the declared frame count even when the file ends early. */
struct film_file {
    FILE *pictures, *sounds;
    uint32_t size;                  /* the file's own length */
    uint32_t tag;                   /* the four bytes it begins with */
    uint32_t frames, complete_frames;
    uint32_t width, height, rate, rate_divisor, picture_flags;
    uint32_t tracks, index_at;      /* the sound tracks, and where the index begins */
    uint32_t track_rate, track_flags; /* the first track's */
    uint32_t largest;               /* the largest complete frame's bytes */
    const uint32_t *index;
};

/* Resolve console paths through the same call the game uses. */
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

static size_t film_file_index_bytes(const struct film_file *file)
{
    return ((size_t)file->frames + 1) * 4;
}

/* Revision k adds a word before the track tables. Each table has
   one word per track, for decoded size, rate and flags, then track ID.
   We need the rate and flags of the first track only. */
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

/* Bit zero marks a key frame. Strip it before comparing offsets,
   including the final offset that delimits the last frame. */
static int film_file_read_index(struct film_file *file, uint32_t *buffer, const char **why)
{
    uint32_t count = file->frames + 1, i;
    uint32_t index_end = file->index_at + film_file_index_bytes(file);
    *why = "the file is damaged: its list of pictures cannot be read";
    if (!film_read(file->pictures, file->index_at, buffer, film_file_index_bytes(file)))
        return 0;
    *why = "the file is damaged: its list of pictures is out of order";
    file->complete_frames = file->largest = 0;
    for (i = 0; i < count; ++i) {
        uint32_t offset = film_word((const uint8_t *)&buffer[i]) & ~1u;
        if (i ? offset <= buffer[i - 1] : offset < index_end)
            return 0;
        buffer[i] = offset;
        if (i && offset <= file->size) {
            file->complete_frames = i;
            if (offset - buffer[i - 1] > file->largest)
                file->largest = offset - buffer[i - 1];
        }
    }
    *why = "the file is cut off before its first picture";
    if (!file->complete_frames)
        return 0;
    file->index = buffer;
    return 1;
}

/* Read the whole frame, then skip each length-prefixed sound packet. */
struct film_parts {
    const uint8_t *picture;
    uint32_t picture_bytes;
};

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

/* Read only the first track. A packet too short to hold its decoded
   size counts as a frame without sound. */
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
