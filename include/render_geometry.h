#ifndef RENDER_GEOMETRY_H
#define RENDER_GEOMETRY_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_stream_description
{
    byte format;
    byte stride;
    byte unknown02[6];
    long offset;
    long unknown0c;
    long buffer;
};
CHECK_SIZE(s_stream_description, 0x14);
CHECK_OFFSET(s_stream_description, format, 0);
CHECK_OFFSET(s_stream_description, stride, 1);
CHECK_OFFSET(s_stream_description, offset, 8);
CHECK_OFFSET(s_stream_description, buffer, 0x10);

struct s_draw_subpart
{
    word first, count;
    dword unknown04;
};
CHECK_SIZE(s_draw_subpart, 8);

struct s_draw_geometry
{
    byte unknown00[8];
    long subpart_count;
    s_draw_subpart *subparts;
    byte unknown10[0x10];
    long index_count;
    word *indices;
    byte unknown28[0x10];
    long stream_count;
    s_stream_description const *streams;
};
CHECK_SIZE(s_draw_geometry, 0x40);
CHECK_OFFSET(s_draw_geometry, subpart_count, 8);
CHECK_OFFSET(s_draw_geometry, subparts, 0xc);
CHECK_OFFSET(s_draw_geometry, index_count, 0x20);
CHECK_OFFSET(s_draw_geometry, indices, 0x24);
CHECK_OFFSET(s_draw_geometry, stream_count, 0x38);
CHECK_OFFSET(s_draw_geometry, streams, 0x3c);

#endif
