/* The scoreboard of a multiplayer match: it lays out the title, the rows of the teams and the rows of the
   players, and draws them. */

#ifndef GAME_ENGINE_SCOREBOARD_H
#define GAME_ENGINE_SCOREBOARD_H

#include "base_definitions.h"

// Player rows reserve space for an icon between the place and the name.
enum
{
	k_place_column_width = 0x19,
	k_player_icon_width = 0x14,
	k_player_name_offset = k_place_column_width + k_player_icon_width,
	k_rounds_column_width = 0x32,
	k_score_column_width = 0x36,
	k_connection_column_width = 7
};

struct s_game_variant_type_view;

/* Tells whether the HUD of a player may be drawn: until the scoreboard, which opens in a quarter of a
   second, is fully open. */
bool __fastcall game_engine_can_draw_hud(long player_index);

/* The lobby and matchmaking use session kind 2 for game types 1 through 4 and 7 through 9. All other types
   use kind 1. */
long __fastcall game_variant_get_session_kind(s_game_variant_type_view const *variant);

/* Copies a string of the multiplayer globals; the buffer stays as it is if they have no string list. */
void __fastcall game_engine_get_localized_text(long string_handle, word *buffer);

/* Tells whether an object is the bomb of an Assault game (game type 9). */
bool __fastcall game_engine_is_assault_bomb(long object_index);

/* Returns the part of the arming time that a bomb was charged, 0 to 1, and 0 outside Assault. */
real __fastcall assault_bomb_get_arming_progress(long object_index);

/* Checks whether a local user's view is held black while level geometry loads. The hold times out after
   about three seconds. Each draw during the hold adds a tick to each HUD message timestamp. */
bool __fastcall game_engine_is_blackout_held(long user_index);

void __fastcall array_fill_sixteen_longs(long *values, long value);

/* Writes a time as minutes and seconds, with a space in place of 0 minutes. */
void __fastcall game_engine_format_time(long seconds, word *text);

/* All machines count down the death marker. Only the host or local game advances marker activity. When the
   current activity expires, the next one lasts half a second. Changes go to clients (mode 4). */
void __fastcall player_marker_update(long player_index);

/* Keeps the teammate who betrayed a player, for the prompt, and tells the clients. Only the first one
   counts until the player lives again. */
void __fastcall game_engine_record_betrayer(long player_index, long betrayer_player_index);

/* Returns the betrayer's index through betrayer_player_index for ten seconds while the victim is dead and
   the betrayer is active, still in the game and on another machine. */
bool __fastcall game_engine_has_betrayal_prompt(long player_index, long *betrayer_player_index);

/* Returns the player with the shortest uninterrupted run of audible speech for this local user. Only runs
   of 4 through 32766 ticks qualify. Returns NONE if no player qualifies. */
long __fastcall voice_get_recent_talker(long user_index);

/* Counts for each local user the ticks in a row that each player of another machine has been heard
   talking. The counts of silent players and of users without a player go back to 0. */
void __fastcall voice_update_talking_frames(void);

/* Returns the ticks left after the game type adjusts the round clock for extra time. */
long __fastcall game_engine_round_ticks_remaining(bool announce_changes);

/* Checks for a player less than 10 units away moving faster than 1.5 units per second at less than 15
   degrees from the direction to the object. */
bool __fastcall object_has_approaching_player(long object_index);

/* Fades the name of the player whom a local player aims at. */
void __fastcall player_name_update_target_fade(long player_index);

/* Outside client mode, show one activity for half a second and queue one more. */
void __fastcall player_marker_set_activity(long player_index, char state);

/* A betrayal victim can request a boot. Announce it with event 0x26 before looking up the player's
   machine. Only the session host can carry out the boot. */
void __fastcall game_engine_boot_player(long player_index);

/* Tests the item's carried position against the first kill plane. A zero height disables the test. The
   item index check rejects zero, not NONE. */
bool __fastcall item_is_below_kill_plane(long item_index);

/* Draws icons first, then header and team backgrounds. */
void __fastcall game_engine_scoreboard_draw(long player_index, real alpha);

#endif
