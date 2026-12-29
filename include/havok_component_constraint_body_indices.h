/* The two rigid bodies that a joint of a physics component connects. */

#ifndef HAVOK_COMPONENT_CONSTRAINT_BODY_INDICES_H
#define HAVOK_COMPONENT_CONSTRAINT_BODY_INDICES_H

struct s_havok_component;

/* constraint_index selects a joint in component->constraints. Reads the bodies' properties
   to write each body's index within its own component. A component index of NONE on the
   second body gives body_index_b = NONE for a world joint. A missing property reads as zero. */
void __fastcall havok_component_constraint_body_indices_get(
	s_havok_component const *component, long constraint_index, long *body_index_a, long *body_index_b);

#endif
