/* A biped standing on another unit can draw its attention. */

#ifndef AI_UNIT_CONTACT_H
#define AI_UNIT_CONTACT_H

/* While AI is active, report contact to both actors. A driver stands in for the vehicle.
   Each actor that can track the other unit raises its detection level and looks at it. */
void __fastcall ai_on_unit_contact(long object_index, long biped_index);

#endif
