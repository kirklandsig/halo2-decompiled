/* The two rigid bodies that a joint of a physics component connects. */

#ifndef PHYSLIB_COMPONENT_CONSTRAINT_BODY_INDICES_H
#define PHYSLIB_COMPONENT_CONSTRAINT_BODY_INDICES_H

struct s_physlib_component;

/* constraint_index selects a joint in component->constraints. Reads the bodies' properties
   to write each body's index within its own component. A component index of NONE on the
   second body gives body_index_b = NONE for a world joint. A missing property reads as zero. */
void __fastcall physlib_component_constraint_body_indices_get(
	s_physlib_component const *component, long constraint_index, long *body_index_a, long *body_index_b);

#endif
