/* The game keeps references to signed-in profiles when the save cache changes. */

#ifndef SAVED_GAME_PROFILE_REFERENCES_H
#define SAVED_GAME_PROFILE_REFERENCES_H

/* Replaces the first matching reference with the last one and shortens the list. Ignores NONE and missing
   indices. */
void __fastcall saved_game_forget_profile_index(long file_index);

#endif
