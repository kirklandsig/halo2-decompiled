// @flags /O2 /Ob1 /Gr
/* Finds the servers that game results are uploaded to: asks the online service for a list, puts it in random
   order and registers the key of the server to connect to. The diagnostic texts it builds are not shown.
   Start at online_result_cache_start for the list and at online_result_get_address for a server. */
#include "base_definitions.h"
#include "globals.h"
#include "online_tasks.h"
#include "online_result_cache.h"
#include "online_logon.h"
#include <xtl.h>
#include <stdarg.h>
#include <stdio.h>
#include "sound_permutations.h"

/* the online service's query calls, declared with plain types */
extern "C" long __stdcall XOnlineQuerySearch(dword procedure, dword query,
    dword flags, dword maximum_results, dword attribute_count,
    const void *attributes, dword parameter_count, const void *parameters,
    void *event, void **task);
extern "C" long __stdcall XOnlineQuerySearchGetResults(void *task,
    dword *returned_size, dword *count, dword *buffer_size, void *buffer);

enum { k_online_result_text_length = 4096 };    /* with the zero at the end */

/* A diagnostic text buffer, filled by the format and append helpers. */
struct s_online_result_text
{
    char buffer[k_online_result_text_length];

    __forceinline void clear(void) { buffer[0] = 0; }
    __forceinline char *text_start(void) { return buffer; }
};

s_online_result_cache g_online_result_cache;

long online_result_query_start(void);
void online_result_query_finish(s_online_operation_record *task);
bool online_result_register(s_online_cached_result *record, IN_ADDR *address);
void online_result_shuffle(dword count, s_online_cached_result *records);
void online_result_describe(s_online_result_text *text, const s_online_cached_result *record);
char *online_result_format(char *text, const char *format, ...);
char *online_result_append(char *text, const char *format, ...);
dword online_result_text_length(const char *text);

/* Tells whether a user is logged on and the service that the upload servers belong to can be
   used. The logon test of online_logon_connected is written out here to match the original's code. */
// @retail 0xb36c0
bool online_result_service_connected(void)
{
	bool logon_succeeded = false;
	bool connected;
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case _online_logon_connected:
			logon_succeeded = true;
			break;
		}
	}
	if (logon_succeeded)
	{
		connected = false;
		for (long i = 0; i < k_online_service_count; i++)
		{
			if (g_online_logon_service_table[i].service_id == k_online_service_result_upload)
				connected = g_online_logon_service_table[i].connect;
		}
	}
	return logon_succeeded && connected;
}

// Starts asking for the upload servers and forgets the list and the registered server.
// @retail 0xb3700
void online_result_cache_start(void)
{
	g_online_result_cache.server_list_task = online_result_query_start();
	online_result_registration_clear();
	g_online_result_cache.valid = false;
}

// Reads the server list once the query has finished.
// @retail 0xb3720
void online_result_cache_update(void)
{
	s_online_operation_record *task = online_task_try_get(g_online_result_cache.server_list_task);
	if (task && (task->flags & _online_task_finished_flag))
		online_result_query_finish(task);
}

// Returns true if it writes the selected server's address to address. Reuses the address of the registered
// server. Trying another index drops the previous registration even if the new registration fails.
// @retail 0xb3770
bool online_result_get_address(long server_index, IN_ADDR *address)
{
	bool result = false;
	if (g_online_result_cache.list.registered_index == server_index)
	{
		*address = g_online_result_cache.list.registered_address;
		result = true;
	}
	else
	{
		IN_ADDR converted = { 0 };
		online_result_registration_clear();
		if (online_result_register(&g_online_result_cache.list.results[server_index], &converted))
		{
			*address = converted;
			g_online_result_cache.list.registered_index = server_index;
			g_online_result_cache.list.registered_address = *address;
			result = true;
		}
	}
	return result;
}

