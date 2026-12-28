/* This interface declares the multiplayer rules that the game calls through g_game_engine_table.
   The table points to objects derived from c_game_engine in multiplayer_mode_classes.h.
   That class supplies the default rules and declares the same 51 virtual methods in the same order.
   The inline bodies here do not supply those defaults.
   To keep the same code in the port, callers pass nonhostile as bool and player slots as longs,
   and read the shared settings result as a byte. */

#ifndef GAME_ENGINE_INTERFACE_H
#define GAME_ENGINE_INTERFACE_H

#include "simulation_types.h"
#include "base_definitions.h"

struct s_engine_settings;
struct s_player_update;
struct s_replicated_player_state;

/* Bonuses that the game variant can give every player. A game mode can give different
   bonuses to an objective carrier, a hill occupant or the juggernaut. */
enum e_player_bonus
{
	_player_bonus_camouflage = 1,
	_player_bonus_extra_damage = 2,
	_player_bonus_damage_resistance = 3
};

/* The match selects one entry by engine_index. Each game type handles its own objectives and scoring. */
class c_game_engine_interface
{
public:
	/* Returns the game type for equipment rules and scoring display.
	   King of the Hill (slot 4) returns _match_engine_inactive. */
	virtual long get_type() { return 0; }
	/* Initializes the game mode for the map and returns true on success.
	   Returning false leaves the map without a game engine. */
	virtual bool initialize_for_map() { return false; }
	virtual void dispose_from_map() {}
	/* Prepares a new round. All game modes return true. */
	virtual bool prepare_round() { return false; }
	/* Returns true if the game mode can use this base on the map.
	   The game checks each designator (base number) before it assigns teams to bases. */
	virtual bool can_use_base(long base_index) { return false; }

	virtual void on_player_joined(long player_index) {}
	/* Gives the game mode a chance to send its opening announcements to the player
	   whose machine is ready to receive them. */
	virtual void on_player_ready(long player_index) {}
	virtual void on_player_left(long player_index) {}
	virtual void on_player_returned(long player_index) {}
	virtual void on_player_index_changed(long old_player_index, long new_player_index) {}
	virtual void on_player_team_changed(long player_index) {}
	/* Does nothing. No game type overrides this callback in slot 11 and nothing calls it.
	   Its intended purpose is unknown. */
	virtual void callback_11() {}

	/* Sets up objectives once the round is active, on clients as well as the host.
	   The distributed host first tries to create the match entities. */
	virtual void on_game_started() {}
	virtual void draw_objective_markers(long player_index) {}
	/* Draws the game mode's markers on the heads-up display for one local user.
	   The default draws nothing. */
	virtual void draw_player_hud(long local_user_index) {}
	virtual void update_player(long player_index) {}
	virtual bool can_pick_up_objective(long player_index, long object_index) { return true; }
	virtual void on_player_at_objective(long player_index, long object_index) {}
	/* Updates match objectives and scoring once per running tick after update_player calls. */
	virtual void update() {}
	/* Returns the player's target movement speed as a multiple of normal speed.
	   A multiplier of 1 gives normal movement speed. */
	virtual real get_player_speed_multiplier(long player_index) { return 0.0f; }

	/* Returns the objective's saved player index or NONE. Capture the Flag and Assault
	   use the most kills on the item's team, or among all players for a neutral item. */
	virtual long get_objective_top_scorer(long object_index) { return NONE; }
	virtual void on_objective_registered(long object_index) {}
	virtual void on_objective_removed(long object_index) {}
	virtual void on_objective_picked_up(long object_index, long unit_index) {}
	virtual void on_objective_dropped(long object_index, long unit_index) {}

