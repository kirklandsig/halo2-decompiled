/* A Havok output stream that writes a binary file through the C library. The file stream factory wraps it in a
   4 KB buffer (havok_file_writer_open.cpp). */

#ifndef HAVOK_STDIO_WRITER_H
#define HAVOK_STDIO_WRITER_H

#include <stdio.h>
#include "havok_buffered_writer.h"

/* The writer owns the file it opens and closes it on destruction. */
class c_havok_stdio_writer : public c_havok_stream_writer
{
public:
	HAVOK_REFERENCED_NEW(k_havok_stream_memory_class)
	FILE *file;
	c_havok_writer_ownership_flag owns_file;

	c_havok_stdio_writer(const char *name);

	/* Detaches the file and closes it if the writer owns it. */
	void close();
	virtual ~c_havok_stdio_writer();

	/* True while a file is attached. */
	virtual s_havok_stream_status status();

	/* Writes the supplied data and returns the number of bytes written, or zero if the file is closed.
	   If fwrite returns zero, the writer detaches the file and closes it if owned.
	   A partial write keeps the file open. */
	virtual int write(const void *data, int count);

	/* Flushes the file, if one is attached. */
	virtual void flush_stream();
	/* Answers true, since a file can seek. */
	virtual void seek_supported(bool *result) { *result = true; }

	/* Moves to a byte offset from the start, the current position or the end of the file.
	   Returns zero on success and one on failure. seek and tell need an attached file. */
	virtual long seek(long offset, long origin);

	/* Returns the byte position, or -1 on failure. */
	virtual long tell();
};

#endif
