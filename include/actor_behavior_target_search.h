/* The search for a target that the actor has lost sight of (behavior group 0x22) and the return to a
   firing position after it (type 0x27). */

#ifndef ACTOR_BEHAVIOR_TARGET_SEARCH_H
#define ACTOR_BEHAVIOR_TARGET_SEARCH_H

struct s_reference;
struct s_slot_handler_1;
struct s_slot_handler_2;

/* Moves the area that is searched now, if any, into the history of the last five. Always returns true. */
bool __fastcall prop_search_record_area(long prop_index);

bool __fastcall prop_search_has_visited_area(long prop_index, short zone_index, short area_index);

/* Makes an area the one that is searched now, unless it is in the history. The parameters are those of
   prop_search_has_visited_area. */
bool __fastcall prop_search_set_new_area(long prop_index, short zone_index, short area_index);

extern s_reference g_ai_area_reference_none;
extern s_slot_handler_1 g_actor_behavior_target_search;
extern s_slot_handler_2 g_actor_behavior_after_search;

#endif
