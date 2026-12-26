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

/* segment holds two world endpoints. Slot 0 takes the closest contact. Nearly parallel segments
   can also give contacts near their starts in slot 1 and their ends in slot 2.
   Set each point's fourth component to its separation limit. A closer contact replaces that slot
   with the point, signed separation and normal. A miss leaves the slot unchanged. */
void __cdecl havok_capsule_segment_get_contacts(
	s_havok_capsule_segment_body const *body, __m128 const *segment, float radius,
	s_havok_capsule_segment_contact *points);

#endif
