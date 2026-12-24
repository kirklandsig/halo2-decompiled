#ifndef RENDER_TARGETS_H
#define RENDER_TARGETS_H

// The table of render targets that src/render_targets.cpp keeps, for the code that only looks at entry 18,
// the copy of the screen that the timed effects use.

/* sub_header is the texture header and elements holds a surface header for each level. flag94 is set for a
   target with a linear layout. A target that is pending release still has its data, but counts as gone. */
struct s_render_target
{
	byte unknown00[4];
	long sub_header[5];
	long elements[4][6];
	long element_count;
	byte unknown7c[4];
	long width;
	long height;
	void *data;
	byte unknown8c[8];
	bool flag94;
	byte is_pending_release;
	byte unknown96[2];
};

extern s_render_target g_render_targets[39];

#endif
