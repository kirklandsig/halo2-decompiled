// Empty stand-ins for four functions of the compression library zlib, which is not part of this source. The stream
// reader (zlib_inflate_loop.cpp, zlib_inflate_streams.cpp) and the block writer (zlib_deflate_block.cpp) call them.
// The checksum here is always 0. The other three always return -2, the library's code for a stream that it cannot work
// with (_zlib_stream_error).
// They are compiled on their own, so that link-time optimization cannot change how arguments are passed.

struct s_inflate_stream;
struct s_block_state;
struct s_deflate_stream;

// @stub 0x2ce9e0
long __stdcall zlib_block_decoder_run(s_block_state *blocks, s_inflate_stream *stream, long result)
{
    return -2;
}

// @stub 0x2ce7b0
unsigned long __stdcall zlib_output_checksum_update(unsigned long checksum, unsigned char const *buffer, unsigned long size)
{
    return 0;
}

// @stub 0x2cb640
long __stdcall zlib_deflate_stream_initialize(s_deflate_stream *stream, long level, long method, long window_bits, long memory_level, long strategy, char const *version, long stream_size)
{
    return -2;
}

// @stub 0x2cb960
long __stdcall zlib_deflate_stream_compress(s_deflate_stream *stream, long flush)
{
    return -2;
}
