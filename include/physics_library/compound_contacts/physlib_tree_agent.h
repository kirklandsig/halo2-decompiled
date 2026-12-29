/* A tree collision agent tests a body against a shape that holds a tree of child shapes. It keeps one entry
   per child that overlaps the other shape's search box. This header declares its two factories, their
   registration and the switch that lets an agent reuse its list of children. */

#ifndef PHYSLIB_TREE_AGENT_H
#define PHYSLIB_TREE_AGENT_H

class c_physlib_bounded_pair_agent;
class c_physlib_reversed_bounded_agent;
struct s_physlib_collision_dispatcher;

/* Allows a tree agent to skip an overlap search and use its previous child list.
   A fresh search still keeps agents for keys that remain in the list.
   Reuse starts enabled. The game disables it before stepping the physics world and when removing scenery.
   Breaking a surface also disables reuse because the children can change while the bounds stay put.
   Nothing enables it again. */
extern bool g_physlib_tree_agent_reuse_enabled;

/* Returns a new collision agent for the ordinary order, with the tree second.
   Both factories save only the contact manager for the child agents. */
c_physlib_bounded_pair_agent *__cdecl physlib_tree_agent_create(long other, long tree, long input,
	long contact_manager);

/* Returns a new collision agent for a pair with the tree first.
   The agent swaps the bodies for each query and turns the results back into the caller's order. */
c_physlib_reversed_bounded_agent *__cdecl physlib_tree_agent_create_swapped(
	long tree, long other, long input, long contact_manager);

/* Registers the agent factory and the penetration, closest point and linear cast queries
   for tree type 3 paired with every shape type in both orders.
   The wildcard -1 covers types 1 through 31. */
void __cdecl physlib_tree_agent_register(s_physlib_collision_dispatcher *table);

#endif
