/* Equipment, one of the kinds of items: its object type, its placement from the scenario and its pickup
   sounds. */

#ifndef EQUIPMENT_H
#define EQUIPMENT_H

struct s_equipment_type_definition_view;

/* Plays the pickup sound of an equipment object, if its tag has one. */
void __fastcall equipment_play_object_pickup_sound(long equipment_index);

/* Plays the pickup sound of an equipment tag, if it has one. */
void __fastcall equipment_play_tag_pickup_sound(long equipment_definition_index);

extern s_equipment_type_definition_view g_object_type_equipment;

#endif
