// port/compat/two_forms_test.cpp: the game's functions that compute something in a part of their own for the whole game
// (#if GAME_BUILD), run on the same made-up input with that part (GAME_BUILD=1, as the port is built) and without it
// (GAME_BUILD=0, the source as the console's compiler reads it for the byte check). two_forms_test.py builds each part
// both ways and compares the numbers, which this program writes to its standard output. A number whose value on the
// console is known, from the order of the calls in the matched code or the processor's rules, is written beside it.
//   1  a sound effect's parameter in fixed point, 0x2221d0
//   2  the camera shake, 0x1546f0
//   3  the random points of a view's drifting layers, 0x28580 by 0x27aa0
//   4  a light's view, 0x497a0: (a) the two modes the source names, (b) any other
//   5  an object about to be drawn, 0x133790: (a) everything but its kind, (b) its kind
//   6  an actor that searches with others, 0x1bed40: (a) with a target, (b) with none
//   7  the objects a group of actors may notice, 0x269870: (a) in a cluster, (b) in none
//   8  the sticks of a gamepad, 0x217c40
//   9  the cosine an impact is held against, 0x378170
//  10  the slot a script's behaviour hands on, 0x1b2e80

#if PORT_FORM_TEST == 1
#include "../../src/sound_dsp_fixed_point.cpp"
#elif PORT_FORM_TEST == 2
#include "../../src/camera_effects.cpp"
#elif PORT_FORM_TEST == 3
#include "../../src/view_projection_and_weather.cpp"
#elif PORT_FORM_TEST == 4
#include "../../src/contrail_rendering.cpp"
#elif PORT_FORM_TEST == 5
#include "../../src/visible_object_submit.cpp"
#elif PORT_FORM_TEST == 6
#include "../../src/actor_behavior_cover_regroup.cpp"
#elif PORT_FORM_TEST == 7
#include "../../src/ai_clumps.cpp"
#elif PORT_FORM_TEST == 8
#include "../../src/input_gamepad_mapping.cpp"
#elif PORT_FORM_TEST == 9
#include "../../src/impacts.cpp"
#else
#include "../../src/actor_behavior_command_script.cpp"
#endif

extern "C" int __cdecl write(int, void const *, unsigned int);

/* a number, the part it belongs to ('a' or 'b') and, if it is known, the console's */
struct s_port_number
{
	long part, known, console, value;
};
static s_port_number port_numbers[0x1000];
static int port_count;

static void port_flush(void)
{
	write(1, port_numbers, port_count * sizeof(s_port_number));
	port_count = 0;
}

static void port_put(char part, bool known, long console, long value)
{
	s_port_number &number = port_numbers[port_count++];
	number.part = part;
	number.known = known;
	number.console = console;
	number.value = value;
	if (port_count == sizeof(port_numbers) / sizeof(*port_numbers))
		port_flush();
}

static long port_bits(real value)
{
	union { real as_real; long as_long; } both;
	both.as_real = value;
	return both.as_long;
}

/* the game's random step, and its result as a real in [0, 1] */
static unsigned long port_seed = 271;
static unsigned long port_step(void)
{
	return port_seed = port_seed * 1664525 + 1013904223;
}
static real port_draw(void)
{
	return (real)(port_step() >> 16) * (1.0f / 65535.0f);
}
static real port_between(real low, real high)
{
	return low + (high - low) * port_draw();
}

/* what a function leaves unset holds whatever was on the stack: other words before each call */
static void __attribute__((noinline)) port_dirty(long word)
{
	long volatile room[0x300];
	for (int i = 0; i < 0x300; i++)
		room[i] = word;
}

#if PORT_FORM_TEST == 1
static void port_test(void)
{
	for (int i = 0; i <= 100000; i++)
	{
		real value = (real)(i - 50000) * (1.0f / 40000.0f);
		real held = value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
		long console = held < 0.0f ? 0x1000000 - (long)((double)held * -8388608.0) : (long)((double)held * 8388607.0);

		port_put('a', true, console, sound_dsp_encode_fixed24(value));
		__asm { fninit }
	}
}

