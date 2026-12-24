// Stubs for game functions called by lane H's code that are not decompiled yet.

#include <xtl.h>
#include <xonline.h>

struct s_player_profile;
struct s_shapes;
union point3f;
struct s_controller_event;



struct s_event;
struct s_event_response;

struct s_dialog_definition;

struct s_screen_parameters;
class c_ui_screen;















struct s_network_session_player;



/* the zlib inflate routines below src/zlib_inflate_streams.cpp's stream code */
struct s_inflate_stream;
struct s_block_state;

// @stub 0x2ce9e0
long __stdcall function_2ce9e0(s_block_state *blocks, s_inflate_stream *stream, long result)
{
    return -2;
}

// @stub 0x2ce7b0
unsigned long __stdcall function_2ce7b0(unsigned long checksum, unsigned char const *buffer, unsigned long size)
{
    return 0;
}

/* the zlib deflate routines under src/zlib_deflate_block.cpp's compressor */
struct s_deflate_stream;

// @stub 0x2cb640
long __stdcall function_2cb640(s_deflate_stream *stream, long level, long method, long window_bits, long memory_level, long strategy, char const *version, long stream_size)
{
    return -2;
}

// @stub 0x2cb960
long __stdcall function_2cb960(s_deflate_stream *stream, long flush)
{
    return -2;
}



