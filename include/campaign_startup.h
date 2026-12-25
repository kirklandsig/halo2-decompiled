/* What happens once a campaign map has started: the level is noted in the players' profiles, and a saved
   campaign is resumed if the player asked for it. */

#ifndef CAMPAIGN_STARTUP_H
#define CAMPAIGN_STARTUP_H

struct s_campaign_start_options_view;

/* For start kind 1, records a non-NONE map in preferences and indexed profiles. */
void __stdcall campaign_on_map_started(s_campaign_start_options_view const *options);

#endif
