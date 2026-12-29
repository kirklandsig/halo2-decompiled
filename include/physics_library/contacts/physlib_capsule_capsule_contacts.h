/* Creates the agent that keeps up to three contacts between two capsules from one physics step to the next.
   Also finds the contacts between a capsule and a segment with a radius, such as the edge of a triangle. */

#ifndef PHYSLIB_CAPSULE_CAPSULE_CONTACTS_H
#define PHYSLIB_CAPSULE_CAPSULE_CONTACTS_H

#include <xmmintrin.h>

class c_physlib_capsule_capsule_agent;
struct s_physlib_capsule_segment_body;
struct s_physlib_capsule_segment_contact;

/* Creates a collision agent for a pair of capsules. The new agent keeps the contact manager
   and starts with all three contact IDs unset. Creation ignores the two bodies and the query input. */
c_physlib_capsule_capsule_agent *__cdecl physlib_capsule_capsule_agent_create(
	long first_side, long second_side, long input, long contact_manager);

/* Finds up to three contacts between a capsule and a segment with a radius. segment holds two world endpoints
   and points has three slots. The caller sets the fourth component of each point to its separation limit.
   Slot 0 takes the closest contact. Only if it improves can nearly parallel segments also give a contact near
   their starts in slot 1 and one near their ends in slot 2. A closer contact replaces its slot with the point,
   signed separation and normal. A miss leaves the slot unchanged. */
void __cdecl physlib_capsule_segment_get_contacts(
	s_physlib_capsule_segment_body const *body, __m128 const *segment, float radius,
	s_physlib_capsule_segment_contact *points);

#endif
