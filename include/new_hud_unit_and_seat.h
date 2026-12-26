/* A unit and each of its seats have separate HUD layouts. Multiplayer prefers the second entry in each list. */

#ifndef NEW_HUD_UNIT_AND_SEAT_H
#define NEW_HUD_UNIT_AND_SEAT_H

struct s_new_hud_unit_definition;
struct s_new_hud_seat_table;

/* Returns the requested layout tag, falling back to the first entry or NONE for an empty list. */
long __fastcall new_hud_get_unit_layout(s_new_hud_unit_definition const *definition, char prefer_second);

/* Requires a valid seat_index in the parent unit's definition. Applies the same fallback to
   that seat's layout list. */
long __fastcall new_hud_get_seat_layout(
	s_new_hud_seat_table const *definition, short seat_index, char prefer_second);

#endif
