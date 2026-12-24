#ifndef STDIO_WRITER_2D7AA0_H
#define STDIO_WRITER_2D7AA0_H
#include <stdio.h>
#include "buffered_writer_2d9e40.h"
// Seven slots in retail table 0x411d88, in order.
class c_havok_stdio_writer : public c_havok_stream_writer
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, release_stream_storage_2d7860)
	FILE *file;
	c_havok_writer_ownership_flag owns_file;
	c_havok_stdio_writer(const char *name);
	void close();
	virtual ~c_havok_stdio_writer();
	virtual s_havok_stream_status status();
	virtual int write(const void *data, int count);
	virtual void flush_stream();
	virtual void query(bool *result) { *result = true; }
	virtual long seek(long offset, long origin);
	virtual long tell();
};
#include "service_streams_2d8780.h"
typedef c_havok_file_stream_factory stdio_stream_factory_2d79c0;
#endif
