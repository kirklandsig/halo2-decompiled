// @flags /O2 /Ob1 /Gr
// The game uploads match results over HTTP. The connection can pause between updates
// while it sends a multipart request or waits for the server's DONE reply.

#include "transaction_storage.h"
#include "base_definitions.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <xtl.h>
#include <stdlib.h>
#include "network_socket.h"
#include "network_address_checks.h"
#include "http_upload_read.h"

enum
{
	k_string_16_max_length = 0xf,
	k_string_256_max_length = 0xff,
	k_string_1024_max_length = 0x3ff,
	k_http_ending_max_length = 0x7f,
	k_http_response_buffer_size = 0x200,
	k_http_hostname_size = 16,
	k_http_send_buffer_size = 0x518,
	_http_upload_kind_none = 0,
	_http_upload_kind_memory = 1,
	_http_upload_kind_file = 2,
	_transport_error_would_block = -2,
	_http_connection_idle = 0,
	_http_connection_connecting,
	_http_connection_sending,
	_http_connection_receiving
};

#define k_http_response_max_length 0x1ff
#define k_http_header_terminator_length 4
#define k_transport_endpoint_connect_option_flag 0x40

// The fixed-size formatters reserve the last byte for a terminator even when the text is too long.
// @retail 0x000b66c0
char *csprintf_1024(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, k_string_1024_max_length, format, arguments);
	buffer[k_string_1024_max_length] = 0;
	return buffer;
}

// @retail 0x000b66f0
char *csprintf_256(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, k_string_256_max_length, format, arguments);
	buffer[k_string_256_max_length] = 0;
	return buffer;
}

// @retail 0x000b6720
unsigned long string_length_255(const char *string)
{
	unsigned long length = 0;
	for (; length < k_string_256_max_length; length++)
	{
		if (!*string++)
			break;
	}
	return length;
}

// @retail 0xb6190
byte string_is_equal(char const *first, char const *second)
{
	return strcmp(first, second) == 0;
}

static __forceinline unsigned long upload_text_length(char const *string)
{
	unsigned long length = 0;
	for (; length < k_http_response_max_length; length++)
	{
		if (!*string++)
			break;
	}
	return length;
}

struct s_upload_text
{
	char bytes[k_http_response_buffer_size];
	char const *get_chars() const { return bytes; }
	long find(long start, char const *substring) const;
	bool copy_range(long start, long count, char *destination) const;
};

// The result is an offset from the start of the response, even when the search starts later.
// @retail 0xb61d0
long s_upload_text::find(long start, char const *substring) const
{
	char const *string = get_chars();
	long result = NONE;
	if (start < (long)upload_text_length(string))
	{
		start += (long)string;
		char const *found = strstr((char const *)start, substring);
		if (found)
			result = found - string;
	}
	return result;
}

static __forceinline char *upload_copy_text(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

// The copy succeeds only for a nonempty range already present in the response.
// The destination needs room for one more byte to terminate the text.
// @retail 0xb6220
bool s_upload_text::copy_range(long start, long count, char *destination) const
{
	char const *string = get_chars();
	bool result = false;
	if (start >= 0 && count > 0)
	{
		long length = (long)upload_text_length(string);
		if (start + count <= length)
		{
			// The size calculation is written this way to match the original's code.
			count = count + 1 > k_http_response_buffer_size ? k_http_response_buffer_size : count + 1;
			start += (long)string;
			upload_copy_text(destination, (char const *)start, count);
			result = true;
		}
	}
	return result;
}

// @retail 0xb6290
char *csprintf_16(char *buffer, char const *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, k_string_16_max_length, format, arguments);
	buffer[k_string_16_max_length] = 0;
	return buffer;
}


struct s_upload_file
{
	byte unknown00[0x108];
	HANDLE handle;
	dword position;
};

// A new upload has a default file name and content type but no data source yet.
// @retail 0xb62b0
s_http_upload *http_upload_initialize(s_http_upload *upload)
{
	char *content_type = upload->content_type;
	char *filename = upload->filename;
	// The volatile stores keep the original's order of writes.
	char volatile &path = upload->path[0];
	path = 0;
	char volatile &header = upload->header[0];
	header = 0;
	char volatile &part = upload->part[0];
	part = 0;
	upload->ending[0] = 0;
	content_type[0] = 0;
	filename[0] = 0;
	char volatile &extra_prefix = upload->extra_headers[0];
	extra_prefix = 0;
	upload->kind = _http_upload_kind_none;
	upload_copy_text(content_type, "text/plain", sizeof(upload->content_type));
	upload_copy_text(filename, "blob", sizeof(upload->filename));
	return upload;
}

