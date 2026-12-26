/* Which player of another machine began to talk last, counted in ticks for each local user. */

#ifndef VOICE_RECENT_TALKER_H
#define VOICE_RECENT_TALKER_H

/* Returns the player with the shortest uninterrupted run of audible speech for this local user. Only runs
   of 4 through 32766 ticks qualify. Returns NONE if no player qualifies. */
long __fastcall voice_get_recent_talker(long user_index);

/* Counts for each local user the ticks in a row that each player of another machine has been heard
   talking. The counts of silent players and of users without a player go back to 0. */
void __fastcall voice_update_talking_ticks(void);

#endif
