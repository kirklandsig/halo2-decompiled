#include "object_tag_definitions.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_iterator.h"
#include "object_tag_definitions.h"

// @flags /O2 /arch:SSE /Gr

/* local views of the object, its header and the object list (the shared
   header data is s_object_header_data in globals.h; 0bad50 and 108a90 keep
   their own views of the same objects) */
struct s_object
{
	byte unknown00[4];
	union
	{
		dword flags;
		struct
		{
			dword : 14;
			dword is_on_garbage_list : 1;
			dword is_exempt_from_cleanup : 1;
			dword : 16;
		};
	};
	byte unknown08[0x14];
	long next_index;
	long next_time;
	byte emblem_foreground;
	byte emblem_background;
	byte export_flags;
	byte unknown27[0xad];
	long network_entity_index;
	byte smoothing_flags;
};

struct s_object_header
{
	short identifier;
	byte is_in_use : 1;
	byte : 7;
	byte type;
	byte unknown04[4];
	s_object *object;
};

struct s_object_list
{
	byte unknown00[4];
	short count;
	short unknown06;
	long first_index;
	byte unknown0c[8];
	long last_loud_shot_time;

};

long *g_object_indices_by_name;
s_object_list *g_object_globals;

struct s_scenario_kind_ab
{
	byte unknown00[0x10];
	short type;
};

// Gives the function values that select an emblem's images and layers on an object.
// @retail 0xbc970
bool object_value_from(long object_index, long id, real *value_out)
{
	real value = 0.0f;
	bool result = false;
	if (object_index != NONE)
	{
		s_object *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
		s_scenario_kind_ab *scenario = (s_scenario_kind_ab *)g_scenario;
		if ((object->export_flags & 8) || !scenario || scenario->type != 0)
		{
			switch (id)
			{
			case 0x0d0005ff: value = 1.0f; break;
			case 0x170005fa: value = object->emblem_foreground * (1.0f / 64.0f); break;
			case 0x170005fb: value = object->emblem_background * (1.0f / 32.0f); break;
			case 0x180005fc: if (!(object->export_flags & 1)) value = 1.0f; break;
			case 0x1d0005fd: value = (object->export_flags & 2) ? 1.0f : -1.0f; break;
			case 0x1d0005fe: value = (object->export_flags & 4) ? 1.0f : -1.0f; break;
			}
			result = true;
		}
	}
	*value_out = value;
	return result;
}

struct s_local_time
{
	long year;
	long month;
	long day;
	long hour;
	long minute;
	long second;
};

void local_time_get(s_local_time *time);
long holiday_get_today();

// Gives a function value from the time since a weapon last fired loudly.
// @retail 0xbca70
real loud_shot_get_function_value()
{
	long stamp = g_object_globals->last_loud_shot_time;
	real result = 1.0f;
	if (stamp && g_game_time_globals->game_time > stamp)
	{
		real elapsed = (g_game_time_globals->game_time - stamp) * g_game_time_globals->rate;
		if (elapsed > 1.0f)
			result = 0.0f;
		else if (elapsed > 20.0f)
			result = 1.0f;
		else
			result = (elapsed - 15.0f) * 0.2f;
	}
	return result;
}

// Gives the hour of the local time as a fraction of twelve hours.
// @retail 0xbcad0
real clock_hour_get_function_value()
{
	s_local_time time;
	local_time_get(&time);
	long hour = time.hour;
	if (hour < 1)
		hour = 1;
	else if (hour > 24)
		hour = 24;
	return (hour % 12) / 12.0f;
}

// Gives the minute of the local time as a fraction of an hour.
// @retail 0xbcb10
real clock_minute_get_function_value()
{
	s_local_time time;
	local_time_get(&time);
	long minute = time.minute;
	if (minute < 0)
		minute = 0;
	else if (minute > 59)
		minute = 59;
	return minute / 60.0f;
}

// Gives the second of the local time as a fraction of a minute.
// @retail 0xbcb60
real clock_second_get_function_value()
{
	s_local_time time;
	local_time_get(&time);
	long second = time.second;
	if (second < 0)
		second = 0;
	else if (second > 59)
		second = 59;
	return second / 60.0f;
}

