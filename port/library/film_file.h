/* A film's container, read with every size and place held against the
   file's own length, so a damaged or cut file ends the film and never the
   game. A part of movie.c and included by it alone: the folder's tests
   hold each C file's public names to the ones the game asks for, so the
   film player is one unit and what is here is private to it.

   The layout, all numbers little-endian and 32 bits unless said: four
   bytes of signature (three letters and the revision's letter), the file's
   length less 8, the number of pictures, the largest frame's bytes, one
   number not used, the width, the height, the rate as two numbers
   (pictures in so many seconds), the picture's flags, the number of sound
   tracks (the newest revision has one more number here); for each track
   its most decoded bytes, then for each its rate and its flags (16 bits
   each), then for each its number; then where each frame begins, one place
   more than there are pictures, the last being the file's end (bit 0 marks
   a picture that needs none before it). A frame is, for each track, the
   bytes of its sound packet and the packet, and then the picture's bytes. */
#ifndef PORT_LIBRARY_MOVIE_FILE_H
#define PORT_LIBRARY_MOVIE_FILE_H

/* The limits a header is held to: the picture's are the decoder's own. */
enum {
    film_most_frames = 1000000, film_most_width = 7680, film_most_height = 4800, film_most_tracks = 256,
    film_head_bytes = 44, film_most_rate = 1000 /* pictures a second */
};

/* A sound track's flags. */
enum { film_track_stereo = 0x2000, film_track_cosine = 0x1000 };

/* One open film. It is opened twice, so that the pictures' reader (the
   game's thread) and the sound's (a thread of its own) each keep their
   own place. INDEX has FRAMES + 1 places, so a frame's bytes are the
   difference of two neighbours. A file that was cut short keeps its count
   of pictures: WHOLE says how many frames are in the file whole. */
struct film_file {
    FILE *pictures, *sounds;
    uint32_t size;                  /* the file's own length */
    uint32_t tag;                   /* the four bytes it begins with */
    uint32_t frames, whole, width, height, rate, rate_divisor, picture_flags;
    uint32_t tracks, index_at;      /* the sound tracks, and where the index begins */
    uint32_t track_rate, track_flags; /* the first track's */
    uint32_t largest;               /* the largest whole frame's bytes */
    const uint32_t *index;
};

/* The game's own way to open a file by the name the console had for it
   (the compiler layer's: it asks the runtime for the host's name where
   the runtime is linked, and takes the name as it is where it is not). */
FILE *port_fopen(const char *name, const char *mode);