	/* Returns the round clock in ticks after any overtime adjustment. */
	virtual long get_round_ticks_remaining(long ticks, bool updates_overtime, bool allows_overtime) { return 0; }
	/* Returns the first team to consider when assigning bases. NONE starts the search at team zero.
	   The search skips teams that are not in play. */
	virtual long get_first_team() { return 0; }
	virtual bool teams_are_hostile(short team, short other_team) { return false; }
	virtual void format_score_column_label(long buffer_address) {}
	virtual void on_player_hit(long attacker_index, long player_index, bool nonhostile) {}
	/* Applies the game mode's scoring and medal rules when a player dies. killer can be NONE.
	   kill_uncredited is true when there is a killer and the teams are nonhostile, including suicides on a team.
	   kill_award is the kill bonus code (0 to 14) or NONE. */
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award) {}
	/* Returns the announcement for this kill or NONE to use the shared rules. */
	virtual long get_kill_event(long killer, long victim, bool kill_uncredited) { return 0; }
	virtual void add_spawn_influences(long player_index, long list_pointer) {}
	/* Returns true if the objective rules allow this player to use the given s_spawn_zone. */
	virtual bool meets_objective_conditions(long player_index, long spawn_zone_address) { return true; }
	/* Returns true if the game mode accepts the selector. Capture the Flag and Assault accept 0.
	   Slayer and Juggernaut accept 1. What the selector represents is unknown. */
	virtual bool accepts_selector(long selector) { return false; }
	/* Returns true if the player has the requested bonus.
	   Bonuses are camouflage (1), extra damage (2) and damage resistance (3). */
	virtual bool player_has_bonus(long player_index, long bonus_type) { return false; }
	virtual void on_round_state_changed(long round_state) {}
	/* Returns a status message or NONE to try a shared message.
	   Set *allow_shared_message nonzero to give a shared message precedence. */
	virtual long get_player_status_message(long player_index, byte *allow_shared_message) { return 0; }
	virtual bool can_delete_objective(long object_index) { return false; }
	/* Returns the entity type for the game mode, or NONE if it needs no entity. */
	virtual long get_simulation_entity_type() { return _simulation_entity_slayer_globals; }
	virtual void on_authority_transfer() {}

	/* Clears the shared settings and sets the team at each base to NONE.
	   Each group of three methods sets the initial state for comparison, collects requested changes
	   and applies them on a client. The groups cover shared settings, the whole game mode and one player.
	   Sizes are in bytes.
	   initialize_mode_state receives the full mode update through s_game_type_state_prefix *. Each mode treats
	   its first bytes as s_engine_settings. initialize_player_state receives an s_player_update
	   through real *. build_shared_settings adds bits to *changed. The mode and player builds
	   replace the requested mask in *flags or *mask with the fields written.
	   apply_shared_settings returns a nonzero byte when it accepts the settings. The shared rules
	   always accept them. apply_mode_update returns true when the mode accepts the update.
	   apply_player_update returns true if the player slot is occupied. An empty slot rejects the update. */
	virtual void initialize_shared_settings(s_engine_settings *settings) {}
	virtual void build_shared_settings(byte mask, dword *changed, s_engine_settings *settings) {}
	virtual byte apply_shared_settings(byte mask, s_engine_settings *settings) { return 0; }

	virtual void initialize_mode_state(long state_size, s_game_type_state_prefix *state) {}
	virtual void build_mode_update(dword *flags, long state_size, long update_address) {}
	virtual bool apply_mode_update(dword flags, long state_size, long update_address) { return false; }

	virtual void initialize_player_state(long player_slot, long state_size, real *state) {}
	virtual void build_player_update(
		long player_slot, dword *mask, long state_size, s_replicated_player_state *state) {}
	virtual bool apply_player_update(
		long player_slot, dword mask, long state_size, s_player_update *update) { return false; }

	/* Writes replacement text for a message token and returns its length in wide characters.
	   Unknown tokens give zero, so the caller copies as much of the token as fits.
	   Territories returns remaining on formatting failure. Both lengths count wide characters. */
	virtual long get_event_token_text(
		long token_address, long token_length, long event_address, long destination_address, long remaining) { return 0; }
};

#endif