#elif PORT_FORM_TEST == 2
static s_camera_effects_globals port_speed;
static s_rumble_globals port_table;
static s_random_globals port_random;
static transform4x3f port_identity;
static real port_angles[3];
static point3f port_offset;
s_camera_effects_globals *g_camera_effects_globals = &port_speed;
s_rumble_globals *g_rumble_state = &port_table;
s_random_globals *g_random_seeds = &port_random;
transform4x3f *g_real_math_identity_matrix4x3 = &port_identity;

void matrix4x3_from_euler_angles(real a, real b, real c, transform4x3f *)
{
	port_angles[0] = a;
	port_angles[1] = b;
	port_angles[2] = c;
}

int __fastcall matrix4x3_concatenate(transform4x3f const *, transform4x3f const *shake, transform4x3f *)
{
	port_offset = shake->position;
	return 0;
}

static void port_test(void)
{
	transform4x3f matrix = port_identity;

	port_speed.flags = 1;
	*(real *)&port_speed.shake_strength = 1.0f;
	port_speed.angles[0] = port_speed.angles[1] = port_speed.angles[2] = 1.0f;
	port_speed.point.x = port_speed.point.y = port_speed.point.z = 1.0f;
	port_random.seed = port_seed;
	for (int i = 0; i < 1000; i++)
	{
		camera_effects_apply_motion(0, &matrix);
		port_step();
		port_step();
		long angle = port_bits(port_draw() * 2.0f - 1.0f);
		port_step();
		port_step();
		long offset = port_bits(port_draw() * 2.0f - 1.0f);
		for (int j = 0; j < 3; j++)
		{
			port_put('a', true, angle, port_bits(port_angles[j]));
			port_put('a', true, offset, port_bits((&port_offset.x)[j]));
		}
	}
}

#elif PORT_FORM_TEST == 3
static s_random_globals port_random;
static s_tag_instance port_tags[2];
static byte port_definition[0x400];
static transform4x3f port_identity;
s_random_globals *g_random_seeds = &port_random;
s_tag_instance *g_tag_instances = port_tags;
transform4x3f *g_real_math_identity_matrix4x3 = &port_identity;

/* what the file's start-up line reads and the function below calls */
extern real const g_view_fallback_horizontal_fov = 1.0f;
s_frame_storage g_frame_storage;
s_render_frame_parameters g_frame_parameters;

void point2f_set(point2f *point, real x, real y)
{
	point->x = x;
	point->y = y;
}

void matrix4x3_invert(transform4x3f const *, transform4x3f *) {}
int __fastcall matrix4x3_concatenate(transform4x3f const *, transform4x3f const *, transform4x3f *) { return 0; }

/* the first call for a view draws its four points; with no depth to fill (every bound 0) it ends soon after */
static void port_test(void)
{
	port_tags[1].bytes = port_definition;
	g_frame_storage.tag_index = 1;
	for (int i = 0; i < 1000; i++)
	{
		port_random.seed = port_seed = 277 + i;
		g_layered_fog_view_states[0].initialized = false;
		layered_fog_update();
		for (int j = 0; j < 4; j++)
		{
			port_step();
			long both = port_bits(port_draw());
			port_put('a', true, both, port_bits(g_layered_fog_view_states[0].points[j].x));
			port_put('a', true, both, port_bits(g_layered_fog_view_states[0].points[j].y));
		}
	}
}

#elif PORT_FORM_TEST == 4
s_render_view_storage g_render_view_storage;
static vector3f port_zero;
vector3f *g_real_math_zero_vector3d = &port_zero;

/* a switch's default: the port reports the place and goes on */
extern "C" void __cdecl port_assume_reached(char const *, int, char const *) {}

struct s_port_view
{
	s_light_projection_constants result;
	vector4f old20, old30;
	long mode;
};

static void port_view(s_port_view *out, s_light_shape_view *source, s_light_frame_view *camera, short view_mode,
	vector3f const *a, vector3f const *b)
{
	s_light_projection_definition flags = { 0 };

	memset(out, 0, sizeof(*out));
	flags.projection_mode = view_mode;
	port_dirty((long)port_step());
	light_build_projection_constants(source, &out->result, camera, &flags, a, b, 1.5f, &out->mode, &out->old20, &out->old30);
}

