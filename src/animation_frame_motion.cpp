// @flags /O2 /Gr /arch:SSE
/* Reads what an animation stores beside its node transforms: how the whole object moves and turns in each
   frame, its position keys, and the nodes that it moves. This file also holds the sound permutation
   history. */
#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "crc.h"
#include "game_state_memory.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_frame_motion.h"
#include "animation_graph_lookups.h"

enum { k_sound_permutation_history_size = 0x1880 };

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

/* An animation's data and its count of frames. frame_info_type says what the movement of a frame holds
   (e_animation_movement). */
struct s_animation_motion_data
{
	byte *data;
	s_anim_header *sizes;
	byte node_count;
	byte frame_info_type;
	short frame_count;

	void movement_get(vector3f *out, long frame, real *turn);
};

/* the movement of a frame in _animation_movement_xyz_turn, with the turn */
struct s_vec4
{
	vector3f v;
	real w;
};

PRIVATE __forceinline void animation_copy_movement_vector(vector3f *destination, byte const *source)
{
	((dword *)destination)[0] = ((dword const *)source)[0];
	((dword *)destination)[1] = ((dword const *)source)[1];
	((dword *)destination)[2] = ((dword const *)source)[2];
}

// Reads the movement of one frame. What the type does not hold stays zero.
// @retail 0x20aa70
void s_animation_motion_data::movement_get(vector3f *out, long frame, real *turn)
{
	short index = (short)frame;
	s_anim_header *header;
	byte *movement;

	*out = *g_real_math_zero_vector3d;
	*turn = 0.0f;
	switch (frame_info_type)
	{
	case _animation_movement_xy:
		header = sizes;
		movement = data + header->static_data_size + header->animated_node_flags_size + index * (long)sizeof(point2f) + header->animated_data_size + header->static_node_flags_size;
		((dword *)out)[0] = ((dword *)movement)[0];
		((dword *)out)[1] = ((dword *)movement)[1];
		break;
	case _animation_movement_xy_turn:
		header = sizes;
		movement = data + header->static_data_size + header->animated_node_flags_size + index * (long)sizeof(vector3f) + header->animated_data_size + header->static_node_flags_size;
		((dword *)out)[0] = ((dword *)movement)[0];
		((dword *)out)[1] = ((dword *)movement)[1];
		*turn = ((real *)movement)[2];
		break;
	case _animation_movement_xyz_turn:
		header = sizes;
		movement = data + header->static_data_size + header->animated_node_flags_size + index * (long)sizeof(s_vec4) + header->animated_data_size + header->static_node_flags_size;
		animation_copy_movement_vector(out, movement);
		*turn = ((real *)movement)[3];
		break;
	}
}

// Averages the movement of all frames. The translation is divided by the frames less one,
// but the turn by all of them. The movement of a single frame stays as it is.
// @retail 0x20ab60
void animation_compute_average_movement(s_animation_motion_data *data, vector3f *sum, real *turn)
{
	byte *movement;
	long i;
	short j;

	*sum = *g_real_math_zero_vector3d;
	*turn = 0.0f;
	switch (data->frame_info_type)
	{
	case _animation_movement_xy:
		for (i = 0; i < data->frame_count; i++)
		{
			s_anim_header *const &header = data->sizes;
			signed char flags_size = header->animated_node_flags_size;
			short static_size = header->static_data_size;
			j = (short)i;
			movement = data->data + static_size + flags_size + j * (long)sizeof(point2f) + header->animated_data_size + header->static_node_flags_size;
			sum->i = ((real *)movement)[0] + sum->i;
			sum->j = ((real *)movement)[1] + sum->j;
		}
		break;
	case _animation_movement_xy_turn:
		for (i = 0; i < data->frame_count; i++)
		{
			s_anim_header *const &header = data->sizes;
			signed char flags_size = header->animated_node_flags_size;
			short static_size = header->static_data_size;
			j = (short)i;
			movement = data->data + static_size + flags_size + j * (long)sizeof(vector3f) + header->animated_data_size + header->static_node_flags_size;
			sum->i = ((real *)movement)[0] + sum->i;
			sum->j = ((real *)movement)[1] + sum->j;
			*turn = ((real *)movement)[2] + *turn;
		}
		break;
	case _animation_movement_xyz_turn:
		for (i = 0; i < data->frame_count; i++)
		{
			s_anim_header *const &header = data->sizes;
			signed char flags_size = header->animated_node_flags_size;
			short static_size = header->static_data_size;
			j = (short)i;
			movement = data->data + static_size + flags_size + j * (long)sizeof(s_vec4) + header->animated_data_size + header->static_node_flags_size;
			sum->i += ((real *)movement)[0];
			sum->j += ((real *)movement)[1];
			sum->k += ((real *)movement)[2];
			*turn += ((real *)movement)[3];
		}
		break;
	}
	if (data->frame_count - 1 > 0)
	{
		sum->i /= (real)data->frame_count - 1.0f;
		sum->j /= (real)data->frame_count - 1.0f;
		sum->k /= (real)data->frame_count - 1.0f;
		*turn /= (real)data->frame_count;
	}
}

// Reads the position of a frame and its change to the next frame. The change is zero at the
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
	long size = k_sound_permutation_history_size;
	dword offset = (dword)game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	game_state_globals.cpu_allocation_size += k_sound_permutation_history_size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
	g_sound_permutation_history_saved_address = offset;
	void *memory = VirtualAlloc(NULL, k_sound_permutation_history_size, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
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
	memset(g_sound_permutation_history, 0, k_sound_permutation_history_size);
}
