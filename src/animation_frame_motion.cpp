// @flags /O2 /Gr /arch:SSE
/* Reads what an animation stores beside its node transforms: how the whole object moves and turns in each
   frame, its position keys, and the nodes that it moves. The file also finds the transforms of an object with
   a physics model, and holds the memory of the sound permutation history. */
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include <xtl.h>
#include <string.h>
#include "crc.h"
#include "game_state_memory.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_frame_motion.h"
#include "object_transforms.h"

/* An object's transforms and the tags of its model. owner_indices holds the object's index and that of its
   physics component, model_references the indices of the model and physics model tags and the model tag's
   data. node_indices points to the physics model tag's data. */
struct s_physics_node_matrices
{
	byte owner_indices[8];
	transform4x3f root_matrix;
	byte model_references[0x48 - 0x3c];
	short *node_indices;
	byte region_permutations[4];
	transform4x3f *bone_transforms;
};

// Gets the root transform, node matrices and model references of an object; false when it has no physics
// model.
// @retail 0x20a9a0
bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index)
{
	bool result = false;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	(void)&definition;
	long model_index = definition->model_tag_index;
	if (model_index != NONE)
	{
		byte *model = g_tag_instances[model_index & 0xffff].bytes;
		long nodes_index = *(long *)(model + 0x24);
		if (nodes_index != NONE)
		{
			byte *nodes = g_tag_instances[nodes_index & 0xffff].bytes;
			byte *indices = (byte *)object + object->region_permutations_offset;
			byte *transforms = (byte *)object + object->node_matrices_offset;
			*(long *)&matrices->owner_indices[0] = object_index;
			*(long *)&matrices->owner_indices[4] = object->havok_component_index;
			object_compute_world_transform(object_index, &matrices->root_matrix);
			*(long *)&matrices->model_references[0] = definition->model_tag_index;
			*(long *)&matrices->model_references[4] = *(long *)(model + 0x24);
			*(byte **)&matrices->model_references[8] = model;
			matrices->node_indices = (short *)nodes;
			*(byte **)&matrices->region_permutations[0] = indices;
			matrices->bone_transforms = (transform4x3f *)transforms;
			result = true;
		}
	}
	return result;
}

byte *g_sound_permutation_history;
dword g_sound_permutation_history_saved_address;
void *g_sound_permutation_history_allocation;

/* The sizes of the parts of an animation's data. The parts follow each other in this order: static data,
   animated data, static node flags, animated node flags, movement data, position keys. */
struct s_anim_header
{
	signed char static_node_flags_size;
	signed char animated_node_flags_size;
	short movement_data_size;
	short position_data_size;
	short static_data_size;
	byte unknown8[4];
	long animated_data_size;
};

/* An animation's data and its count of frames. type says what the movement of a frame holds: 1 is i and j, 2
   is i, j and the turn, 3 is i, j, k and the turn. */
struct s_animation_motion_data
{
	byte *data;
	s_anim_header *sizes;
	byte node_count;
	byte frame_info_type;
	short frame_count;

	void movement_get(vector3f *out, long index, real *w);
};

struct s_vec4 { vector3f v; real w; };
struct real_vector2d_copy
{
	real i, j;
};

PRIVATE __forceinline void animation_copy_movement_vector(vector3f *destination, byte const *source)
{
	((dword *)destination)[0] = ((dword const *)source)[0];
	((dword *)destination)[1] = ((dword const *)source)[1];
	((dword *)destination)[2] = ((dword const *)source)[2];
}

// Reads the movement of one frame; w gets the turn. What the type does not hold stays zero.
// @retail 0x20aa70
void s_animation_motion_data::movement_get(vector3f *out, long index_, real *w)
{
	short index = (short)index_;
	s_anim_header *h;
	byte *p;

	*out = *g_real_math_zero_vector3d;
	*w = 0.0f;
	switch (frame_info_type)
	{
	case 1:
		h = sizes;
		p = data + h->static_data_size + h->animated_node_flags_size + index * 8 + h->animated_data_size + h->static_node_flags_size;
		((dword *)out)[0] = ((dword *)p)[0];
		((dword *)out)[1] = ((dword *)p)[1];
		break;
	case 2:
		h = sizes;
		p = data + h->static_data_size + h->animated_node_flags_size + index * 12 + h->animated_data_size + h->static_node_flags_size;
		((dword *)out)[0] = ((dword *)p)[0];
		((dword *)out)[1] = ((dword *)p)[1];
		*w = ((real *)p)[2];
		break;
	case 3:
		h = sizes;
		p = data + h->static_data_size + h->animated_node_flags_size + index * 16 + h->animated_data_size + h->static_node_flags_size;
		animation_copy_movement_vector(out, p);
		*w = ((real *)p)[3];
		break;
	}
}

