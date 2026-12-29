/* Two views of the physics world. c_physlib_entity_remover takes an entity out of its simulation island and the
   broad phase. c_physlib_entity_inserter puts one in. An island is a group of bodies solved together. The broad
   phase finds overlapping bounding boxes. An entity without a shape stays out of that search.
   When a body changes between fixed and movable motion, the world removes it and puts it back.
   When the caller changes the collision filter and requests a refresh, physlib_world_refresh_pairs.cpp uses both
   views to rebuild the collision pairs for bodies in active and inactive islands. It marks those islands
   for a split check and checks every query volume against the new filter.
   The fixed island skips the pair rebuild. */

#ifndef PHYSLIB_ENTITY_REINSERTION_H
#define PHYSLIB_ENTITY_REINSERTION_H

class c_physlib_indexed_island_entity;
struct s_physlib_removable_constraint_list;

/* The world moves constraints and actions between islands when a body changes between fixed and movable motion.
   A constraint joins two bodies. An action acts on a list of bodies at each simulation step.
   When a body becomes fixed, the fixed island takes its joints with other fixed bodies.
   This transfer skips contact constraints. The fixed island also takes actions that involve
   no other movable body.
   When the body becomes movable, physlib_entity_extract_world_constraints saves its constraints from the
   fixed island in removed. Both extraction and transfer request detachment of the body after they
   handle its connections. A locked world queues the removal. The connections have already moved
   or been saved.
   physlib_world_reinsert_constrained_entity receives the saved constraints as added and gives them
   to the body's new island. The new island also takes the body's actions held by the fixed island.
   Both reinsertion methods keep the entity's ID and the world's reference. They skip the insertion
   event. The constrained form also queues island merges for connections through joints and actions.
   The files that define these methods each have a view of the world with the fields that they need. */
class c_physlib_entity_remover
{
public:
	void physlib_broadphase_remove_entity(c_physlib_indexed_island_entity *entity);
	void physlib_entity_transfer_fixed_connections(c_physlib_indexed_island_entity *entity);
	void physlib_entity_extract_world_constraints(
		c_physlib_indexed_island_entity *entity, s_physlib_removable_constraint_list *removed);
};

struct s_physlib_world_entity;
struct s_physlib_entity_constraints;

/* physlib_world_reinsert_entity puts a body that becomes fixed into its island and the broad phase.
   When a body becomes movable, physlib_world_reinsert_constrained_entity also restores its connections.
   The comment above c_physlib_entity_remover explains how the connections move. */
class c_physlib_entity_inserter
{
public:
	void physlib_world_assign_entity_island(s_physlib_world_entity *entity);
	void physlib_broadphase_insert_entity(s_physlib_world_entity *entity);
	void physlib_world_reinsert_entity(s_physlib_world_entity *entity);
	void physlib_world_reinsert_constrained_entity(
		s_physlib_world_entity *entity, s_physlib_entity_constraints const *added);
};

#endif
