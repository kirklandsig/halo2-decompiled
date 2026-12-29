// @flags /O2 /Gr
/* Keeps the list of widgets attached to each object and calls their types to update and draw them.
   Antennas, cloth and liquids share the list. Each widget holds a handle into its own type's pool.
   object_widgets_new builds the list. render_queue_fill_surface_record near the end chooses the shaders for one
   pass of a surface in the render queue, for cloth and also for the rings around a hill or a bomb site. */

#include "tag_groups.h"
#include "shader_pass_records.h"
#include "base_definitions.h"
#include "globals.h"
#include "render_view_storage.h"
#include "data_array.h"
#include "effects.h"
#include "object_widgets.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "geometry_materials.h"
#include "render_modes.h"
#include "render_queue_sources.h"
#include "render_light_setup.h"
#include "render_visibility_lists.h"
#include "visibility_query_record.h"
#include "render_queue.h"
#include "record_pool.h"
#include "flexible_chain.h"
#include "cloth_pool.h"
#include "flexible_surface.h"
#include "liquids.h"
#include "particle_tag_interface.h"

void render_queue_add_surface(short group, long tag, long unused_part_type, real screen_size, t_record_fill fill,
	dword draw, t_transparent_draw_callback callback, void *geometry_handle, point3f const *position);

enum { k_object_widget_capacity = 0x40 };

// Cloth and objective rings share this group. The other sort groups are in render_queue.h.
enum { _sort_group_queued_surface = 0 };
#define k_widget_screen_size 640.0f // In pixels. The size selects the level of detail of the material.

struct s_widget
{
	word salt; // The pool's mark that tells this use of the slot from others (data_array.h). Zero in a free slot.
	short type; // Its place in g_object_widget_type_table.
	long handle; // In the pool of that type, or NONE.
	long next_widget_index; // In the object's list, or NONE at its end.
};
CHECK_SIZE(s_widget, 0xc);
CHECK_OFFSET(s_widget, handle, 4);
CHECK_OFFSET(s_widget, next_widget_index, 8);

// The widget table and its lookup both take a signed group tag.
struct s_widget_reference
{
	long group_tag;
	long tag_index;
};
CHECK_SIZE(s_widget_reference, sizeof(s_tag_reference));
CHECK_OFFSET(s_object_definition, widgets, 0x9c);

#define WIDGET_GET(index) TABLE_ENTRY(s_widget, g_object_widgets->data, ((index) & k_record_pool_index_mask))

// Does nothing. Fills the catch_up and draw slots of cloth, which needs neither operation.
// The widget code calls only draw. Nothing calls catch_up.
static void __stdcall widget_null_callback(long, long)
{
}

// The routines of the three widget types, in the field order of s_widget_type. The second value is unknown04.
// Any later zero means that the type has no such routine.
// The table passes handles and function addresses in 32-bit slots for all three widget types.
s_widget_type g_object_widget_type_table[k_object_widget_type_count] =
{
	{
		_tag_code_antenna,
		0x0,
		(void (*)(void))antennas_pool_create,
		(void (*)(void))antennas_activate,
		(void (*)(void))antennas_deactivate,
		(void *)antennas_pool_forget,
		(long (__stdcall *)(long, long))antenna_chain_create,
		(void (__stdcall *)(long))antenna_chain_release,
		(void (__stdcall *)(long))antennas_chains_advance_all,
		(long)antenna_catch_up,
		0,
		0,
		0,
		(void (__stdcall *)(short, long))antenna_queue_draw
	},
	{
		_tag_code_cloth,
		0x0,
		(void (*)(void))cloths_initialize,
		(void (*)(void))cloths_activate,
		(void (*)(void))cloths_deactivate,
		(void *)cloths_dispose,
		(long (__stdcall *)(long, long))cloth_new,
		(void (__stdcall *)(long))cloth_delete,
		(void (__stdcall *)(long))cloths_update,
		(long)widget_null_callback,
		(long)cloth_draw_pass,
		(t_transparent_draw_callback)cloth_draw_transparent_layers,
		(long (__stdcall *)(long))cloth_get_material,
		(void (__stdcall *)(short, long))widget_null_callback
	},
	{
		_tag_code_liquid,
		0x0,
		(void (*)(void))liquids_initialize,
		(void (*)(void))liquids_activate,
		(void (*)(void))liquids_deactivate,
		(void *)liquids_dispose,
		(long (__stdcall *)(long, long))liquid_create_or_retarget,
		(void (__stdcall *)(long))liquid_delete,
		(void (__stdcall *)(long))liquids_update,
		0,
		0,
		0,
		0,
		0
	}
};

// Returns the widget type for a tag group. A definition can ask for a group that has none, which gives NONE.
PRIVATE short widget_type_find(long group_tag)
{
	short i;

	for (i = 0; i < k_object_widget_type_count; i++)
	{
		if (g_object_widget_type_table[i].group_tag == group_tag)
			return i;
	}

	return NONE;
}

