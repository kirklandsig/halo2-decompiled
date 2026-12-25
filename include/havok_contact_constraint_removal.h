/* Taking a contact point out of a contact constraint, and two small functions that many other parts share. */

#ifndef HAVOK_CONTACT_CONSTRAINT_REMOVAL_H
#define HAVOK_CONTACT_CONSTRAINT_REMOVAL_H

/* Returns the object it is given and changes nothing. s_havok_shared_deactivator_description's constructor and game
   code call it. */
void *__fastcall havok_noop_constructor(void *object);

#endif
