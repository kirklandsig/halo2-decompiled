/* Actors searching for a lost target use the target's shared history of recently searched areas
   to choose where to look next. They can ask a nearby searcher for covering fire.
   When the search ends they can return to a firing position.
   The history belongs to the prop, the record that a group of nearby actors (a clump) shares for an object or swarm. */

#ifndef ACTOR_BEHAVIOR_TARGET_SEARCH_H
#define ACTOR_BEHAVIOR_TARGET_SEARCH_H

struct s_reference;
struct s_slot_group_handler;
struct s_slot_action_handler;
struct s_slot_trigger_handler;

/* An area reference stores the zone in entry_index and the area in block_or_type.
   Both are NONE when no area is selected. */
extern s_reference g_ai_area_reference_none;

extern s_slot_group_handler g_actor_behavior_target_search;
extern s_slot_action_handler g_actor_behavior_after_search;

/* Moves the current area, if any, into the last five searched for this prop and clears the current area.
   Always returns true. */
bool __fastcall prop_search_record_area(long prop_index);

/* Returns true if the area is among the last five recorded for this prop. The area of the current search
   does not count until prop_search_record_area stores it. */
bool __fastcall prop_search_has_visited_area(long prop_index, short zone_index, short area_index);

/* Sets the current search area and returns true if the area is absent from the recent history.
   Otherwise returns false and leaves the current area alone. */
bool __fastcall prop_search_set_new_area(long prop_index, short zone_index, short area_index);

extern s_slot_trigger_handler g_actor_behavior_request_support;

#endif
