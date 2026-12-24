// @flags /O2 /arch:SSE /Gr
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

struct s_interface_function_context
{
	s_particle_system_datum const *particle_system;
	real (__stdcall *get_shader_input)(s_particle_system_datum const *, long);
	byte field_8[0x70];
};

struct s_particle_sprite_draw_context
{
	s_interface_definition const *sprite_definition;
	byte const *bitmap;
	byte const *sequence;
	real aspect_ratio;
};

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

// Selects the bitmap sequence and shader pass and draws each particle at the location as a sprite.
// @retail 0x2243c0
void __stdcall particle_render_sprite_pass(s_interface_definition *arg_0, long arg_1, long arg_2,
	long arg_3, long arg_4, long arg_5)
{
	s_particle_sprite_draw_context local_0;
	s_particle_input_cache local_1;
	byte const *local_2 = (byte const *)arg_0;
	if (*(long const *)(local_2 + 0x8c) > 0)
	{
		render_context_initialize(&g_particle_sprite_shader_context);
		g_particle_sprite_shader_context.particle_system = (s_particle_system_datum const *)arg_1;
		g_particle_sprite_shader_context.get_shader_input = particle_system_get_shader_input;
		shader_inputs_set_context(&g_particle_sprite_shader_context);
		if (particle_sprite_bind_shader_pass(arg_3, g_real_math_identity_matrix4x3, *(word const *)(local_2 + 4), arg_4, arg_5))
		{
			byte const *local_3 = *(byte const *const *)(local_2 + 0x90);
			local_1.mask = 0;
			local_1.system = 0;
			local_1.location = 0;
			local_1.particle = 0;
			local_0.sprite_definition = arg_0;
			local_0.aspect_ratio = 1.0f;
			local_0.bitmap = 0;
			local_0.sequence = 0;
			long local_4 = **(short const *const *)(local_3 + 0x60);
			if (local_4 != NONE)
			{
				long local_5 = *(long const *)(*(byte const *const *)(local_3 + 8) + local_4 * 12);
				if (local_5 != NONE)
				{
					local_0.bitmap = g_tag_instances[local_5 & 0xffff].bytes;
					long local_6 = *(long const *)(local_0.bitmap + 0x3c);
					if (local_6 > 0)
						local_0.sequence = *(byte const *const *)(local_0.bitmap + 0x40) +
							(*(short const *)(local_2 + 8) % local_6) * 0x3c;
					if (*(long const *)(local_0.bitmap + 0x44) <= 0)
						goto local_7;
					byte const *local_8 = *(byte const *const *)(local_0.bitmap + 0x48);
					short local_9 = *(short const *)(local_8 + 4);
					short local_10 = *(short const *)(local_8 + 6);
					if (local_9 != local_10)
						local_0.aspect_ratio = (real)local_9 / (real)local_10;
				}
			}
			{
			if (arg_1)
			{
				local_1.system = (void *)arg_1;
				local_1.mask = 0;
			}
			if (arg_2)
			{
				local_1.location = (void *)arg_2;
				local_1.mask = 0;
			}
			dword local_11 = *(dword const *)(local_2 + 0x98) & 0x107f0;
			particle_evaluate_inputs(local_11, local_1.system, local_1.location,
				local_1.particle, local_1.values);
			local_1.mask |= local_11;
			particle_location_visit_particles((s_particle_value_cache *)&local_1,
				(s_particle_system_datum *)arg_1, (s_particle_location_datum *)arg_2,
				(t_particle_draw_callback)particle_on_sprite_draw, &local_0);
			}
		local_7:
			g_particle_sprite_pass_active = false;
		}
	}
}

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

/* the values of the shader-pass lookup are the fields of one local record, as
   in material_pass_select and shader_draw_to_target: retail masks the fallback tag in place, keeps the
   tag table in EDI, forms the pass entry's address before reading through it,
   and carries the vertex stream's type and offset alongside the lookup */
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

// Binds the model geometry and vertex program and draws a mesh for each particle at the location.
// @retail 0x224db0
void __stdcall particle_render_model_pass(s_interface_definition *arg_0, long arg_1, long arg_2,
	long arg_3, long arg_4)
{
	s_particle_model_draw_context local_0;
	s_particle_input_cache local_1;
	s_particle_shader_pass_lookup lookup;
	byte *local_2 = (byte *)arg_0;
	long const local_tag = *(long const *)(local_2 + 0x1c);
	lookup.instance = &g_tag_instances[(short)*(long const *)(local_2 + 0x1c)];
	dword group = *(dword const *)lookup.instance->group_and_index;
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
		((*(word const *)lookup.entry & 0x1ff) + arg_3);
	lookup.pass_entry = *(byte const *const *)(lookup.tables + 0x14) +
		((*lookup.range & 0x1ff) + arg_4) * 10;
	lookup.pass_data = g_tag_instances[*(long const *)(lookup.pass_entry + 4) & 0xffff].bytes;
	lookup.records = *(byte const *const *)(lookup.pass_data + 0x20);
	lookup.record = *(byte const *const *)(lookup.records + 4) + 0x132;
	lookup.program_data = g_tag_instances[*(long const *)(lookup.record + 0x100) & 0xffff].bytes;
	byte const *local_11 = *(byte const *const *)(lookup.program_data + 8) + 0x1c;
	local_1.mask = 0;
	local_1.system = 0;
	local_1.location = 0;
	local_1.particle = 0;
	if (geometry_cache_block_acquire((s_geometry_block_info *)(local_2 + 0xa0), 3))
	{
		lookup.program = *(long const *)(lookup.record + 0x100);
		vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, lookup.program, 1);
		byte const *local_12 = *(byte const *const *)(local_2 + 0x9c);
		lookup.vertex_type = local_12[0];
		lookup.vertex_offset = *(long const *)(local_12 + 8);
		vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, *(long const *)(local_12 + 0x10),
			local_12[1], lookup.vertex_offset, g_vertex_stream_descriptor_table[lookup.vertex_type]);
		vertex_shader_apply(g_shader_storage.binding_cache);
		vertex_compression_set_constants(0, 0);
		render_context_initialize(&g_particle_model_shader_context);
		g_particle_model_shader_context.get_shader_input = particle_system_get_shader_input;
		g_particle_model_shader_context.particle_system = (s_particle_system_datum const *)arg_1;
		shader_inputs_set_context(&g_particle_model_shader_context);
		shader_pass_set(*(long const *)(local_2 + 0x1c), 0, arg_3, arg_4, 1, 10000.0f);
		local_0.mesh_settings = arg_0;
		local_0.constant_index = vertex_input_index(local_11, 14);
		if ((void *)arg_1 != local_1.system)
		{
			local_1.system = (void *)arg_1;
			local_1.mask &= 0xfffff98f;
		}
		if ((void *)arg_2 != local_1.location)
		{
			local_1.location = (void *)arg_2;
			local_1.mask &= 0xfffecf7f;
		}
		dword local_16 = *(dword const *)(local_2 + 0xd8) & 0x107f0;
		particle_evaluate_inputs(~local_1.mask & local_16, local_1.system, local_1.location,
			local_1.particle, local_1.values);
		local_1.mask |= local_16;
		particle_location_visit_particles((s_particle_value_cache *)&local_1,
			(s_particle_system_datum *)arg_1, (s_particle_location_datum *)arg_2,
			(t_particle_draw_callback)particle_on_model_draw, &local_0);
	}
}