static void port_test(void)
{
	for (int i = 0; i < 4000; i++)
	{
		s_light_shape_view source;
		s_light_frame_view camera;
		vector3f colour[2];
		s_port_view view, second;
		short mode = (short)(i & 3);

		for (unsigned int j = 0; j < sizeof(source) / 4; j++)
			((real *)&source)[j] = port_between(0.5f, 4.0f);
		for (unsigned int j = 0; j < sizeof(camera) / 4; j++)
			((real *)&camera)[j] = port_between(-1.0f, 1.0f);
		for (int j = 0; j < 6; j++)
			((real *)colour)[j] = port_between(0.0f, 2.0f);
		source.kind = mode == 1 ? 2 : i & 4 ? 2 : 0; /* mode 1 is for the second shape alone */
		port_view(&view, &source, &camera, mode, &colour[0], &colour[1]);
		port_view(&second, &source, &camera, 2, &colour[0], &colour[1]);
		/* the console tests for mode 1 alone: any other gives what mode 2 gives */
		for (unsigned int j = 0; j < sizeof(view) / 4; j++)
			port_put(mode == 1 || mode == 2 ? 'a' : 'b', mode != 1, ((long *)&second)[j], ((long *)&view)[j]);
	}
}

#elif PORT_FORM_TEST == 5
s_render_view_storage g_render_view_storage;
s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
real g_render_object_screen_size_scale = 0.75f;
static s_bit_vector_pool port_pool;
static s_object_render_request port_object;
static bool port_seen;

void visibility_move_lit_models_first(s_bit_vector_pool *) {}
dword visibility_get_geometry_flags(s_bit_vector_pool const *, word flags) { return flags * 3; }

void object_get_distance_fades(long, real distance, byte *level, byte *other)
{
	*level = 1 + (byte)(distance * 0.01f);
	*other = 0;
}

/* an object with one part, that neither fades nor is hidden */
void object_render_batch_prepare(bool, long, long, real, real, s_object_render_request *from_4, point3f const *, bool)
{
	s_object_render_request *object = (s_object_render_request *)((byte *)from_4 - 4);
	object->model_count = 1;
	object->uses_first_person_models = true;
	object->batch_flags = 0;
}

void object_render_request_submit(s_object_render_request const *object, bool)
{
	port_object = *object;
	port_seen = true;
}

static void port_test(void)
{
	static s_record_pool pool;
	static s_visible_object_header_view record;
	static s_visible_object_view instance;
	static s_visible_item_list_view list;
	static short flags, markers;
	static long objects;
	long counter = 0;

	record.instance = &instance;
	pool.data = (byte *)&record;
	g_object_headers = &pool;
	list.object_count = 1;
	list.flags = &flags;
	list.object_indices = &objects;
	list.cluster_mask_indices = &markers;
	port_pool.lists[2] = (c_entry_list *)&list;
	for (unsigned int i = 0; i < sizeof(g_render_view_storage) / 4; i++)
		((real *)&g_render_view_storage)[i] = port_between(-2.0f, 2.0f);
	for (int i = 0; i < 20000; i++)
	{
		instance.center.x = port_between(-50.0f, 50.0f);
		instance.center.y = port_between(-50.0f, 50.0f);
		instance.center.z = port_between(-50.0f, 50.0f);
		instance.radius = port_between(0.1f, 5.0f);
		flags = (short)(port_step() >> 16);
		markers = (short)(port_step() >> 30) - 1;
		port_pool.mode = i % 3;
		port_seen = false;
		port_dirty((long)port_step());
		visibility_submit_object(&port_pool, 0, false, &counter, i, true);
		s_object_render_request const &o = port_object;
		long const found[] = { port_seen, o.object_index, port_bits(o.bounds_radius), (long)o.geometry_flags, (long)o.part_visibility_flags,
			port_bits(o.projected_diameter), *(long const *)o.camera_distance, o.distance_opacity, o.cluster_mask_index, o.depth_group_index, o.has_depth_group,
			o.override_material_index, o.is_camouflage_pass, port_bits(o.camouflage_strength), port_bits(o.overlay_opacity), port_bits(o.group_depth) };
		for (unsigned int j = 0; j < sizeof(found) / 4; j++)
			port_put('a', false, 0, found[j]);
		port_put('b', false, 0, o.depth_group_type);
	}
}

