/* The game uploads match results over HTTP. */

#ifndef HTTP_CONNECTION_H
#define HTTP_CONNECTION_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_socket.h"
#include "transaction_storage.h"

enum
{
	k_http_response_buffer_size = 0x200,
	k_http_hostname_size = 16
};

/* s_http_connection::state */
enum e_http_connection_state
{
	_http_connection_idle = 0,
	_http_connection_connecting,
	_http_connection_sending,
	_http_connection_receiving
};

/* The connection that sends an upload and waits for the server's answer. */
struct s_http_connection
{
	s_network_address_and_port address;
	char hostname[k_http_hostname_size];
	s_transport_endpoint internal_endpoint;
	s_transport_endpoint *endpoint;
	s_http_upload upload;
	char response[k_http_response_buffer_size];
	long response_length;
	long attempt_count;
	long state;                     /* an e_http_connection_state */

	s_http_connection();
	bool connect(long address, word port, char const *path, bool use_connect_option);
	bool receive(bool *complete);
	bool send();
};
CHECK_OFFSET(s_http_connection, upload, 0x30);

/* The connection of the game results (online_storage.cpp). */
extern s_http_connection g_online_result_upload_connection;

/* The fixed-size formatters reserve the last byte for a terminator even when the text is too long. */
char *__cdecl csprintf_1024(char *buffer, const char *format, ...);

char *__cdecl csprintf_256(char *buffer, const char *format, ...);

/* The request position resets even if the file fails to rewind. A failed seek returns false. */
bool __fastcall http_upload_rewind(s_http_upload *upload);

/* Content-Length covers the part header, the data and the closing boundary. The request header itself
   counts only toward the total bytes to send. */
void __fastcall http_upload_build_headers(s_http_upload *upload);

/* Closing prepares the upload for a retry. The connection closes even if the rewind fails. */
bool __stdcall http_connection_close(void *block);

/* Each update handles one phase of the upload. A true return with complete still false means the caller
   should poll again. Failure and a DONE reply both close the connection. */
bool __fastcall http_connection_update(s_http_connection *connection, bool *complete);

#endif
