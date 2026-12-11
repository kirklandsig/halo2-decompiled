/* Select a sample sink and publish complete stereo PCM blocks to a wave file. */
#define _POSIX_C_SOURCE 200809L
#include "output.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const struct sound_sink *sink;
enum { wave_header_size = 44 };
static int wave_fd = -1;
static uint32_t bytes;
extern const struct sound_sink *sound_host_open(const char *) __attribute__((weak));

static void put32(unsigned char *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        p[i] = (unsigned char)(value >> (i * 8));
}

static int write_at(off_t offset, const void *data, size_t size)
{
    const unsigned char *p = data;
    while (size) {
        ssize_t n = pwrite(wave_fd, p, size, offset);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return 0;
        p += n;
        offset += n;
        size -= (size_t)n;
    }
    return 1;
}

static int wave_header(void)
{
    unsigned char header[wave_header_size] = {0};
    memcpy(header, "RIFF", 4);
    put32(header + 4, bytes + 36);
    memcpy(header + 8, "WAVEfmt ", 8);
    put32(header + 16, 16);
    header[20] = 1;
    header[22] = 2;
    put32(header + 24, sound_output_rate);
    put32(header + 28, sound_output_rate * 4);
    header[32] = 4;
    header[34] = 16;
    memcpy(header + 36, "data", 4);
    put32(header + 40, bytes);
    return write_at(0, header, sizeof(header));
}

static int wave_write(const int16_t *stereo, unsigned frames)
{
    unsigned room = (UINT32_MAX - 36 - bytes) / 4;
    unsigned count = frames < room ? frames : room;
    if (!write_at((off_t)bytes + wave_header_size, stereo, count * 4))
        return 0;
    /* A timed game run can end between mixer calls without releasing the device. */
    bytes += count * 4;
    return wave_header() && count == frames;
}

static void wave_close(void)
{
    int ok = ftruncate(wave_fd, (off_t)bytes + wave_header_size) == 0 && wave_header();
    if (close(wave_fd) || !ok)
        fputs("sound: could not finalize wave file\n", stderr);
    wave_fd = -1;
}

static const struct sound_sink wave_sink = {wave_write, wave_close};

void sound_output_open(void)
{
    const char *path = getenv("HALO2_PORT_SOUND_WAV");
    const char *name = getenv("HALO2_PORT_SOUND_OUTPUT");
    if (path && *path) {
        bytes = 0;
        wave_fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
        if (wave_fd >= 0 && wave_header())
            sink = &wave_sink;
        else {
            if (wave_fd >= 0) close(wave_fd);
            wave_fd = -1;
            fputs("sound: could not open wave output, using silence\n", stderr);
        }
    } else if (name && *name && sound_host_open) {
        sink = sound_host_open(name);
    }
}

int sound_output_active(void)
{
    return sink != NULL;
}

void sound_output_write(const int16_t *stereo, unsigned frames)
{
    if (sink && !sink->write(stereo, frames)) {
        fputs("sound: output stopped, using silence\n", stderr);
        sound_output_close();
    }
}

void sound_output_close(void)
{
    if (sink) {
        sink->close();
        sink = NULL;
    }
}
