/* An actor searching for a lost target checks the areas it has already visited. When the search ends it can
   return to a firing position. */

#ifndef ACTOR_BEHAVIOR_TARGET_SEARCH_H
#define ACTOR_BEHAVIOR_TARGET_SEARCH_H

struct s_reference;
struct s_slot_handler_1;
struct s_slot_handler_2;

/* Both the zone and area are NONE when no search area is selected. */
extern s_reference g_ai_area_reference_none;
extern s_slot_handler_1 g_actor_behavior_target_search;
extern s_slot_handler_2 g_actor_behavior_after_search;

/* Moves the current area, if any, into the last five searched for this prop and clears the current area.
   Always returns true. */
bool __fastcall prop_search_record_area(long prop_index);

/* Checks the zone and area against the last five recorded areas, excluding the current search. */
bool __fastcall prop_search_has_visited_area(long prop_index, short zone_index, short area_index);

/* Returns false and leaves the current area alone if the area is in the recent history. Otherwise sets it as
   the current area and returns true. */
bool __fastcall prop_search_set_new_area(long prop_index, short zone_index, short area_index);

#endif
