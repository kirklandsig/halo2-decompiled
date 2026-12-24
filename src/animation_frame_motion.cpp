// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "crc.h"
#include "game_state_memory.h"
#include "globals.h"
#include "real_math_types.h"

struct s_physics_node_matrices
{
	byte owner_indices[8];
	transform4x3f root_matrix;
	byte model_references[0x48 - 0x3c];
	short *node_indices;
	byte region_permutations[4];
	transform4x3f *bone_transforms;
};

transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);

// Gets the root transform, node matrices and model references for an object with a physics model.
// @retail 0x20a9a0
bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index)
{
	bool result = false;
	byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
	byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
	(void)&definition;
	long model_index = *(long *)(definition + 0x38);
	if (model_index != NONE)
	{
		byte *model = g_tag_instances[model_index & 0xffff].bytes;
		long nodes_index = *(long *)(model + 0x24);
		if (nodes_index != NONE)
		{
			byte *nodes = g_tag_instances[nodes_index & 0xffff].bytes;
			byte *indices = object + *(short *)(object + 0x11a);
			byte *transforms = object + *(short *)(object + 0x116);
			*(long *)&matrices->owner_indices[0] = object_index;
			*(long *)&matrices->owner_indices[4] = *(long *)(object + 0xb4);
			object_compute_world_transform(object_index, &matrices->root_matrix);
			*(long *)&matrices->model_references[0] = *(long *)(definition + 0x38);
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

struct s_anim_data
{
	byte *base;
	s_anim_header *header;
	byte unknown8;
	byte type;
	short count;

	void movement_get(vector3f *out, long index, real *w);
};

struct s_vec4 { vector3f v; real w; };
struct real_vector2d_copy
{
	real i, j;
};


PRIVATE __forceinline void animation_copy_movement_vector(vector3f *arg_0, byte const *arg_1)
{
	((dword *)arg_0)[0] = ((dword const *)arg_1)[0];
	((dword *)arg_0)[1] = ((dword const *)arg_1)[1];
	((dword *)arg_0)[2] = ((dword const *)arg_1)[2];
}

// @retail 0x20aa70
void s_anim_data::movement_get(vector3f *out, long index_, real *w)
{
	short index = (short)index_;
	s_anim_header *h;
	byte *p;

	*out = *g_real_math_zero_vector3d;
	*w = 0.0f;
	switch (type)
	{
	case 1:
		h = header;
		p = base + h->static_data_size + h->animated_node_flags_size + index * 8 + h->animated_data_size + h->static_node_flags_size;
		((dword *)out)[0] = ((dword *)p)[0];
		((dword *)out)[1] = ((dword *)p)[1];
		break;
	case 2:
		h = header;
		p = base + h->static_data_size + h->animated_node_flags_size + index * 12 + h->animated_data_size + h->static_node_flags_size;
		((dword *)out)[0] = ((dword *)p)[0];
		((dword *)out)[1] = ((dword *)p)[1];
		*w = ((real *)p)[2];
		break;
	case 3:
		h = header;
		p = base + h->static_data_size + h->animated_node_flags_size + index * 16 + h->animated_data_size + h->static_node_flags_size;
		animation_copy_movement_vector(out, p);
		*w = ((real *)p)[3];
		break;
	}
}
// Averages translation over frame intervals and turn over frames, leaving a single sample unchanged.
// @retail 0x20ab60
void animation_compute_average_movement(s_anim_data *data, vector3f *sum, real *w)
{
	byte *p;
	long i;
	short j;

	*sum = *g_real_math_zero_vector3d;
	*w = 0.0f;
	switch (data->type)
	{
	case 1:
		for (i = 0; i < data->count; i++)
		{
			s_anim_header *const &h = data->header;
			signed char prefix = h->animated_node_flags_size;
			short header_offset = h->static_data_size;
			j = (short)i;
			p = data->base + header_offset + prefix + j * 8 + h->animated_data_size + h->static_node_flags_size;
			sum->i = ((real *)p)[0] + sum->i;
			sum->j = ((real *)p)[1] + sum->j;
		}
		break;
	case 2:
		for (i = 0; i < data->count; i++)
		{
			s_anim_header *const &h = data->header;
			signed char prefix = h->animated_node_flags_size;
			short header_offset = h->static_data_size;
			j = (short)i;
			p = data->base + header_offset + prefix + j * 12 + h->animated_data_size + h->static_node_flags_size;
			sum->i = ((real *)p)[0] + sum->i;
			sum->j = ((real *)p)[1] + sum->j;
			*w = ((real *)p)[2] + *w;
		}
		break;
	case 3:
		for (i = 0; i < data->count; i++)
		{
			s_anim_header *const &h = data->header;
			signed char prefix = h->animated_node_flags_size;
			short header_offset = h->static_data_size;
			j = (short)i;
			p = data->base + header_offset + prefix + j * 16 + h->animated_data_size + h->static_node_flags_size;
			sum->i += ((real *)p)[0];
			sum->j += ((real *)p)[1];
			sum->k += ((real *)p)[2];
			*w += ((real *)p)[3];
		}
		break;
	}
	if (data->count - 1 > 0)
	{
		sum->i /= (real)data->count - 1.0f;
		sum->j /= (real)data->count - 1.0f;
		sum->k /= (real)data->count - 1.0f;
		*w /= (real)data->count;
	}
}

// Reads the frame position and its change to the next frame, leaving the change zero at the last frame.
// @retail 0x20ad40
void animation_sample_position_key(s_anim_data *data, vector3f *a, vector3f *b, long index)
{
	s_anim_header *h;

	*a = *(vector3f *)g_real_math_origin3d;
	*b = *g_real_math_zero_vector3d;
	h = data->header;
	if (h->position_data_size != 0)
	{
		vector3f *keys = (vector3f *)(data->base + (h->movement_data_size + h->static_data_size + h->animated_node_flags_size + h->animated_data_size + h->static_node_flags_size));
		*a = keys[index];
		if (index + 1 < data->count)
		{
			b->i = keys[index + 1].i - keys[index].i;
			b->j = keys[index + 1].j - keys[index].j;
			b->k = keys[index + 1].k - keys[index].k;
		}
	}
}

// Adds nodes with static or animated rotation, translation or scale to the destination mask.
// @retail 0x20adf0
void animation_merge_node_flags(s_anim_data *data, byte *dest)
{
	if (data->header->animated_node_flags_size)
	{
		byte *src = data->base + data->header->static_data_size + data->header->animated_data_size + data->header->static_node_flags_size;
		long n = data->header->animated_node_flags_size / 3;

		for (long i = 0; i < n; i++)
		{
			dest[i] |= src[i];
			dest[i] |= src[n + i];
			dest[i] |= src[2 * n + i];
		}
	}
	if (data->header->static_node_flags_size)
	{
		if (data->header->static_data_size)
		{
			byte *src = data->base + data->header->static_data_size + data->header->animated_data_size;
			long n = data->header->static_node_flags_size / 3;

			for (long i = 0; i < n; i++)
			{
				dest[i] |= src[i];
				dest[i] |= src[n + i];
				dest[i] |= src[2 * n + i];
			}
		}
	}
}
// Reserves game state space and allocates a separate buffer for sound permutation history and timers.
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

// Clears the used permutations, previous choices and sound timers for a new map.
// @retail 0x20af90
void sound_permutation_history_reset(void)
{
	memset(g_sound_permutation_history, 0, 0x1880);
}