static __forceinline bool upload_file_seek(s_upload_file *file)
{
	file->position = SetFilePointer(file->handle, 0, 0, FILE_BEGIN);
	bool result = file->position != INVALID_SET_FILE_POINTER;
	if (!result)
	{
		GetLastError();
		SetLastError(0);
	}
	return result;
}

// The request position resets even if the file fails to rewind. A failed seek returns false.
// @retail 0xb6570
bool http_upload_rewind(s_http_upload *upload)
{
	bool result = true;
	if (upload->kind == _http_upload_kind_file)
	{
		s_upload_file *file = upload->file;
		if (file->position)
		{
			if (!upload_file_seek(file))
				result = false;
		}
	}
	upload->position = 0;
	return result;
}

// Content-Length covers the part header, the data and the closing boundary.
// The request header itself counts only toward the total bytes to send.
// @retail 0xb65f0
void http_upload_build_headers(s_http_upload *upload)
{
	upload_copy_text(upload->ending, "\r\n--BUNGIEr0x0rz--\r\n", sizeof(upload->ending));
	unsigned long length = 0;
	char const *string = upload->ending;
	for (; length < k_http_ending_max_length; length++)
	{
		if (!*string++)
			break;
	}
	upload->ending_length = length;
	csprintf_256(upload->part, "--BUNGIEr0x0rz\r\nContent-Disposition: form-data; name=\"upload\"; filename=\"%s\"\r\nContent-Type: %s\r\n\r\n", upload->filename, upload->content_type);
	upload->part_length = string_length_255(upload->part);
	csprintf_1024(upload->header, "POST %s HTTP/1.0\r\nContent-type: multipart/form-data; boundary=BUNGIEr0x0rz\r\nContent-Length: %d\r\n%s\r\n", upload->path, upload->part_length + upload->ending_length + upload->file_length, upload->extra_headers);
	length = 0;
	string = upload->header;
	for (; length < k_string_1024_max_length; length++)
	{
		if (!*string++)
			break;
	}
	upload->header_length = length;
}


static char g_http_content_length_header[] = "Content-Length: ";

// The parser expects Content-Length to be the last header, with a blank line before the body.
// It returns true once it can copy the entire nonempty body. Only an exact DONE sets complete.
// @retail 0xb5f10
bool http_response_check_done(char const *response, bool *complete)
{
	s_upload_text buffer;
	char length_text[k_http_response_buffer_size];
	char body[k_http_response_buffer_size];
	bool result = false;
	upload_copy_text(buffer.bytes, response, sizeof(buffer));
	long begin = buffer.find(0, g_http_content_length_header);
	*complete = false;
	if (begin != NONE)
	{
		begin += strlen(g_http_content_length_header);
		long end = buffer.find(begin, "\r\n");
		if (end != NONE)
		{
			length_text[0] = 0;
			if (buffer.copy_range(begin, end - begin, length_text))
			{
				body[0] = 0;
				long size = atoi(length_text);
				if (buffer.copy_range(end + k_http_header_terminator_length, size, body))
				{
					result = true;
					*(byte *)complete = string_is_equal(body, "DONE");
				}
			}
		}
	}
	return result;
}

/* The upload starts at byte 48 of the connection. The result uploader fills that same
   storage through g_online_result_upload_connection before opening the connection. */
struct s_http_connection
{
	s_network_address_and_port address;
	char hostname[k_http_hostname_size];
	s_transport_endpoint internal_endpoint;
	s_transport_endpoint *endpoint;
	byte unknown30[4];
	char path[0x80];
	byte unknownb4[0x634 - 0xb4];
	long upload_header_length;
	long upload_part_length;
	long upload_ending_length;
	byte unknown640[0x96c - 0x640];
	long upload_file_length;
	long upload_position;
	char response[k_http_response_buffer_size];
	long response_length;
	long attempt_count;
	long state;
	s_http_connection();
	bool connect(long address, word port, char const *path, bool use_connect_option);
	bool receive(bool *complete);
	bool send();
};

/* The caller supplies the IPv4 address and port in network byte order. The game counts the
   attempt and saves the path as soon as the connection starts, even when it is still pending.
   The optional flag asks the transport to apply option 5 before connecting. */
// @retail 0xb5d40
bool s_http_connection::connect(long address, word port, char const *path, bool use_connect_option)
{
	s_http_connection *connection = this;
	connection->address.address_length = k_ipv4_address_length;
	connection->address.ipv4_address = htonl(address);
	connection->address.port = htons(port);
	connection->hostname[0] = 0;
	csprintf_16(connection->hostname, "%d.%d.%d.%d", (byte)address, (byte)(address >> 8), (byte)(address >> 16), (byte)(address >> 24));
	if (transport_address_is_set(&connection->address))
	{
		// The local endpoint pointer and repeated test of opened match the original's code.
		s_transport_endpoint *endpoint = connection->endpoint;
		endpoint->socket = NONE;
		endpoint->flags = 0;
		endpoint->type = _transport_endpoint_tcp;
		if (use_connect_option)
			connection->endpoint->flags |= k_transport_endpoint_connect_option_flag;
		bool opened = transport_endpoint_begin_connection(connection->endpoint, &connection->address);
		if (opened)
			connection->attempt_count++;
		else
			transport_endpoint_close(connection->endpoint);
		if (opened)
		{
			connection->state = _http_connection_connecting;
			upload_copy_text(connection->path, path, sizeof(connection->path));
			return true;
		}
	}
	return false;
}

