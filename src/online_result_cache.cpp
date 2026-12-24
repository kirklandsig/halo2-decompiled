// @flags /O2 /Ob1 /Gr
/* Finds the servers that game results are uploaded to: asks the online service for a list, puts it in random
   order and registers the key of the server to connect to. The diagnostic texts it builds are not shown. */
#include "base_definitions.h"
#include "globals.h"
#include "online_tasks.h"
#include "online_result_cache.h"
#include <xtl.h>
#include <stdarg.h>
#include <stdio.h>

/* the online service's query calls, declared with plain types */
extern "C" long __stdcall XOnlineQuerySearch(dword procedure, dword query,
    dword flags, dword maximum_results, dword attribute_count,
    const void *attributes, dword parameter_count, const void *parameters,
    void *event, void **task);
extern "C" long __stdcall XOnlineQuerySearchGetResults(void *task,
    dword *returned_size, dword *count, dword *buffer_size, void *buffer);

/* one of the online services that the logon asks for, as in online_logon.cpp */
struct s_online_service
{
    DWORD service_id;
    long unknown04;
    bool connect;
};
extern s_online_service g_online_logon_service_table[13];

/* A diagnostic text buffer, filled by the format and append helpers. */
struct s_online_result_text
{
    char buffer[4096];

    __forceinline void clear(void) { buffer[0] = 0; }
    __forceinline char *text_start(void) { return buffer; }
};

s_online_result_cache g_online_result_cache;

long online_result_query_start(void);
void online_result_registration_clear(void);
void online_result_query_finish(s_online_operation_record *task);
bool online_result_register(s_online_cached_result *record, IN_ADDR *address);
void online_result_shuffle(dword count, s_online_cached_result *records);
void online_result_describe(s_online_result_text *text, const s_online_cached_result *record);
long sound_random_range(short lower, short upper);
char *online_result_format(char *text, const char *format, ...);
char *online_result_append(char *text, const char *format, ...);
dword online_result_text_length(const char *text);

/* Tells whether a user is logged on and the service that the upload servers belong to (0x4d530064) can be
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
        case 1:
            logon_succeeded = true;
            break;
        }
    }
    if (logon_succeeded)
    {
        connected = false;
        for (long i = 0; i < 13; i++)
            if (g_online_logon_service_table[i].service_id == 0x4d530064)
                connected = g_online_logon_service_table[i].connect;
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
    if (task && (task->flags & 4))
        online_result_query_finish(task);
}

// Gets the address to reach a server of the list at. Only one server is registered at a time, so another
// index replaces the last one.
// @retail 0xb3770
bool online_result_get_address(long index, IN_ADDR *address)
{
    bool result = false;
    if (g_online_result_cache.list.registered_index == index)
    {
        *address = g_online_result_cache.list.registered_address;
        result = true;
    }
    else
    {
        IN_ADDR converted = { 0 };
        online_result_registration_clear();
        if (online_result_register(&g_online_result_cache.list.results[index], &converted))
        {
            *address = converted;
            g_online_result_cache.list.registered_index = index;
            g_online_result_cache.list.registered_address = *address;
            result = true;
        }
    }
    return result;
}

// Returns the task index for a query of up to eight servers (type 0x28), or NONE on failure.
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
            dword attributes[8] = { 0, 0, 0x80200001, 0x24,
                0x80200002, 8, 0x80200003, 0x10 };
            if (XOnlineQuerySearch(0xaaaa, 1, 0, 8, 4, attributes,
                0, NULL, NULL, &task->handle) >= 0)
            {
                task->flags = 1;
                task->type = 0x28;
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

// The caller supplies a nonempty list because the unsigned loop bound subtracts one from count.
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
        result = (long)0x80004005;
    online_task_close(g_online_result_cache.server_list_task);
    g_online_result_cache.server_list_task = NONE;
    if (result >= 0 && g_online_result_cache.list.count > 0)
    {
        text.clear();
        online_result_format(text.text_start(), "online:stats: XOnlineQuerySearchGetResults succeeded with %d servers: ", g_online_result_cache.list.count);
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

// Returns false if registration or address conversion fails. A conversion failure undoes registration.
// The original passes 0 for the error string in the unused diagnostic text.
// @retail 0xb3a70
bool online_result_register(s_online_cached_result *record, IN_ADDR *address)
{
    bool result = false;
    s_online_result_text text;
    if (XNetRegisterKey(&record->key_id, &record->key) == 0)
    {
        g_online_result_cache.list.key_count++;
        if (XNetTsAddrToInAddr((TSADDR *)&record->address, 0x4d530064,
            &record->key_id, address) == 0)
        {
            result = true;
        }
        else
        {
            text.clear();
            if (g_online_result_cache.list.registered_address.s_addr)
            {
                XNetConnect(g_online_result_cache.list.registered_address);
                g_online_result_cache.list.registered_address.s_addr = 0;
            }
            XNetUnregisterKey(&record->key_id);
            g_online_result_cache.list.key_count--;
            online_result_format(text.text_start(), "XNetTsAddrToInAddr() failed in register_ip_and_key() with error code %s.  ", 0);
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
        s_online_cached_result *record = &g_online_result_cache.list.results[g_online_result_cache.list.registered_index];
        if (g_online_result_cache.list.registered_address.s_addr)
        {
            XNetConnect(g_online_result_cache.list.registered_address);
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
    for (dword i = 0; i < 8; i++)
        online_result_append(text->text_start(), "%02X", record->key_id.ab[i]);
    online_result_append(text->text_start(), ".  TsAddr: ina %08X, inaOnline %08X, wPortOnline %08X, abEnet ",
        record->address.ina.s_addr, record->address.inaOnline.s_addr, record->address.wPortOnline);
    for (dword j = 0; j < 6; j++)
        online_result_append(text->text_start(), "%02X", record->address.abEnet[j]);
    online_result_append(text->text_start(), ", abOnline ");
    for (dword k = 0; k < 20; k++)
        online_result_append(text->text_start(), "%02X", record->address.abOnline[k]);
    online_result_append(text->text_start(), ".  KEK: ");
    for (dword l = 0; l < 16; l++)
        online_result_append(text->text_start(), "%02X", record->key.ab[l]);
    online_result_append(text->text_start(), ".  EntitiyID: ");
    for (dword m = 0; m < 8; m++)
        online_result_append(text->text_start(), "%02X", ((const byte *)&record->entity)[m]);
    online_result_append(text->text_start(), ".");
}

// Writes a formatted text of at most 4095 characters to a buffer of 4096.
// @retail 0xb3c80
char *online_result_format(char *text, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    _vsnprintf(text, 4095, format, arguments);
    text[4095] = 0;
    return text;
}

// Appends a formatted text to a buffer of 4096 characters, cut to what still fits.
// @retail 0xb3cb0
char *online_result_append(char *text, const char *format, ...)
{
    dword length = online_result_text_length(text);
    dword remaining = 4096 - length;
    char *end = text + length;
    va_list arguments;
    va_start(arguments, format);
    _vsnprintf(end, remaining - 1, format, arguments);
    end[remaining - 1] = 0;
    return text;
}

// Gets the length of a text, at most 4095.
// @retail 0xb3cf0
dword online_result_text_length(const char *text)
{
    dword length = 0;
    for (; length < 4095; length++)
        if (!*text++)
            break;
    return length;
}
