#ifndef HAVOK_DEFAULT_CONSTRUCTION_H
#define HAVOK_DEFAULT_CONSTRUCTION_H

/* Returns the object it is given and changes nothing. s_havok_shared_deactivator_description's constructor and game
   code call it. */
void *__fastcall havok_noop_constructor(void *object);

#endif
