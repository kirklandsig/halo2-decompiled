/* Finds a recorded animation of the scenario by its name. */

#ifndef RECORDED_ANIMATION_LOOKUP_H
#define RECORDED_ANIMATION_LOOKUP_H

struct s_scenario_recordings_view;

/* Returns the index of the first entry with the name, or NONE. Upper and lower case count as the same. */
short __fastcall recorded_animation_find_by_name(s_scenario_recordings_view const *scenario, char const *name);

#endif
