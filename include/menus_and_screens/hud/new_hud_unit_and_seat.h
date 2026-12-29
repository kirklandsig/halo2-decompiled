/* A unit and each of its seats have separate HUD layouts. Multiplayer prefers the second entry in each list. */

#ifndef NEW_HUD_UNIT_AND_SEAT_H
#define NEW_HUD_UNIT_AND_SEAT_H

struct s_unit_definition;

/* Returns the HUD layout tag for the unit itself. prefer_second asks for the second entry of the
   unit's list. Falls back to the first entry, or to NONE for an empty list. */
long __fastcall new_hud_get_unit_layout(s_unit_definition const *definition, char prefer_second);

/* Returns the HUD layout tag for a seat of the unit. prefer_second asks for the second entry of the
   seat's list. Falls back to the first entry, or to NONE for an empty list.
   Requires a valid seat_index in the parent unit's definition. */
long __fastcall new_hud_get_seat_layout(
	s_unit_definition const *definition, short seat_index, char prefer_second);

#endif
