/* Campaign allies can turn hostile after repeated incidents and make peace as incidents expire. */

#ifndef GAME_ALLEGIANCES_H
#define GAME_ALLEGIANCES_H

/* Allocates and clears the game state that holds team alliances. */
void game_allegiance_globals_allocate(void);

/* Clears alliances for a new map and puts each team at peace with itself. */
void game_allegiances_reset_for_map(void);

/* Lets one incident of each alliance expire when its timer runs out. Peace returns with the last one. */
void __fastcall game_allegiances_update(void);

/* Tells whether two teams are enemies, which includes allies whose alliance is broken. The game engine
   decides it in multiplayer. A team that is NONE is everyone's enemy. */
bool __fastcall game_is_team_hostile(short team_a, short team_b);

/* Includes broken campaign alliances. In multiplayer returns true for teams that do not oppose
   each other. NONE is never an ally. */
bool __fastcall game_has_team_alliance(short team_a, short team_b);

/* Tells whether two campaign teams are allies whose alliance is broken at the moment. */
bool __fastcall game_allegiance_has_hostile_allies(short team_a, short team_b);

/* Makes peace between two campaign teams. A ninth distinct alliance is ignored. The provokes
   flags select which teams can cause incidents. NONE disables the threshold or the decay timer.
   Renewal clears the count and timer but keeps the slot's last incident time. */
void __fastcall game_allegiance_set(
	short team_a, short team_b, bool team_b_provokes, bool team_a_provokes, short incident_threshold,
	short incident_decay_ticks);

/* Ends a campaign alliance, so that the teams are enemies again. Returns false if they had none. */
bool __fastcall game_allegiance_disband_team_alliance(short team_a, short team_b);

/* Both teams share the incident count and last incident time. Counts a permitted act by team_a
   against team_b only after more than 0.2 seconds, rounded to ticks, since the last counted act.
   Types 0, 1 and 2 add one, add three and subtract one. Returns true at or above an enabled
   threshold, even if the alliance was already broken. */
bool __stdcall game_allegiance_apply_team_provocation(short team_a, short team_b, short incident_type);

/* Postpones decay only for an alliance with incidents, enabled decay and permission for team_a
   to provoke team_b. */
void __fastcall game_allegiance_restart_decay(short team_a, short team_b);

#endif
