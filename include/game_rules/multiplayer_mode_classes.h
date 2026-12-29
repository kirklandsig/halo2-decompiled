/* The rules of a multiplayer match as classes. c_game_engine has the default rules. Each game type inherits them and
   overrides what it plays differently.
   Slayer, Oddball and King of the Hill are declared below it. The other classes stand elsewhere: Capture the Flag and
   Assault in ctf_assault_engine.h, Juggernaut in juggernaut.cpp and Territories in hill_and_territories.cpp.
   The game calls the rules of the current match through c_game_engine_interface, and game_engine_interface.h
   describes more of the methods. The last group of methods sends changes of the match from the host to the clients. */

#ifndef MULTIPLAYER_MODE_CLASSES_H
#define MULTIPLAYER_MODE_CLASSES_H

#include "simulation_types.h"
#include "saved_game_variant_types.h"
#include "base_definitions.h"

struct s_match_state_update;
struct s_player_update;
struct s_replicated_player_state;

/* The default rules of a match. A method with an empty body does nothing unless a game type overrides it.
   g_game_engine_table holds these objects as c_game_engine_interface pointers, so the 51 virtual methods stand in the
   same order there. Some parameter types and the return type of apply_shared_update differ. */
class c_game_engine
{
public:
	/* Return the game type (e_match_engine) used to select equipment rules. The default is Oddball, which inherits
	   this method. Slayer inherits the default of get_simulation_entity_type instead. */
	virtual long get_type();
	virtual bool set_up_for_map() { return false; }
	virtual void clean_up_after_map() {}
	virtual bool prepare_round();

	/* Tell whether the map has what the mode needs at a base before teams are assigned to bases. */
	virtual bool can_use_base(long base_index) { return true; }
	virtual void on_player_joined(long player_index) {}
	virtual void on_player_ready(long player_index) {}
	virtual void on_player_left(long player_index) {}
	virtual void on_player_returned(long player_index) {}
	virtual void on_player_index_changed(long old_player_index, long new_player_index) {}
	virtual void on_player_team_changed(long player_index) {}

	/* Does nothing. No mode overrides this method and nothing calls it, so its purpose is unknown. */
	virtual void callback_11() {}
	virtual void on_game_started() {}

	/* The first method draws the marks of the mode in the world, such as the ring around the hill. The second draws
	   those on the HUD of one local player. The game calls update_player for each player before it calls update
	   for the whole match. */
	virtual void draw_objective_markers(long player_index) {}
	virtual void draw_player_hud(long local_user_index) {}
	virtual void update_player(long player_index) {}
	virtual bool can_pick_up_objective(long player_index, long object_index) { return true; }
	virtual void on_player_at_objective(long player_index, long object_index) {}
	virtual void update() {}

	/* Return the player's target movement speed as a multiple of normal speed.
	   The default is 1. A mode can slow down or speed up an objective carrier. */
	virtual real get_player_speed_multiplier(long player_index);

	/* Returns the recorded top scorer of a flag or bomb, the player with the most kills on its team or among all players
	   for a neutral one. The default and the other modes return NONE. */
	virtual long get_objective_top_scorer(long object_index);
	virtual void on_objective_registered(long object_index) {}
	virtual void on_objective_removed(long object_index) {}
	virtual void on_objective_picked_up(long item_index, long unit_index) {}
	virtual void on_objective_dropped(long item_index, long unit_index) {}

	/* Return the number of ticks left in the round after any overtime adjustment.
	   The default returns ticks_remaining unchanged. A mode can extend play into overtime. */
	virtual long get_round_ticks_remaining(long ticks_remaining, bool updates_overtime, bool allows_overtime);

	/* Return the first team to consider when assigning bases (team designators).
	   NONE starts at team zero. */
	virtual long get_first_team() { return NONE; }
	virtual bool teams_are_hostile(short team, short other_team);

	/* Copies the localized heading of the score column to the word * in buffer_address. There must be room for
	   k_localized_text_capacity wide characters. */
	virtual void format_score_column_label(long buffer_address);

	/* Does nothing, since no mode overrides it. The game calls it when a hit on a player names an attacker
	   and the sum of shield and body damage exceeds k_real_epsilon. An invalid attacker becomes NONE.
	   It passes nonhostile as a bool. */
	virtual void on_player_hit(long attacker_index, long player_index, long nonhostile) {}

