#ifndef RENDER_GLOBALS_DEFINITION_H
#define RENDER_GLOBALS_DEFINITION_H

#include "tag_links.h"
#include "layout_checks.h"

struct s_render_globals_definition
{
	s_tag_reference bitmap04;
	s_tag_reference bitmap0c;
	s_tag_reference bitmap14;
	s_tag_reference first_filter;
	s_tag_reference rings;
	s_tag_reference last_filter;
	s_tag_reference bitmap34;
	s_tag_reference slide;
	s_tag_reference overlay;
	byte unknown48[0x58 - 0x48];
	long vertex_shader_count;
	s_tag_reference *vertex_shaders;
	s_tag_reference default_bitmap;
	byte unknown68[0xcc - 0x68];
	s_tag_reference default_material;
};

CHECK_SIZE(s_render_globals_definition, 0xd4);
CHECK_OFFSET(s_render_globals_definition, bitmap04.tag_index, 0x4);
CHECK_OFFSET(s_render_globals_definition, bitmap0c.tag_index, 0xc);
CHECK_OFFSET(s_render_globals_definition, bitmap14.tag_index, 0x14);
CHECK_OFFSET(s_render_globals_definition, first_filter.tag_index, 0x1c);
CHECK_OFFSET(s_render_globals_definition, rings.tag_index, 0x24);
CHECK_OFFSET(s_render_globals_definition, last_filter.tag_index, 0x2c);
CHECK_OFFSET(s_render_globals_definition, bitmap34.tag_index, 0x34);
CHECK_OFFSET(s_render_globals_definition, slide.tag_index, 0x3c);
CHECK_OFFSET(s_render_globals_definition, overlay.tag_index, 0x44);
CHECK_OFFSET(s_render_globals_definition, default_bitmap.tag_index, 0x64);
CHECK_OFFSET(s_render_globals_definition, default_material.tag_index, 0xd0);
CHECK_OFFSET(s_render_globals_definition, vertex_shaders, 0x5c);

extern byte *g_render_globals_definition;

inline s_render_globals_definition *render_globals_get()
{
	return (s_render_globals_definition *)g_render_globals_definition;
}

#endif
