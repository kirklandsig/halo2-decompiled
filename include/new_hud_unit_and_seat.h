/* Picks the HUD layout that the definition of a unit gives the unit itself or one of its seats. */

#ifndef NEW_HUD_UNIT_AND_SEAT_H
#define NEW_HUD_UNIT_AND_SEAT_H

struct s_new_hud_unit_definition;
struct s_new_hud_seat_table;

/* Returns the HUD layout of a unit, preferring the second entry if asked, or -1 if the list is empty. */
long __fastcall new_hud_get_unit_layout(s_new_hud_unit_definition const *definition, char second);

/* Returns the HUD layout of a seat, preferring the second entry if asked, or -1 if the list is empty. */
long __fastcall new_hud_get_seat_layout(
	s_new_hud_seat_table const *definition, short element_index, char second);

#endif