	/* Scores a player's death by the rules of the game type. killer can be NONE. kill_uncredited is true if there is a
	   killer whose team is not hostile to the victim's, as in a betrayal. kill_award is a code for what set the
	   kill apart, such as a headshot or a streak (_kill_award_... in game_engine_shared_rules.cpp), or NONE. */
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award) {}

	/* Return the event to announce, or NONE to use the usual kill announcement. */
	virtual long get_kill_event(long attacker_index, long victim_index, bool kill_uncredited);

	/* Adds places that make the spawn points near them more or less likely for this player, such as a hill or a ball.
	   list_pointer is the address of an s_spawn_influence_list. */
	virtual void add_spawn_influences(long player_index, long list_pointer);

	/* Returns true if the s_spawn_zone at spawn_zone_address counts for this player now. A zone of Capture the Flag or
	   Assault can depend on a flag or bomb being at home or away. */
	virtual bool meets_objective_conditions(long player_index, long spawn_zone_address) { return true; }

	/* Return true if the game mode accepts the selector.
	   Slayer and Juggernaut accept 1. Capture the Flag and Assault accept 0.
	   The other modes accept none. Nothing calls the method, so what a selector stands for is unknown. */
	virtual bool accepts_selector(long selector) { return false; }

	/* Return true if the player has the requested bonus.
	   bonus_type selects camouflage, extra damage or damage resistance from e_player_bonus.
	   The default reads the same variant rules for every player. */
	virtual bool player_has_bonus(long player_index, long bonus_type);
	virtual void on_round_state_changed(long round_state);

	/* Return a notice for the player or NONE. Write true to *allow_shared_message to let a shared
	   message take priority. The caller also checks for a shared message if the result is NONE. */
	virtual long get_player_status_message(long player_index, byte *allow_shared_message);

	/* Returns true if the cleanup of the map may delete this flag, bomb or ball. No mode overrides the default, so it
	   never does. */
	virtual bool can_delete_objective(long object_index) { return false; }

	/* Returns the type of the simulation entity, the record through which the host sends the mode's updates to the
	   clients. The default is Slayer's. */
	virtual long get_simulation_entity_type();

	/* Restores what the game type needs when this machine takes over the match as host or resumes it alone. */
	virtual void on_authority_transfer();

	/* The remaining methods but the last carry changes from the host to the clients, for the settings that all modes
	   share, for the mode and for one player. In each group the first method fills in the starting state, the second
	   collects on the host what has changed since and the third applies it on a client. Sizes are in bytes. */

	/* Clear the shared state and set the team at every base to NONE. */
	virtual void initialize_shared_state(s_match_state_update *update);

	/* Copy the selected groups that differ from the last update into update.
	   Add their bits to *changed. The mask selects the groups to compare. */
	virtual void build_shared_update(byte mask, dword *changed, s_match_state_update *update);

	/* Apply the groups of the shared state selected by mask and return true.
	   The game finished bit in mask starts the countdown once, regardless of the value sent. */
	virtual bool apply_shared_update(byte mask, s_match_state_update *update);

	/* These three fill in, collect and apply the state of the mode. It starts with s_match_state_update, and update points
	   to the whole of it. King of the Hill adds the hill index and the occupant mask. update_address is the same
	   pointer as a long. build_mode_update replaces *flags with the bits of what it wrote. apply_mode_update returns
	   true if the mode accepts the update. */
	virtual void initialize_mode_state(long state_size, s_match_state_update *update) {}
	virtual void build_mode_update(dword *flags, long state_size, long update_address) {}
	virtual bool apply_mode_update(dword flags, long state_size, long update_address) { return false; }

	/* Sets the speed factor to 1, the betrayer to NONE and every other field to zero. */
	virtual void initialize_player_state(long player_slot, long state_size, s_player_update *state);

	/* Compare requested fields with the saved state. Replace the mask with the fields
	   written, or zero for an empty or invalid slot. Always write a requested death
	   marker for an occupied slot so the client restarts its timer. */
	virtual void build_player_update(
		short player_slot, dword *mask, long state_size, s_replicated_player_state *state);

	/* Apply the selected fields to the player and return true if the slot is occupied.
	   An empty slot rejects the update. */
	virtual bool apply_player_update(short player_slot, dword mask, long state_size, s_player_update *update);

	/* Writes the text for a token of a match message, such as #territory_name, and returns its length in wide characters.
	   The default returns zero, which tells the caller to copy as much of the token as fits.
	   Territories returns remaining if formatting fails.
	   The addresses are those of the token and the destination, both wide characters, and of the s_event. remaining
	   is the room left at the destination. */
	virtual long get_event_token_text(
		long token_address, long token_length, long event_address, long destination_address, long remaining);
};

/* Sends the state that all modes share as the whole update of the mode. It comes in five groups: the teams, the
   round state, the end of the game, the round number and the round timer. Slayer and Oddball need no more. */
