/* port: the machine's accounts and an attempt to sign in with one
   (docs/how_it_works.md, "Probes, broadcasts and accounts"). The accounts are the
   port's setting (PORT_ONLINE_ACCOUNTS, online_host.h). There is no service behind them: a
   sign-in with one of them runs for a second and ends as an attempt to reach a
   service that does not answer, and nobody is ever signed in. Without the
   setting there are none, and every answer here is the offline one
   (online_offline.cpp's, which leaves these five calls out where this file has
   them). */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* the online service record and trace (online_offline.cpp), so these calls
   show in both as the stand-ins' do */
extern "C" void __cdecl port_online_note_call(const void *function, const char *name, const void *frame);
#define PORT_NATIVE_CALLED(function) \
	port_online_note_call((const void *)&function, #function, __builtin_frame_address(0))

/* a sign-in task (XONLINETASK_HANDLE points at one) */
struct port_xonlinetask
{
	bool used;
	unsigned started;          /* port_net_milliseconds at XOnlineLogon */
	HRESULT result;            /* that it runs, and once ended, how */
};

/* how long an attempt runs, in milliseconds: long enough for the online task screen to show it */
const unsigned PORT_LOGON_ATTEMPT_MS = 1000;
const int port_logon_task_room = 4;
static port_xonlinetask port_logon_tasks[port_logon_task_room];

/* the sign-in task that a handle names, or NULL for any other */
static port_xonlinetask *port_logon_task(XONLINETASK_HANDLE task)
{
	for (int i = 0; i < port_logon_task_room; i++)
		if (task == &port_logon_tasks[i] && port_logon_tasks[i].used)
			return &port_logon_tasks[i];
	return NULL;
}

/* an account's id: a hash of its gamertag (FNV-1a), so that an account keeps
   its id from run to run; never 0 */
static ULONGLONG port_account_id(const char *name)
{
	const ULONGLONG fnv_offset_basis = 0xcbf29ce484222325ull;
	const ULONGLONG fnv_prime = 0x100000001b3ull;
	ULONGLONG hash = fnv_offset_basis;
	for (; *name; name++)
		hash = (hash ^ (unsigned char)*name) * fnv_prime;
	return hash ? hash : 1;
}

/* the index-th account's user record; false when there are not that many. The
   id must not be 0: the slot profile signs in to the service only with one that
   is not (xuid_valid, player_slot_sign_in.cpp). No options: no pass code is
   asked for (online_user_requires_passcode 0x6c830) */
static bool port_account_user(int index, XONLINE_USER *user)
{
	char name[PORT_ONLINE_GAMERTAG_ROOM];
	memset(name, 0, sizeof(name));
	if (!port_online_account(index, name))
		return false;
	memset(user, 0, sizeof(*user));
	user->xuid.qwUserID = port_account_id(name);
	user->xuid.dwUserFlags = 0;
	memcpy(user->szGamertag, name, sizeof(user->szGamertag));
	user->dwUserOptions = 0;
	user->hr = S_OK;
	return true;
}

/* whether the user is one of this machine's accounts */
static bool port_is_account(const XONLINE_USER *user)
{
	XONLINE_USER account;
	if (!user->xuid.qwUserID)
		return false;
	for (int i = 0; port_account_user(i, &account); i++)
		if (account.xuid.qwUserID == user->xuid.qwUserID &&
			strncmp(account.szGamertag, user->szGamertag, XONLINE_GAMERTAG_SIZE) == 0)
			return true;
	return false;
}

/* The accounts, into an array of 16 users: S_OK and how many, 0 without any
   (online_get_users 0x6c800, from c_gamertag_select_list::initialize 0x24af1a and
   online_find_automatic_signin_user 0x24ab0c). */
HRESULT __stdcall XOnlineGetUsers(XONLINE_USER *users, DWORD *count)
{
	PORT_NATIVE_CALLED(XOnlineGetUsers);
	DWORD found = 0;
	XONLINE_USER user;
	while (found < PORT_ONLINE_ACCOUNTS_MAX && port_account_user((int)found, &user))
	{
		if (users)
			memcpy(&users[found], &user, sizeof(user));   /* a constant size: no library call */
		found++;
	}
	if (count)
		*count = found;
	return S_OK;
}

/* Starts an attempt to sign in. Returns S_OK and a task when one of the four
   users is an account of this machine's and a task slot and output pointer are
   available. Otherwise returns the offline answer, a failure and no task.
   online_logon_add_user 0x6c8b0 calls this, from the slot profile's
   sign_in_live 0x24b824, with the signing-in user at its controller's place. It
   keeps the task as g_online_logon_task_index, and the online task screen
   (online_task_screen_open 0x1487c3) waits for it. After a failure sign_in_live
   runs sign_in_failed 0x24ba33 at once. */
HRESULT __stdcall XOnlineLogon(const XONLINE_USER *users, const DWORD *services, DWORD service_count, HANDLE event, PXONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineLogon);
	(void)services; (void)service_count; (void)event;
	if (task)
		*task = NULL;
	bool known = false;
	for (int i = 0; users && !known && i < XONLINE_MAX_LOGON_USERS; i++)
		known = port_is_account(&users[i]);
	if (!known || !task)
		return E_FAIL;
	for (int i = 0; i < port_logon_task_room; i++)
	{
		port_xonlinetask *entry = &port_logon_tasks[i];
		if (!entry->used)
		{
			entry->used = true;
			entry->started = port_net_milliseconds();
			entry->result = XONLINETASK_S_RUNNING;
			*task = entry;
			return S_OK;
		}
	}
	return E_FAIL;
}