// Allocates the pool of 64 widgets and initializes each widget type.
// @retail 0xd4830
void object_widgets_initialize(void)
{
	short i;

	g_object_widgets = data_new_inlined("widget", k_object_widget_capacity, sizeof(s_widget), 0, g_game_state_allocator);

	for (i = 0; i < k_object_widget_type_count; i++)
	{
		if (g_object_widget_type_table[i].initialize)
			g_object_widget_type_table[i].initialize();
	}
}

// Empties and enables the widget pool and activates each widget type for a new map.
// @retail 0xd4890
void object_widgets_on_map_load(void)
{
	short i;

	g_object_widgets->valid = 1;
	record_pool_release_all(g_object_widgets);

	for (i = 0; i < k_object_widget_type_count; i++)
	{
		if (g_object_widget_type_table[i].activate)
			g_object_widget_type_table[i].activate();
	}
}

// Deactivates the widget types and marks the widget pool invalid when a map ends.
// @retail 0xd48d0
void object_widgets_on_map_unload(void)
{
	short i;

	for (i = 0; i < k_object_widget_type_count; i++)
	{
		if (g_object_widget_type_table[i].deactivate)
			g_object_widget_type_table[i].deactivate();
	}

	g_object_widgets->valid = 0;
}

// Updates all widget types. The long holds the bits of a real giving the frame time in seconds.
// Cloth takes one step regardless of elapsed time.
// @retail 0xd4db0
void __stdcall object_widgets_update_frame(long elapsed_seconds_bits)
{
	long const *elapsed_seconds_reference = &elapsed_seconds_bits;
	s_widget_type *entry = g_object_widget_type_table;

	for (long remaining = k_object_widget_type_count; remaining != 0; --remaining, ++entry)
	{
		if (entry->advance_simulation)
			entry->advance_simulation(*elapsed_seconds_reference);
	}
}

// Creates the widgets that the object's definition asks for and links them to the object. A widget is left
// out when its type fails to create it. Any previous list is discarded without freeing it.
// @retail 0xd4900
void object_widgets_new(long object_index)
{
	s_object_header_datum *header =
		TABLE_ENTRY(s_object_header_datum, g_object_headers->data, (object_index & k_object_pool_index_mask));
	s_object_common_datum *object = header->object;
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	short i;

	object->widget_head = NONE;

	for (i = 0; i < definition->widgets.count; i++)
	{
		s_widget_reference *reference = &((s_widget_reference *)definition->widgets.address)[i];
		short type = widget_type_find(reference->group_tag);

		if (type != NONE && reference->tag_index != NONE)
		{
			s_widget_type *widget_type = &g_object_widget_type_table[type];
			long widget_index = record_pool_allocate(g_object_widgets);

			if (widget_index != NONE)
			{
				s_widget *widget = WIDGET_GET(widget_index);

				widget->type = type;

				if (widget_type->create)
				{
					widget->handle = widget_type->create(reference->tag_index, object_index);

					if (widget->handle != NONE)
					{
						widget->next_widget_index = object->widget_head;
						object->widget_head = widget_index;
					}
					else
					{
						record_pool_release(g_object_widgets, widget_index);
					}
				}
				else
				{
					widget->next_widget_index = object->widget_head;
					object->widget_head = widget_index;
					widget->handle = NONE;
				}
			}
		}
	}
}

// Releases each widget from its type's pool before freeing its entry in the shared widget list.
// @retail 0xd4a60
void object_widgets_delete(long object_index)
{
	s_object_header_datum *header =
		TABLE_ENTRY(s_object_header_datum, g_object_headers->data, (object_index & k_object_pool_index_mask));
	s_object_common_datum *object = header->object;
	long widget_index = object->widget_head;

	while (widget_index != NONE)
	{
		s_widget *widget = WIDGET_GET(widget_index);
		long next_index = widget->next_widget_index;

		if (widget->handle != NONE)
			g_object_widget_type_table[widget->type].dispose(widget->handle);

		record_pool_release(g_object_widgets, widget_index);
		widget_index = next_index;
	}

	object->widget_head = NONE;
}

// Removes the first widget with this handle, regardless of type. A handle of NONE matches nothing.
// @retail 0xd4ae0
void object_widget_delete(long object_index, long handle)
{
	if (handle != NONE)
	{
		s_object_header_datum *header =
			TABLE_ENTRY(s_object_header_datum, g_object_headers->data, (object_index & k_object_pool_index_mask));
		s_object_common_datum *object = header->object;
		long widget_index = object->widget_head;

		if (widget_index != NONE)
		{
			s_widget *widget = WIDGET_GET(widget_index);

			if (widget->handle == handle)
			{
				s_widget_type *widget_type = &g_object_widget_type_table[widget->type];
				object->widget_head = widget->next_widget_index;

				if (widget->handle != NONE)
					widget_type->dispose(widget->handle);

				record_pool_release(g_object_widgets, widget_index);
			}
			else
			{
				while (widget_index != NONE)
				{
					s_widget *previous = WIDGET_GET(widget_index);
					long next_index = previous->next_widget_index;
					if (next_index == NONE)
						break;
					widget = WIDGET_GET(next_index);
					if (widget->handle == handle)
					{
						previous->next_widget_index = widget->next_widget_index;
						if (widget->handle != NONE)
							g_object_widget_type_table[widget->type].dispose(widget->handle);
						record_pool_release(g_object_widgets, next_index);
						break;
					}
					widget_index = next_index;
				}
			}
		}
	}
}