static uint32_t film_word(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* COUNT bytes from PLACE, all of them or nothing. */
static int film_read(FILE *file, uint32_t place, void *out, size_t count)
{
    return fseek(file, (long)place, SEEK_SET) == 0 && fread(out, 1, count, file) == count;
}

static void film_file_close(struct film_file *file)
{
    if (file->pictures)
        fclose(file->pictures);
    if (file->sounds)
        fclose(file->sounds);
    file->pictures = file->sounds = NULL;
}

/* Opens the film the game calls NAME and reads the header: 1, or 0 with
   *WHY in plain words. The index is read apart, into room the caller has
   for it. */
static int film_file_open(struct film_file *file, const char *name, const char **why)
{
    uint8_t head[film_head_bytes + 4], track[4];
    uint32_t revision, extra;
    uint64_t index_end;
    long size;
    memset(file, 0, sizeof(*file));
    errno = 0;
    file->pictures = port_fopen(name, "rb");
    if (!file->pictures) {
        *why = errno == ENOENT || errno == ENOTDIR ? "the file is not there" : "the file cannot be opened";
        return 0;
    }
    *why = "the file cannot be opened";
    file->sounds = port_fopen(name, "rb");
    if (!file->sounds)
        goto bad;
    *why = "the file is not a film of a kind the port plays";
    if (fseek(file->pictures, 0, SEEK_END) != 0 || (size = ftell(file->pictures)) < film_head_bytes ||
        !film_read(file->pictures, 0, head, film_head_bytes))
        goto bad;
    file->size = (uint32_t)size;
    file->tag = film_word(head);
    revision = file->tag >> 24;
    if (head[0] != 'B' || head[1] != 'I' || head[2] != 'K' || !revision || !strchr("bfghik", (int)revision))
        goto bad;
    *why = "the file is damaged: its header does not fit it";
    file->frames = film_word(head + 8);
    file->width = film_word(head + 20);
    file->height = film_word(head + 24);
    file->rate = film_word(head + 28);
    file->rate_divisor = film_word(head + 32);
    file->picture_flags = film_word(head + 36);
    file->tracks = film_word(head + 40);
    extra = revision == 'k' ? 4 : 0;
    if (!file->frames || file->frames > film_most_frames || !file->width || file->width > film_most_width ||
        !file->height || file->height > film_most_height || !file->rate || !file->rate_divisor ||
        file->rate / file->rate_divisor > film_most_rate || file->rate_divisor / file->rate > 1 ||
        file->tracks > film_most_tracks)
        goto bad;
    file->index_at = film_head_bytes + extra + file->tracks * 12;
    index_end = file->index_at + ((uint64_t)file->frames + 1) * 4;
    if (index_end > file->size)
        goto bad;
    if (file->tracks) {
        if (!film_read(file->pictures, film_head_bytes + extra + file->tracks * 4, track, 4))
            goto bad;
        file->track_rate = (uint32_t)track[0] | ((uint32_t)track[1] << 8);
        file->track_flags = (uint32_t)track[2] | ((uint32_t)track[3] << 8);
        if (!file->track_rate)
            goto bad;
    }
    return 1;
bad:
    film_file_close(file);
    return 0;
}

static size_t film_file_index_bytes(const struct film_file *file)
{
    return ((size_t)file->frames + 1) * 4;
}

/* Reads the index into ROOM and holds every place against its neighbour
   and the file: 1, or 0 with *WHY. */
static int film_file_read_index(struct film_file *file, uint32_t *room, const char **why)
{
    uint32_t count = file->frames + 1, before = file->index_at + count * 4, i;
    *why = "the file is damaged: its list of pictures cannot be read";
    if (!film_read(file->pictures, file->index_at, room, film_file_index_bytes(file)))
        return 0;
    *why = "the file is damaged: its list of pictures is out of order";
    file->whole = file->largest = 0;
    for (i = 0; i < count; ++i) {
        uint32_t place = film_word((const uint8_t *)&room[i]) & ~1u;
        if (i ? place <= room[i - 1] : place < before)
            return 0;
        room[i] = place;
        if (i && place <= file->size) {
            file->whole = i;
            if (place - room[i - 1] > file->largest)
                file->largest = place - room[i - 1];
        }
    }
    *why = "the file is cut off before its first picture";
    if (!file->whole)
        return 0;
    file->index = room;
    return 1;
}

/* A frame's parts in ROOM (LARGEST bytes at least): the first track's
   sound packet, which begins with four bytes that say how many bytes of
   sound it decodes to (NULL and 0 when the frame has none), and the
   picture's bytes. 0 when the frame is not whole in the file or its parts
   do not fit it. */
struct film_parts {
    const uint8_t *sound, *picture;
    uint32_t sound_bytes, picture_bytes;
};

static int film_file_frame(const struct film_file *file, uint32_t frame, uint8_t *room, struct film_parts *parts)
{
    uint32_t bytes, at = 0, track;
    if (frame >= file->whole)
        return 0;
    bytes = file->index[frame + 1] - file->index[frame];
    if (!film_read(file->pictures, file->index[frame], room, bytes))
        return 0;
    parts->sound = NULL;
    parts->sound_bytes = 0;
    for (track = 0; track < file->tracks; ++track) {
        uint32_t size;
        if (bytes - at < 4)
            return 0;
        size = film_word(room + at);
        at += 4;
        if (size > bytes - at)
            return 0;
        if (!track && size >= 4) {
            parts->sound = room + at;
            parts->sound_bytes = size;
        }
        at += size;
    }
    parts->picture = room + at;
    parts->picture_bytes = bytes - at;
    return 1;
}

/* Only the first track's sound packet of a frame, read into ROOM: its
   bytes in *BYTES, 0 for a frame without one. 0 as above. */
static int film_file_sound(const struct film_file *file, uint32_t frame, uint8_t *room, uint32_t *bytes)
{
    uint8_t word[4];
    uint32_t size, all;
    *bytes = 0;
    if (frame >= file->whole || !file->tracks)
        return 0;
    all = file->index[frame + 1] - file->index[frame];
    if (all < 4 || !film_read(file->sounds, file->index[frame], word, 4))
        return 0;
    size = film_word(word);
    if (size > all - 4)
        return 0;
    if (size < 4)
        return 1;
    if (!film_read(file->sounds, file->index[frame] + 4, room, size))
        return 0;
    *bytes = size;
    return 1;
}

#endif
