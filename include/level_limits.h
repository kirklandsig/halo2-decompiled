/* Checks whether the game's tables have room for a level's structures, liquid effects and moving parts
   that characters walk on. A liquid effect draws strips of sprites along arcs.
   The console takes the level's numbers unchecked and writes past its tables. The PC version skips
   what does not fit or draws the arcs with fewer segments. */

#ifndef LEVEL_LIMITS_H
#define LEVEL_LIMITS_H

#include "port_differences.h"

#if GAME_BUILD

#include "globals.h"
#include "liquid_draw.h"
#include "path_node_bindings.h"
#include "sound_portal_paths.h"
#include "structure_geometry.h"

/* Tells whether the game's tables have room for a part of a level: for its clusters, instances, portals with their
   points, background sounds and sound environments. */
inline bool structure_bsp_has_room(s_structure_bsp_tag const *structure)
{
	enum { k_portal_point_limit = 64 }; /* while the camera clips a portal (portal_get_projection) */
	bool result = structure->cluster_count <= k_maximum_clusters &&
		structure->instance_count <= k_structure_instance_limit &&
		structure->portal_count <= k_machine_portal_limit &&
		structure->background_sound_count <= k_maximum_background_sounds &&
		structure->sound_environment_count <= k_maximum_background_sounds;

	for (long i = 0; result && i < structure->portal_count; i++)
		result = structure->portals[i].vertex_count <= k_portal_point_limit;
	if (!result)
		port_game_note("a part of this level is larger than the game has room for: it is not loaded");
	return result;
}

/* Returns true if the level supplies a valid index into the table that ties path points to moving parts
   of objects. The table has slots 0 through 99. */
inline bool path_node_binding_has_place(long index)
{
	if (index >= 0 && index < k_path_node_binding_count)
		return true;
	port_game_note("this level has more than 100 moving parts to walk on: characters do not know the rest");
	return false;
}

/* Returns the number of liquid arcs the game can animate, up to three.
   Each arc needs its own record of the changing noise values that move its points. */
inline long liquid_get_arc_count(s_liquid_definition const *definition)
{
	enum { k_liquid_arc_limit = 3 };

	if (definition->arc_count <= k_liquid_arc_limit)
		return definition->arc_count;
	port_game_note("this level has a liquid with more than 3 arcs: the rest of them are left out");
	return k_liquid_arc_limit;
}

/* Returns how often the four segments of an arc are halved. Six times make the 256 segments that the arrays hold. */
inline long liquid_get_arc_exponent(long exponent)
{
	enum { k_liquid_exponent_limit = 6 };

	if (exponent > k_liquid_exponent_limit)
	{
		port_game_note("this level has a liquid with arcs of more than 256 segments: they are drawn with 256");
		return k_liquid_exponent_limit;
	}
	return exponent < 0 ? 0 : exponent;
}

#endif

#define LIQUID_ARC_COUNT(definition) PORT_OR_CONSOLE(liquid_get_arc_count(definition), definition->arc_count)
#define LIQUID_ARC_EXPONENT(arc) PORT_OR_CONSOLE(liquid_get_arc_exponent(arc->subdivision_exponent), arc->subdivision_exponent)

#endif