/* The query of the online service that lists the upload servers. */
enum
{
	k_upload_server_query_procedure = 0xaaaa,
	k_upload_server_query_dataset = 1
};

/* What the service calls the fields of s_online_cached_result. */
#define k_upload_server_entity_attribute 0
#define k_upload_server_address_attribute 0x80200001
#define k_upload_server_key_id_attribute 0x80200002
#define k_upload_server_key_attribute 0x80200003

// Starts the query for up to k_maximum_upload_servers servers. Returns the task index, or NONE on failure.
// Each attribute id and size pair requests one field of s_online_cached_result in record order.
// @retail 0xb37f0
long online_result_query_start(void)
{
	long index = online_task_new_if_logged_on();
	if (index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(index);
		if (task)
		{
			dword attributes[] =
			{
				k_upload_server_entity_attribute, 0,
				k_upload_server_address_attribute, sizeof(XNADDR),
				k_upload_server_key_id_attribute, sizeof(XNKID),
				k_upload_server_key_attribute, sizeof(XNKEY)
			};
			if (XOnlineQuerySearch(k_upload_server_query_procedure, k_upload_server_query_dataset, 0,
				k_maximum_upload_servers, sizeof(attributes) / (2 * sizeof(attributes[0])), attributes,
				0, NULL, NULL, &task->handle) >= 0)
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_result_query;
				task->controller_index = NONE;
			}
			else
			{
				online_task_close(index);
				index = NONE;
			}
		}
	}
	return index;
}

// Puts the servers in random order. The caller supplies a nonempty list because the unsigned loop bound subtracts
// one from count.
// @retail 0xb38d0
void online_result_shuffle(dword count, s_online_cached_result *records)
{
	for (dword i = 0; i < count - 1; i++)
	{
		long chosen = sound_random_range((short)i, (short)count);
		s_online_cached_result temporary = records[i];
		records[i] = records[chosen];
		records[chosen] = temporary;
	}
}

// Reads the servers that the finished query found and closes its task. The list becomes valid only if there
// is at least one server. The text that describes them is built but not used.
// @retail 0xb3970
void online_result_query_finish(s_online_operation_record *task)
{
	dword returned_size = 0;
	dword buffer_size = sizeof(g_online_result_cache.list.results);
	s_online_result_text text;
	long result;
	if (online_result_service_connected())
		result = XOnlineQuerySearchGetResults(task->handle, &returned_size,
			&g_online_result_cache.list.count, &buffer_size, g_online_result_cache.list.results);
	else
		result = E_FAIL;
	online_task_close(g_online_result_cache.server_list_task);
	g_online_result_cache.server_list_task = NONE;
	if (result >= 0 && g_online_result_cache.list.count > 0)
	{
		text.clear();
		online_result_format(text.text_start(),
			"online:stats: XOnlineQuerySearchGetResults succeeded with %d servers: ", g_online_result_cache.list.count);
		for (dword i = 0; i < g_online_result_cache.list.count; i++)
		{
			online_result_append(text.text_start(), "|Server %d)  ", i);
			online_result_describe(&text, &g_online_result_cache.list.results[i]);
			online_result_append(text.text_start(), "|  ");
		}
		g_online_result_cache.valid = true;
		online_result_shuffle(g_online_result_cache.list.count, g_online_result_cache.list.results);
	}
}

