/* Choose a sample sink at device creation and finalize a stereo PCM wave file. */
#include "output.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct sound_sink *sink;
static FILE *wave;
static uint32_t bytes;
extern const struct sound_sink *sound_host_open(const char *) __attribute__((weak));

static void put32(unsigned char *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        p[i] = (unsigned char)(value >> (i * 8));
}

static int wave_header(void)
{
    unsigned char header[44] = {0};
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
    return fwrite(header, 1, sizeof(header), wave) == sizeof(header);
}

static int wave_write(const int16_t *stereo, unsigned frames)
{
    unsigned room = (UINT32_MAX - 36 - bytes) / 4;
    size_t count = fwrite(stereo, 4, frames < room ? frames : room, wave);
    bytes += (uint32_t)count * 4;
    return count == frames;
}

static void wave_close(void)
{
    int ok = fseek(wave, 0, SEEK_SET) == 0 && wave_header();
    if (fclose(wave) || !ok)
        fputs("sound: could not finalize wave file\n", stderr);
    wave = NULL;
}

static const struct sound_sink wave_sink = {wave_write, wave_close};

void sound_output_open(void)
{
    const char *path = getenv("HALO2_PORT_SOUND_WAV");
    const char *name = getenv("HALO2_PORT_SOUND_OUTPUT");
    if (path && *path) {
        bytes = 0;
        wave = fopen(path, "wb");
        if (wave && wave_header())
            sink = &wave_sink;
        else {
            if (wave) fclose(wave);
            wave = NULL;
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
