/* What happens once a campaign map has started: the level is noted in the preferences and the players' profiles.
   Then, outside cooperative play, the game tries to load the saved campaign if the player asked to resume it. */

#ifndef CAMPAIGN_STARTUP_H
#define CAMPAIGN_STARTUP_H

struct s_game_options;

/* Notes the campaign map, unless its ID is NONE, in the preferences and in every stored profile that is in use.
   Outside cooperative play, a request to resume then tries to load the save of the only signed-in player.
   Nothing is loaded if several or no players are signed in, if the profile is not stored or if its save does not fit
   the running game. */
void __stdcall campaign_on_map_started(s_game_options const *options);

#endif
