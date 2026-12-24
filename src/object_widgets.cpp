// @flags /O2 /Gr
/* The widgets of objects: antennas, cloths and liquids that hang on an object and move by themselves. This
   file keeps the list of widgets of each object and hands the work on to the code of the widget's type. */

#include "base_definitions.h"
#include "globals.h"
#include "render_view_storage.h"
#include "data_array.h"
#include "effects.h"

/* what the render queue sorts its draws by */
struct s_sort_record
{
	word index;
	word key;
	byte material_variant;
	byte group;
	word subkey;
	word vertex_shader_variant;
	word unknown0a;
	dword geometry_key;
	dword shader_block;
	dword unknown14;
};

typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);
typedef void (__stdcall *t_41490_callback)(void *);

long material_stage_choose_variant(long tag, long stage, long pass, bool first, bool second);
void render_queue_add_surface(short group, long tag, long kind, real distance, t_record_fill fill,
	dword value, t_41490_callback callback, void *context, point3f const *position);

/* A widget type: its tag group (key) and its functions. Some fields hold something else than their names say:
   unknown14 disposes of the type, advance_simulation takes the elapsed seconds, tag_index is the function
   that draws one pass of a surface (0 when the type does not use the render queue), callback draws the
   surface when it is sorted by depth, and get_kind returns the material. */
struct s_widget_type
{
	long key;
	long unknown04;
	void (*initialize)(void);
	void (*activate)(void);
	void (*deactivate)(void);
	void *unknown14;
	long (__stdcall *create)(long arg, long object_index);
	void (__stdcall *dispose)(long handle);
	void (__stdcall *advance_simulation)(long object_index);
	long unknown24;
	long tag_index;
	t_41490_callback callback;
	long (__stdcall *get_kind)(long handle);
	void (__stdcall *draw)(short group, long handle);
};

/* One widget of an object. handle is its index in the pool of its type; next is the object's next widget. */
struct s_widget
{
	word identifier;
	short type;
	long handle;
	long next;
};

/* a widget that an object's definition asks for: the tag group of its type, and its own tag */
struct s_widget_reference
{
	long key;
	long arg;
};

struct s_widget_object_tag_data
{
	byte unknown00[0x9c];
	long count;
	s_widget_reference *references;
};

struct s_widget_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

struct s_widget_object
{
	long tag_index;
	byte unknown04[0xdc - 4];
	long widget_head;
};

void __stdcall antennas_pool_create(void);
void __stdcall antennas_activate(void);
void __stdcall antennas_deactivate(void);
void __stdcall antennas_pool_forget(void);
long __stdcall antenna_chain_create(long, long);
void __stdcall antenna_chain_release(long);
void __stdcall antennas_chains_advance_all(real);
void __stdcall antenna_catch_up(long, long);
void __stdcall antenna_queue_draw(short, long);
void __stdcall cloths_initialize(void);
void __stdcall cloths_activate(void);
void __stdcall cloths_deactivate(void);
void __stdcall cloths_dispose(void);
long __stdcall cloth_new(long, long);
void __stdcall cloth_delete(long);
void __stdcall cloths_update(real);
void __stdcall cloth_draw_pass(long, long, long, long, long, long, void *);
void __stdcall cloth_draw_transparent_layers(void *);
long __stdcall cloth_get_material(long);
void liquids_initialize(void);
void liquids_activate(void);
void liquids_deactivate(void);
void liquids_dispose(void);
long __stdcall liquid_create_or_retarget(long, long);
void __stdcall liquid_delete(long);
void __stdcall liquids_update(real);

/* for the functions that a cloth does not need */
static void __stdcall widget_null_callback(long, long) {}

