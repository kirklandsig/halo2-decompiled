/* A pair of capsules can keep three contacts. The same search tests a capsule against a thick segment. */

#ifndef HAVOK_CAPSULE_CAPSULE_CONTACTS_H
#define HAVOK_CAPSULE_CAPSULE_CONTACTS_H

#include <xmmintrin.h>

class c_havok_capsule_capsule_agent;
struct s_havok_capsule_segment_body;
struct s_havok_capsule_segment_contact;

/* The new agent keeps the contact manager and starts with all three IDs unset.
   Creation ignores the two bodies and the query input. */
c_havok_capsule_capsule_agent *__cdecl havok_capsule_capsule_agent_create(
	long first_side, long second_side, long input, long contact_manager);

/* Finds up to three contacts between a capsule and a segment of the given radius, whose ends are in the
   world. The caller sets the fourth term of each of the three points to how far away a contact still
   counts. */
void __cdecl havok_capsule_segment_get_contacts(
	s_havok_capsule_segment_body const *body, __m128 const *segment, float radius,
	s_havok_capsule_segment_contact *points);

#endif
