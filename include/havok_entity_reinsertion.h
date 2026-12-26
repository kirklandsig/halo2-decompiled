/* How the world puts an entity into its simulation island, a group of bodies solved together, and into the broad
   phase, the search for overlapping bounding boxes, and takes it out again. An entity that enters the world goes
   into both and one that leaves goes out of both. When its motion changes between fixed and movable, it goes out
   and back in. A change of the collision filter does the same in the broad phase alone, to find the pairs anew. */

#ifndef HAVOK_ENTITY_REINSERTION_H
#define HAVOK_ENTITY_REINSERTION_H

class c_havok_indexed_island_entity;
struct s_havok_removable_constraint_list;

/* Constraints, which join two bodies, belong to an island and change hands with a body's motion. When the body
   becomes fixed, the fixed island takes its joints with other fixed bodies and the actions that involve no other
   movable body. When the body becomes movable, havok_entity_extract_world_constraints takes its constraints out of
   the fixed island into removed, and havok_world_reinsert_constrained_entity gives them, as added, to the body's
   new island.
   The files that define these methods each have a view of the world with the fields that they need. */
class c_havok_entity_remover
{
public:
	void havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity);
	void havok_entity_transfer_fixed_connections(c_havok_indexed_island_entity *entity);
	void havok_entity_extract_world_constraints(
		c_havok_indexed_island_entity *entity, s_havok_removable_constraint_list *removed);
};

struct s_havok_world_entity;
struct s_havok_entity_constraints;

class c_havok_entity_inserter
{
public:
	void havok_world_assign_entity_island(s_havok_world_entity *member);
	void havok_broadphase_insert_entity(s_havok_world_entity *member);
	void havok_world_reinsert_entity(s_havok_world_entity *member);
	void havok_world_reinsert_constrained_entity(
		s_havok_world_entity *member, s_havok_entity_constraints const *added);
};

#endif
