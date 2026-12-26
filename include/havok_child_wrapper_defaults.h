/* Default description of the shape that wraps one other shape. */

#ifndef HAVOK_CHILD_WRAPPER_DEFAULTS_H
#define HAVOK_CHILD_WRAPPER_DEFAULTS_H

/* Constructs an eight-byte description with user value 0 and no child.
   Supply a child before calling havok_child_wrapper_create, which takes a reference to it. */
void __cdecl havok_child_wrapper_initialize_info(void *memory);

#endif
