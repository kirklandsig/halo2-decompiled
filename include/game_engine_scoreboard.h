/* The multiplayer scoreboard and the HUD around it, including player names, voice and activity markers,
   objective warnings, the round clock and the prompt to remove a teammate for betrayal. */

#ifndef GAME_ENGINE_SCOREBOARD_H
#define GAME_ENGINE_SCOREBOARD_H

#include "base_definitions.h"

enum { k_scoreboard_score_label = 0x8000102 };

/* Column widths in pixels. Player rows reserve room for an icon between place and name. */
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

/* The HUD stays visible until the scoreboard finishes opening, a quarter of a second after it starts. */
bool __fastcall game_engine_can_draw_hud(long player_index);

/* Returns 2 for distributed simulation in game types 1 through 4 and 7 through 9.
   Returns 1 for synchronous simulation in all other game types. */
long __fastcall game_variant_get_simulation_kind(s_game_variant_type_view const *variant);

/* Copies a multiplayer string into a buffer of 256 wide characters. A missing string gives empty text.
   Without the tag, its string list or a loaded language table, the buffer stays as it is. */
void __fastcall game_engine_get_localized_text(long string_handle, word *buffer);

/* Tells whether an object is the bomb of an Assault game (game type 9). */
bool __fastcall game_engine_is_assault_bomb(long object_index);

/* Returns the part of the arming time that a bomb was charged, 0 to 1, and 0 outside Assault. */
real __fastcall assault_bomb_get_arming_progress(long object_index);

/* The overlay releases the blackout when geometry arrives or after more draws of this view
   than there are ticks in three seconds. */
bool __fastcall game_engine_is_blackout_held(long user_index);

void __fastcall array_fill_sixteen_longs(long *values, long value);

/* Writes a time as minutes and seconds, with a space in place of 0 minutes. */
void __fastcall game_engine_format_time(long seconds, word *text);

/* All machines count down the death marker. Except on distributed clients, the next activity
   takes over for half a second when the current one expires. The host sends waypoint changes. */
void __fastcall player_marker_update(long player_index);

/* Keeps the teammate who betrayed a player, for the prompt, and tells the clients. Only the first one
   counts until the player lives again. */
void __fastcall game_engine_record_betrayer(long player_index, long betrayer_player_index);

/* Starts a ten-second prompt when the victim is dead and the betrayer is active, still in the game
   and on another machine. Writes the betrayer's index only while the prompt is available.
   The timer resets when either player no longer meets these conditions. */
bool __fastcall game_engine_has_betrayal_prompt(long player_index, long *betrayer_player_index);

/* Returns the player with the shortest uninterrupted run of audible speech for this local user. Only runs
   of 4 through 32766 ticks qualify. Returns NONE if no player qualifies. */
long __fastcall voice_get_recent_talker(long user_index);

/* Counts for each local user the ticks in a row that each player of another machine has been heard
   talking. The counts of silent players and of users without a player go back to 0. */
void __fastcall voice_update_talking_frames(void);

/* Returns the ticks left including overtime. With announce_changes set, updates overtime and
   announces the first adjustment until an unadjusted reading resets the announcement. */
long __fastcall game_engine_round_ticks_remaining(bool announce_changes);

/* Ignoring height, tests for a player within 10 units moving faster than 1.5 units per second
   and less than 15 degrees off a direct approach. */
bool __fastcall object_has_approaching_player(long object_index);

/* Fades the target name in or switches names in quarter-second steps. Looking away fades it out in a second. */
void __fastcall player_name_update_target_fade(long player_index);

/* Outside distributed client mode, shows one activity for half a second and queues one more.
   A third distinct activity brings the queued one forward unless the current one is damage.
   State zero clears both. */
void __fastcall player_marker_set_activity(long player_index, char state);

/* player_index identifies the betrayer. Announces the boot request with event 0x26 before looking up
   the betrayer's machine. Only the session host can remove that machine from the game. */
void __fastcall game_engine_boot_player(long player_index);

/* Tests the item's carried position against the first kill plane. A zero height disables the test. The
   item index check rejects zero and lets NONE through. */
bool __fastcall item_is_below_kill_plane(long item_index);

/* Builds the board at the requested opacity, draws icons and row backgrounds, then connection bars and text.
   The local player's row gets a border. */
void __fastcall game_engine_scoreboard_draw(long player_index, real alpha);

#endif
