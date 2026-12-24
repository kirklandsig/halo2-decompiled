#ifndef PAIR_SYMMETRY_H
#define PAIR_SYMMETRY_H

// The shared success query writes through its argument and uses no object state.
class c_havok_pair_symmetry_query
{
public:
	static void __stdcall havok_pair_agent_is_symmetric(bool *result);
};

#endif
