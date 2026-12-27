/* The Havok file stream factory wraps this binary file writer in a 4 KB buffer. */

#ifndef HAVOK_STDIO_WRITER_H
#define HAVOK_STDIO_WRITER_H

#include <stdio.h>
#include "havok_buffered_writer.h"
#include "havok_stream_services.h"

typedef c_havok_file_stream_factory c_havok_stdio_factory;

/* The writer owns the file it opens and closes it on destruction. */
class c_havok_stdio_writer : public c_havok_stream_writer
{
public:
	REFERENCED_NEW_WITH_RELEASE(k_havok_stream_memory_class, void, havok_stream_free_block)
	FILE *file;
	c_havok_writer_ownership_flag owns_file;

	c_havok_stdio_writer(const char *name);

	/* Detach the file, closing it only if owned. */
	void close();
	virtual ~c_havok_stdio_writer();

	/* True while a file is attached. */
	virtual s_havok_stream_status status();

	/* Writes the supplied data and returns the number of bytes written, or zero if the file is closed.
	   If fwrite returns zero, the writer detaches the file and closes it if owned.
	   A partial write keeps the file open. */
	virtual int write(const void *data, int count);

	/* Flush only if a file is attached. */
	virtual void flush_stream();
	virtual void seek_supported(bool *result) { *result = true; }

	/* Seek by a byte offset from the start, current position or end.
	   Return zero on success and one on failure. Seek and tell require an attached file. */
	virtual long seek(long offset, long origin);

	/* Return the byte position or -1 on failure. */
	virtual long tell();
};

#endif
