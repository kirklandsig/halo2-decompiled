/* Xbox Live returns a list of servers for game results. The game shuffles the list and registers
   one server at a time for the upload. */

#ifndef ONLINE_RESULT_CACHE_H
#define ONLINE_RESULT_CACHE_H

#include "base_definitions.h"
#include <xtl.h>
#include "layout_checks.h"

enum { k_maximum_upload_servers = 8 };

/* One server that takes the results of games, as the online service describes it in its reply. The service places a
   word before each address, key ID and key. Nothing reads these three words, so what they hold is unknown. */
#pragma pack(push, 2)
struct s_online_upload_server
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
CHECK_SIZE(s_online_upload_server, 0x4a);

/* The upload tries these servers in shuffled order. Registering a server gives its key to the console's network
   library and converts its address to the IN_ADDR that the upload connects to. Only the registered server has a
   converted address. */
struct s_online_upload_server_list
{
	s_online_upload_server servers[k_maximum_upload_servers];
	dword count; /* Use only while the cache is valid. */
	long registered_index; /* NONE between registrations. */
	IN_ADDR registered_address;
	long key_count;     /* the number of registered keys */
};
CHECK_SIZE(s_online_upload_server_list, 0x260);

/* The list of upload servers and the task that asks the online service for it. The task is closed once the query
   has finished. It is closed earlier if the upload is given up, the connection to the service changes or the
   network shuts down. */
struct s_online_result_cache
{
	bool valid;         /* The query returned at least one server. */
	long server_list_task;    /* the online task that queries the server list, or NONE */
	s_online_upload_server_list list;
};
CHECK_SIZE(s_online_result_cache, 0x268);

extern s_online_result_cache g_online_result_cache;

/* Tells whether the logon is connected and found the optional service that the upload servers belong to. */
bool __fastcall online_result_service_connected(void);

/* Requests a new server list, drops the current registration and marks the old list invalid. */
void __fastcall online_result_cache_start(void);

/* Collects the upload server list when the query finishes. Closes the task and shuffles a successful,
   nonempty reply. */
void __fastcall online_result_cache_update(void);

/* Returns true if it writes the selected server's address to address. The list must be valid.
   server_index runs from zero through count - 1. Reuses the registered address or releases it before
   registering another server. Returns false without writing address if registration or conversion fails. */
bool __fastcall online_result_get_address(long server_index, IN_ADDR *address);

/* Takes back the registration of the current server, if there is one. */
void __fastcall online_result_registration_clear(void);

#endif
