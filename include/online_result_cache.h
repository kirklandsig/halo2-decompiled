#ifndef ONLINE_RESULT_CACHE_H
#define ONLINE_RESULT_CACHE_H
/* The servers that game results can be uploaded to: the list that the online service returns, and the one
   server of it whose key and address are registered for a connection. */
#include <xtl.h>
#include "layout_checks.h"

/* Each query result stores one server with two-byte alignment. */
#pragma pack(push, 2)
struct s_online_cached_result
{
    unsigned __int64 entity;
    word unknown08;
    XNADDR address;
    word unknown2e;
    XNKID key_id;
    word unknown38;
    XNKEY key;
};
#pragma pack(pop)
CHECK_SIZE(s_online_cached_result, 0x4a);

enum { k_maximum_upload_servers = 8 };

/* the servers, and the address of the registered one (registered_index is NONE for none) */
struct s_online_result_list
{
    s_online_cached_result results[k_maximum_upload_servers];
    dword count;
    long registered_index;
    IN_ADDR registered_address;
    long key_count;     /* the number of registered keys */
};
CHECK_SIZE(s_online_result_list, 0x260);

/* network_create_subsystems clears the whole cache as one block. */
struct s_online_result_cache
{
    bool valid;         /* The query returned at least one server. */
    long server_list_task;    /* the online task that queries the server list, or NONE */
    s_online_result_list list;
};
CHECK_SIZE(s_online_result_cache, 0x268);

extern s_online_result_cache g_online_result_cache;

bool __fastcall online_result_service_connected(void);

/* Starts asking for the upload servers and forgets the list and the registered server. */
void __fastcall online_result_cache_start(void);

/* Reads the server list once the query has finished. */
void __fastcall online_result_cache_update(void);

/* Gets the address to reach a server of the list at. Only one server is registered at a time, so another
   index replaces the last one. */
bool __fastcall online_result_get_address(long index, IN_ADDR *address);

/* Takes back the registration of the current server, if there is one. */
void __fastcall online_result_registration_clear(void);

#endif
