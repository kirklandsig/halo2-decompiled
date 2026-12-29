/* An HTTP upload keeps the data source, the surrounding text and the next position to read. */

#ifndef HTTP_UPLOAD_STATE_H
#define HTTP_UPLOAD_STATE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* Where the data of an upload comes from. */
enum e_http_upload_kind
{
	_http_upload_kind_none,         /* there is nothing to send */
	_http_upload_kind_memory,
	_http_upload_kind_file
};

/* Request buffer capacities in bytes, including the terminating zero. */
enum
{
	k_http_upload_path_capacity = 0x80,
	k_http_upload_header_capacity = 0x400,
	k_http_upload_part_capacity = 0x100,
	k_http_upload_ending_capacity = 0x80,
	k_http_upload_content_type_capacity = 0x20,
	k_http_upload_filename_capacity = 0x104,
	k_http_upload_extra_headers_capacity = 0x200
};

struct s_file_location;

/* The HTTP connection keeps one upload. The request carries the data as the only part of a multipart form.
   header is the request header. part is the text before the data, a boundary line and the headers of
   that part. ending is the closing boundary. http_upload_read_next copies the header, part, data and
   ending in order. position is the byte offset in the whole request. A failed file read
   advances it by the requested count. A short send backs it up to the first unsent byte.
   path is the path on the server and extra_headers supplies additional header lines. */
struct s_http_upload
{
	long kind;                      /* an e_http_upload_kind */
	char path[k_http_upload_path_capacity];
	char header[k_http_upload_header_capacity];
	char part[k_http_upload_part_capacity];
	char ending[k_http_upload_ending_capacity];
	/* http_upload_build_headers counts bytes without the terminators. */
	long header_length;
	long part_length;
	long ending_length;
	char content_type[k_http_upload_content_type_capacity];
	char filename[k_http_upload_filename_capacity];
	char extra_headers[k_http_upload_extra_headers_capacity];
	byte const *memory;
	s_file_location *file;
	long upload_data_length; /* bytes of data from memory or the file, without the text around them */
	long position;
};

CHECK_OFFSET(s_http_upload, content_type, 0x610);
CHECK_OFFSET(s_http_upload, memory, 0x934);
CHECK_OFFSET(s_http_upload, upload_data_length, 0x93c);
CHECK_SIZE(s_http_upload, 0x944);

#endif