/* antenna, cloth and liquid */
s_widget_type g_object_widget_type_table[3] =
{
	{
		0x616e7421,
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
		0x636c7764,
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
		(t_41490_callback)cloth_draw_transparent_layers,
		(long (__stdcall *)(long))cloth_get_material,
		(void (__stdcall *)(short, long))widget_null_callback
	},
	{
		0x7464746c,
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

/* Finds the widget type with a tag group, or NONE. */
PRIVATE short widget_type_find(long key)
{
	short i;

	for (i = 0; i < 3; i++)
	{
		if (g_object_widget_type_table[i].key == key)
			return i;
	}

	return NONE;
}

// Allocates the pool of 64 widgets and initializes each widget type.
// @retail 0xd4830
void object_widgets_initialize(void)
{
	short i;

	g_object_widgets = data_new_inlined("widget", 0x40, sizeof(s_widget), 0, g_game_state_allocator);

	for (i = 0; i < 3; i++)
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

	for (i = 0; i < 3; i++)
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

	for (i = 0; i < 3; i++)
	{
		if (g_object_widget_type_table[i].deactivate)
			g_object_widget_type_table[i].deactivate();
	}

	g_object_widgets->valid = 0;
}

// Moves the widgets of all objects on by a frame. The parameter is not an object: it holds the elapsed
// seconds, a real passed as a long. It is read through a pointer to match the original's code.
// @retail 0xd4db0
void __stdcall object_widgets_update_frame(long object_index)
{
	long const *index_reference = &object_index;
	s_widget_type *entry = g_object_widget_type_table;

	for (long remaining = 3; remaining != 0; --remaining, ++entry)
	{
		if (entry->advance_simulation)
			entry->advance_simulation(*index_reference);
	}
}

// Creates the widgets that a new object's definition asks for and links them to the object. A widget is left
// out when its type fails to create it.
// @retail 0xd4900
void object_widgets_new(long object_index)
{
	s_widget_object_header *header = (s_widget_object_header *)(g_object_headers->data + (object_index & 0xffff) * 12);
	s_widget_object *object = (s_widget_object *)header->object;
	s_widget_object_tag_data *field_4_7 = (s_widget_object_tag_data *)g_tag_instances[object->tag_index & 0xffff].bytes;
	short i;

	object->widget_head = NONE;

	for (i = 0; i < field_4_7->count; i++)
	{
		s_widget_reference *reference = &field_4_7->references[i];
		short type = widget_type_find(reference->key);

		if (type != NONE && reference->arg != NONE)
		{
			s_widget_type *widget_type = &g_object_widget_type_table[type];
			long widget_index = record_pool_allocate(g_object_widgets);

			if (widget_index != NONE)
			{
				s_widget *widget = (s_widget *)(g_object_widgets->data + (widget_index & 0xffff) * 12);

				widget->type = type;

				if (widget_type->create)
				{
					widget->handle = widget_type->create(reference->arg, object_index);

					if (widget->handle != NONE)
					{
						widget->next = object->widget_head;
						object->widget_head = widget_index;
					}
					else
					{
						record_pool_release(g_object_widgets, widget_index);
					}
				}
				else
				{
					widget->next = object->widget_head;
					object->widget_head = widget_index;
					widget->handle = NONE;
				}
			}
		}
	}
}

// Deletes all widgets of an object.
// @retail 0xd4a60
void object_widgets_delete(long object_index)
{
	s_widget_object_header *header = (s_widget_object_header *)(g_object_headers->data + (object_index & 0xffff) * 12);
	s_widget_object *object = (s_widget_object *)header->object;
	long widget_index = object->widget_head;

	while (widget_index != NONE)
	{
		s_widget *widget = (s_widget *)(g_object_widgets->data + (widget_index & 0xffff) * 12);
		long next = widget->next;

		if (widget->handle != NONE)
			g_object_widget_type_table[widget->type].dispose(widget->handle);

		record_pool_release(g_object_widgets, widget_index);
		widget_index = next;
	}

	object->widget_head = NONE;
}

// Deletes the one widget of an object that has the given handle, whatever its type. The first widget in the
// list is handled apart from the others.
// @retail 0xd4ae0
void object_widget_delete(long object_index, long handle)
{
    if (handle != NONE)
    {
        s_widget_object_header *header = (s_widget_object_header *)(g_object_headers->data + (object_index & 0xffff) * 12);
        s_widget_object *object = (s_widget_object *)header->object;
        long widget_index = object->widget_head;

        if (widget_index != NONE)
        {
            s_widget *widget = (s_widget *)(g_object_widgets->data + (widget_index & 0xffff) * 12);

            if (widget->handle == handle)
            {
                s_widget_type *widget_type = &g_object_widget_type_table[widget->type];
                object->widget_head = widget->next;

                if (widget->handle != NONE)
                    widget_type->dispose(widget->handle);

                record_pool_release(g_object_widgets, widget_index);
            }
            else
            {
                while (widget_index != NONE)
                {
                    s_widget *previous = (s_widget *)(g_object_widgets->data + (widget_index & 0xffff) * 12);
                    long next_index = previous->next;
                    if (next_index == NONE)
                        break;
                    widget = (s_widget *)(g_object_widgets->data + (next_index & 0xffff) * 12);
                    if (widget->handle == handle)
                    {
                        previous->next = widget->next;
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

// Fills the sort record of a surface for one pass and stage of its material: the shader variant and the
// shader data. Returns false when the material draws nothing in that stage. Stages 3 and 10 have their own
// variants; that of stage 10 depends on bits 4 and 5 of the view's flags. The two tag groups tested are those
// of the particles, whose material comes from their tag interface.
// @retail 0xd4bc0
bool __stdcall render_queue_fill_surface_record(long tag, long context, long pass, long stage,
	long entry, long handle, void *record)
{
	s_sort_record *out = (s_sort_record *)record;
	out->group = 0;
	out->geometry_key = NONE;
	out->subkey = 0xffff;
	out->material_variant = material_stage_choose_variant(tag, stage, pass, true, false);
	if (stage == 3)
		out->material_variant = 2;
	else if (stage == 10)
		out->material_variant = (bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1) ? 0 : 1;
	bool result = out->material_variant != 0xff;
	if (result)
	{
		long const *reference;
		dword kind = *(dword *)g_tag_instances[(short)tag].group_and_index;
		if (kind == 0x5052544d || kind == 0x70727433)
			reference = particle_get_tag_interface(tag)->particle_get_material_parameters();
		else
			reference = *(long **)(g_tag_instances[tag & 0xffff].bytes + 0x24);
		byte *groups = *(byte **)(g_tag_instances[*reference & 0xffff].bytes + 0x5c);
		long group = *(word *)(*(byte **)(groups + 4) + pass * 10) & 0x1ff;
		long first = (*(word **)(groups + 0xc))[group + stage] & 0x1ff;
		long material = *(long *)(*(byte **)(groups + 0x14) + (first + entry) * 10 + 4);
		byte *data = *(byte **)(*(byte **)(g_tag_instances[material & 0xffff].bytes + 0x20) + 4);
		out->shader_block = (dword)data;
		out->vertex_shader_variant = 0;
		out->unknown14 = 0;
	}
	return result;
}



// Draws the widgets of an object in a render group, through the render queue or directly, as their type does.
// Group 1 is drawn only when the flags have bit 0x1000, group 2 only with 0x2000. The material's level of
// detail is always that of a distance of 640.
// @retail 0xd4cf0
void __stdcall object_widgets_submit_for_draw(long object_index, short group, dword flags)
{
    dword const *flags_reference = &flags;
    s_widget_object_header *header = (s_widget_object_header *)(g_object_headers->data + (object_index & 0xffff) * 12);
    s_widget_object *object = (s_widget_object *)header->object;
    long index = object->widget_head;
    while (index != NONE)
    {
        s_widget *widget = (s_widget *)(g_object_widgets->data + (index & 0xffff) * 12);
        s_widget_type *type = &g_object_widget_type_table[widget->type];
        if ((group != 2 || (*flags_reference & 0x2000)) &&
            (group != 1 || (*flags_reference & 0x1000)))
        {
            if (type->tag_index)
            {
                render_queue_add_surface(group, type->get_kind(widget->handle), NONE, 640.0f,
                    (t_record_fill)render_queue_fill_surface_record, type->tag_index, type->callback,
                    (void *)widget->handle, (point3f const *)((byte *)object + 0x30));
            }
            if (type->draw)
                type->draw(group, widget->handle);
        }
        index = widget->next;
    }
}
