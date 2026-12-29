/* The game sends match results as a multipart HTTP request. Each update advances the connection,
   sends more of the request or checks for the server's DONE reply.
   This header also declares string formatters shared with other parts of the game. */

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

	/* Start idle and register a callback to close the connection on transport shutdown.
	   The callback of g_online_result_upload_connection never runs, because transport_layer_create
	   clears all registrations after this constructor. */
	s_http_connection();

	/* Start a connection and return true if it starts, even if still pending.
	   Save the path on success. Supply the IPv4 address and port in network byte order.
	   With unprotected set, ask for a connection without encryption or proof of who the server is.
	   The transport continues the attempt even if the socket refuses that option. */
	bool connect(long address, word port, char const *path, bool unprotected);

	/* Read the reply and return true while waiting for more data or on success.
	   Expect Content-Length as the last header, followed by a blank line and the body.
	   Set complete only for an exact DONE body.
	   A different body, a full buffer without a complete reply or a closed socket fails the upload. */
	bool receive(bool *complete);

	/* Send the request and return true if blocked or ready to receive the reply.
	   Resume at the first unsent byte. */
	bool send();
};
CHECK_OFFSET(s_http_connection, upload, 0x30);

/* Online storage supplies the results buffer and polls this connection until completion or timeout. */
extern s_http_connection g_online_result_upload_connection;

/* Format text into the supplied 1024 or 256 byte buffer and return that buffer.
   Both formatters reserve its last byte for a terminator. */
char *__cdecl csprintf_1024(char *buffer, const char *format, ...);
char *__cdecl csprintf_256(char *buffer, const char *format, ...);

/* Rewind the request for another send and return true unless a file seek fails.
   The request position resets even if the file fails to rewind. */
bool __fastcall http_upload_rewind(s_http_upload *upload);

/* Builds the request header, the part header and the closing boundary and records their lengths.
   Content-Length covers the part header, the data and the closing boundary. The request header itself
   counts only toward the total bytes to send. */
void __fastcall http_upload_build_headers(s_http_upload *upload);

/* Close the connection passed as context and return true unless the rewind for a retry fails.
   An idle connection needs no work and returns true. */
bool __stdcall http_connection_close(void *context);

/* Handle one phase of the upload and return true if the upload is pending or complete.
   If the result is true and complete is false, poll again.
   Failure and a DONE reply both close the connection. */
bool __fastcall http_connection_update(s_http_connection *connection, bool *complete);

#endif
