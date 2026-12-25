// The Havok file stream factory wraps this binary file writer in a 4 KB buffer.
#ifndef HAVOK_STDIO_WRITER_H
#define HAVOK_STDIO_WRITER_H
#include <stdio.h>
#include "havok_buffered_writer.h"

// The virtual table at 0x411d88 has seven entries.
class c_havok_stdio_writer : public c_havok_stream_writer
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, havok_stream_free_block)
	FILE *file;
	c_havok_writer_ownership_flag owns_file;
	c_havok_stdio_writer(const char *name);
	void close();
	virtual ~c_havok_stdio_writer();
	virtual s_havok_stream_status status();
	virtual int write(const void *data, int count);
	virtual void flush_stream();
	virtual void seek_supported(bool *result) { *result = true; }
	virtual long seek(long offset, long origin);
	virtual long tell();
};
#include "havok_stream_services.h"
typedef c_havok_file_stream_factory c_havok_stdio_factory;
#endif