// Closing prepares the upload for a retry. The connection closes even if the rewind fails.
// @retail 0xb5e40
bool __stdcall http_connection_close(void *context)
{
	s_http_connection *connection = (s_http_connection *)context;
	bool result = true;
	if (connection->state)
	{
		if (!http_upload_rewind((s_http_upload *)((byte *)connection + 0x30)))
			result = false;
		transport_endpoint_close(connection->endpoint);
		connection->attempt_count--;
		connection->state = _http_connection_idle;
	}
	return result;
}

// @retail 0xb6180
bool __stdcall http_connection_on_transport_shutdown(void *context)
{
	return http_connection_close(context);
}

void transport_register_transition_functions(transport_transition_function startup, transport_transition_function shutdown, transport_transition_function reset, void *context);

/* At startup g_online_result_upload_connection registers a shutdown callback so the
   transport can close an unfinished upload. The connection starts idle. */
// @retail 0xb5cd0
s_http_connection::s_http_connection()
{
	hostname[0] = 0;
	http_upload_initialize((s_http_upload *)((byte *)this + 0x30));
	memset(&internal_endpoint, 0, sizeof(internal_endpoint));
	endpoint = &internal_endpoint;
	state = _http_connection_idle;
	transport_register_transition_functions(0, (transport_transition_function)http_connection_on_transport_shutdown, 0, this);
}

// A read that would block (-2) leaves the upload pending. The response can grow to 511 bytes.
// The upload fails if the body differs from DONE or the buffer fills before the body is complete.
// @retail 0xb60e0
bool s_http_connection::receive(bool *complete)
{
	bool result = false;
	char *buffer = response + response_length;
	*complete = false;
	long received = transport_endpoint_receive(endpoint, buffer, (short)(k_http_response_max_length - response_length));
	if (received > 0)
	{
		response_length += received;
		response[(dword)response_length] = 0;
		bool done = false;
		if (http_response_check_done(response, &done))
		{
			if (done)
			{
				result = true;
				*complete = result;
			}
		}
		else if (response_length < k_http_response_max_length)
			result = true;
	}
	else if (received == _transport_error_would_block)
		result = true;
	return result;
}

/* A short send leaves the position at the first unsent byte. If the send would block (-2),
   the sender restores the buffer's starting position and returns true so the next update retries it.
   Only a complete request moves the connection on to the response. */
// @retail 0xb6000
bool s_http_connection::send()
{
	bool result;
	byte buffer[k_http_send_buffer_size];
	long position;
	do
	{
		position = upload_position;
		long written = 0;
		result = false;
		if (!http_upload_read_next((s_http_upload *)((byte *)this + 0x30), buffer, sizeof(buffer), &written))
			goto return_exit;
		short sent;
		if (!written)
			sent = 0;
		else
			sent = transport_endpoint_send(endpoint, buffer, (short)written);
		if (sent < 0)
		{
			if (sent != _transport_error_would_block)
				goto return_exit;
			break;
		}
		result = true;
		if (sent < written)
			upload_position = position + sent;
	} while (upload_position != upload_file_length + upload_ending_length + upload_part_length + upload_header_length);
	if (result)
	{
		response_length = 0;
		state = _http_connection_receiving;
	}
	else
	{
		upload_position = position;
		result = true;
	}

return_exit:
	return result;
}

// Each update handles one phase of the upload. A true return with complete still false
// means the caller should poll again. Failure and a DONE reply both close the connection.
// @retail 0xb5e90
bool http_connection_update(s_http_connection *connection, bool *complete)
{
	bool result = false;
	*complete = false;
	if (connection->state == _http_connection_connecting)
	{
		bool connected = false;
		if (transport_endpoint_test_connection(connection->endpoint, &connected))
		{
			result = true;
			if (connected)
				connection->state = _http_connection_sending;
		}
	}
	else if (connection->state == _http_connection_sending)
	{
		if (connection->send())
			result = true;
	}
	else if (connection->state == _http_connection_receiving)
	{
		if (connection->receive(complete))
			result = true;
	}
	if (!result || *complete)
		http_connection_close(connection);
	return result;
}
