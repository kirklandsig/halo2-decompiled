/* Runs the game's music decoder on a file and writes its samples for test_music.py.

     music_test FILE OUT REQUEST [OFFSET [NEXT ...]]

   Read up to 4 MiB from FILE starting at OFFSET (default 0). Set OFFSET
   to the first byte of a piece to test it without cutting it out of a larger file.
   Each NEXT names another file to play from its start into the same output.
   The input callback supplies at most 7,000 bytes per call to exercise short reads.
   Ask the decoder for REQUEST bytes at a time (65,536 in the main menu,
   16,384 during play). REQUEST must be a positive multiple of four,
   the size of one stereo frame in bytes. Each piece stops at the first
   short output packet or its packet limit. The test writes samples to OUT and
   reports bytes, calls and timings. It exits with 2 if it cannot start
   (arguments, files, memory, a thread or the decoder) and with 3 if a
   decoding call fails or a sample converts incorrectly.
   The program is linked without output.c, so it has a sound_output_active
   of its own. MUSIC_TEST_NO_OUTPUT=1 simulates an inactive output.
   MUSIC_TEST_NO_INPUT_MEMORY=1 simulates failure to allocate the input buffer.
   MUSIC_TEST_LIMITS gives one digit per piece, how many packets to
   request before a stop. With no digit the piece plays to the end.
   MUSIC_TEST_OTHER_THREAD=1 prepares the decoder on a separate thread. */
#define _POSIX_C_SOURCE 200809L
#include "music.h"
#include "../runtime/host_faults.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include "../runtime/monotonic.h"

ENTRY(WmaCreateInMemoryDecoderEx, 20);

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
    return port_monotonic_us() / 1e3;
}

/* The decoder's table, as the game's calls go through it. */
struct methods {
    void *unused0;
    void (METHOD *release)(struct XWmaFileMediaObject *);
    void *unused2, *unused3;
    HRESULT (METHOD *process)(struct XWmaFileMediaObject *, XMEDIAPACKET *, XMEDIAPACKET *);
};

/* Prepares the music decoder on a separate thread. The device can start
   on one thread and ask for music on another. */
static void *prepare(void *unused)
{
    port_host_fault_stack();
    (void)unused;
    sound_music_prepare();
    return NULL;
}

struct measurements {
    unsigned long bytes, calls;
    double longest_ms, all_ms;
};

static int play(struct file *file, FILE *out, BYTE *buffer, DWORD request, struct measurements *stats, int limit)
{
    WAVEFORMATEX format;
    struct XWmaFileMediaObject *decoder = NULL;
    WmaCreateInMemoryDecoderEx(read_file, file, PORT_WMA_YIELD_RATE, &format, &decoder);
    if (!decoder)
        return 2;
    const struct methods *methods = *(const struct methods *const *)decoder;
    DWORD done;

    /* Like the game, stop at the first short output packet. */
    while (limit) {
        XMEDIAPACKET packet = {buffer, request, &done, NULL, NULL, NULL};
        double start = now_ms();
        if (methods->process(decoder, NULL, &packet) < 0)
            return 3;
        double took = now_ms() - start;
        stats->all_ms += took;
        if (took > stats->longest_ms)
            stats->longest_ms = took;
        fwrite(buffer, 1, done, out);
        stats->bytes += done;
        ++stats->calls;
        if (done < request)
            break;
        if (limit > 0)
            --limit;
    }
    methods->release(decoder);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 4 || argv[3][0] < '0' || argv[3][0] > '9')
        return 2;
    char *end;
    unsigned long request = strtoul(argv[3], &end, 10);
    if (*end || !request || request > UINT32_MAX || request % 4)
        return 2;

    /* The stand-in supplies finite samples in range. Check silence for NaN and clipping at both ends here. */
    if (sound_music_sample(NAN) != 0 || sound_music_sample(INFINITY) != 32767 ||
        sound_music_sample(-INFINITY) != -32768)
        return 3;
    struct file file = {NULL, 0};
    FILE *out = fopen(argv[2], "wb");
    if (!out)
        return 2;
    enum { most = 4 << 20 };
    file.data = getenv("MUSIC_TEST_NO_INPUT_MEMORY") ? NULL : malloc(most);
    if (!file.data)
        return 2;
    BYTE *buffer = malloc(request);
    if (!buffer)
        return 2;
    double began = now_ms();
    if (getenv("MUSIC_TEST_OTHER_THREAD")) {
        pthread_t thread;
        if (pthread_create(&thread, NULL, prepare, NULL) || pthread_join(thread, NULL))
            return 2;
    } else {
        sound_music_prepare();
    }
    double load_ms = now_ms() - began;
    struct measurements stats = {0};
    const char *path = argv[1];
    const char *limits = getenv("MUSIC_TEST_LIMITS");
    long offset = argc > 4 ? (long)strtoul(argv[4], NULL, 10) : 0;
    for (int next = 5; ; ++next) {
        FILE *in = fopen(path, "rb");
        if (!in || (offset && fseek(in, offset, SEEK_SET)))
            return 2;
        file.size = (DWORD)fread(file.data, 1, most, in);
        fclose(in);
        int result = play(&file, out, buffer, request, &stats, limits && *limits ? *limits++ - '0' : -1);
        if (result)
            return result;
        if (next >= argc)
            break;
        path = argv[next];
        offset = 0;
    }
    free(buffer);
    free(file.data);
    fclose(out);
    printf("bytes %lu calls %lu longest %.2f ms all %.1f ms load %.1f ms\nDONE\n",
           stats.bytes, stats.calls, stats.longest_ms, stats.all_ms, load_ms);
    return 0;
}
