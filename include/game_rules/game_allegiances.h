/* Defines campaign alliances and the tests for allies and enemies in campaign and multiplayer games.
   Most names here call an alliance an allegiance.
   Killing an actor on an allied team can count as one or three incidents.
   Campaign allies can turn hostile after repeated incidents and make peace as incidents expire.
   A broken alliance still counts as an alliance, but the teams are hostile.
   In multiplayer the active game engine decides which teams oppose each other. A game engine is the rules
   of one multiplayer game type, such as Slayer. */

#ifndef GAME_ALLEGIANCES_H
#define GAME_ALLEGIANCES_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_allegiance_team_count = 16,
	k_maximum_game_allegiances = 8,
	k_allegiance_word_count = k_allegiance_team_count * k_allegiance_team_count / 32
};

/* What an act against an ally does to the incident count of the alliance. */
enum e_allegiance_incident
{
	_incident_single = 0, /* adds one */
	_incident_triple = 1, /* adds three */
	_incident_subtract_one = 2
};

/* An alliance between two campaign teams.
   Both teams share one incident count. A provocation can add one or three, or subtract one.
   At incident_threshold the teams become hostile but remain allies.
   The count falls by one when the decay timer expires after incident_decay_ticks ticks.
   A counted provocation restarts the timer. While the count is positive, a hit on an allied
   actor by a team allowed to provoke it also restarts the timer.
   NONE disables the corresponding threshold or timer.
   The provokes flags tell which teams can cause incidents.
   Breaking, restoring or removing the alliance sets changed. game_allegiance_set clears it. Nothing reads it. */
struct s_team_alliance
{
	short team_a;
	short team_b;
	short incident_threshold;
	short incident_decay_ticks;
	bool team_b_provokes;
	bool team_a_provokes;
	bool broken;
	bool changed;
	short incidents;
	short decay_timer;
	long last_incident_time;
};

/* The current alliances and two tables with a bit for each pair of teams. The bit number is the first team
   times k_allegiance_team_count plus the second team. An alliance sets or clears the bits of both orders.
   A set bit in ally_bits means that the teams are allies, even while their alliance is broken.
   A set bit in peace_bits means that they are not enemies. */
struct s_game_allegiance_globals
{
	short allegiance_count;
	byte unknown02[2];
	s_team_alliance allegiances[k_maximum_game_allegiances];
	dword ally_bits[k_allegiance_word_count];
	dword peace_bits[k_allegiance_word_count];
};
CHECK_OFFSET(s_game_allegiance_globals, ally_bits, 0xa4);
CHECK_OFFSET(s_game_allegiance_globals, peace_bits, 0xc4);
CHECK_SIZE(s_game_allegiance_globals, 0xe4);

extern s_game_allegiance_globals *g_game_allegiance_globals;

/* Allocates and clears the game state that holds team alliances. */
void game_allegiance_globals_allocate(void);

/* Clears alliances for a new map and puts each team at peace with itself. */
void game_allegiances_reset_for_map(void);

/* Lets one incident of each alliance expire when its timer runs out. Peace returns with the last one. */
void __fastcall game_allegiances_update(void);

/* Tells whether two teams are enemies, which includes allies whose alliance is broken. The game engine
   decides it in multiplayer. A team that is NONE is everyone's enemy. */
bool __fastcall game_is_team_hostile(short team_a, short team_b);

/* Tells whether two teams are allies, also while their alliance is broken. In multiplayer all teams that do not
   oppose each other are allies. A team that is NONE has no allies. */
bool __fastcall game_has_team_alliance(short team_a, short team_b);

/* Tells whether two campaign teams are allies whose alliance is broken at the moment. */
bool __fastcall game_allegiance_has_hostile_allies(short team_a, short team_b);

/* Creates or renews the alliance between two campaign teams and puts them at peace.
   A ninth distinct alliance is ignored. The provokes flags select which teams can cause incidents.
   NONE disables the threshold or the decay timer.
   Renewal clears the count and timer but keeps the slot's last incident time. */
void __fastcall game_allegiance_set(
	short team_a, short team_b, bool team_b_provokes, bool team_a_provokes, short incident_threshold,
	short incident_decay_ticks);

/* Ends a campaign alliance and returns true if it removes one. The teams become enemies again.
   Returns false if they had no alliance. */
bool __fastcall game_allegiance_disband_team_alliance(short team_a, short team_b);

/* Counts an act of team_a against its ally team_b as an incident. Returns true only if the act counts and
   the incidents reach an enabled threshold, which breaks the peace.
   An act counts only if the alliance's provokes flag for team_a is set. Both teams share the count and last
   incident time.
   An act is ignored unless more than 0.2 seconds, rounded to ticks, have passed since the last counted act.
   incident_type is one of e_allegiance_incident. A count at or above the threshold qualifies even if the
   alliance was already broken. */
bool __stdcall game_allegiance_apply_team_provocation(short team_a, short team_b, short incident_type);

/* Restarts the decay timer of the alliance after team_a hurts team_b, which postpones the next decrease
   of the incident count. Does this only for an alliance with incidents, enabled decay and permission
   for team_a to provoke team_b. */
void __fastcall game_allegiance_restart_decay(short team_a, short team_b);

/* Asks the active game engine whether two teams are enemies. False if no engine is active. */
bool __fastcall game_engine_is_opposing_team(short team, short other_team);

#endif
