// @flags /O2 /arch:SSE /Gr

// Sets up the shader pass, the textures or geometry and the shared inputs for the particles of one location,
// then has each particle drawn as a sprite or as a model.

#include "tag_groups.h"
#include "shader_pass_records.h"
#include "geometry_materials.h"
#include "bitmap_sequences.h"
#include "shader_cache.h"
#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "particle_render_passes.h"
#include "particle_tag_views.h"
#include "render_geometry.h"
#include "effects.h"
#include "vertex_inputs.h"
#include "effect_sprite_drawing.h"
#include "character_physics_walking.h"
#include "fullscreen_passes.h"
#include "shader_pass_parameters.h"
#include "particle_shader_inputs.h"
#include "particle_simulation_and_rendering.h"
#include "particle_sprite.h"
#include "particle_tag_interface.h"
#include "geometry_cache.h"
#include "render_device.h"
#include "particle_mesh.h"
#include "particle_property_inputs.h"
#include "object_drawing_state.h"

enum
{
	_particle_model_pass_group = 0,
	_particle_model_pass_variant = 1,
};

s_shader_input_context g_particle_sprite_shader_context;
s_shader_input_context g_particle_model_shader_context;

// Draws the particles at a location as sprites. The sprite tag gives the initial sequence, but a particle
// can pick another at draw time. A missing bitmap leaves the aspect ratio at 1. A bitmap tag with no images
// cancels the draw.
// @retail 0x2243c0
void __stdcall particle_render_sprite_pass(s_interface_definition *definition, long system_address, long location_address,
	long tag_index, long stage, long pass)
{
	s_draw_sprite_context draw_context;
	s_particle_input_cache input_cache;
	s_particle_tag_view const *sprite = (s_particle_tag_view const *)definition;
	if (sprite->shader_count > 0)
	{
		// Let the pass read the age and random values of this particle system.
		render_context_initialize(&g_particle_sprite_shader_context);
		g_particle_sprite_shader_context.object_index = system_address;
		g_particle_sprite_shader_context.read_function_value = (t_shader_input_function)particle_system_get_shader_input;
		shader_inputs_set_context(&g_particle_sprite_shader_context);
		if (particle_sprite_bind_shader_pass(tag_index, g_real_math_identity_matrix4x3, sprite->shader_variant, stage, pass))
		{
			s_material_shader_data const *first_shader = (s_material_shader_data const *)sprite->shaders;
			input_cache.mask = 0;
			input_cache.system = 0;
			input_cache.location = 0;
			input_cache.particle = 0;

			// The first entry in the shader's index table selects the bitmap.
			// Its first image supplies the aspect ratio for the whole sequence.
			draw_context.definition = sprite;
			draw_context.aspect_ratio = 1.0f;
			draw_context.bitmap = 0;
			draw_context.sequence = 0;
			long bitmap_slot = *first_shader->bitmap_index_table;
			if (bitmap_slot != NONE)
			{
				long bitmap_tag_index = first_shader->bitmaps[bitmap_slot].bitmap_tag_index;
				if (bitmap_tag_index != NONE)
				{
					draw_context.bitmap = g_tag_instances[bitmap_tag_index & k_tag_index_mask].bitmap;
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

			// Evaluate shared inputs once before choosing each particle's frame and color.
			if (system_address)
			{
				input_cache.system = (s_particle_system_datum *)system_address;
				input_cache.mask = 0;
			}
			if (location_address)
			{
				input_cache.location = (s_particle_location_datum *)location_address;
				input_cache.mask = 0;
			}
			dword input_mask = sprite->input_mask & k_particle_inputs_shared;
			particle_evaluate_inputs(input_mask, input_cache.system, input_cache.location,
				input_cache.particle, input_cache.values);
			input_cache.mask |= input_mask;
			particle_location_visit_particles(&input_cache, (s_particle_system_datum *)system_address,
				(s_particle_location_datum *)location_address, particle_on_sprite_draw, &draw_context);
		finish_pass:
			g_particle_sprite_pass_active = false;
		}
	}
}

/* Follow the material's template through its stage and pass tables to the mesh vertex program. They are fields of one
   record, as in material_pass_select and shader_draw_to_target, to match the original's code. */
struct s_particle_shader_pass_lookup
{
	s_tag_instance const *instance;
	long const *material_reference;
	s_particle_model_render_tag const *render_tag;
	s_material_shader_template const *material_template;
	s_shader_pass_tables const *tables;
	s_shader_stage_group const *stage_group;
	word const *stage_range;
	s_shader_pass_entry const *pass_entry;
	s_shader_pass_tag const *pass_tag;
	s_shader_pass_contents const *pass_definition;
	s_shader_pass_variant const *variant;
	long program;
	s_vertex_shader_tag const *vertex_shader;
	long vertex_layout;
	long vertex_offset;
};

// Draws the particles at a location as models. May wait for the geometry cache to load the model.
// @retail 0x224db0
void __stdcall particle_render_model_pass(s_interface_definition *definition, long system_address, long location_address,
	long stage, long pass)
{
	s_draw_mesh_context draw_context;
	s_particle_input_cache input_cache;
	s_particle_shader_pass_lookup lookup;
	s_particle_model_definition *model = (s_particle_model_definition *)definition;
	long const render_tag_index = model->render_tag_index;
	lookup.instance = &g_tag_instances[(short)model->render_tag_index];
	dword group = lookup.instance->group_tag;

	// Particle tags supply their material through the interface. Other tags store it directly.
	if (group == _tag_code_particle_model || group == _tag_code_particle)
		lookup.material_reference = particle_get_tag_interface(render_tag_index)->shader_reference();
	else
	{
		lookup.render_tag = (s_particle_model_render_tag const *)g_tag_instances[render_tag_index & k_tag_index_mask].bytes;
		lookup.material_reference = lookup.render_tag->data;
	}

	// Find the requested stage and pass at the material's first level of detail.
	// The pass's second variant names the vertex shader. Use its mesh entry.
	lookup.material_template = (s_material_shader_template const *)g_tag_instances[
		*lookup.material_reference & k_tag_index_mask].bytes;
	lookup.tables = lookup.material_template->tables;
	lookup.stage_group = lookup.tables->groups;
	lookup.stage_range = lookup.tables->stage_ranges +
		(SHADER_RANGE_FIRST(lookup.stage_group->stage_range) + stage);
	lookup.pass_entry = TABLE_ENTRY(s_shader_pass_entry const, lookup.tables->passes,
		SHADER_RANGE_FIRST(*lookup.stage_range) + pass);
	lookup.pass_tag = (s_shader_pass_tag const *)g_tag_instances[lookup.pass_entry->pass_tag & k_tag_index_mask].bytes;
	lookup.pass_definition = lookup.pass_tag->definition;
	lookup.variant = lookup.pass_definition->variants + _particle_model_pass_variant;
	lookup.vertex_shader = (s_vertex_shader_tag const *)g_tag_instances[lookup.variant->vertex_shader_tag & k_tag_index_mask].bytes;
	byte const *input_declaration = (byte const *)&lookup.vertex_shader->entries[_vertex_shader_variant_mesh];
	input_cache.mask = 0;
	input_cache.system = 0;
	input_cache.location = 0;
	input_cache.particle = 0;

	// Bind the model's vertex stream once for the whole location.
	if (geometry_cache_block_acquire(&model->geometry, k_geometry_block_read_and_wait))
	{
		lookup.program = lookup.variant->vertex_shader_tag;
		vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, lookup.program, _vertex_shader_variant_mesh);
		s_stream_description const *vertex_stream = model->vertex_stream;
		lookup.vertex_layout = vertex_stream->format;
		lookup.vertex_offset = vertex_stream->offset;
		vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, vertex_stream->buffer,
			vertex_stream->stride, lookup.vertex_offset, g_vertex_stream_descriptor_table[lookup.vertex_layout]);
		vertex_shader_apply(g_shader_cache.binding_cache);
		vertex_compression_set_constants(0, 0);

		// The shader reads system inputs by name; look up the vertex input slot for particle color.
		render_context_initialize(&g_particle_model_shader_context);
		g_particle_model_shader_context.read_function_value = (t_shader_input_function)particle_system_get_shader_input;
		g_particle_model_shader_context.object_index = system_address;
		shader_inputs_set_context(&g_particle_model_shader_context);
		shader_pass_set(model->render_tag_index, _particle_model_pass_group, stage, pass,
			_particle_model_pass_variant, k_shader_scale_for_full_detail);
		draw_context.definition = model;
		draw_context.color_input = vertex_input_index(input_declaration, _vertex_input_type_color);

		// Refresh shared inputs before drawing a mesh for each particle.
		if ((s_particle_system_datum *)system_address != input_cache.system)
		{
			input_cache.system = (s_particle_system_datum *)system_address;
			input_cache.mask &= ~k_particle_inputs_of_system;
		}
		if ((s_particle_location_datum *)location_address != input_cache.location)
		{
			input_cache.location = (s_particle_location_datum *)location_address;
			input_cache.mask &= ~k_particle_inputs_of_location;
		}
		dword input_mask = model->input_mask & k_particle_inputs_shared;
		particle_evaluate_inputs(~input_cache.mask & input_mask, input_cache.system, input_cache.location,
			input_cache.particle, input_cache.values);
		input_cache.mask |= input_mask;
		particle_location_visit_particles(&input_cache, (s_particle_system_datum *)system_address,
			(s_particle_location_datum *)location_address, (t_particle_draw_callback)particle_on_model_draw, &draw_context);
	}
}
