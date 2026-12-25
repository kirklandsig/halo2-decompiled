/* Agent for two capsules, which keeps the ids of up to three contacts between them, and the search for
   those contacts, which also serves a capsule and a segment. */

#ifndef HAVOK_CAPSULE_CAPSULE_CONTACTS_H
#define HAVOK_CAPSULE_CAPSULE_CONTACTS_H

#include <xmmintrin.h>

class c_havok_capsule_capsule_agent;
struct s_havok_capsule_segment_body;
struct s_havok_capsule_segment_contact;

/* The value argument supplies the contact manager. Creation leaves all three IDs unset and ignores both
   bodies and the query input. */
c_havok_capsule_capsule_agent *__cdecl havok_capsule_capsule_agent_create(
	long first_side, long second_side, long input, long value);

/* Finds up to three contacts between a capsule and a segment of the given radius, whose ends are in the
   world. The caller sets the fourth term of each of the three points to how far away a contact still
   counts. */
void __cdecl havok_capsule_segment_get_contacts(
	s_havok_capsule_segment_body const *body, __m128 const *segment, float radius,
	s_havok_capsule_segment_contact *points);

#endif