// Gives a function value that tells which holiday today is, or 0.
// @retail 0xbcbb0
real holiday_get_function_value()
{
	/* Retail retains the scratch value's stores, including the initial zero. */
	volatile real result = 0.0f;
	switch (holiday_get_today())
	{
	case 1: result = 0.25f; return 0.25f;
	case 2: result = 0.5f; return 0.5f;
	case 3: result = 0.75f; return 0.75f;
	case 4: result = 1.0f; break;
	}
	return result;
}

void object_dispatch_attach_simulation_entity(long object_index);
void object_dispatch_detach_simulation_entity(long object_index);
void object_dispatch_object_removed(long object_index, long a);
void object_dispatch_player_removed(long object_index, long a);

// Returns the object that at present bears a scenario object name, or -1.
// @retail 0xbb760
long object_from_scenario_name(short index)
{
	if (index >= 0 && index < 0x280)
		return g_object_indices_by_name[index];
	return NONE;
}

// Stores the network entity of an object and tells the object's type of it.
// @retail 0xbb780
void object_attach_simulation_entity(long object_index, long value)
{
	((s_object_header *)g_object_headers->data)[object_index & 0xffff].object->network_entity_index = value;
	object_dispatch_attach_simulation_entity(object_index);
}

__declspec(noinline) void object_detach_simulation_entity(long object_index);

// Tells an object's type that its network entity goes away, and clears it.
// @retail 0xbb7b0
void object_detach_simulation_entity(long object_index)
{
	s_object *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	object_dispatch_detach_simulation_entity(object_index);
	object->network_entity_index = NONE;
	object->smoothing_flags = 0;
}

PRIVATE __forceinline void object_clear_notification_inline(long object_index)
{
	s_object *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	object_dispatch_detach_simulation_entity(object_index);
	object->network_entity_index = NONE;
	object->smoothing_flags = 0;
}

// Detaches the network entity from every object that has one.
// @retail 0xbb7f0
void objects_detach_simulation_entities()
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, 0, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		if (state.object->network_entity_index != NONE)
			object_clear_notification_inline(state.iterator.object_index);
	}
}

// Tells every object that an object is being removed, so that it can drop its references.
// @retail 0xbb880
void __stdcall objects_notify_object_removed(long a)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, 0, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		object_dispatch_object_removed(state.iterator.object_index, a);
	}
}

// Tells every object that a player is being removed, so that it can drop its references.
// @retail 0xbb8f0
void objects_notify_player_removed(long a)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, 0, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		object_dispatch_player_removed(state.iterator.object_index, a);
	}
}

// Puts an object on the garbage list with the time it may be deleted from, or takes it off.
// @retail 0xbb950
void object_list_update(long object_index, bool add, long delta)
{
	s_object_header *header = &((s_object_header *)g_object_headers->data)[object_index & 0xffff];
	s_object *object = header->object;

	if (add)
	{
		if (!TEST_FIELD_BIT(object->is_on_garbage_list) && !TEST_FIELD_BIT(object->is_exempt_from_cleanup))
		{
			s_object_list *list = g_object_globals;
			object->next_index = list->first_index;
			list->first_index = object_index;
			object->is_on_garbage_list = 1;
			if (TEST_FIELD_BIT(header->is_in_use))
				list->count++;
		}
		object->next_time = (object->next_time > delta + g_game_time_globals->game_time) ? object->next_time : delta + g_game_time_globals->game_time;
	}
	else if (TEST_FIELD_BIT(object->is_on_garbage_list))
	{
		s_object_list *list = g_object_globals;
		long *link = &list->first_index;
		while (*link != object_index)
			link = &((s_object_header *)g_object_headers->data)[*link & 0xffff].object->next_index;
		long &next = object->next_index;
		*link = next;
		next = NONE;
		object->flags &= ~0x4000UL;
		if (TEST_FIELD_BIT(header->is_in_use))
			list->count--;
	}
}

