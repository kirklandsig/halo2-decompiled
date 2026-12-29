// @flags /O2 /Ob1 /arch:SSE /Gr
/* The uploader reads a multipart HTTP request in chunks. A single offset counts bytes across
   both headers, the data and the closing boundary so a send can resume anywhere. */

#include "http_upload_state.h"
#include "base_definitions.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <xtl.h>
#include <stdlib.h>
#include "network_socket.h"
#include "http_upload_read.h"
#include "files.h"
#include "http_connection.h"

enum { k_http_path_max_length = 0x7f };

// Copies the next chunk of the multipart request and returns true if the caller can use the buffer.
// A successful read at the end reports zero bytes. The request position advances by the count reported.
// The path must be nonempty and the source must be memory or a file.
// Reading from position zero rebuilds the headers, including on a retry.
// A file error still counts the requested bytes. Discard the buffer on failure.
// @retail 0xb6320
bool http_upload_read_next(s_http_upload *upload, byte *buffer, long maximum, long *written)
{
	s_http_upload &state = *upload;
	bool result = false;
	byte *out = buffer;
	long remaining = maximum;
	bool valid = true;
	if (state.kind != _http_upload_kind_file && state.kind != _http_upload_kind_memory)
		valid = false;
	char const *path = state.path;
	unsigned long length = 0;
	for (; length < k_http_path_max_length; ++length)
	{
		if (!*path++)
			break;
	}
	if (length && valid)
	{
		if (!state.position)
			http_upload_build_headers(&state);
		result = true;
		while (state.position != state.ending_length + state.upload_data_length + state.part_length + state.header_length &&
			remaining > 0)
		{
			// Subtract each section's length until position is relative to the section being copied.
			long position = state.position;
			long count;
			if (position < state.header_length)
			{
				count = remaining > state.header_length - position ? state.header_length - position : remaining;
				memcpy(out, state.header + position, count);
			}
			else if ((position -= state.header_length) < state.part_length)
			{
				count = remaining > state.part_length - position ? state.part_length - position : remaining;
				memcpy(out, state.part + position, count);
			}
			else if ((position -= state.part_length) < state.upload_data_length)
			{
				count = remaining > state.upload_data_length - position ? state.upload_data_length - position : remaining;
				if (state.kind == _http_upload_kind_memory)
					memcpy(out, state.memory + position, count);
				else
				{
					s_file_location *file = state.file;
					bool success = true;
					// A short send can move the request position back while the file stays ahead.
					if (file->position != position)
					{
						file->position = SetFilePointer(file->handle, position, 0, FILE_BEGIN);
						success = file->position != INVALID_SET_FILE_POINTER;
					}
					if (success)
					{
						dword received;
						bool all_received = false;
						if (ReadFile(file->handle, out, count, &received, 0))
						{
							if (received == count)
								all_received = true;
							else
								SetLastError(ERROR_HANDLE_EOF);
						}
						file->position += received;
						success = all_received;
					}
					if (!success)
					{
						GetLastError();
						SetLastError(0);
						result = false;
					}
				}
			}
			else if ((position -= state.upload_data_length) < state.ending_length)
			{
				count = remaining > state.ending_length - position ? state.ending_length - position : remaining;
				memcpy(out, state.ending + position, count);
			}
			else
			{
				result = false;
				break;
			}
			// Even a failed read counts the requested bytes. The sender discards that buffer.
			out += count;
			state.position += count;
			remaining = maximum - (out - buffer);
		}
		*written = out - buffer;
	}
	return result;
}
