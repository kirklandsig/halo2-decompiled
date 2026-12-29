/* Capture the Flag and Assault share rules for carrying, dropping and returning flags and bombs. Each of
   these items has a slot in g_ctf_objective_table (ctf_assault_engine.h), by the team that it belongs to.
   A distributed client is a machine in a network game that leaves these rules to the host. */

#ifndef CTF_ASSAULT_H
#define CTF_ASSAULT_H

#include "base_definitions.h"

/* The slot of an item that belongs to no team. The teams have slots 0 to 7. */
enum { _objective_slot_neutral = 8 };

/* The subtypes of the events (s_event) that tell players what happens to an item. The group of the event is
   _game_event_group_ctf or _game_event_group_assault. Names with objective are for both. */
enum e_ctf_assault_event_subtype
{
	_objective_event_player_ready = 0, /* A player joined. */
	_objective_event_picked_up = 1,
	_objective_event_dropped = 2,
	_objective_event_returned_by_player = 3,
	_objective_event_returned_automatically = 4, /* Its time ran out or it fell out of the level. */
	_objective_event_scored = 5,
	_objective_event_defending_team = 6, /* Names the only team that defends. */
	_objective_event_return_refused = 7,
	_ctf_event_player_near_unattended = 12, /* Somebody comes near an item that lay alone for a while. */
	_ctf_event_score_refused = 13,
	_assault_event_bomb_planted = 13,
	_assault_event_arming_started = 14,
	_assault_event_bomb_armed = 15,
	_assault_event_player_near_unattended = 16
};

/* Status of each flag or bomb in the objective table. The flags are macros to match the original's code. */
enum
{
	k_ctf_slot_away_from_home_bit = 0,
	k_ctf_slot_planted_bit = 1,
	k_ctf_slot_fully_charged_bit = 3
};

#define k_ctf_slot_away_from_home_flag 1
#define k_ctf_slot_planted_flag 2
#define k_ctf_slot_has_eligible_player_nearby_flag 4
#define k_ctf_slot_fully_charged_flag 8

union point3f;

/* Where ctf_find_nearby_goal looks from. */
struct s_ctf_goal_query
{
	point3f const *carrier_position;
};

/* Returns how far a bomb is charged, 0 to 1: its charge time divided by the arming time, using one second
   for a zero setting. A fully charged bomb gives 1 and a bomb without an objective slot gives 0. */
real __fastcall assault_bomb_charge_fraction(long object_index);

/* Resets the timer and the bomb charge and returns the item to its spawn marker if it has one. Does nothing
   without an objective slot. A planted bomb detonates first unless skips_detonation is set or the game is
   ending. If it does so at a target goal, the game tries to award a planter who is still in the game a point.
   Only a return with a spawn marker clears the flags for away from home, planted and fully charged. The one for
   an eligible player nearby stays as it is. */
void __fastcall ctf_return_objective_home(long object_index, bool skips_detonation);

/* Returns a goal marker less than one world unit from the carrier, or NONE. Takes the first match
   per active team and keeps the last matching team's result. Flags need the carrier's own team,
   bombs another team, restricted to the defender in one-sided Assault. */
long __fastcall ctf_find_nearby_goal(s_ctf_goal_query query, long team);

/* Broadcasts a warning that names the player whose score was refused, or whose return was refused if
   is_score_refused is false. Both warnings share a timer for each player slot.
   More than four seconds must pass before the next warning.
   A distributed client sends no warning. */
void __fastcall ctf_warn_action_blocked(long player_index, bool is_score_refused);

/* Returns whether the unit is inside the arming cylinder of another base whose team has players. */
bool __fastcall assault_is_in_arming_zone(long team, long unit_index);

/* Tries to give the player a point for a captured flag or a detonated bomb, and announces the score against
   team even if the point is refused. Only an accepted point counts toward the player's statistics. */
void __fastcall ctf_award_objective_point(long player_index, long team);

/* Plants a bomb for the player at a goal marker: places it, records the planter, starts the fuse (default 10
   seconds), announces it and clears ownership. Without a marker or a slot nothing is planted, but in Assault a bomb
   with a slot earns its planter credit even if marker_index is NONE. */
void __fastcall assault_plant_bomb(long marker_index, long object_index, long player_index);

/* Tells whether a weapon is the bomb of an Assault game. Pass a weapon or NONE, which gives false. The
   kind of the object is not checked. */
bool __fastcall game_engine_is_assault_bomb(long object_index);

/* Returns the part of the arming time that a bomb was charged, 0 to 1, and 0 outside Assault. */
real __fastcall assault_bomb_get_arming_progress(long object_index);

#endif