/* ---- the task, each frame ----
   XOnlineTaskContinue ends a sign-in attempt once its time is over, and returns
   how the attempt stands. XOnlineLogonTaskGetResults returns the same and
   changes nothing.
   online_logon_task_update 0x6c2a0 (from online_tasks_update 0x6b4a0) makes the
   next two calls, by online_task_continue 0x6c670 and
   online_task_get_logon_status 0x6cd50. The update ignores the return value of
   XOnlineTaskContinue and takes the status from XOnlineLogonTaskGetResults.
   While the attempt runs both give XONLINETASK_S_RUNNING (status 0), and
   the screen keeps waiting. The first
   XOnlineTaskContinue after PORT_LOGON_ATTEMPT_MS ends it, and from then on both
   give XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE. The game then marks the task as
   failed (online_task_logon_failed), the screen's wait ends without a look for
   the service (online_logon_update_qos_probe 0x2bb04e), and
   player_slot_on_logon_update 0x24b869 runs sign_in_failed: the profile stays
   off the service.
   "Connected" is never given, so everything that requires online_logon_connected() to succeed
   stays as it is offline. No other task ever starts; any other handle gets the
   offline failure. */

HRESULT __stdcall XOnlineTaskContinue(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineTaskContinue);
	port_xonlinetask *entry = port_logon_task(task);
	if (!entry)
		return E_FAIL;
	if (entry->result == XONLINETASK_S_RUNNING && port_net_milliseconds() - entry->started >= PORT_LOGON_ATTEMPT_MS)
		entry->result = XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE;
	return entry->result;
}

HRESULT __stdcall XOnlineLogonTaskGetResults(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineLogonTaskGetResults);
	port_xonlinetask *entry = port_logon_task(task);
	return entry ? entry->result : E_FAIL;
}

/* the game frees the task's slot (online_task_close 0x6b640); any other handle gets S_OK too */
HRESULT __stdcall XOnlineTaskClose(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineTaskClose);
	port_xonlinetask *entry = port_logon_task(task);
	if (entry)
		memset(entry, 0, sizeof(*entry));
	return S_OK;
}

#endif
