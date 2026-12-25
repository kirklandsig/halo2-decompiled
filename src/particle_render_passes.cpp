// @flags /O2 /arch:SSE /Gr

// Sets up the shader pass, the textures or geometry and the shared inputs for the particles of one location,
// then has each particle drawn as a sprite or as a model.

#include "tag_groups.h"
#include "shader_pass_records.h"
#include "geometry_materials.h"
#include "bitmap_sequences.h"
#include "shader_cache.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "particle_render_passes.h"
#include "particle_tag_views.h"
#include "render_geometry.h"
#include "effects.h"
#include "vertex_inputs.h"

#include "camera_director_and_spectator.h"
#include "character_physics_walking.h"
#include "fullscreen_passes.h"
#include "shader_pass_parameters.h"
#include "particle_shader_inputs.h"
#include "particle_simulation_and_rendering.h"
#include "particle_sprite.h"
#include "record_pool.h"
#include "biped_airborne.h"
#include "geometry_cache.h"
#include "render_device.h"
#include "particle_mesh.h"

struct s_particle_system_datum;
struct s_particle_location_datum;
struct s_particle_motion_view;
struct s_particle_input_cache;
struct s_draw_sprite_seed;
struct s_particle_input_cache;
struct s_draw_sprite_context;

typedef void (__stdcall *t_particle_draw_callback)(s_particle_motion_view *, s_particle_input_cache *,
	point3f const *, vector3f const *, real, color4f const *, void *);

// What a shader asks for its inputs while particles are drawn: the system and the function that answers.
struct s_interface_function_context
{
	s_particle_system_datum const *particle_system;
	real (__stdcall *get_shader_input)(s_particle_system_datum const *, long);
	byte field_8[0x70];
};

// What particle_on_sprite_draw gets for each particle.
struct s_particle_sprite_draw_context
{
	s_interface_definition const *sprite_definition;
	s_bitmap_tag const *bitmap;
	s_bitmap_sequence const *sequence;
	real aspect_ratio;
};

#include "particle_property_inputs.h"

s_interface_function_context g_particle_sprite_shader_context;
s_interface_function_context g_particle_model_shader_context;
void particle_location_visit_particles(s_particle_input_cache *, s_particle_system_datum *, s_particle_location_datum *,
	t_particle_draw_callback, void *);

// Draws sprites using the tag's sequence index modulo the sequence count and the first bitmap's
// aspect ratio. Without a bitmap reference the ratio defaults to 1. A referenced tag with no bitmaps,
// a missing shader or a failed pass binding prevents drawing.
// @retail 0x2243c0
void __stdcall particle_render_sprite_pass(s_interface_definition *definition, long drawn_system, long drawn_location,
	long tag_index, long stage, long pass)
{
	s_particle_sprite_draw_context draw_context;
	s_particle_input_cache input_cache;
	s_particle_tag_view const *sprite = (s_particle_tag_view const *)definition;
	if (sprite->shader_count > 0)
	{
		render_context_initialize(&g_particle_sprite_shader_context);
		g_particle_sprite_shader_context.particle_system = (s_particle_system_datum const *)drawn_system;
		g_particle_sprite_shader_context.get_shader_input = particle_system_get_shader_input;
		shader_inputs_set_context(&g_particle_sprite_shader_context);
		if (particle_sprite_bind_shader_pass(tag_index, g_real_math_identity_matrix4x3, sprite->shader_variant, stage, pass))
		{
			s_material_shader_data const *first_shader = (s_material_shader_data const *)sprite->shaders;
			input_cache.mask = 0;
			input_cache.system = 0;
			input_cache.location = 0;
			input_cache.particle = 0;
			draw_context.sprite_definition = definition;
			draw_context.aspect_ratio = 1.0f;
			draw_context.bitmap = 0;
			draw_context.sequence = 0;
			long bitmap_slot = *first_shader->bitmap_index_table;
			if (bitmap_slot != NONE)
			{
				long bitmap_tag_index = first_shader->bitmaps[bitmap_slot].bitmap_tag_index;
				if (bitmap_tag_index != NONE)
				{
					draw_context.bitmap = g_tag_instances[bitmap_tag_index & 0xffff].group;
					long sequence_count = draw_context.bitmap->sequence_count;
					if (sequence_count > 0)
						draw_context.sequence = draw_context.bitmap->sequences +
							(sprite->first_sequence % sequence_count);
					if (draw_context.bitmap->bitmap_count <= 0)
						goto finish_pass;
					s_bitmap_element const *first_bitmap = draw_context.bitmap->bitmaps;
					short width = first_bitmap->width;
					short height = first_bitmap->height;
					if (width != height)
						draw_context.aspect_ratio = (real)width / (real)height;
				}
			}
			{
			if (drawn_system)
			{
				input_cache.system = (void *)drawn_system;
				input_cache.mask = 0;
			}
			if (drawn_location)
			{
				input_cache.location = (void *)drawn_location;
				input_cache.mask = 0;
			}
			// 0x107f0 selects the inputs that are the same for all particles of the location.
			dword input_mask = sprite->input_mask & 0x107f0;
			particle_evaluate_inputs(input_mask, input_cache.system, input_cache.location,
				input_cache.particle, input_cache.values);
			input_cache.mask |= input_mask;
			particle_location_visit_particles((s_particle_input_cache *)&input_cache,
				(s_particle_system_datum *)drawn_system, (s_particle_location_datum *)drawn_location,
				(t_particle_draw_callback)particle_on_sprite_draw, &draw_context);
			}
		finish_pass:
			g_particle_sprite_pass_active = false;
		}
	}
}

