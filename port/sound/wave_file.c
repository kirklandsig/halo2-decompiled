/* The wave file that the mix goes into when HALO2_PORT_SOUND_WAV names one:
   the plain format for two speakers, the extended one for six. The header is
   written anew after every block, so a run that is stopped leaves a file
   that plays. */
#define _POSIX_C_SOURCE 200809L
#include "wave_file.h"
#include "bytes.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* The bytes of the header: the plain one, and the extended one, whose mask
   names the six speakers. */
enum {
    wave_plain_header = 44, wave_extended_header = 68,
    wave_outside_format = 28, /* 12 for RIFF and WAVE, 8 each for the fmt and data chunk headers */
    wave_pcm = 1, wave_extensible = 0xfffe,
    wave_extension_bytes = 22, /* valid bits, speaker mask and PCM identifier */
    wave_six_speakers = 0x3f   /* front pair, center, low frequency and rear pair */
};

/* Byte offsets in the file. Stereo ends the format before the extension size. */
enum {
    format_tag = 20, channel_count = 22, sample_rate = 24, byte_rate = 28, block_align = 32,
    bits_per_sample = 34, extension_size = 36, valid_bits_per_sample = 38, speaker_mask = 40, subformat = 44
};

static unsigned channels;   /* 2 or 6 */
static int wave_fd = -1;
static uint32_t bytes;      /* of samples in the file */

static unsigned wave_header_size(void)
{
    return channels == 2 ? wave_plain_header : wave_extended_header;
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

/* Writes the wave header with the current sample data size. Returns 1 if the
   whole header is written, otherwise 0. Stereo uses
   a 16-byte PCM format. The Windows device also needs a two-byte extension
   size for stereo. The extended header also gives the valid bits, the speaker
   mask and the PCM subformat identifier. */
static int wave_header(void)
{
    unsigned char header[wave_extended_header] = {0};
    unsigned size = wave_header_size(), frame = 2 * channels;
    unsigned format = channels == 2 ? wave_pcm : wave_extensible;
    memcpy(header, "RIFF", 4);
    sound_put_le32(header + 4, bytes + size - 8);
    memcpy(header + 8, "WAVEfmt ", 8);
    sound_put_le32(header + 16, size - wave_outside_format);
    header[format_tag] = (unsigned char)format;
    header[format_tag + 1] = (unsigned char)(format >> 8);
    header[channel_count] = (unsigned char)channels;
    sound_put_le32(header + sample_rate, sound_output_rate);
    sound_put_le32(header + byte_rate, sound_output_rate * frame);
    header[block_align] = (unsigned char)frame;
    header[bits_per_sample] = 16;
    if (channels != 2) {
        header[extension_size] = wave_extension_bytes;
        header[valid_bits_per_sample] = 16;
        sound_put_le32(header + speaker_mask, wave_six_speakers);
        memcpy(header + subformat, sound_pcm_id, sizeof(sound_pcm_id));
    }
    memcpy(header + size - 8, "data", 4);
    sound_put_le32(header + size - 4, bytes);
    return write_at(0, header, size);
}

/* Appends as many whole frames as the wave file's 32-bit sizes allow.
   Returns 1 only if it writes every requested frame and updates the header.
   A write failure or a request beyond the 4 GB limit returns 0, which
   ends the recording. */
static int wave_write(const int16_t *frames, unsigned count)
{
    unsigned frame = 2 * channels;
    unsigned room = (UINT32_MAX - (wave_header_size() - 8) - bytes) / frame;
    unsigned taken = count < room ? count : room;
    if (!write_at((off_t)bytes + wave_header_size(), frames, taken * frame))
        return 0;
    bytes += taken * frame;
    return wave_header() && taken == count;
}

static void wave_close(void)
{
    int ok = ftruncate(wave_fd, (off_t)bytes + wave_header_size()) == 0 && wave_header();
    if (close(wave_fd) || !ok)
        fputs("sound: could not finalize wave file\n", stderr);
    wave_fd = -1;
}

const struct sound_sink sound_wave_sink = {wave_write, wave_close};

/* Remember the last recording's path and channel count if the path fits.
   A new device resumes at BYTES if both match and the file reopens.
   Otherwise it tries to start a new recording. If neither open succeeds,
   the saved path, channel count and BYTES stay available for the next device. */
static char last_path[1024];
static unsigned last_channels;

void sound_wave_open(const char *path, unsigned width, const struct sound_sink **sink)
{
    int again = !strcmp(path, last_path) && last_channels == width;
    channels = width;
    wave_fd = again ? open(path, O_WRONLY | O_CLOEXEC) : -1;
    if (wave_fd < 0) {
        wave_fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
        if (wave_fd >= 0)
            bytes = 0;
    }
    if (wave_fd >= 0 && wave_header()) {
        __atomic_store_n(sink, &sound_wave_sink, __ATOMIC_RELAXED);
        last_path[0] = 0;
        if (strlen(path) < sizeof(last_path))
            strcpy(last_path, path);
        last_channels = channels;
    } else {
        if (wave_fd >= 0)
            close(wave_fd);
        wave_fd = -1;
        fputs("sound: could not open wave output, using silence\n", stderr);
    }
}
