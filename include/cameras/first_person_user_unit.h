/* Choosing the unit whose first person view a local user sees. */

#ifndef FIRST_PERSON_USER_UNIT_H
#define FIRST_PERSON_USER_UNIT_H

/* Sets the unit whose first person view the user sees. NONE clears the unit.
   representation_index is the player model that selects the arms and body models (first_person_users.h).
   Changing units rebuilds both weapon slots. A change to representation_index alone has no effect,
   even if first_person_representation_for_game now gives a different representation. */
void __fastcall first_person_user_set_unit(long unit_index, long user_index, long representation_index);

void __fastcall first_person_user_clear_unit(long user_index);

#endif
