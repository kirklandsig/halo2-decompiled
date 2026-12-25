/* The list of the campaign's pause screen: resume, revert to the last checkpoint, restart the level, open
   the controller settings, and quit. */

#ifndef PAUSE_GAME_H
#define PAUSE_GAME_H

/* The next two are called when the player confirms a dialog. The main loop acts on the flags they set. */
bool __stdcall pause_game_quit_confirmed(long controller_index);

#endif
