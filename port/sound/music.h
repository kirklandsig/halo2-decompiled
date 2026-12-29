/* The game's compressed music: its container read here (music.c), its
   blocks decoded by a library (music_linux.c, music_windows.c).
   The Android and Mac apps can include the library. Other builds use
   the host's copy by default. */
#ifndef PORT_SOUND_MUSIC_H
#define PORT_SOUND_MUSIC_H

#include "state.h"

/* sound_music_start saves the game's read callback and context for one
   piece. It returns NULL if allocation fails.
   sound_music_read writes up to BYTES of 16-bit stereo at 44,100 Hz
   into OUT and returns the byte count. Ask for whole stereo pairs
   so a short read means the piece ends.
   If the host cannot decode a supported piece, it plays in silence.
   sound_music_end releases the decoder and the piece's buffers. */
struct sound_music;
struct sound_music *sound_music_start(port_wma_read_callback read, void *context);
unsigned sound_music_read(struct sound_music *music, BYTE *out, unsigned bytes);
void sound_music_end(struct sound_music *music);

/* The host's decoder found and loaded, once, so the first piece does not
   wait for the disk (mixer.c calls it as an output opens). */
void sound_music_prepare(void);

/* ---- the host's side ---- */

/* The music's form, as its container gives it: the channels, the samples
   a second, the bytes a second, the bytes of one block, and the ten bytes
   of settings that the decoder needs with it. music_kind is the format tag
   of WMA version 2, the only kind that music.c reads. */
enum { music_settings_bytes = 10, music_kind = 0x161, music_rate = 44100 };
struct sound_music_form {
    unsigned channels, rate, bytes_a_second, block;
    uint8_t settings[music_settings_bytes];
};

/* sound_music_room reserves space for COUNT more stereo pairs and
   returns the first free pair, or NULL on failure. The caller fills
   the pairs and increases sound->count by the number written. */
struct sound_music_pairs {
    int16_t (*pairs)[2];
    unsigned count, capacity;
};
int16_t (*sound_music_room(struct sound_music_pairs *sound, unsigned count))[2];
int16_t sound_music_sample(double value); /* 1.0 is full scale */

/* One thread at a time calls the host decoder.
   load keeps the library loaded and returns NULL on success. On failure
   it returns a message for the player.
   open returns a decoder for one piece, or NULL if it cannot open the
   format. REFUSED gives the player advice in that case.
   decode appends stereo pairs from one block. A NULL block asks for
   any remaining sound at the end. It returns 1 on success, even when
   no pairs are ready yet, and 0 on failure, possibly after appending pairs.
   close releases the decoder for that piece. */
struct sound_music_host {
    const char *name, *refused;
    const char *(*load)(void);
    void *(*open)(const struct sound_music_form *form);
    int (*decode)(void *decoder, const uint8_t *block, unsigned bytes, struct sound_music_pairs *sound);
    void (*close)(void *decoder);
};
extern const struct sound_music_host sound_music_host;

#endif