#elif PORT_FORM_TEST == 6
s_record_pool *g_actors, *g_prop_references, *g_clumps, *g_joint_states;
static long port_actors[2][sizeof(s_actor_view) / 4];
static long port_view[sizeof(s_prop_view_fields) / 4];

s_prop_tracking_view *prop_view_get_from_node(s_prop_node *) { return (s_prop_tracking_view *)port_view; }

static void port_test(void)
{
	static s_record_pool actors, props;
	static byte nodes[4 * sizeof(s_prop_node_view)];
	s_actor_view *actor = (s_actor_view *)port_actors[0];

	actors.data = (byte *)port_actors;
	props.data = nodes;
	g_actors = &actors;
	g_prop_references = &props;
	for (int i = 0; i < 20000; i++)
	{
		s_slot_target_list list;
		s_prop_view_fields *view = (s_prop_view_fields *)port_view;
		bool none = i & 1;

		for (unsigned int j = 0; j < sizeof(port_actors) / 4; j++)
			((long *)port_actors)[j] = (long)port_step();
		for (int j = 0; j < 10; j++)
			list.entries[j].actor_index = (long)(port_step() >> 30) - 1 > 0 ? 1 : NONE;
		/* with no target this is the memory past the arrays, which may hold anything */
		view->last_position_sight = (short)(port_step() >> 30) - 1;
		*(byte *)&view->is_last_position_checked = (byte)(port_step() >> 31);
		actor->prop_ref_index = none ? NONE : i & 2 ? 1 : 0;
		actor_behavior_cover_regroup_control(0, 0, &list);
		long const found[] = { actor->aiming_mode, actor->aiming_direction_type, actor->wants_weapon_lowered, actor->looking_mode,
			actor->looking_direction_type, actor->looking_target.object_index, actor->unknown444 };
		for (unsigned int j = 0; j < sizeof(found) / 4; j++)
			port_put(none ? 'b' : 'a', false, 0, found[j]);
	}
}

#elif PORT_FORM_TEST == 7
s_record_pool *g_actors, *g_clumps, *g_object_headers;
s_structure_bsp_tag *g_loaded_level_section;
s_object_masks_storage g_object_masks_storage;

/* nothing is kept (see below), so there is nothing to sort */
extern "C" void __cdecl port_qsort(void *, size_t, size_t, int (__cdecl *)(void const *, void const *)) {}
static byte port_objects[64][0x200];
static long port_actor[sizeof(s_actor_view) / 4];
static bool port_taken[64];
static dword port_visible[16];
static int port_next;

void *actor_get_character_perception_settings(long) { return 0; }
void bitset_or(dword const *, dword const *b, dword *destination, long bit_count)
{
	for (int i = 0; i < (bit_count + 31) >> 5; i++)
		destination[i] |= b[i];
}
s_object *object_advance_walk(s_object_table_cursor *iterator)
{
	if (port_next == 64)
		return 0;
	iterator->object_index = port_next;
	return (s_object *)port_objects[port_next++];
}
/* the first call for each object the function takes up */
s_object *object_try_get(long object_index, dword)
{
	port_taken[object_index & 63] = true;
	return 0;
}

