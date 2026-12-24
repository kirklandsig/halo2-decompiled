// @flags /O2 /arch:SSE /Gr

// Sets up the shader pass, the textures or geometry and the shared inputs for the particles of one location,
// then has each particle drawn as a sprite or as a model.

#include "shader_cache.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "particle_render_passes.h"
#include "effects.h"
#include "vertex_inputs.h"

struct s_particle_system_datum;
struct s_particle_location_datum;
struct s_particle_motion_view;
struct s_particle_value_cache;
struct s_draw_sprite_seed;
struct s_draw_value_cache;
struct s_draw_sprite_context;

typedef void (__stdcall *t_particle_draw_callback)(s_particle_motion_view *, s_particle_value_cache *,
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
	byte const *bitmap;
	byte const *sequence;
	real aspect_ratio;
};

// The 17 particle inputs. A set bit in mask says that the value is up to date for the system, location and
// particle.
struct s_particle_input_cache
{
	real values[17];
	dword mask;
	void *system;
	void *location;
	void const *particle;
};

s_interface_function_context g_particle_sprite_shader_context;
s_interface_function_context g_particle_model_shader_context;
extern byte g_particle_sprite_pass_active;
extern transform4x3f *g_real_math_identity_matrix4x3;
void render_context_initialize(s_interface_function_context *);
void shader_inputs_set_context(void *);
real __stdcall particle_system_get_shader_input(s_particle_system_datum const *, long);
bool particle_sprite_bind_shader_pass(long tag, transform4x3f const *matrix, long variant, long stage, long pass);
void __stdcall particle_evaluate_inputs(dword, void *, void *, void const *, real *);
void particle_location_visit_particles(s_particle_value_cache *, s_particle_system_datum *, s_particle_location_datum *,
	t_particle_draw_callback, void *);
void __stdcall particle_on_sprite_draw(s_draw_sprite_seed const *, s_particle_value_cache *,
	point3f *, point3f *, real, color4f const *, s_draw_sprite_context *);

