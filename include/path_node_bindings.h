/* A binding ties path points to a node of an object, such as a lift.
   A node is a part of the object's model with its own transform.
   The level supplies a table of sectors (patches of navigable surface) and placed objects.
   path_rebuild_node_bindings uses it to fill the runtime table for the loaded part of the level
   (the structure BSP).
   A path point's binding_index selects a binding, or NONE for a point in world space. */

#ifndef PATH_NODE_BINDINGS_H
#define PATH_NODE_BINDINGS_H

#include "base_definitions.h"

struct s_path_object_sector_table;
union point3f;
struct s_path_node_position;
union vector3f;

enum { k_path_node_binding_count = 100 };

/* Each active entry in g_path_node_bindings identifies the object and node that path points follow.
   An entry is unused when object_index is NONE. Rebuilding the table clears only that field
   in each of the 100 entries before filling the active ones.
   vertical_axis selects the node axis that becomes z in pathfinding coordinates. projection_side selects
   the order of the other two axes. */
struct s_path_node_binding
{
	long object_index;
	short unknown04;
	short node_index;
	byte unknown08[2];
	byte vertical_axis;
	byte projection_side;
	byte unknown0c[4];
};

/* Maps path points to the objects and nodes they move with. */
extern s_path_node_binding *g_path_node_bindings;

/* Fills in the node bindings of a placed machine or scenery object and always returns false. */
bool __fastcall path_bind_object_nodes(s_path_object_sector_table *table, long object_index);

/* Returns the index in g_path_node_bindings of an object's node, or NONE if the node has none. The low byte of the
   collision model key selects the node. A key of NONE skips the lookup. */
short __fastcall path_get_object_node_binding_index(long object_index, long bsp_key);

/* Returns the index in g_path_node_bindings of the node that a sector moves with, or NONE if no binding
   is found. A sector can belong to an object that has no node bindings. */
short __fastcall path_get_sector_binding_index(long sector_index);

/* Converts a path point to world space and returns true if the conversion succeeds or the binding is NONE.
   All four node conversions copy the input for NONE and return true.
   A missing object or invalid node also copies the input but returns false. */
bool __fastcall path_node_point_to_world(short binding_index, point3f const *point, point3f *out);

/* Writes the world position of a path point to out and returns out. If the point is already in world space,
   or its object or node is missing, out gets the stored coordinates. */
point3f *__fastcall path_point_get_world_position(s_path_node_position const *point, point3f *out);

/* Converts a vector to world space and returns true if the conversion succeeds or the binding is NONE.
   It handles missing objects and invalid nodes as path_node_point_to_world does for a point. */
bool __fastcall path_node_vector_to_world(short binding_index, vector3f const *vector, vector3f *out);

/* Expresses a world point relative to an object node and returns true if the conversion succeeds
   or the binding is NONE. */
bool __fastcall path_node_point_from_world(short binding_index, point3f const *point, point3f *out);

/* Expresses a world vector relative to an object node and returns true if the conversion succeeds
   or the binding is NONE. */
bool __fastcall path_node_vector_from_world(short binding_index, vector3f const *vector, vector3f *out);

/* Return the distance in world units from a path point to a world position. */
real __fastcall path_point_world_distance(s_path_node_position const *first, point3f const *second);

/* Clears the node bindings and rebuilds them from the placed objects in the new BSP. */
void __fastcall path_rebuild_node_bindings(void);

#endif
