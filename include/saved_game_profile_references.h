/* The retained list keeps one 0x44-byte record per signed-in profile across cache changes. */

#ifndef SAVED_GAME_PROFILE_REFERENCES_H
#define SAVED_GAME_PROFILE_REFERENCES_H

void __fastcall saved_game_forget_profile_index(long file_index);

#endif
