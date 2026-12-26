/* The game sends match results as a multipart HTTP request. Each update advances the connection,
   sends more of the request or checks for the server's DONE reply. */

#ifndef HTTP_CONNECTION_H
#define HTTP_CONNECTION_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_socket.h"
#include "http_upload_state.h"

enum
{
	k_http_response_buffer_size = 0x200,
	k_http_hostname_size = 16
};

/* The uploader returns to idle on completion or failure. */
enum e_http_connection_state
{
	_http_connection_idle = 0,
	_http_connection_connecting,
	_http_connection_sending,
	_http_connection_receiving
};

/* The results uploader keeps one connection across retries. */
struct s_http_connection
{
	s_network_address_and_port address;
	char hostname[k_http_hostname_size]; /* Dotted decimal IPv4 address. */
	s_transport_endpoint internal_endpoint;
	s_transport_endpoint *endpoint; /* Initially points to internal_endpoint. */
	s_http_upload upload;
	char response[k_http_response_buffer_size];
	long response_length; /* Bytes received, excluding the terminator. */
	long attempt_count; /* Starting a connection adds one and closing it subtracts one. */
	long state;                     /* an e_http_connection_state */

	/* Start idle and register a callback to close the connection on transport shutdown. */
	s_http_connection();

	/* Supply the IPv4 address and port in network byte order. With use_connect_option set, the
	   transport sets the socket's connection data before connecting. Return true and save the
	   path if the connection starts, even if still pending. */
	bool connect(long address, word port, char const *path, bool use_connect_option);

	/* Expect Content-Length as the last header, followed by a blank line and the body.
	   Set complete only for an exact DONE body. Return true while waiting for more data or on success.
	   A different body, a full buffer without a complete reply or a closed socket fails the upload. */
	bool receive(bool *complete);

	/* Resume at the first unsent byte. Return true if blocked or ready to receive the reply. */
	bool send();
};
CHECK_OFFSET(s_http_connection, upload, 0x30);

/* Online storage supplies the results buffer and polls this connection until completion or timeout. */
extern s_http_connection g_online_result_upload_connection;

/* Return the supplied 1024 or 256 byte buffer. Both formatters reserve its last byte for a terminator. */
char *__cdecl csprintf_1024(char *buffer, const char *format, ...);
char *__cdecl csprintf_256(char *buffer, const char *format, ...);

/* Goes back to the start of the request so that it can be sent again. The request position resets even
   if the file fails to rewind. A failed seek returns false. */
bool __fastcall http_upload_rewind(s_http_upload *upload);

/* Builds the request header, the part header and the closing boundary and records their lengths.
   Content-Length covers the part header, the data and the closing boundary. The request header itself
   counts only toward the total bytes to send. */
void __fastcall http_upload_build_headers(s_http_upload *upload);

/* Close the connection passed as context and rewind for a retry. Return false only if the rewind
   fails. An idle connection needs no work. */
bool __stdcall http_connection_close(void *context);

/* Each update handles one phase of the upload. A true return with complete still false means the caller
   should poll again. Failure and a DONE reply both close the connection. */
bool __fastcall http_connection_update(s_http_connection *connection, bool *complete);

#endif
