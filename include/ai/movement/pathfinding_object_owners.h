/* Binds placed scenery and machines to the sectors (patches of ground) that the loaded part of the level
   (the structure BSP) keeps for them. An owner is the record that lists the sectors of one object.
   The owner index selects it in the BSP's pathfinding data.
   Also lists the placed scenery and machines in scenario order. */

#ifndef PATHFINDING_OBJECT_OWNERS_H
#define PATHFINDING_OBJECT_OWNERS_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_path_object_counts;

/* The sectors that move with one node of an owner, from first_sector through last_sector. */
struct s_pathfinding_sector_range
{
	long bsp_key; /* A collision hit on this part of the object has the same full BSP key. */
	long first_sector;
	long last_sector;
	short node_index; /* the object's node, an index in s_pathfinding_sector_owner::nodes */
	short unknown0e;
};

CHECK_SIZE(s_pathfinding_sector_range, 0x10);
CHECK_OFFSET(s_pathfinding_sector_range, node_index, 0xc);

/* The level's entry for one node of a placed object. It gives the node's index in g_path_node_bindings
   and the axis order that path_permute_node_axes uses to turn node coordinates into pathfinding coordinates. */
struct s_path_object_node
{
	short binding_index;
	byte vertical_axis; /* 0 to 2 for x, y or z of the node */
	byte projection_side; /* 0 or 1, the order of the other two axes */
};

/* An owner: a placed object or a structure instance (a piece of geometry placed in the level) that has sectors
   of its own, first_sector through last_sector. Only an object has ranges, which tie its sectors to its nodes. */
struct s_pathfinding_sector_owner
{
	dword has_node_bindings : 1;
	dword : 31;
	long first_sector;
	long last_sector;
	long range_count;
	s_pathfinding_sector_range *ranges;
	long node_count;
	s_path_object_node *nodes;
};

CHECK_SIZE(s_pathfinding_sector_owner, 0x1c);
CHECK_OFFSET(s_pathfinding_sector_owner, ranges, 0x10);
CHECK_OFFSET(s_pathfinding_sector_owner, nodes, 0x18);

/* An object as pathfinding reads it. Scenery and machines store their owner indices at different offsets.
   The index selects the object's record in the current BSP's owner table, or is NONE
   if the object has none. An owner can have sectors without any node bindings.
   A node binding makes path points follow a moving part of the object (see path_node_bindings.h). */
struct s_pathfinding_object
{
	long definition_index;
	dword flags;
	byte unknown08[0xaa - 8];
	byte type;
	byte unknownab[0x130 - 0xab];
	short scenery_pathfinding_owner_index;
	byte unknown132[0x1d4 - 0x132];
	short machine_pathfinding_owner_index;
};

CHECK_OFFSET(s_pathfinding_object, type, 0xaa);
CHECK_OFFSET(s_pathfinding_object, scenery_pathfinding_owner_index, 0x130);
CHECK_OFFSET(s_pathfinding_object, machine_pathfinding_owner_index, 0x1d4);

/* Fill objects with the indices of placed scenery, then machines, in scenario order.
   Machine slots start after all scenery slots, including empty ones. A slot at or above
   maximum_count ends the walk for that object type. Unfilled slots and BSP instance slots
   hold NONE. A BSP instance is a piece of geometry placed in the level.
   counts is g_scenario, cast to this type.
   Return the full slot count, including BSP instances and slots beyond the buffer. */
long __fastcall path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count);

/* Return the object's index in the current BSP's pathfinding owner table, or NONE.
   Only scenery and machines have such an index. */
short __fastcall path_get_object_owner_index(long object_index);

/* Replaces the pathfinding owners of placed scenery and machines for the new BSP.
   Applies each object's policy for whether actors treat it as an obstacle.
   An existing flag to skip the obstacle survives the change of BSP. */
void __fastcall path_bind_objects_to_bsp(short bsp_index);

#endif
