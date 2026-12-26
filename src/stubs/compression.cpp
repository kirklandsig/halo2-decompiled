// Empty stand-ins for the functions of the compression library that the stream reader and the block writer
// call. The library itself is not part of this source.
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
