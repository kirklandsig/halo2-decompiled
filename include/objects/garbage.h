/* The garbage object type represents temporary debris and uses the item callbacks.
   Creation sets an expiration tick 10 to 20 seconds ahead, but nothing in the source reads it.
   Cleanup checks garbage_time instead. Deactivation can also remove the debris. */

#ifndef GARBAGE_H
#define GARBAGE_H

struct s_garbage_type_definition_view;

extern s_garbage_type_definition_view g_object_type_garbage;

#endif
