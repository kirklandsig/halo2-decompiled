/* The control hints shown to local players. The game watches their actions and saves progress
   in each profile. Notifications for players without a local user do nothing. */

#ifndef PLAYER_HINTS_H
#define PLAYER_HINTS_H

#include "base_definitions.h"

struct s_player_hint_definition;
struct s_player_request_history_entry;
struct s_player_action;

/* Notes for one second that a player tried to use a device, which fulfills the hint for it even if the
   device refuses. */
void __fastcall player_hint_on_device_use(long player_index);

/* Notes for one second that a player touched a grenade that fits in the inventory, so that the grenade hint
   can be shown. A distributed client notes it before the host has handed over the grenade. */
void __fastcall player_hint_on_grenade_pickup(long player_index);

/* Returns the text identifier for a hint or zero if the HUD has no such entry. */
long __fastcall player_hint_get_string_id(long index);

/* Returns the HUD settings for a hint index or null if the table or entry is missing. */
s_player_hint_definition *__fastcall player_hint_get_definition(long index);

/* Adds a unit request and its result to the history of the local player who controls the unit.
   A request asks the unit for an action, such as leaving a vehicle. request_type is an e_unit_request_type
   (unit_request_dispatch.h). The hints for entering, leaving and boarding a vehicle read the history. */
void __fastcall player_request_record_unit_action(long player_index, long request_type, byte result);

/* Tells whether one of the four recorded requests has the given type and is younger than the limit in
   ticks. A rejected request also counts. */
bool __fastcall player_request_is_recent(s_player_request_history_entry *entries, long request_type, long age_limit);

/* Tells whether a local player has completed a hint. Returns false if local_index is NONE. */
bool __fastcall player_hint_is_complete(long local_index, long hint_index);

/* Returns the local player's progress for a hint, from 0 to 3. A value of 3 means complete,
   even if the goal requires only one success. Returns 0 if local_index is NONE. */
long __fastcall player_hint_get_progress(long local_index, long hint_index);

/* Saves the last two actions and tracks interaction attempts and weapon switches.
   Outside a seat, a request for a primary slot other than the unit's desired primary slot
   counts as a switch, even during a switch. Two seconds without another such request
   reset the count. */
void __fastcall player_hint_record_action(long player_index, s_player_action *source);

/* Returns true if the unit can steer its vehicle and the vehicle belongs to the requested
   hint group. The vehicle definition selects a group of control prompts with its hint_type
   field. See e_vehicle_hint_type in vehicle_tag_definition.h.
   With any_nonzero, any nonzero group also qualifies. */
bool __fastcall player_drives_vehicle_for_hint(long unit_index, long hint_type, bool any_nonzero);

/* Restores each local player's hint progress from the profile signed in on the player's controller, or clears
   it if there is none. Skips players without a controller. Only incomplete hints can start again. */
void __fastcall player_hint_state_load_profiles();

/* Advances timers and chooses one control hint. The priority hint for the light or
   camouflage button wins the tick it starts. Otherwise lower indices take precedence.
   Skips disabled hints and campaign play on Heroic or Legendary. */
void __fastcall player_hint_update(long player_index);

/* Saves each local player's hint progress to the profile it came from. Updates only slots
   still holding that profile. A zero flush defers the write during play. A nonzero flush
   also saves changes left pending by an earlier update. */
void __stdcall player_hint_state_save_profiles(dword flush);

/* Records the request type and result at the current tick in the oldest of four slots. Ties go to
   the first slot with that time. */
void __fastcall player_request_history_record(s_player_request_history_entry *entries, short request_type, byte result);

#endif
