/* The game's music decoder on its own, for test.py's "music" part: the
   decoder object made and asked as the game's music codec does it, over a
   container in a file, its sound written to another.

     music_test FILE OUT REQUEST [OFFSET]

   FILE is mapped and read through the callback from OFFSET on, no more
   than 7,000 bytes a call (so a packet comes in pieces, as it may where
   the game's cache ends one); REQUEST is the bytes asked for at a time
   (the game: 65,536). Prints the bytes, the calls and the longest call.
   MUSIC_TEST_NO_OUTPUT=1 says that no output plays. */
#define _POSIX_C_SOURCE 200809L
#include "music.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

ENTRY(WmaCreateInMemoryDecoder, 20);

int sound_output_active(void)
{
    return !getenv("MUSIC_TEST_NO_OUTPUT");
}

struct file { BYTE *data; DWORD size; };

static DWORD WINAPI read_file(void *context, DWORD offset, DWORD count, void **data)
{
    struct file *file = context;
    DWORD left = offset < file->size ? file->size - offset : 0;
    if (count > 7000)
        count = 7000;
    *data = left ? file->data + offset : NULL;
    return left < count ? left : count;
}

static double now_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * 1e3 + now.tv_nsec / 1e6;
}

/* The decoder's table, as the game's calls go through it. */
struct methods {
    void *unused0;
    void (METHOD *release)(struct XMediaObject *);
    void *unused2, *unused3;
    HRESULT (METHOD *process)(struct XMediaObject *, XMEDIAPACKET *, XMEDIAPACKET *);
};

int main(int argc, char **argv)
{
    struct file file = {NULL, 0};
    FILE *in = argc > 3 ? fopen(argv[1], "rb") : NULL, *out = argc > 3 ? fopen(argv[2], "wb") : NULL;
    if (!in || !out || fseek(in, argc > 4 ? (long)strtoul(argv[4], NULL, 10) : 0, SEEK_SET))
        return 2;
    enum { most = 4 << 20 };
    file.data = malloc(most);
    file.size = file.data ? (DWORD)fread(file.data, 1, most, in) : 0;
    DWORD request = strtoul(argv[3], NULL, 10);
    BYTE *buffer = malloc(request);
    if (!buffer)
        return 2;
    double began = now_ms();
    sound_music_prepare();
    double loaded = now_ms() - began, longest = 0, whole = 0;
    WAVEFORMATEX format;
    struct XMediaObject *decoder = NULL;
    WmaCreateInMemoryDecoder(read_file, &file, 1, &format, &decoder);
    if (!decoder)
        return 2;
    const struct methods *methods = *(const struct methods *const *)decoder;
    unsigned long bytes = 0, calls = 0;
    DWORD done;
    do {
        XMEDIAPACKET packet = {buffer, request, &done, NULL, NULL, NULL};
        double start = now_ms();
        if (methods->process(decoder, NULL, &packet) < 0)
            return 3;
        double took = now_ms() - start;
        whole += took;
        longest = took > longest ? took : longest;
        fwrite(buffer, 1, done, out);
        bytes += done;
        ++calls;
    } while (done == request);
    methods->release(decoder);
    fclose(out);
    printf("bytes %lu calls %lu longest %.2f ms all %.1f ms load %.1f ms\nDONE\n", bytes, calls, longest, whole, loaded);
    return 0;
}
