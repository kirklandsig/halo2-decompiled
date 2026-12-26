/* Havok finds the closest contact and tests for overlap between two capsules.
   Both queries compare the distance between their finite segments with the sum of their radii. */

#ifndef HAVOK_CAPSULE_CAPSULE_QUERIES_H
#define HAVOK_CAPSULE_CAPSULE_QUERIES_H

class c_havok_capsule_capsule_closest_view
{
public:
	void havok_capsule_capsule_agent_closest(
		void const *first_body, void const *second_body, void const *input, void *collector);
};

/* Reports the closest contact on the second capsule when the gap is at most the input tolerance. */
void __cdecl havok_capsule_capsule_closest_points(
	void const *first_body, void const *second_body, void const *input, void *collector);

/* Reports the pair when the segments are closer than the sum of the radii. Ignores input,
   so neither tangency nor a gap within tolerance counts. */
void __cdecl havok_capsule_capsule_penetrations(
	void const *first_body, void const *second_body, void const *input, void *collector);

#endif
