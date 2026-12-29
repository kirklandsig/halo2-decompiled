/* The physics library finds the closest contact and tests for overlap between two capsules.
   Both queries compare the distance between their finite segments with the sum of their radii. */

#ifndef PHYSLIB_CAPSULE_CAPSULE_QUERIES_H
#define PHYSLIB_CAPSULE_CAPSULE_QUERIES_H

/* The closest point query of the agent for two capsules. The agent is cast to this class for the call.
   The class has no fields because the query does not use the agent's state. */
class c_physlib_capsule_capsule_closest_view
{
public:
	void physlib_capsule_capsule_agent_closest(
		void const *first_body, void const *second_body, void const *input, void *collector);
};

/* Reports the closest contact on the second capsule when the gap is at most the input tolerance. */
void __cdecl physlib_capsule_capsule_closest_points(
	void const *first_body, void const *second_body, void const *input, void *collector);

/* Reports the pair when the segments are closer than the sum of the radii. Ignores input,
   so neither tangency nor a gap within tolerance counts. */
void __cdecl physlib_capsule_capsule_penetrations(
	void const *first_body, void const *second_body, void const *input, void *collector);

#endif
