/* An HTTP upload keeps the data source, the surrounding text and the next position to read. */
#ifndef TRANSACTION_STORAGE_H
#define TRANSACTION_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

struct s_upload_file;

/* Where the data of an upload comes from. */
enum e_http_upload_kind
{
	_http_upload_kind_none,         /* there is nothing to send */
	_http_upload_kind_memory,
	_http_upload_kind_file
};

/* http_upload_build_headers builds the text around the data. http_upload_read_next copies the header,
   part, data and ending in order. position counts bytes requested so far, even on a failed file read.
   path is the path on the server and extra_headers supplies additional header lines. */
struct s_http_upload
{
    long kind;                      /* an e_http_upload_kind */
    char path[0x80];
    char header[0x400];
    char part[0x100];
    char ending[0x80];
    long header_length;
    long part_length;
    long ending_length;
    char content_type[0x20];
    char filename[0x104];
    char extra_headers[0x200];
    byte const *memory;
    s_upload_file *file;
    long file_length;
    long position;
};

struct s_transaction_storage
{
    s_http_upload state;
};

/* The upload of game results in progress. It lies inside the upload connection, from offset 0x30 on:
   online_result_upload_start fills it in there and the connection sends it from there. */
struct s_http_connection;
extern s_http_connection g_online_result_upload_connection;
CHECK_OFFSET(s_transaction_storage, state.kind, 0x0);
CHECK_OFFSET(s_transaction_storage, state.content_type, 0x610);
CHECK_OFFSET(s_transaction_storage, state.memory, 0x934);
CHECK_OFFSET(s_transaction_storage, state.file_length, 0x93c);

CHECK_SIZE(s_transaction_storage, 0x944);

#endif
