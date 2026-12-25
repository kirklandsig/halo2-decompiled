/* The startup entry in g_game_subsystem_callback_table prepares movie playback to use game memory. */

#ifndef BINK_INITIALIZATION_H
#define BINK_INITIALIZATION_H

/* Clears the playback state, has the movie library allocate through the game's functions and allows
   playback. */
void bink_playback_register_memory_callbacks(void);

#endif
