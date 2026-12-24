#ifndef BREAKABLE_SURFACE_DESTRUCTION_H
#define BREAKABLE_SURFACE_DESTRUCTION_H

struct s_havok_tree_reuse_flag
{
	s_havok_tree_reuse_flag(bool value) : field_0(value) {}
	s_havok_tree_reuse_flag(s_havok_tree_reuse_flag const &other) : field_0(other.field_0) {}

	bool field_0;
};

void __cdecl havok_set_tree_agent_reuse(s_havok_tree_reuse_flag arg_0);

#endif