static void port_test(void)
{
	static s_record_pool actors, clumps, objects;
	static byte clump[0x50];
	static byte structure[0x200];
	static s_object_header_view headers[64];

	actors.data = (byte *)port_actor;
	clumps.data = clump;
	objects.data = (byte *)headers;
	g_actors = &actors;
	g_clumps = &clumps;
	g_object_headers = &objects;
	g_loaded_level_section = (s_structure_bsp_tag *)structure;
	*(dword **)(structure + 0x58) = port_visible;
	*(long *)(structure + 0x9c) = 512;
	for (int i = 0; i < 64; i++)
	{
		*(void **)&headers[i].object = port_objects[i];
		((s_slot_object_view *)port_objects[i])->first_child_index = NONE;
		((s_slot_object_view *)port_objects[i])->next_object_index = NONE;
	}
	for (int i = 0; i < 2000; i++)
	{
		((s_clump *)clump)->first_prop = NONE;
		((s_clump *)clump)->first_actor_index = 0;
		((s_clump *)clump)->minimum_prop_priority = 1; /* nothing is urgent enough to be kept */
		((s_actor_view *)port_actor)->next_index = NONE;
		*(short *)((byte *)port_actor + 0x254) = 0;
		for (int j = 0; j < 16; j++)
			port_visible[j] = (dword)port_step();
		for (int j = 0; j < 64; j++)
		{
			*(short *)(port_objects[j] + 0x2c) = j & 1 ? NONE : (short)(port_step() >> 23);
			port_taken[j] = false;
		}
		port_next = 0;
		port_dirty((long)port_step());
		clump_update_prop_list(0);
		for (int j = 0; j < 64; j++)
		{
			short cluster = *(short *)(port_objects[j] + 0x2c);
			/* the word in front of the console's table is 0x86868686, and bit 31 of it is set */
			long console = cluster == NONE ? 1 : (port_visible[cluster >> 5] >> (cluster & 31)) & 1;
			port_put(j & 1 ? 'b' : 'a', true, console, port_taken[j]);
		}
	}
}

#elif PORT_FORM_TEST == 8
s_input_globals g_input_globals;
byte g_input_gamepad_globals[0x1bc];
bool input_is_using_flight_controls(long) { return true; }

static void port_test(void)
{
	for (int i = 0; i < 65536; i += 4)
	{
		for (int j = 0; j < 4; j++)
		{
			s_input_state *state = (s_input_state *)&g_input_globals.gamepad_states[j];
			s_gamepad_preferences *preferences = &((s_gamepad_preferences *)g_input_gamepad_globals)[j];

			g_input_globals.gamepads[j] = state;
			state->thumbsticks[0] = (short)(i + j - 32768);
			state->thumbsticks[1] = (short)(port_step() >> 16);
			state->thumbsticks[2] = (short)(port_step() >> 16);
			state->thumbsticks[3] = (short)(i + j - 32768);
			preferences->stick_layout = (short)(i >> 2) & 3;
			preferences->is_look_inverted = (port_step() >> 31) != 0;
		}
		input_apply_layouts();
		for (int j = 0; j < 4; j++)
			for (int k = 0; k < 7; k++)
				port_put('a', false, 0, port_bits((&((s_mapped_gamepad_state *)(g_input_gamepad_globals + 0x70))[j].left_trigger)[k]));
	}
}

#elif PORT_FORM_TEST == 9
static void port_test(void)
{
	double volatile angle = 45.0;
	real console;

	__asm { fld angle }
	__asm { fcos }
	__asm { fstp console }
	port_put('a', true, port_bits(console), port_bits(g_impact_matching_normal_cosine));
}

#else
/* one actor whose script runs a behaviour of type 0x2b, one of those that write to the slot they are handed */
s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];
long g_actor_behavior_decision_stamp = 1;
dword g_actor_behavior_state_mask, g_actor_behavior_allowed_types[5];
short g_actor_behavior_result_none = -1, g_actor_behavior_result_continue = -2;
s_record_pool *g_actors;
static long port_actor[sizeof(s_actor_view) / sizeof(long)];
static long port_argument;

static short __stdcall port_evaluate(long, s_slot *, long argument)
{
	port_argument = argument;
	return g_actor_behavior_result_continue;
}

static void port_test(void)
{
	static s_record_pool pool;
	static s_slot_handler handler;
	s_actor_view *actor = (s_actor_view *)port_actor;

	g_actors = &pool;
	pool.data = (byte *)actor;
	handler.evaluate_argument = port_evaluate;
	g_actor_behavior_handler_table[0x2b] = &handler;
	g_actor_behavior_allowed_types[0x2b >> 5] = 0xffffffff;
	actor->slots[1].type = 0x2b;
	((s_command_script_behavior_state *)&actor->slots[0])->child_active = true;
	for (int i = 0; i < 20000; i++)
	{
		long slot = (long)port_step();
		port_argument = ~slot;
		actor_behavior_command_script_choose(0, 0, (t_slot_choice_argument)slot);
		port_put('a', true, slot, port_argument); /* 0x1b2f42 pushes all four bytes */
	}
}
#endif

extern "C" int __cdecl main(void)
{
	port_test();
	port_flush();
	return 0;
}