// Fills the sort record for one shader pass of a surface. Returns true if the selected shader variant is not NONE.
// group selects the material's level of detail, stage the render mode and pass_index the pass within that mode.
// t_record_fill in render_queue.h calls these arguments pass, stage and entry.
// The lightmap stage always uses the object lightmap variant. The shadow caster stage uses the
// single-object variant for an object shadow in the small shadow map and the model variant otherwise.
// Both stages override the material's choice. Other stages keep it.
// NONE returns false so the caller skips this pass. Nothing here uses context or handle, which every fill routine takes.
// @retail 0xd4bc0
bool __stdcall render_queue_fill_surface_record(long tag, long context, long group, long stage,
	long pass_index, long handle, void *record)
{
	s_sort_record *out = (s_sort_record *)record;
	out->group = _sort_group_queued_surface;
	out->geometry_key = NONE;
	out->subkey = k_no_sort_subkey;
	out->material_variant = material_stage_choose_variant(tag, stage, group, true, false);
	if (stage == _render_mode_lightmap)
		out->material_variant = _lightmap_kind_object;
	else if (stage == _render_mode_shadow_casters)
		out->material_variant = (bool)((g_render_view_storage.flags >> _view_light_is_object_shadow_bit) & 1) &&
			!(bool)((g_render_view_storage.flags >> _view_light_uses_full_shadow_map_bit) & 1) ?
			_shadow_caster_model_alone : _shadow_caster_model;
	bool result = out->material_variant != (byte)NONE;
	if (result)
	{
		// Particles supply the template reference through their tag interface.
		long const *reference;
		// This group lookup uses the signed low word of the tag index.
		dword kind = g_tag_instances[(short)tag].group_tag;
		if (kind == _tag_code_particle_model || kind == _tag_code_particle)
			reference = particle_get_tag_interface(tag)->shader_reference();
		else
			reference = &((s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes)->data->template_index;
		s_shader_pass_tables *tables =
			((s_material_shader_template *)g_tag_instances[*reference & k_tag_index_mask].bytes)->tables;
		s_shader_stage_group const *row = TABLE_ENTRY(s_shader_stage_group const, tables->groups, group);
		long first_stage = SHADER_RANGE_FIRST(row->stage_range);
		long first_pass = SHADER_RANGE_FIRST(tables->stage_ranges[first_stage + stage]);
		s_shader_pass_entry const *selected = TABLE_ENTRY(s_shader_pass_entry const, tables->passes, first_pass + pass_index);
		long pass_tag = selected->pass_tag;
		s_shader_pass_variant *variants =
			((s_shader_pass_tag *)g_tag_instances[pass_tag & k_tag_index_mask].bytes)->definition->variants;
		out->pass = variants;
		out->vertex_shader_variant = 0;
		out->object = 0;
	}
	return result;
}

// Submits an object's widgets for drawing in a render queue. group is a _render_queue_* and flags holds the
// k_visible_item_*_flag bits of the listed object. Cloth enters the queue at a fixed screen size.
// Antennas queue an empty draw callback in the player view. Liquids skip this path.
// In a light's queues the listed object's visibility flags apply to its whole attachment tree.
// @retail 0xd4cf0
void __stdcall object_widgets_submit_for_draw(long object_index, short group, dword flags)
{
	dword const *flags_reference = &flags;
	s_object_header_datum *header =
		TABLE_ENTRY(s_object_header_datum, g_object_headers->data, (object_index & k_object_pool_index_mask));
	s_object_common_datum *object = header->object;
	long index = object->widget_head;
	while (index != NONE)
	{
		s_widget *widget = WIDGET_GET(index);
		s_widget_type *type = &g_object_widget_type_table[widget->type];
		if ((group != _render_queue_shadow_casters || (*flags_reference & k_visible_item_casts_shadow_flag)) &&
			(group != _render_queue_lit || (*flags_reference & k_visible_item_is_lit_flag)))
		{
			if (type->draw_pass_function)
			{
				render_queue_add_surface(group, type->get_widget_material(widget->handle), NONE, k_widget_screen_size,
					(t_record_fill)render_queue_fill_surface_record, type->draw_pass_function, type->draw_transparent_layers,
					(void *)widget->handle, &object->bounds_center);
			}
			if (type->draw)
				type->draw(group, widget->handle);
		}
		index = widget->next_widget_index;
	}
}
