/* Holds a level against its memory and the game's tables as it loads, and later its liquid effects and the moving
   parts that characters walk on. A liquid effect draws strips of sprites along arcs.
   The console takes the level's numbers unchecked and writes past its tables. The PC version skips
   what does not fit or draws the arcs with fewer segments. */

#ifndef LEVEL_LIMITS_H
#define LEVEL_LIMITS_H

#include "port_differences.h"

#if GAME_BUILD

#include "globals.h"
#include "liquid_draw.h"
#include "path_node_bindings.h"

struct s_cache_header;
struct s_cache_tags_header;
struct s_structure_bsp_reference;

/* The port checks a level's data as map_tags_and_load_progress.cpp loads it, against the memory it goes into and against
   the game's tables. It leaves out what the game has no room for. The first four functions return false for a level that
   the console could not play either, after they have told the player why the game goes back to the menu:
   - port_level_blocks_fit, before the level is read: its blocks of data fit into the memory that it asks for.
   - port_level_data_fits checks the tag list after the read. If the file names a scenario, it checks that the
     scenario and common settings are in memory too. It fits the data to the tables.
   - port_level_part_fits, before a part of the level is read: the part goes where the data leaves room for it.
   - port_level_part_data_fits, after that: the part has its clusters, 512 at most. Fits the part to the tables.
   port_level_tell_why only tells the player why and always returns false.
   The two for a part are in port/runtime/level_parts.cpp, the others in port/runtime/level_data.cpp.
   A program without the port takes every level as it stands. */
#ifdef PORT_LEVEL_DATA
bool __fastcall port_level_blocks_fit(s_cache_header const *header);
bool __fastcall port_level_data_fits(s_cache_tags_header const *tags, void const *memory, dword size);
bool __fastcall port_level_part_fits(s_structure_bsp_reference const *part);
bool __fastcall port_level_part_data_fits(s_structure_bsp_reference *part);
bool __fastcall port_level_tell_why(char const *why);
#else
inline bool __fastcall port_level_blocks_fit(s_cache_header const *) { return true; }
inline bool __fastcall port_level_data_fits(s_cache_tags_header const *, void const *, dword) { return true; }
inline bool __fastcall port_level_part_fits(s_structure_bsp_reference const *) { return true; }
inline bool __fastcall port_level_part_data_fits(s_structure_bsp_reference *) { return true; }
inline bool __fastcall port_level_tell_why(char const *) { return false; }
#endif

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
