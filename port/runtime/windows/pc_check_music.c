/* port/runtime/windows/pc_check_music.c: the part of check-pc.exe that looks
   for Windows's decoder of the game's music, by the game's own code for it
   (port/sound/music_windows.c): the decoder's file is loaded and a decoder
   is made, as when the mixer starts with sound output active. No music is
   read. It is a file of its own because the sound folder's headers bring
   the sound device's names along, which the other parts have no use for. */

#include "../../sound/music.h"

const char *port_pc_check_music(void);

/* Returns NULL instead of reserving space for decoded samples.
   music_windows.c asks for space only when it decodes music.
   This check only starts the decoder. */
int16_t (*sound_music_room(struct sound_music_pairs *sound, unsigned count))[2]
{
	(void)sound;
	(void)count;
	return NULL;
}

/* NULL when the decoder is here and starts, else what is missing */
const char *port_pc_check_music(void) { return sound_music_host.load(); }
