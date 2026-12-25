/* The tag data of particles ('prt3') and particle models ('PRTM'), as the two particle tag interfaces
   (src/visual_effects_particle_interfaces.cpp) read them. */

#ifndef PARTICLE_TAG_VIEWS_H
#define PARTICLE_TAG_VIEWS_H

#include "object_kinds.h"
#include "layout_checks.h"
#include "geometry_cache.h"

struct s_stream_description;

struct s_effect_particle_system_definition;

/* The flags that every particle and particle model tag starts with. The render functions
   (src/particle_render_passes.cpp) take either kind of tag as this. */
struct s_interface_definition
{
	unsigned long flag0 : 1;
	unsigned long flag1 : 1;
	unsigned long flag2 : 1;
	unsigned long flag3 : 1;
	unsigned long flag4 : 1;
	unsigned long flag5 : 1;
	unsigned long flag6 : 1;
	unsigned long multiplied : 1;
	unsigned long tinted : 1;
	unsigned long dies_at_rest : 1;
	unsigned long dies_on_surface : 1;
	unsigned long dies_on_object : 1;
	unsigned long flag12 : 1;
	unsigned long flag13 : 1;
	unsigned long uses_first_material_variant : 1;
	unsigned long flag15 : 1;
	unsigned long flags_high : 16;
};

/* The head of a function's data. type is the kind of output: 0 is a number, whose range is held here; the
   others are colors, and their curve runs from 0 to 1. */
struct s_function_header
{
	byte unknown00;
	union
	{
		byte flags;
		struct
		{
			byte unknown01 : 4;
			byte type : 4;
		};
	};
	byte unknown02[2];
	real minimum;
	real maximum;
};

/* a function held in tag data (size, then address) */
struct s_function_data
{
	long size;
	s_function_header *header;

	/* A numeric curve can store its larger endpoint in minimum. Color curves always return 1 here. */
	real get_range_maximum()
	{
		real minimum = (header->type == _object_kind_biped) ? header->minimum : 0.0f;
		real maximum = (header->type == _object_kind_biped) ? header->maximum : 1.0f;
		return (minimum > maximum) ? minimum : maximum;
	}
};

/* a particle ('prt3') */
struct s_particle_tag_view : s_interface_definition
{
	word shader_variant;
	byte unknown06[2];
	short first_sequence;
	short sequence_count;
	byte unknown0c[0x44 - 0xc];
	s_function_data size_curve;
	byte unknown4c[0x6c - 0x4c];
	long impact_effect_group;
	long impact_effect_index;
	long death_effect_group;
	long death_effect_index;
	long name_count;
	long const *names;
	long particle_system_count;
	s_effect_particle_system_definition *system_entries;
	long shader_count;
	long const *shaders;
	byte unknown94[4];
	dword input_mask;
};

/* a particle model ('PRTM') */
struct s_particle_model_definition : s_interface_definition
{
	byte unknown04[0x18 - 0x04];
	dword render_group_tag;
	long render_tag_index;
	byte unknown20[0x60 - 0x20];
	long impact_effect_group;
	long impact_effect_index;
	long death_effect_group;
	long death_effect_index;
	long name_count;
	long const *names;
	long particle_system_count;
	s_effect_particle_system_definition *system_entries;
	byte unknown80[0x9c - 0x80];
	s_stream_description const *vertex_stream;
	s_geometry_block_info geometry;
	byte unknownc4[0xd8 - 0xc4];
	dword input_mask;
};

/* the tag that holds the geometry of a particle model */
struct s_particle_model_render_tag
{
	byte unknown00[0x24];
	long const *shader_reference;
};

CHECK_SIZE(s_interface_definition, 4);
CHECK_SIZE(s_function_header, 0xc);
CHECK_OFFSET(s_function_header, flags, 1);
CHECK_OFFSET(s_function_header, minimum, 4);
CHECK_OFFSET(s_function_header, maximum, 8);
CHECK_SIZE(s_particle_tag_view, 0x9c);
CHECK_OFFSET(s_particle_tag_view, shader_variant, 4);
CHECK_OFFSET(s_particle_tag_view, first_sequence, 8);
CHECK_OFFSET(s_particle_tag_view, sequence_count, 0xa);
CHECK_OFFSET(s_particle_tag_view, shader_count, 0x8c);
CHECK_OFFSET(s_particle_tag_view, input_mask, 0x98);
CHECK_OFFSET(s_particle_tag_view, size_curve, 0x44);
CHECK_OFFSET(s_particle_tag_view, name_count, 0x7c);
CHECK_OFFSET(s_particle_tag_view, shaders, 0x90);
CHECK_SIZE(s_particle_model_definition, 0xdc);
CHECK_OFFSET(s_particle_model_definition, vertex_stream, 0x9c);
CHECK_OFFSET(s_particle_model_definition, geometry, 0xa0);
CHECK_OFFSET(s_particle_model_definition, input_mask, 0xd8);
CHECK_SIZE(s_particle_model_render_tag, 0x28);
CHECK_OFFSET(s_particle_model_render_tag, shader_reference, 0x24);
CHECK_OFFSET(s_particle_model_definition, render_tag_index, 0x1c);
CHECK_OFFSET(s_particle_model_definition, system_entries, 0x7c);

#endif
