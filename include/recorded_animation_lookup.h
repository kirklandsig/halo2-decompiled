/* Finds a recorded animation of the scenario by its name. */

#ifndef RECORDED_ANIMATION_LOOKUP_H
#define RECORDED_ANIMATION_LOOKUP_H

struct s_named_entry_owner;

/* Returns the index of the first entry with the name, or NONE. Upper and lower case count as the same. */
short __fastcall named_entry_find(s_named_entry_owner const *owner, char const *name);

#endif
