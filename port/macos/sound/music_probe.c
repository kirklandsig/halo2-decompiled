/* port/macos/sound/music_probe.c: the music's decoder on real data, for
   build.py, which compares what it writes to OUT with what ffmpeg decodes.
     probe blocks BLOCKS OUT FILE.wma   the decoder alone (no stored pointer):
                                        the form from FILE's header, the
                                        blocks as ffmpeg takes them out
     probe file FILE.wma OUT            sound_music_start and _read, as
                                        decoder.c calls them (needs
                                        host-width PORT_ADDRESS) */
#include "music.h"
#include "bytes.h"
#include <stdio.h>
#include <stdlib.h>

/* what music.c asks of output.c: there is somebody to hear it */
int sound_output_active(void)
{
    return 1;
}

/* a file's first 4 MB; size 0 when it cannot be read */
static BYTE *load(const char *path, size_t *size)
{
    FILE *in = fopen(path, "rb");
    enum { capacity = 4 << 20 };
    BYTE *data = malloc(capacity);
    *size = in && data ? fread(data, 1, capacity, in) : 0;
    if (in)
        fclose(in);
    return data;
}

#ifdef PORT_MACOS_HOSTWIDTH
struct file { BYTE *data; size_t size; };
/* Point *data at the file's bytes starting at offset and return the number
   available, up to count. At or past the end, set *data to NULL and return 0. */
static DWORD WINAPI read_file(void *context, DWORD offset, DWORD count, void **data)
{
    struct file *file = context;
    size_t left = offset < file->size ? file->size - offset : 0;
    *data = left ? file->data + offset : NULL;
    return left < count ? (DWORD)left : count;
}
#endif

int main(int argc, char **argv)
{
    if (argc < 4)
        return 2;
    size_t size;
    BYTE *data = load(argv[2], &size);
    FILE *out = fopen(argv[3], "wb");
    if (!size || !out)
        return 2;
    sound_music_prepare();
    unsigned long written = 0;
    if (argv[1][0] == 'b' && argc > 4) {
        size_t header_size;
        BYTE *header = load(argv[4], &header_size);
        /* the mark of the header's part about a sound, as the file has it, and how far behind it the wave format is */
        enum { FORMAT_AT = 54 };
        enum { CHANNELS_AT = 2, SAMPLE_RATE_AT = 4, BYTE_RATE_AT = 8, BLOCK_SIZE_AT = 12, SETTINGS_AT = 18 };
        static const uint8_t audio[16] = {0x40, 0x9e, 0x69, 0xf8, 0x4d, 0x5b, 0xcf, 0x11,
                                          0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};
        size_t at = 0;
        while (at + sizeof(audio) < header_size && memcmp(header + at, audio, sizeof(audio)))
            ++at;
        const BYTE *wave = header + at + FORMAT_AT; /* at the offsets music.c uses */
        /* The test tone needs only the low 1, 2 and 3 bytes of the channel count and the two rates. */
        struct sound_music_form form = {
            .channels = wave[CHANNELS_AT],
            .rate = sound_le16(wave + SAMPLE_RATE_AT),
            .bytes_a_second = sound_le16(wave + BYTE_RATE_AT) | wave[BYTE_RATE_AT + 2] << 16,
            .block = sound_le16(wave + BLOCK_SIZE_AT),
        };
        memcpy(form.settings, wave + SETTINGS_AT, sizeof(form.settings));
        void *decoder = sound_music_host.open(&form);
        if (!decoder) {
            puts("no decoder");
            return 3;
        }
        struct sound_music_pairs sound = {NULL, 0, 0};
        for (size_t from = 0; from + form.block <= size; from += form.block)
            if (!sound_music_host.decode(decoder, data + from, form.block, &sound))
                return 4;
        sound_music_host.decode(decoder, NULL, 0, &sound);
        written = fwrite(sound.pairs, sizeof(*sound.pairs), sound.count, out) * sizeof(*sound.pairs);
        sound_music_host.close(decoder);
        printf("blocks of %u, %u channels;", form.block, form.channels);
    } else {
#ifdef PORT_MACOS_HOSTWIDTH
        struct file file = {data, size};
        struct sound_music *music = sound_music_start(read_file, &file);
        static BYTE buffer[65536];
        unsigned got;
        do {
            got = sound_music_read(music, buffer, sizeof(buffer));
            written += fwrite(buffer, 1, got, out);
        } while (got == sizeof(buffer));
        sound_music_end(music);
#else
        return 2;
#endif
    }
    fclose(out);
    printf("%lu bytes decoded\n", written);
    return 0;
}
