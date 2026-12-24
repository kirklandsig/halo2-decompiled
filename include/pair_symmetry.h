#ifndef PAIR_SYMMETRY_H
#define PAIR_SYMMETRY_H
// Havok (third-party physics library): the answer that several kinds of pair agents share when they are asked
// whether they treat their two shapes alike.

// The query always sets the result to true and uses no data of an object.
class c_havok_pair_symmetry_query
{
public:
	static void __stdcall havok_pair_agent_is_symmetric(bool *result);
};

#endif
