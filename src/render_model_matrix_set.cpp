#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "geometry_cache.h"
#include <string.h>
// @flags /O2 /arch:SSE /Gr

extern dword g_geometry_cache_memory;

struct s_node_matrix
{
	real rows[3][4];
};

struct s_render_model_matrix_view
{
	byte field_0[4];
	byte flags;
	byte field_5[0x17];
	long region_count;
	byte field_20[8];
	byte *sections;
	byte field_2c[0xc];
	byte *blend_groups;
	char lod_indices[0xc];
	long node_count;
};

struct s_render_model_matrix_set
{
	short base_matrix_count;
	short field_2;
	short region_matrix_ranges[16][2];
	s_node_matrix transforms[256];
};

long render_model_build_vertex_matrices(long model_index, s_node_matrix *matrices, transform4x3f const *nodes);
transform4x3f const *__stdcall object_nodes_complete_for_rendering(long arg_1, byte const *arg_2, transform4x3f const *arg_3);

/* builds the node matrices for render_model_build_matrix_set. The 16-byte aligned array lives here because a
   function that declares one itself moves the register arguments of the functions it reaches to the stack, and
   LTCG sets those conventions before inlining */
PRIVATE __forceinline void node_matrices_build(long arg_1, transform4x3f const *arg_3, byte const *arg_4, s_render_model_matrix_set *arg_7,
	s_render_model_matrix_view *local_2, long local_3)
{
	__declspec(align(16)) s_node_matrix local_1[255];
	s_node_matrix *local_4 = (local_2->flags & 4) ? local_1 : arg_7->transforms;
	arg_7->field_2 = (short)local_2->region_count;
	long local_5 = render_model_build_vertex_matrices(arg_1, local_4, arg_3);
	byte *local_6 = local_2->blend_groups + local_3 * 12;
	for (long local_7 = 0; local_7 < *(long *)(local_6 + 4); local_7++)
	{
		byte *local_8 = *(byte **)(local_6 + 8) + local_7 * 16;
		s_node_matrix local_9;
		memset(&local_9, 0, sizeof(local_9));
		real local_10 = 0.0f;
		for (dword local_11 = 0; local_11 < 4; local_11++)
		{
			dword local_12 = local_8[local_11];
			if (local_12 == 0xff)
				break;
			s_node_matrix *local_13 = &local_4[local_12];
			real local_14 = local_11 < 3 ? ((real *)(local_8 + 4))[local_11] : 1.0f - local_10;
			local_9.rows[0][0] = local_13->rows[0][0] * local_14 + local_9.rows[0][0];
			local_9.rows[0][1] = local_13->rows[0][1] * local_14 + local_9.rows[0][1];
			local_9.rows[0][2] = local_13->rows[0][2] * local_14 + local_9.rows[0][2];
			local_9.rows[0][3] = local_13->rows[0][3] * local_14 + local_9.rows[0][3];
			local_9.rows[1][0] = local_13->rows[1][0] * local_14 + local_9.rows[1][0];
			local_9.rows[1][1] = local_13->rows[1][1] * local_14 + local_9.rows[1][1];
			local_9.rows[1][2] = local_13->rows[1][2] * local_14 + local_9.rows[1][2];
			local_9.rows[1][3] = local_13->rows[1][3] * local_14 + local_9.rows[1][3];
			local_9.rows[2][0] = local_13->rows[2][0] * local_14 + local_9.rows[2][0];
			local_9.rows[2][1] = local_13->rows[2][1] * local_14 + local_9.rows[2][1];
			local_9.rows[2][2] = local_13->rows[2][2] * local_14 + local_9.rows[2][2];
			local_9.rows[2][3] = local_13->rows[2][3] * local_14 + local_9.rows[2][3];
			local_10 = local_14 + local_10;
		}
		local_4[local_5++] = local_9;
	}
	if (local_2->flags & 4)
	{
		arg_7->transforms[0] = local_4[0];
		local_5 = 1;
	}
	arg_7->base_matrix_count = (short)local_5;
	for (long local_15 = 0; local_15 < local_2->region_count; local_15++)
	{
		byte local_16 = arg_4[local_15];
		if (local_16 != 0xff)
		{
			byte *local_17 = local_2->sections + local_16 * 0x5c;
			byte *local_18 = NULL;
			if (!g_geometry_cache_memory || geometry_cache_block_acquire((s_geometry_block_info *)(local_17 + 0x38), 0))
				local_18 = *(byte **)(local_17 + 0x34);
			if (*(long *)(local_18 + 0x64) > 0)
			{
				byte *local_19 = *(byte **)(local_18 + 0x68);
				arg_7->region_matrix_ranges[local_15][0] = (short)local_5;
				arg_7->region_matrix_ranges[local_15][1] = *(short *)(local_18 + 0x64);
				for (long local_20 = 0; local_20 < *(long *)(local_18 + 0x64); local_20++)
					arg_7->transforms[local_5++] = local_4[local_19[local_20]];
			}
			else
			{
				arg_7->region_matrix_ranges[local_15][0] = 0;
				arg_7->region_matrix_ranges[local_15][1] = local_17[0x24];
				if (!arg_7->region_matrix_ranges[local_15][1])
					arg_7->region_matrix_ranges[local_15][1] = (short)(local_2->node_count < 40 ? local_2->node_count : 40);
			}
		}
		else
		{
			arg_7->region_matrix_ranges[local_15][0] = 0;
			arg_7->region_matrix_ranges[local_15][1] = 0;
		}
	}
}

// Builds the matrices of the nodes, blended nodes and shown sections of a model from its node positions.
// @retail 0x137800
void render_model_build_matrix_set(long arg_2, long arg_1, transform4x3f const *arg_3, byte const *arg_4, long arg_5, bool arg_6, s_render_model_matrix_set *arg_7)
{
	s_render_model_matrix_view *local_2 = (s_render_model_matrix_view *)g_tag_instances[arg_1 & 0xffff].bytes;
	long local_3 = local_2->lod_indices[arg_5];
	if (!arg_6 && arg_2 != NONE)
		arg_3 = object_nodes_complete_for_rendering(arg_2, arg_4, arg_3);
	node_matrices_build(arg_1, arg_3, arg_4, arg_7, local_2, local_3);
}