// Draws sprites using the tag's sequence index modulo the sequence count and the first bitmap's
// aspect ratio. Without a bitmap reference the ratio defaults to 1. A referenced tag with no bitmaps,
// a missing shader or a failed pass binding prevents drawing.
// @retail 0x2243c0
void __stdcall particle_render_sprite_pass(s_interface_definition *definition, long drawn_system, long drawn_location,
	long tag_index, long stage, long pass)
{
	s_particle_sprite_draw_context draw_context;
	s_particle_input_cache input_cache;
	byte const *definition_bytes = (byte const *)definition;
	if (*(long const *)(definition_bytes + 0x8c) > 0)
	{
		render_context_initialize(&g_particle_sprite_shader_context);
		g_particle_sprite_shader_context.particle_system = (s_particle_system_datum const *)drawn_system;
		g_particle_sprite_shader_context.get_shader_input = particle_system_get_shader_input;
		shader_inputs_set_context(&g_particle_sprite_shader_context);
		if (particle_sprite_bind_shader_pass(tag_index, g_real_math_identity_matrix4x3, *(word const *)(definition_bytes + 4), stage, pass))
		{
			byte const *first_shader = *(byte const *const *)(definition_bytes + 0x90);
			input_cache.mask = 0;
			input_cache.system = 0;
			input_cache.location = 0;
			input_cache.particle = 0;
			draw_context.sprite_definition = definition;
			draw_context.aspect_ratio = 1.0f;
			draw_context.bitmap = 0;
			draw_context.sequence = 0;
			long bitmap_slot = **(short const *const *)(first_shader + 0x60);
			if (bitmap_slot != NONE)
			{
				long bitmap_tag_index = *(long const *)(*(byte const *const *)(first_shader + 8) + bitmap_slot * 12);
				if (bitmap_tag_index != NONE)
				{
					draw_context.bitmap = g_tag_instances[bitmap_tag_index & 0xffff].bytes;
					long sequence_count = *(long const *)(draw_context.bitmap + 0x3c);
					if (sequence_count > 0)
						draw_context.sequence = *(byte const *const *)(draw_context.bitmap + 0x40) +
							(*(short const *)(definition_bytes + 8) % sequence_count) * 0x3c;
					if (*(long const *)(draw_context.bitmap + 0x44) <= 0)
						goto finish_pass;
					byte const *first_bitmap = *(byte const *const *)(draw_context.bitmap + 0x48);
					short width = *(short const *)(first_bitmap + 4);
					short height = *(short const *)(first_bitmap + 6);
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
			dword input_mask = *(dword const *)(definition_bytes + 0x98) & 0x107f0;
			particle_evaluate_inputs(input_mask, input_cache.system, input_cache.location,
				input_cache.particle, input_cache.values);
			input_cache.mask |= input_mask;
			particle_location_visit_particles((s_particle_value_cache *)&input_cache,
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
struct s_draw_mesh_context;
c_particle_tag_interface *particle_get_tag_interface(long);
bool geometry_cache_block_acquire(s_geometry_block_info *, dword);
void vertex_shader_load(s_shader_cache *, long, long);
void vertex_stream_add(s_shader_cache *, long, long, long, byte const *);
void __stdcall vertex_shader_apply(void *);
void vertex_compression_set_constants(real const *, long);
void shader_pass_set(long, long, long, long, long, real);
void __stdcall particle_on_model_draw(s_draw_mesh_seed const *, s_draw_value_cache *,
	point3f const *, vector3f const *, real, color4f const *, s_draw_mesh_context const *);

/* The steps from a material to its shader pass and vertex program. They are fields of one record, as in
   material_pass_select and shader_draw_to_target, to match the original's code. */
struct s_particle_shader_pass_lookup
{
	s_tag_instance const *instance;
	long const *parameters;
	byte const *fallback_data;
	byte const *template_data;
	byte const *tables;
	byte const *entry;
	word const *range;
	byte const *pass_entry;
	byte const *pass_data;
	byte const *records;
	byte const *record;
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
	byte *definition_bytes = (byte *)definition;
	long const local_tag = *(long const *)(definition_bytes + 0x1c);
	lookup.instance = &g_tag_instances[(short)*(long const *)(definition_bytes + 0x1c)];
	dword group = *(dword const *)lookup.instance->group_and_index;
	// 'PRTM' and 'prt3' tags give their material through their interface, any other tag holds it at +0x24.
	if (group == 0x5052544d || group == 0x70727433)
		lookup.parameters = particle_get_tag_interface(local_tag)->particle_get_material_parameters();
	else
	{
		lookup.fallback_data = g_tag_instances[local_tag & 0xffff].bytes;
		lookup.parameters = *(long const *const *)(lookup.fallback_data + 0x24);
	}
	lookup.template_data = g_tag_instances[*lookup.parameters & 0xffff].bytes;
	lookup.tables = *(byte const *const *)(lookup.template_data + 0x5c);
	lookup.entry = *(byte const *const *)(lookup.tables + 4);
	lookup.range = (word const *)*(byte const *const *)(lookup.tables + 0xc) +
		((*(word const *)lookup.entry & 0x1ff) + stage);
	lookup.pass_entry = *(byte const *const *)(lookup.tables + 0x14) +
		((*lookup.range & 0x1ff) + pass) * 10;
	lookup.pass_data = g_tag_instances[*(long const *)(lookup.pass_entry + 4) & 0xffff].bytes;
	lookup.records = *(byte const *const *)(lookup.pass_data + 0x20);
	lookup.record = *(byte const *const *)(lookup.records + 4) + 0x132;
	lookup.program_data = g_tag_instances[*(long const *)(lookup.record + 0x100) & 0xffff].bytes;
	byte const *input_declaration = *(byte const *const *)(lookup.program_data + 8) + 0x1c;
	input_cache.mask = 0;
	input_cache.system = 0;
	input_cache.location = 0;
	input_cache.particle = 0;
	if (geometry_cache_block_acquire((s_geometry_block_info *)(definition_bytes + 0xa0), 3))
	{
		lookup.program = *(long const *)(lookup.record + 0x100);
		vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, lookup.program, 1);
		byte const *vertex_stream = *(byte const *const *)(definition_bytes + 0x9c);
		lookup.vertex_type = vertex_stream[0];
		lookup.vertex_offset = *(long const *)(vertex_stream + 8);
		vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, *(long const *)(vertex_stream + 0x10),
			vertex_stream[1], lookup.vertex_offset, g_vertex_stream_descriptor_table[lookup.vertex_type]);
		vertex_shader_apply(g_shader_storage.binding_cache);
		vertex_compression_set_constants(0, 0);
		render_context_initialize(&g_particle_model_shader_context);
		g_particle_model_shader_context.get_shader_input = particle_system_get_shader_input;
		g_particle_model_shader_context.particle_system = (s_particle_system_datum const *)drawn_system;
		shader_inputs_set_context(&g_particle_model_shader_context);
		shader_pass_set(*(long const *)(definition_bytes + 0x1c), 0, stage, pass, 1, 10000.0f);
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
		dword input_mask = *(dword const *)(definition_bytes + 0xd8) & 0x107f0;
		particle_evaluate_inputs(~input_cache.mask & input_mask, input_cache.system, input_cache.location,
			input_cache.particle, input_cache.values);
		input_cache.mask |= input_mask;
		particle_location_visit_particles((s_particle_value_cache *)&input_cache,
			(s_particle_system_datum *)drawn_system, (s_particle_location_datum *)drawn_location,
			(t_particle_draw_callback)particle_on_model_draw, &draw_context);
	}
}
