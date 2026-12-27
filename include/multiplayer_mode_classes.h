/* Slayer, Oddball and King of the Hill share multiplayer rules and supply their own scoring, markers
   and player bonuses. The game calls them through c_game_engine_interface in game_engine_interface.h.
   The classes also build and apply updates that send shared match settings, game mode state
   and individual player state from the host to clients. */

#ifndef MULTIPLAYER_MODE_CLASSES_H
#define MULTIPLAYER_MODE_CLASSES_H

#include "simulation_types.h"
#include "saved_game_variant_types.h"
#include "base_definitions.h"

struct s_engine_settings;
struct s_player_update;
struct s_replicated_player_state;

/* The default rules occupy the same 51 slots as the interface used by the callers. */
class c_game_engine
{
public:
	/* Return the game type used to select equipment rules. The default is Oddball.
	   Oddball inherits this method. Slayer inherits the default simulation entity type. */
	virtual long get_type();
	virtual bool initialize_for_map() { return false; }
	virtual void dispose_from_map() {}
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

	/* Draw for one view. The game updates each player before calling update for the whole match. */
	virtual void draw_objective_markers(long player_index) {}
	virtual void draw_player_hud(long local_user_index) {}
	virtual void update_player(long player_index) {}
	virtual bool can_pick_up_objective(long player_index, long object_index) { return true; }
	virtual void on_player_at_objective(long player_index, long object_index) {}
	virtual void update() {}

	/* Return the player's target movement speed as a multiple of normal speed.
	   The default is 1. A mode can slow down or speed up an objective carrier. */
	virtual real get_player_speed_multiplier(long player_index);
	virtual long get_objective_top_scorer(long object_index);
	virtual void on_objective_registered(long object_index) {}
	virtual void on_objective_removed(long object_index) {}
	virtual void on_objective_picked_up(long item_index, long unit_index) {}
	virtual void on_objective_dropped(long item_index, long unit_index) {}

	/* Return the number of ticks left in the round after any overtime adjustment.
	   The default returns ticks_remaining unchanged. A mode can extend play into overtime. */
	virtual long get_round_ticks_remaining(long ticks_remaining, bool updates_overtime, bool allows_overtime);

	/* Return the team that comes first when the bases of the map (its team designators) are handed out,
	   or NONE for no preference. */
	virtual long get_first_team() { return NONE; }
	virtual bool teams_are_hostile(short team, short other_team);
	virtual void format_score_column_label(long buffer);
	virtual void on_player_hit(long attacker_index, long player_index, long nonhostile) {}
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long award) {}

	/* Return the event to announce, or NONE to use the usual kill announcement. */
	virtual long get_kill_event(long attacker_index, long victim_index, bool kill_uncredited);
	virtual void add_spawn_influences(long player_index, long list_pointer);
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

	/* Return a notice for the player or NONE. Write true to *allow_override to let a shared
	   message take priority. The caller also checks for a shared message if the result is NONE. */
	virtual long get_player_status_message(long player_index, byte *allow_override);
	virtual bool can_delete_objective(long object_index) { return false; }
	virtual long get_simulation_entity_type();
	virtual void on_authority_transfer();

	/* Clear the shared settings and set every team designator to NONE.
	   Each group of three methods initializes state, builds an update and applies it on a client.
	   The groups cover shared settings, the whole game mode and a single player, in that order.
	   For initialize_mode_state, supply space for the full mode update. The s_engine_settings
	   pointer addresses its first bytes. King of the Hill also stores the hill index and the
	   mask of players in the hill after the shared settings. */
	virtual void initialize_shared_settings(s_engine_settings *settings);

	/* Copy the selected groups that differ from the saved settings into settings.
	   Add their bits to *changed. The mask selects the groups to compare. */
	virtual void build_shared_settings(byte mask, dword *changed, s_engine_settings *settings);

	/* Apply the shared match settings selected by mask and return true.
	   The game finished bit in mask starts the finish countdown regardless of the value sent. */
	virtual bool apply_shared_settings(byte mask, s_engine_settings *settings);

	virtual void initialize_mode_state(long state_size, s_engine_settings *update) {}
	virtual void build_mode_update(dword *flags, long state_size, long update) {}
	virtual bool apply_mode_update(dword flags, long state_size, long update) { return false; }

	virtual void initialize_player_state(long player_slot, long state_size, s_player_update *state);

	/* Build a player update by comparing the requested fields with the saved state.
	   Replace the requested mask with the fields written, or zero for an empty slot.
	   Always write a requested death marker so the client restarts its timer. */
	virtual void build_player_update(
		short player_slot, dword *mask, long state_size, s_replicated_player_state *state);

	/* Apply the selected fields to the player and return true if the slot is occupied.
	   An empty slot rejects the update. */
	virtual bool apply_player_update(short player_slot, dword mask, long state_size, s_player_update *update);

	/* Write the replacement text for a recognized event token and return the character count.
	   The default returns zero, which tells the caller to copy the token itself. */
	virtual long get_event_token_text(long token, long token_length, long event, long destination, long remaining);
};