class c_game_engine_shared_updates : public c_game_engine
{
public:
	virtual void initialize_mode_state(long state_size, s_match_state_update *update);
	virtual void build_mode_update(dword *flags, long state_size, long update_address);
	virtual bool apply_mode_update(dword flags, long state_size, long update_address);
};

/* Slayer awards points for kills and tracks an optional target for each player. */
class c_kill_scoring_engine : public c_game_engine_shared_updates
{
public:
	virtual long get_type() { return _match_engine_slayer; }
	virtual bool set_up_for_map();
	virtual void on_player_joined(long player_index);
	virtual void on_player_ready(long player_index);

	/* Updates each matching target index so players keep the same target when that player changes slots. */
	virtual void on_player_index_changed(long old_player_index, long new_player_index);
	virtual void draw_player_hud(long local_user_index);

	/* Score a Slayer death except on distributed clients. If the victim has left,
	   skip the base kill score or penalty but keep the death penalty.
	   A kill award and a leader kill can both earn bonuses. */
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award);

	/* Return true only for selector 1, as Juggernaut does. */
	virtual bool accepts_selector(long selector);
};

/* The common base of Oddball and King of the Hill. It gives both the same localized score heading. */
class c_oddball_hill_engine_base : public c_game_engine_shared_updates
{
public:
	virtual void format_score_column_label(long buffer_address);
};

/* Oddball tracks the balls on the map and counts each full second of possession, even without a score. */
class c_ball_possession_engine : public c_oddball_hill_engine_base
{
public:
	virtual long get_simulation_entity_type() { return _simulation_entity_oddball_globals; }
	virtual bool set_up_for_map();
	virtual void on_player_ready(long player_index);
	virtual void draw_player_hud(long local_user_index);
	virtual void update_player(long player_index);

	/* Update each ball the variant calls for that has a home marker.
	   Try to create it if its objective entry is missing. The host does this in distributed games. */
	virtual void update();
	virtual real get_player_speed_multiplier(long player_index);

	/* Pickup starts the ball's scoring timer. Dropping the ball stops it. */
	virtual void on_objective_picked_up(long item_index, long unit_index);
	virtual void on_objective_dropped(long item_index, long unit_index);

	/* Counts credited kills of ball carriers and by ball carriers for the results. They earn no points. */
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award);
	virtual void add_spawn_influences(long player_index, long list_pointer);

	/* Return true if the player has the requested bonus. Ball carriers use the carrier
	   settings. Other players use the shared variant rules. */
	virtual bool player_has_bonus(long player_index, long bonus_type);
	virtual long get_player_status_message(long player_index, byte *allow_shared_message);
};

/* King of the Hill tracks the active hill and the players inside its boundary. */
class c_hill_game_engine : public c_oddball_hill_engine_base
{
public:
	/* Return _match_engine_inactive for equipment placement. The original does so too, although
	   g_game_engine_table has this object at _match_engine_king_of_the_hill. The game uses the inactive type
	   number for map items and starting weapons. The engine is still active, so wildcard entries also match. */
	virtual long get_type() { return _match_engine_inactive; }
	virtual long get_simulation_entity_type() { return _simulation_entity_king_globals; }
	virtual bool set_up_for_map();

	/* Select hill zero, set its timer and return true even without a usable boundary.
	   A move interval of zero seconds keeps the hill in place. */
	virtual bool prepare_round();
	virtual void on_player_ready(long player_index);
	virtual void draw_objective_markers(long player_index);
	virtual void draw_player_hud(long local_user_index);

	/* Runs the hill for one tick. Does nothing on a distributed client or once the finish countdown has started.
	   Records one bit per player inside the hill before scoring control and trying to move it.
	   When the timer expires, restart it and request a hill index update even if the hill stays put.
	   The host sends changes in the occupant mask to clients. */
	virtual void update();
	virtual void update_player(long player_index);

	/* Counts credited kills of players in the hill and by players in it for the results. They earn no points. */
	virtual void on_player_kill(long killer_index, long victim_index, bool kill_uncredited, long kill_award);
	virtual void add_spawn_influences(long player_index, long list_pointer);
	virtual bool player_has_bonus(long player_index, long bonus_type);
	virtual void initialize_mode_state(long state_size, s_match_state_update *mode_update);
	virtual void build_mode_update(dword *flags, long state_size, long update_address);

	/* Apply the requested hill index and occupant mask on the client. Return true if the
	   shared update succeeds or none is requested. Try to rebuild the boundary only
	   when the hill index changes. Failure to rebuild it does not affect the result. */
	virtual bool apply_mode_update(dword flags, long state_size, long update_address);
};

#endif
