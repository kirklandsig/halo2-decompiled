/* What happens once a campaign map has started: the level is noted in the players' profiles, and a saved
   campaign is resumed if the player asked for it. */

#ifndef CAMPAIGN_STARTUP_H
#define CAMPAIGN_STARTUP_H

struct s_game_options;

/* In the campaign, notes the level in the preferences and in the players' profiles. Then, unless the game is
   cooperative, loads the saved campaign if the player asked to resume it: that of the only player's profile,
   or one without a profile. */
void __stdcall campaign_on_map_started(s_game_options const *options);

#endif