// What particle_on_model_draw gets for each particle. constant_index is the vertex program input of type 14,
// or NONE.
struct s_particle_model_draw_context
{
	s_interface_definition const *mesh_settings;
	long constant_index;
};

struct s_shader_cache;
struct s_geometry_block_info;
struct s_draw_mesh_seed;

/* The steps from a material to its shader pass and vertex program. They are fields of one record, as in
   material_pass_select and shader_draw_to_target, to match the original's code. */
struct s_particle_shader_pass_lookup
{
	s_tag_instance const *instance;
	long const *parameters;
	s_particle_model_render_tag const *fallback_data;
	s_material_shader_template const *template_data;
	s_shader_pass_tables const *tables;
	s_shader_stage_group const *entry;
	word const *range;
	s_shader_pass_entry const *pass_entry;
	byte const *pass_data;
	byte const *records;
	s_shader_pass_program_view const *record;
	long program;
	byte const *program_data;
	long vertex_type;
	long vertex_offset;
};

// Draws the particles at a location as models. Draws nothing when the geometry cache does not have the model.
// @retail 0x224db0
void __stdcall particle_render_model_pass(s_interface_definition *definition, long drawn_system, long drawn_location,
	long stage, long pass)
{
	s_particle_model_draw_context draw_context;
	s_particle_input_cache input_cache;
	s_particle_shader_pass_lookup lookup;
	s_particle_model_definition *model = (s_particle_model_definition *)definition;
	long const local_tag = model->render_tag_index;
	lookup.instance = &g_tag_instances[(short)model->render_tag_index];
	dword group = *(dword const *)lookup.instance->group_and_index;
	// 'PRTM' and 'prt3' tags give their material through their interface, any other tag holds it at +0x24.
	if (group == _tag_code_particle_model || group == _tag_code_particle)
		lookup.parameters = particle_get_tag_interface(local_tag)->shader_reference();
	else
	{
		lookup.fallback_data = (s_particle_model_render_tag const *)g_tag_instances[local_tag & 0xffff].bytes;
		lookup.parameters = lookup.fallback_data->shader_reference;
	}
	lookup.template_data = (s_material_shader_template const *)g_tag_instances[*lookup.parameters & 0xffff].bytes;
	lookup.tables = lookup.template_data->tables;
	lookup.entry = lookup.tables->groups;
	lookup.range = lookup.tables->stage_ranges +
		((lookup.entry->stage_range & 0x1ff) + stage);
	lookup.pass_entry = (s_shader_pass_entry const *)((byte const *)lookup.tables->passes +
		((*lookup.range & 0x1ff) + pass) * 10);
	lookup.pass_data = g_tag_instances[lookup.pass_entry->pass_tag & 0xffff].bytes;
	lookup.records = *(byte const *const *)(lookup.pass_data + 0x20);
	lookup.record = *(s_shader_pass_program_view const *const *)(lookup.records + 4) + 1;
	lookup.program_data = g_tag_instances[lookup.record->program & 0xffff].bytes;
	byte const *input_declaration = *(byte const *const *)(lookup.program_data + 8) + 0x1c;
	input_cache.mask = 0;
	input_cache.system = 0;
	input_cache.location = 0;
	input_cache.particle = 0;
	if (geometry_cache_block_acquire(&model->geometry, 3))
	{
		lookup.program = lookup.record->program;
		vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, lookup.program, 1);
		s_stream_description const *vertex_stream = model->vertex_stream;
		lookup.vertex_type = vertex_stream->format;
		lookup.vertex_offset = vertex_stream->offset;
		vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, vertex_stream->buffer,
			vertex_stream->stride, lookup.vertex_offset, g_vertex_stream_descriptor_table[lookup.vertex_type]);
		vertex_shader_apply(g_shader_storage.binding_cache);
		vertex_compression_set_constants(0, 0);
		render_context_initialize(&g_particle_model_shader_context);
		g_particle_model_shader_context.get_shader_input = particle_system_get_shader_input;
		g_particle_model_shader_context.particle_system = (s_particle_system_datum const *)drawn_system;
		shader_inputs_set_context(&g_particle_model_shader_context);
		shader_pass_set(model->render_tag_index, 0, stage, pass, 1, 10000.0f);
		draw_context.mesh_settings = definition;
		draw_context.constant_index = vertex_input_index(input_declaration, 14);
		// Another system or location makes the inputs that come from it out of date.
		if ((void *)drawn_system != input_cache.system)
		{
			input_cache.system = (void *)drawn_system;
			input_cache.mask &= 0xfffff98f;
		}
		if ((void *)drawn_location != input_cache.location)
		{
			input_cache.location = (void *)drawn_location;
			input_cache.mask &= 0xfffecf7f;
		}
		dword input_mask = model->input_mask & 0x107f0;
		particle_evaluate_inputs(~input_cache.mask & input_mask, input_cache.system, input_cache.location,
			input_cache.particle, input_cache.values);
		input_cache.mask |= input_mask;
		particle_location_visit_particles((s_particle_input_cache *)&input_cache,
			(s_particle_system_datum *)drawn_system, (s_particle_location_datum *)drawn_location,
			(t_particle_draw_callback)particle_on_model_draw, &draw_context);
	}
}
