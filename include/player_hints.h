/* The control hints shown to local players: records what each player does, chooses the hint to show, and
   keeps in the player's profile how often each hint was followed. */

#ifndef PLAYER_HINTS_H
#define PLAYER_HINTS_H

#include "base_definitions.h"

struct s_player_hint_definition;
struct s_player_request_history_entry;
struct s_player_action;

/* Notes for one second that a player used a device, which fulfils the hint for it. */
void __fastcall player_hint_on_device_use(long player_index);

/* Notes for one second that a player picked up a grenade, so that the grenade hint can be shown. */
void __fastcall player_hint_on_grenade_pickup(long player_index);

/* Returns the text identifier for a hint or zero if the HUD has no such entry. */
long __fastcall player_hint_get_string_id(long index);

/* Returns the HUD settings for a hint index or null if the table or entry is missing. */
s_player_hint_definition *__fastcall player_hint_get_definition(long index);

/* Adds a unit request and its result to the history of the local player who controls the unit. */
void __fastcall player_request_record_unit_action(long player_index, long type, byte result);

/* Tells whether one of the four recorded requests has the given type and is younger than the limit in
   ticks. */
bool __fastcall player_request_is_recent(s_player_request_history_entry *entries, long type, long age_limit);

/* Tells whether a local player has completed a hint, so that it is not shown again. */
bool __fastcall player_hint_is_complete(long player, long index);

/* Returns the progress of a hint for a local player, from 0 to 3, or 0 for player -1. */
long __fastcall player_hint_get_progress(long player, long index);

/* Saves the last two actions and tracks interaction attempts. Outside a seat, each action requesting a
   different main hand slot counts as a switch. Two seconds without another request reset the count. */
void __fastcall player_hint_record_action(long player_index, s_player_action *source);

/* Tells whether a unit sits in the driver's seat of a vehicle in the given hint group.
   With any_nonzero, any nonzero group also qualifies. */
bool __fastcall player_drives_vehicle_for_hint(long object_index, long type, bool any_nonzero);

/* Skips players without a controller. For each remaining player, load hint progress from the profile or
   clear it if no profile is available. Only incomplete hints can start again. */
void __fastcall player_hint_state_load_profiles();

/* Updates enabled hints except on Heroic and Legendary in campaign. */
void __fastcall player_hint_update(long player_index);

/* Saves hint progress only if the same profile is still in the slot. */
void __stdcall player_hint_state_save_profiles(dword flush);

#endif
