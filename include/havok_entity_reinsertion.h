/* The world takes an entity out of its island and the broad phase, and puts it back, when the entity enters or
   leaves the world, when its motion changes between fixed and movable or when the collision filter changes. */

#ifndef HAVOK_ENTITY_REINSERTION_H
#define HAVOK_ENTITY_REINSERTION_H

class c_havok_indexed_island_entity;
struct s_havok_removable_constraint_list;

/* The files that define these methods each have a view of the world with the fields that they need. */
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
