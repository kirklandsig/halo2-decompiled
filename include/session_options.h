/* The game checks session settings and the roster. */

#ifndef SESSION_OPTIONS_H
#define SESSION_OPTIONS_H

struct s_session_options;

/* Machines and active player IDs must be unique. */
bool __stdcall session_options_are_valid(const s_session_options *options);

/* Two games must agree on the map, session type, tick rate and occupied local player indices. Campaign
   games also compare difficulty and co-op play. Multiplayer games compare the rules. */
bool __stdcall session_options_match(const s_session_options *first, const s_session_options *second);

/* The game picks connected controllers first and fills any remaining places with unused indices. It sorts
   the chosen indices before assigning players to slots on the local machine. */
void __stdcall session_options_add_local_players(long count, s_session_options *options);

#endif