// Averages the movement of all frames; w gets the turn. The translation is divided by the frames less one,
// but the turn by all of them. The movement of a single frame stays as it is.
// @retail 0x20ab60
void animation_compute_average_movement(s_animation_motion_data *data, vector3f *sum, real *w)
{
	byte *p;
	long i;
	short j;

	*sum = *g_real_math_zero_vector3d;
	*w = 0.0f;
	switch (data->frame_info_type)
	{
	case 1:
		for (i = 0; i < data->frame_count; i++)
		{
			s_anim_header *const &h = data->sizes;
			signed char prefix = h->animated_node_flags_size;
			short header_offset = h->static_data_size;
			j = (short)i;
			p = data->data + header_offset + prefix + j * 8 + h->animated_data_size + h->static_node_flags_size;
			sum->i = ((real *)p)[0] + sum->i;
			sum->j = ((real *)p)[1] + sum->j;
		}
		break;
	case 2:
		for (i = 0; i < data->frame_count; i++)
		{
			s_anim_header *const &h = data->sizes;
			signed char prefix = h->animated_node_flags_size;
			short header_offset = h->static_data_size;
			j = (short)i;
			p = data->data + header_offset + prefix + j * 12 + h->animated_data_size + h->static_node_flags_size;
			sum->i = ((real *)p)[0] + sum->i;
			sum->j = ((real *)p)[1] + sum->j;
			*w = ((real *)p)[2] + *w;
		}
		break;
	case 3:
		for (i = 0; i < data->frame_count; i++)
		{
			s_anim_header *const &h = data->sizes;
			signed char prefix = h->animated_node_flags_size;
			short header_offset = h->static_data_size;
			j = (short)i;
			p = data->data + header_offset + prefix + j * 16 + h->animated_data_size + h->static_node_flags_size;
			sum->i += ((real *)p)[0];
			sum->j += ((real *)p)[1];
			sum->k += ((real *)p)[2];
			*w += ((real *)p)[3];
		}
		break;
	}
	if (data->frame_count - 1 > 0)
	{
		sum->i /= (real)data->frame_count - 1.0f;
		sum->j /= (real)data->frame_count - 1.0f;
		sum->k /= (real)data->frame_count - 1.0f;
		*w /= (real)data->frame_count;
	}
}

// Reads the position of a frame into a and its change to the next frame into b. The change is zero at the
// last frame, and both are zero for an animation without position keys.
// @retail 0x20ad40
void animation_sample_position_key(s_animation_motion_data *data, vector3f *position_out, vector3f *delta_out, long index)
{
	s_anim_header *h;

	*position_out = *(vector3f *)g_real_math_origin3d;
	*delta_out = *g_real_math_zero_vector3d;
	h = data->sizes;
	if (h->position_data_size != 0)
	{
		vector3f *keys = (vector3f *)(data->data + (h->movement_data_size + h->static_data_size + h->animated_node_flags_size + h->animated_data_size + h->static_node_flags_size));
		*position_out = keys[index];
		if (index + 1 < data->frame_count)
		{
			delta_out->i = keys[index + 1].i - keys[index].i;
			delta_out->j = keys[index + 1].j - keys[index].j;
			delta_out->k = keys[index + 1].k - keys[index].k;
		}
	}
}

// Merges the rotation, translation and scale masks into dest so each affected node has one bit.
// Static masks contribute only when the animation also contains static data.
// @retail 0x20adf0
void animation_merge_node_flags(s_animation_motion_data *data, byte *dest)
{
	if (data->sizes->animated_node_flags_size)
	{
		byte *src = data->data + data->sizes->static_data_size + data->sizes->animated_data_size + data->sizes->static_node_flags_size;
		long n = data->sizes->animated_node_flags_size / 3;

		for (long i = 0; i < n; i++)
		{
			dest[i] |= src[i];
			dest[i] |= src[n + i];
			dest[i] |= src[2 * n + i];
		}
	}
	if (data->sizes->static_node_flags_size)
	{
		if (data->sizes->static_data_size)
		{
			byte *src = data->data + data->sizes->static_data_size + data->sizes->animated_data_size;
			long n = data->sizes->static_node_flags_size / 3;

			for (long i = 0; i < n; i++)
			{
				dest[i] |= src[i];
				dest[i] |= src[n + i];
				dest[i] |= src[2 * n + i];
			}
		}
	}
}

// Includes the history size in the game state's allocation size and checksum and saves the address
// of the reserved space. The history itself uses a separate allocation.
// @retail 0x20aee0
void sound_permutation_history_initialize(void)
{
	long size = 0x1880;
	dword offset = (dword)game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	game_state_globals.cpu_allocation_size += 0x1880;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, 4);
	g_sound_permutation_history_saved_address = offset;
	void *memory = VirtualAlloc(NULL, 0x1880, 0x101000, PAGE_READWRITE);
	if (!memory)
	{
		GetLastError();
	}
	g_sound_permutation_history_allocation = memory;
	g_sound_permutation_history = (byte *)memory;
}

// Frees the sound permutation buffer and clears its pointers and game state location.
// @retail 0x20af50
void sound_permutation_history_dispose(void)
{
	if (!VirtualFree(g_sound_permutation_history_allocation, 0, MEM_RELEASE))
	{
		GetLastError();
	}
	g_sound_permutation_history_allocation = NULL;
	g_sound_permutation_history_saved_address = 0;
	g_sound_permutation_history = NULL;
}

// Forgets the permutations that were played, the last choices and the sound timers, for a new map.
// @retail 0x20af90
void sound_permutation_history_reset(void)
{
	memset(g_sound_permutation_history, 0, 0x1880);
}