// Returns true if it registers the server's key and converts the server's address successfully.
// Returns false if either step fails. A failed conversion also undoes the registration. If an address is still on
// record from before, it first closes the connection to that address. The only caller has cleared it already.
// The original passes 0 for the error string in the unused diagnostic text.
// @retail 0xb3a70
bool online_result_register(s_online_cached_result *record, IN_ADDR *address)
{
	bool result = false;
	s_online_result_text text;
	if (XNetRegisterKey(&record->key_id, &record->key) == 0)
	{
		g_online_result_cache.list.key_count++;
		if (XNetTsAddrToInAddr((TSADDR *)&record->address, k_online_service_result_upload,
			&record->key_id, address) == 0)
		{
			result = true;
		}
		else
		{
			text.clear();
			if (g_online_result_cache.list.registered_address.s_addr)
			{
				XNetUnregisterInAddr(g_online_result_cache.list.registered_address);
				g_online_result_cache.list.registered_address.s_addr = 0;
			}
			XNetUnregisterKey(&record->key_id);
			g_online_result_cache.list.key_count--;
			online_result_format(text.text_start(),
				"XNetTsAddrToInAddr() failed in register_ip_and_key() with error code %s.  ", 0);
			online_result_describe(&text, record);
		}
	}
	return result;
}

// Takes back the registration of the current server, if there is one.
// @retail 0xb3b10
void online_result_registration_clear(void)
{
	if (g_online_result_cache.list.registered_index != NONE)
	{
		s_online_cached_result *record =
			&g_online_result_cache.list.results[g_online_result_cache.list.registered_index];
		// The connection has to close before the key that protects it goes.
		if (g_online_result_cache.list.registered_address.s_addr)
		{
			XNetUnregisterInAddr(g_online_result_cache.list.registered_address);
			g_online_result_cache.list.registered_address.s_addr = 0;
		}
		XNetUnregisterKey(&record->key_id);
		g_online_result_cache.list.key_count--;
		g_online_result_cache.list.registered_index = NONE;
		g_online_result_cache.list.registered_address.s_addr = 0;
	}
}

// Appends a server's key id, addresses, key and id to a text, mostly as hexadecimal digits.
// @retail 0xb3b70
void online_result_describe(s_online_result_text *text, const s_online_cached_result *record)
{
	online_result_append(text->text_start(), "SessionID: ");
	for (dword i = 0; i < sizeof(record->key_id.ab); i++)
		online_result_append(text->text_start(), "%02X", record->key_id.ab[i]);
	online_result_append(text->text_start(), ".  TsAddr: ina %08X, inaOnline %08X, wPortOnline %08X, abEnet ",
		record->address.ina.s_addr, record->address.inaOnline.s_addr, record->address.wPortOnline);
	for (dword j = 0; j < sizeof(record->address.abEnet); j++)
		online_result_append(text->text_start(), "%02X", record->address.abEnet[j]);
	online_result_append(text->text_start(), ", abOnline ");
	for (dword k = 0; k < sizeof(record->address.abOnline); k++)
		online_result_append(text->text_start(), "%02X", record->address.abOnline[k]);
	online_result_append(text->text_start(), ".  KEK: ");
	for (dword l = 0; l < sizeof(record->key.ab); l++)
		online_result_append(text->text_start(), "%02X", record->key.ab[l]);
	online_result_append(text->text_start(), ".  EntitiyID: ");
	for (dword m = 0; m < sizeof(record->entity); m++)
		online_result_append(text->text_start(), "%02X", ((const byte *)&record->entity)[m]);
	online_result_append(text->text_start(), ".");
}

// Writes a formatted text to a buffer of k_online_result_text_length characters.
// @retail 0xb3c80
char *online_result_format(char *text, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(text, k_online_result_text_length - 1, format, arguments);
	text[k_online_result_text_length - 1] = 0;
	return text;
}

// Appends a formatted text to such a buffer, cut to what still fits.
// @retail 0xb3cb0
char *online_result_append(char *text, const char *format, ...)
{
	dword length = online_result_text_length(text);
	dword remaining = k_online_result_text_length - length;
	char *end = text + length;
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(end, remaining - 1, format, arguments);
	end[remaining - 1] = 0;
	return text;
}

// Gets the length of a text in such a buffer.
// @retail 0xb3cf0
dword online_result_text_length(const char *text)
{
	dword length = 0;
	for (; length < k_online_result_text_length - 1; length++)
	{
		if (!*text++)
			break;
	}
	return length;
}