#include "real_math_types.h"
#include <math.h>

transform4x3f *object_node_transform(long object_index, short node_index);
real angle_subtract_wrapped(real a, real b);
real light_switch_get_fraction();
real game_engine_get_maximum_shield(long player_index, long type);

// Gives the values every object has: vitality, heading, variant, clock, emblem and script values.
// @retail 0xbcc20
bool __stdcall object_query_function_value(long object_index, long id, real *out, bool *active)
{
    byte *object = (byte *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    bool forced_active = false;
    bool result = true;
    real value = 0.0f;
    switch (id)
    {
    case 0x030005a6: value = 1.0f; break;
    case 0x040005a7: value = 0.0f; break;
    case 0x0500055b: value = TEST_FIELD_BIT(((s_object_flags_10a *)object)->has_died) ? 0.0f : 1.0f; break;
    case 0x0700055c:
        {
            transform4x3f *matrix = object_node_transform(object_index, 0);
            if (fabs(matrix->forward.k) < 0.995f)
            {
                real angle = (real)atan2(matrix->forward.i, matrix->forward.j);
                value = angle_subtract_wrapped(angle, *(real *)((byte *)g_scenario + 0x1c)) * 0.15915493667125702f + 0.5f;
            }
            else
                value = 1.0f;
        }
        break;
    case 0x0700055d:
        {
            byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
            byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
            if (*(long *)(model + 0x50) > 0)
            {
                long variant = *(char *)(object + 0xb1) + 1;
                variant = variant < 0 ? 0 : variant > *(long *)(model + 0x50) ? *(long *)(model + 0x50) : variant;
                value = (real)variant / *(long *)(model + 0x50);
            }
        }
        break;
    case 0x070006ba: value = holiday_get_function_value(); break;
    case 0x090006b5: value = loud_shot_get_function_value(); break;
    case 0x0a0006b6: value = clock_hour_get_function_value(); break;
    case 0x0a0006b9: value = 1.0f; break;
    case 0x0c0006b7: value = clock_minute_get_function_value(); break;
    case 0x0c0006b8: value = clock_second_get_function_value(); break;
    case 0x0d000558: value = *(real *)(object + 0xec); break;
    case 0x0f000559: value = *(real *)(object + 0xf0); break;
    case 0x0f0005aa: value = (((dword)object_index * 0x19660d + 0x3c6ef35f) >> 16) * 0.000015259021893143654f; break;
    case 0x0f0005ac:
        if ((g_current_game_options->state != 2 || !((1 << object[0xaa]) & 3) || *(long *)(object + 0x13c) == NONE ||
            game_engine_get_maximum_shield(*(long *)(object + 0x13c), 2) > 0.0f) && *(real *)(object + 0xf0) == 0.0f)
            value = 1.0f;
        else
            value = 0.0f;
        break;
    case 0x100006b4: value = 1.0f; break;
    case 0x13000556: value = *(real *)(object + 0xf8); break;
    case 0x130006bb: value = light_switch_get_fraction(); break;
    case 0x15000557: value = *(real *)(object + 0xf4); break;
    case 0x1800055a: value = *(real *)(object + 0xf0) - 1.0f; break;
    case 0x1a00071a: value = *(real *)((byte *)g_object_globals + 0x70); break;
    case 0x1a00071b: value = *(real *)((byte *)g_object_globals + 0x74); break;
    case 0x1a00071c: value = *(real *)((byte *)g_object_globals + 0x78); break;
    case 0x1a00071d: value = *(real *)((byte *)g_object_globals + 0x7c); break;
    case 0x0d0005ff: case 0x170005fa: case 0x170005fb:
    case 0x180005fc: case 0x1d0005fd: case 0x1d0005fe:
        forced_active = object_value_from(object_index, id, &value); break;
    default: result = false; break;
    }
    if (value < 0.0f)
        value = 0.0f;
    else if (value > 1.0f)
        value = 1.0f;
    *out = value;
    if (forced_active)
        *active = true;
    else
        *active = value > 0.0f;
    return result;
}

/* the base object type (g_object_type_base): its name, group tag, datum size, its
   callbacks and its type list, which holds only itself */
struct s_object_base_type_definition
{
    char const *name;
    long group_tag;
    short datum_size;
    short unknown0a;
    long unknown0c;
    void *functions[29];
    void *types[2];
    byte unknown8c[0xc8 - 0x8c];
};

void __stdcall object_create_variant_objects(long index);
void __stdcall callback_ignore_argument(dword value);

extern s_object_base_type_definition g_object_type_base;

s_object_base_type_definition g_object_type_base =
{
    "object",
    'obje',
    0x12c,
    NONE,
    NONE,
    {
        NULL, NULL, NULL, NULL,
        NULL, NULL, NULL, NULL,
        NULL, NULL, (void *)object_create_variant_objects, NULL,
        NULL, NULL, NULL, (void *)object_query_function_value,
        NULL, NULL, NULL, NULL,
        NULL, NULL, NULL, NULL,
        NULL, NULL, NULL, NULL,
        (void *)callback_ignore_argument
    },
    { &g_object_type_base, NULL }
};

struct s_colour_choice_ab
{
    real weight;
    color3f lower;
    color3f upper;
    long required_model_variant;
};
struct s_colour_choices_ab
{
    long count;
    s_colour_choice_ab *choices;
    long function_count;
    struct s_colour_function_ab *functions;
};
hsv3f *red_green_blue_to_hue(color3f const *rgb, hsv3f *hsv);
color3f *color_interpolate(color3f *result, color3f const *a, color3f const *b, dword flags, real t);
color3f *hue_to_red_green_blue(hsv3f const *hsv, color3f *rgb);
void object_render_state_update_colors(long object_index, bool force);

// Sets an object's tint colors from those given, or picks them by weight from its definition.
// @retail 0xbe240
void __stdcall object_choose_tint_colors(long object_index, dword color_mask, color3f const *colors)
{

    byte *object = (byte *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    s_object_definition const *definition = (s_object_definition const *)g_tag_instances[*(long *)object & 0xffff].bytes;
    color3f *output = (color3f *)(object + *(short *)(object + 0x126));
    long count = (long)((dword)(long)*(short *)(object + 0x124) / 12) / 2;
    for (long i = 0; count > i; ++i)
    {
        s_colour_choices_ab const *entry = &((s_colour_choices_ab const *)definition->tint_sets.address)[i];
        if (color_mask & (1 << i))
            output[i] = colors[i];
        else
        {
            output[i] = *(color3f *)g_color_rgb_white;
            long choice_count = entry->count;
            if (0 < choice_count)
            {
                long last = NONE;
                dword eligible = 0;
                long variant = 0;
                real weight = 0.0f;
                real index = (real)i;
                real seed = (real)fabs((*(real *)(object + 0x6c) * 744.1241455078125f + *(real *)(object + 0x64) * 315.89312744140625f + index * 431.1289367675781f) + *(real *)(object + 0x68) * 587.1294555664062f);
                real selection = (real)fmod(seed, 1.0f);
                seed = (real)fabs(index * 0.7121099829673767f + *(real *)(object + 0x68));
                real blend = (real)fmod(seed, 1.0f);
                char variant_index = *(char *)(object + 0xb1);

                if (variant_index != NONE && definition->model_tag_index != NONE)
                {
                    byte *model = g_tag_instances[definition->model_tag_index & 0xffff].bytes;
                    variant = *(long *)(*(byte **)(model + 0x54) + variant_index * 0x38);
                }

                for (long j = 0; choice_count > j; ++j)
                {
                    s_colour_choice_ab *choice = &entry->choices[j];
                    if (!choice->required_model_variant || choice->required_model_variant == variant)
                    {
                        last = j;
                        weight += choice->weight;
                        eligible |= 1 << j;
                    }
                }
                if (eligible && weight > 0.0f)
                {
                    real cumulative = 0.0f;
                    real target = selection * weight;
                    long j = 0;
                    do
                    {
                        s_colour_choice_ab *choice = &entry->choices[j];
                        if (eligible & (1 << j))
                        {
                            cumulative += choice->weight;
                            if (j == last || cumulative >= target)
                            {
                                color_interpolate(&output[i], &choice->lower, &choice->upper, 1, blend);
                                break;
                            }
                        }
                        ++j;
                    } while (j < choice_count);
                    /* a statement the release build compiles out: retail keeps the
                       selection loop's exit join as its own block (the 1.0 load on the
                       not-found path sits ahead of the count reload there) */
                    do {} while (false);
                }
            }
        }
        output[i].red = output[i].red < 0.0f ? 0.0f : output[i].red > 1.0f ? 1.0f : output[i].red;
        output[i].green = output[i].green < 0.0f ? 0.0f : output[i].green > 1.0f ? 1.0f : output[i].green;
        output[i].blue = output[i].blue < 0.0f ? 0.0f : output[i].blue > 1.0f ? 1.0f : output[i].blue;
        output[i + count] = output[i];
    }

    object_render_state_update_colors(object_index, true);
}

bool __stdcall object_find_named_value(long object_index, long name, real *value);

// Returns the value of an object's named function, or 0 when the function is off.
// @retail 0xbe8b0
real __stdcall object_get_function_value_or_zero(long object_index, long name)
{
    real value;
    if (!object_find_named_value(object_index, name, &value))
        value = 0.0f;
    return value;
}

// Returns the scale of an object's attachment from its function value, and the object's scale if asked.
// @retail 0xbe6d0
real object_attachment_get_scale(long object_index, long attachment_index)
{
    byte *object = (byte *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    byte *attachment = *(byte **)(definition + 0x98) + attachment_index * 24;
    real value = 1.0f;
    long name = *(long *)(attachment + 0x10);
    if (name)
        object_find_named_value(object_index, name, &value);
    if ((bool)(((dword)*(word *)(definition + 2) >> 9) & 1))
        return *(real *)(object + 0xa0) * value;
    return value;
}

struct s_colour_function_ab
{
    long unused;
    dword flags;
    color3f lower;
    color3f upper;
    long scale_name;
    long blend_name;
};
color3f *color_interpolate(color3f *result, color3f const *a, color3f const *b, dword flags, real t);

// Computes an object's current tint colors from the base colors and the functions that change them.
// @retail 0xbe8e0
bool __stdcall object_update_tint_colors(long object_index)
{
    byte *object = (byte *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    s_object_definition const *definition =
        (s_object_definition const *)g_tag_instances[*(long *)object & 0xffff].bytes;
    bool result = false;
    if (definition->runtime_flags & 1)
    {
        color3f *base = (color3f *)(object + *(short *)(object + 0x126));
        long count = (long)((dword)(long)*(short *)(object + 0x124) / 12) / 2;
        for (long i = 0; i < count; i++)
        {
            s_colour_choices_ab *entry = &((s_colour_choices_ab *)definition->tint_sets.address)[i];
            color3f *current = &base[count + i];
            *current = base[i];
            for (long j = 0; j < entry->function_count; ++j)
            {
                s_colour_function_ab *function = &entry->functions[j];
                if (function->blend_name)
                {
                    color_interpolate(current, &function->lower, &function->upper, function->flags, object_get_function_value_or_zero(object_index, function->blend_name));
                }
            }
            for (long j = 0; j < entry->function_count; ++j)
            {
                s_colour_function_ab *function = &entry->functions[j];
                if (function->scale_name)
                {
                    real value = object_get_function_value_or_zero(object_index, function->scale_name);
                    current->red *= value;
                    current->green *= value;
                    current->blue *= value;
                }
            }
            current->red = current->red < 0.0f ? 0.0f : current->red > 1.0f ? 1.0f : current->red;
            current->green = current->green < 0.0f ? 0.0f : current->green > 1.0f ? 1.0f : current->green;
            current->blue = current->blue < 0.0f ? 0.0f : current->blue > 1.0f ? 1.0f : current->blue;
            result = true;
        }
    }
    return result;
}
