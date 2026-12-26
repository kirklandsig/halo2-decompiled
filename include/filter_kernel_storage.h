/* Each frame layered_fog_update sets the textures, motion and depth of four sheets of fog. */

#ifndef FILTER_KERNEL_STORAGE_H
#define FILTER_KERNEL_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

enum
{
	k_fog_sheet_row_count = 5,  /* four sheets and the unused row */
	k_fog_sheet_row_width = 14  /* in reals */
};

/* One row of g_filter_kernel_storage per fog sheet. bitmap selects the animation frame, whose low short the blend pass reads, and
   fraction gives the progress through it. The first three weights go to the shader as an RGB color.
   The fourth gives the sheet's depth between the near and far bounds, from 0 to 1. */
struct s_layered_fog_sheet
{
	long bitmap;
	real fraction;
	union
	{
		real weights[4];
		struct
		{
			color3f color;
			real relative_depth;
		};
	};
	real coordinates[8];
};
CHECK_SIZE(s_layered_fog_sheet, 0x38);
CHECK_OFFSET(s_layered_fog_sheet, relative_depth, 0x14);
CHECK_OFFSET(s_layered_fog_sheet, coordinates, 0x18);

/* Rows 1 to 4 hold one fog sheet each. Row 0 is unused. Each row starts with a bitmap index stored
   as a long, an animation fraction, three blend weights and the sheet's relative depth from 0 to 1.
   The last eight values map screen positions to texture coordinates. scale adjusts for target size,
   aspect stretches the sheets and multiplier scales the blend weights. */
struct s_filter_kernel_storage
{
	real rows[k_fog_sheet_row_count][k_fog_sheet_row_width];
	long render_target_index;
	real scale;
	real aspect;
	real multiplier;
	bool cuts_sheets_separately; /* Keeps one channel per sheet so scene depth can cut each separately. */
};

CHECK_OFFSET(s_filter_kernel_storage, render_target_index, 0x118);
CHECK_OFFSET(s_filter_kernel_storage, cuts_sheets_separately, 0x128);
CHECK_SIZE(s_filter_kernel_storage, 0x12c);

extern s_filter_kernel_storage g_filter_kernel_storage;

#endif
