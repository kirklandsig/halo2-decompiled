/* Views of an object and of its entry in the object table, and the definition of an object function, for
   object_regions.cpp and object_function_evaluate.cpp. */
#ifndef OBJECT_REGIONS_H
#define OBJECT_REGIONS_H
#include "base_definitions.h"
#include "particle_properties.h"

struct s_object
{
	byte unknown00[4];
	dword : 26;
	dword is_variant_child : 1;
	dword : 5;
	byte unknown08[0xc];
	long parent_index;
	byte unknown18[0xc0 - 0x18];
    word physics_and_script_flags;
    byte unknownc2[0x124 - 0xc2];
	short markers_size;
	short markers_offset;
};

struct s_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

struct s_object_function_ab
{
    dword flags;
    long input_name;
    long output_name;
    long enable_name;
    real threshold;
    s_tag_data curve;
    long scale_name;
};

#endif
