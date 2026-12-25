/* The game's compressed music: its container read here (music.c), its
   blocks decoded by the host's own decoder (music_linux.c,
   music_windows.c), so the port carries no decoder of its own. */
#ifndef PORT_SOUND_MUSIC_H
#define PORT_SOUND_MUSIC_H

#include "state.h"

/* One piece of music, read through the game's callback. NULL without the
   memory for it. sound_music_read gives the next BYTES of 16-bit stereo
   at 44,100 Hz, fewer at the piece's end. With no decoder on the host, or
   a form it does not take, that is silence as long as the music. */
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
   of settings that the decoder needs with it. */
enum { music_settings_bytes = 10, music_kind = 0x161, music_rate = 44100 };
struct sound_music_form {
    unsigned channels, rate, bytes_a_second, block;
    uint8_t settings[music_settings_bytes];
};

/* Decoded sound, stereo pairs: a decoder adds to it (sound_music_room
   makes the room; NULL without the memory). */
struct sound_music_pairs {
    int16_t (*pairs)[2];
    unsigned count, capacity;
};
int16_t (*sound_music_room(struct sound_music_pairs *sound, unsigned count))[2];
int16_t sound_music_sample(double value); /* 1.0 is full scale */

/* The host's decoder: load finds it (NULL when it is there, and it stays
   loaded; else what is missing and what the player can install for it, in
   plain words), open makes one for a piece (NULL when it does not take the
   form: REFUSED says what the player can do then), decode takes one block and
   adds what it gives, or with no block what it still holds at the end (0 when
   it could not), close ends it. All are called by one thread at a time. */
struct sound_music_host {
    const char *name, *refused;
    const char *(*load)(void);
    void *(*open)(const struct sound_music_form *form);
    int (*decode)(void *decoder, const uint8_t *block, unsigned bytes, struct sound_music_pairs *sound);
    void (*close)(void *decoder);
};
extern const struct sound_music_host sound_music_host;

#endif
