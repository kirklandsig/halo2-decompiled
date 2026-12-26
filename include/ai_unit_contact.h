/* Contact between a biped and another unit can draw either actor's attention. */

#ifndef AI_UNIT_CONTACT_H
#define AI_UNIT_CONTACT_H

/* While AI is active, report contact to both actors. A driver stands in for the vehicle.
   An actor must already have a link to its group's record of the other unit. It sets both
   detection levels to high and requests a look at the unit for 1.5 seconds. A higher
   priority look takes precedence. */
void __fastcall ai_on_unit_contact(long object_index, long biped_index);

#endif