/* Slayer and Oddball send only the five shared groups of match settings. */
class c_game_engine_shared_updates : public c_game_engine
{
public:
	virtual void initialize_mode_state(long state_size, s_engine_settings *update);
	virtual void build_mode_update(dword *flags, long state_size, long update);
	virtual bool apply_mode_update(dword flags, long state_size, long update);
};

/* Slayer keeps a target for each player and awards points for kills. */
class c_kill_scoring_engine : public c_game_engine_shared_updates
{
public:
	virtual long get_type() { return _match_engine_slayer; }
	virtual bool initialize_for_map();
	virtual void on_player_joined(long player_index);
	virtual void on_player_ready(long player_index);

	/* Updates each matching target index so players keep the same target when that player changes slots. */
	virtual void on_player_index_changed(long old_player_index, long new_player_index);
	virtual void draw_player_hud(long local_user_index);

	/* Apply Slayer points and penalties for a death.
	   The kill award and the bonus for killing a leader can both score. */
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long award);

	/* Return true only for selector 1, as Juggernaut does. */
	virtual bool accepts_selector(long selector);
};

/* Oddball and King of the Hill use the same localized score heading. */
class c_oddball_hill_engine_base : public c_game_engine_shared_updates
{
public:
	virtual void format_score_column_label(long buffer);
};

/* Oddball tracks the balls on the map and scores the time each carrier holds one. */
class c_ball_possession_engine : public c_oddball_hill_engine_base
{
public:
	virtual long get_simulation_entity_type() { return _simulation_entity_oddball_globals; }
	virtual bool initialize_for_map();
	virtual void on_player_ready(long player_index);
	virtual void draw_player_hud(long local_user_index);
	virtual void update_player(long player_index);

	/* Update each ball that has a home marker and replace it if it is missing.
	   In a distributed game the host does this work. */
	virtual void update();
	virtual real get_player_speed_multiplier(long player_index);

	/* Pickup starts the scoring timer. Dropping the ball stops it. */
	virtual void on_objective_picked_up(long item_index, long unit_index);
	virtual void on_objective_dropped(long item_index, long unit_index);
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long award);
	virtual void add_spawn_influences(long player_index, long list_pointer);

	/* Return true if the player has the requested bonus. Ball carriers use the carrier
	   settings. Other players use the shared variant rules. */
	virtual bool player_has_bonus(long player_index, long bonus_type);
	virtual long get_player_status_message(long player_index, byte *allow_override);
};

/* King of the Hill tracks the active hill and the players inside its boundary. */
class c_hill_game_engine : public c_oddball_hill_engine_base
{
public:
	/* Return _match_engine_inactive for equipment placement.
	   As in the original, the hill engine is registered at 4 despite this return value. */
	virtual long get_type() { return _match_engine_inactive; }
	virtual long get_simulation_entity_type() { return _simulation_entity_king_globals; }
	virtual bool initialize_for_map();

	/* Select the initial hill, set the timer for its first move and return true.
	   A move interval of zero seconds keeps the hill in place. */
	virtual bool prepare_round();
	virtual void on_player_ready(long player_index);
	virtual void draw_objective_markers(long player_index);
	virtual void draw_player_hud(long local_user);

	/* Score control of the hill and try to move it when the timer expires.
	   If no other hill is available, restart the timer and keep the current hill.
	   The host sends clients a mask with one bit set for each player inside the hill. */
	virtual void update();
	virtual void update_player(long player_index);
	virtual void on_player_kill(long killer_index, long victim_index, bool kill_uncredited, long award);
	virtual void add_spawn_influences(long player_index, long list_pointer);
	virtual bool player_has_bonus(long player_index, long bonus_type);
	virtual void initialize_mode_state(long state_size, s_engine_settings *state_pointer);
	virtual void build_mode_update(dword *flags, long state_size, long update_address);

	/* Apply the selected hill settings on the client and return true if the shared
	   settings succeed or none are requested. Update the hill and its occupants
	   as requested. Rebuild the boundary only when the hill index changes. */
	virtual bool apply_mode_update(dword flags, long state_size, long update_address);
};

#endif
