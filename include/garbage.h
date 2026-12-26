/* Temporary debris uses the item callbacks. Creation sets an expiration tick 10 to 20 seconds ahead.
   The garbage list has a separate cleanup time, and deactivation can remove the debris sooner. */

#ifndef GARBAGE_H
#define GARBAGE_H

struct s_garbage_type_definition_view;

extern s_garbage_type_definition_view g_object_type_garbage;

#endif
