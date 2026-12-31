/* port: offline stand-ins for the console's network and voice calls
   (port/platform/xtl_net.h and xhv.h). The link is down, so the game
   never starts its transport. No socket opens and no headset is present.
   See online_service_offline.cpp for the online service.

   Start with XNetGetEthernetLinkStatus to see why the transport stays
   off. XNetRandom shows what still runs offline.

   Each library function here is one the game's compiled objects need and
   the image lacks, with the calling convention the game calls it with
   (__stdcall on x86: the callers push the arguments and never take them back), so
   each has the same decorated name as the game's reference. Built as a
   game file is built (port/probe.py's command uses clang with Microsoft's
   layout and defaults to __fastcall on x86). ARM has one calling convention.
   online_offline_test.cpp checks the answers in both builds.

   With PORT_ONLINE_NATIVE defined, the files listed in online_native.h
   supply the network and voice calls. Both builds use the byte-order
   calls, port_fd_isset and XNetTsAddrToInAddr here. XNetRandom asks the
   host for its bytes first in a native build. */

#include "xhv.h"
#include "online_offline.h"
#include <time.h>
#ifdef PORT_ONLINE_NATIVE
#include "online_host.h"   /* port_net_random */
#endif

/* ---- private helpers -------------------------------------------------- */

namespace
{

#ifndef PORT_ONLINE_NATIVE
/* the BSD-style calls' failure result (the game compares with -1) */
const int port_socket_error = -1;
#endif

/* a generator of its own, so the game's rand() sequence is left alone:
   xorshift64*, seeded once from the clock and an address */
unsigned long long port_random_state __attribute__((aligned(8)));

BYTE port_random_byte(unsigned long long &state)
{
	if (state == 0)
	{
		unsigned long long seed = (unsigned long long)(unsigned long)time(NULL);
		seed = seed * 0x9e3779b97f4a7c15ULL ^ (unsigned long long)(unsigned long)&port_random_state;
		state = seed ? seed : 0x2545f4914f6cdd1dULL;
	}
	unsigned long long x = state;
	x ^= x >> 12;
	x ^= x << 25;
	x ^= x >> 27;
	state = x;
	return (BYTE)((x * 0x2545f4914f6cdd1dULL) >> 56);
}

}

/* ---- sockets: never opened offline (the transport never starts) -------- */

#ifndef PORT_ONLINE_NATIVE

int __stdcall WSAStartup(WORD version, WSADATA *data)
{
	(void)version;
	port_clear(data, sizeof(*data));
	return 1;                          /* nonzero: not started */
}

int __stdcall WSACleanup(void) { return 0; }

/* the game only compares the reason with WSAEWOULDBLOCK (try again later)
   and WSAEHOSTUNREACH; offline every socket call fails for good */
int __stdcall WSAGetLastError(void) { return WSAEHOSTUNREACH; }

int __stdcall ioctlsocket(long s, long command, DWORD *argument)
{
	(void)s; (void)command; (void)argument;
	return port_socket_error;
}

int __stdcall closesocket(long s) { (void)s; return port_socket_error; }

long __stdcall socket(int family, int type, int protocol)
{
	(void)family; (void)type; (void)protocol;
	return -1;                         /* NONE: the game drops the endpoint */
}

int __stdcall bind(long s, const struct sockaddr *address, int length)
{
	(void)s; (void)address; (void)length;
	return port_socket_error;
}

int __stdcall connect(long s, const struct sockaddr *address, int length)
{
	(void)s; (void)address; (void)length;
	return port_socket_error;
}

int __stdcall send(long s, const char *buffer, int length, int flags)
{
	(void)s; (void)buffer; (void)length; (void)flags;
	return port_socket_error;
}

int __stdcall recv(long s, char *buffer, int length, int flags)
{
	(void)s; (void)buffer; (void)length; (void)flags;
	return port_socket_error;
}

int __stdcall sendto(long s, const char *buffer, int length, int flags, const struct sockaddr *to, int to_length)
{
	(void)s; (void)buffer; (void)length; (void)flags; (void)to; (void)to_length;
	return port_socket_error;
}

int __stdcall recvfrom(long s, char *buffer, int length, int flags, struct sockaddr *from, int *from_length)
{
	(void)s; (void)buffer; (void)length; (void)flags; (void)from; (void)from_length;
	return port_socket_error;
}

int __stdcall setsockopt(long s, int level, int name, const char *value, int length)
{
	(void)s; (void)level; (void)name; (void)value; (void)length;
	return port_socket_error;
}

int __stdcall getsockopt(long s, int level, int name, char *value, int *length)
{
	(void)s; (void)level; (void)name; (void)value; (void)length;
	return port_socket_error;
}

int __stdcall shutdown(long s, int how) { (void)s; (void)how; return port_socket_error; }
#endif

/* byte order: the console and the port's hosts are little-endian, the
   network big-endian; these are pure functions, done for real */
DWORD __stdcall htonl(DWORD value)
{
	return ((value & 0xffUL) << 24) | ((value & 0xff00UL) << 8) |
		((value >> 8) & 0xff00UL) | ((value >> 24) & 0xffUL);
}

WORD __stdcall htons(WORD value)
{
	return (WORD)(((value & 0xff) << 8) | ((value >> 8) & 0xff));
}

/* Returns 1 if the socket belongs to the console's set (xtl_net.h),
   or 0 if it does not. */
int __stdcall port_fd_isset(long s, fd_set *set)
{
	for (DWORD i = 0; i < set->port_count; i++)
		if (set->port_sockets[i] == s)
			return 1;
	return 0;
}

#ifndef PORT_ONLINE_NATIVE
int __stdcall select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout)
{
	(void)ignored; (void)read_set; (void)write_set; (void)error_set; (void)timeout;
	return port_socket_error;
}
#endif

/* ---- the secure network layer ----------------------------------------- */

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetStartup(const XNetStartupParams *parameters) { (void)parameters; return 1; }
int __stdcall XNetCleanup(void) { return 0; }

/* no link: transport_update never starts the transport */
DWORD __stdcall XNetGetEthernetLinkStatus(void) { return 0; }

DWORD __stdcall XNetGetTitleXnAddr(XNADDR *address)
{
	port_clear(address, sizeof(*address));
	return XNET_GET_XNADDR_NONE;       /* network_session_host refuses network games */
}
#endif

/* Fills the buffer with random bytes and returns 0. The offline build uses
   the local generator. The native build asks the host first and uses the
   generator if that fails.
   transport_get_random_bytes calls this even offline.
   transport_get_random_identifier asks again while all 8 bytes are zero.
   The game uses these bytes for game IDs, search IDs and join requests. The host
   supplies them when possible because two copies of the local generator
   give the same sequence if their states have the same address and both
   copies first ask in the same second. */
int __stdcall XNetRandom(BYTE *buffer, DWORD count)
{
#ifdef PORT_ONLINE_NATIVE
	if (port_net_random(buffer, count) == 0)
		return 0;
#endif
	/* Advance the generator once per byte and save the new state once
	   per request. If another caller saves its state first, generate
	   the whole buffer again starting from that state. */
	unsigned long long before = __atomic_load_n(&port_random_state, __ATOMIC_RELAXED), after;
	do
	{
		after = before;
		for (DWORD i = 0; i < count; i++)
			buffer[i] = port_random_byte(after);
	} while (!__atomic_compare_exchange_n(&port_random_state, &before, after, false,
		__ATOMIC_RELAXED, __ATOMIC_RELAXED));
	return 0;
}

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetCreateKey(XNKID *kid, XNKEY *key)
{
	port_clear(kid, sizeof(*kid));     /* the game tries to register the key even on failure */
	port_clear(key, sizeof(*key));
	return 1;
}

int __stdcall XNetRegisterKey(const XNKID *kid, const XNKEY *key) { (void)kid; (void)key; return 1; }
int __stdcall XNetUnregisterKey(const XNKID *kid) { (void)kid; return 1; }

int __stdcall XNetXnAddrToInAddr(const XNADDR *address, const XNKID *kid, IN_ADDR *result)
{
	(void)address; (void)kid;
	port_clear(result, sizeof(*result));
	return 1;
}

int __stdcall XNetInAddrToXnAddr(IN_ADDR address, XNADDR *result, XNKID *kid)
{
	(void)address;
	port_clear(result, sizeof(*result));
	port_clear(kid, sizeof(*kid));
	return 1;
}
#endif

/* Fails and clears the address: there is no server of the online service to
   reach. There is none natively either, so both builds use this function. */
int __stdcall XNetTsAddrToInAddr(const TSADDR *address, DWORD service, const XNKID *kid, IN_ADDR *result)
{
	(void)address; (void)service; (void)kid;
	port_clear(result, sizeof(*result));
	return 1;
}

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetConnect(IN_ADDR address) { (void)address; return 1; }

/* no connection to close */
int __stdcall XNetUnregisterInAddr(IN_ADDR address) { (void)address; return 1; }

/* anything but 2 is "not connected" to network_observer_answer_connect_request */
DWORD __stdcall XNetGetConnectStatus(IN_ADDR address) { (void)address; return 0; }
#endif

/* ---- quality-of-service probes ---------------------------------------- */

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetQosListen(const XNKID *kid, const BYTE *data, DWORD size, DWORD bits_per_second, DWORD flags)
{
	(void)kid; (void)data; (void)size; (void)bits_per_second; (void)flags;
	return 1;
}

int __stdcall XNetQosLookup(DWORD count, const XNADDR **addresses, const XNKID **kids, const XNKEY **keys,
	DWORD zero4, DWORD zero5, DWORD zero6, DWORD probes, DWORD bits_per_second, DWORD zero9,
	DWORD zero10, XNQOS **result)
{
	(void)count; (void)addresses; (void)kids; (void)keys; (void)zero4; (void)zero5; (void)zero6;
	(void)probes; (void)bits_per_second; (void)zero9; (void)zero10;
	if (result)
		*result = NULL;
	return 1;                          /* the handle stays NONE */
}

int __stdcall XNetQosRelease(XNQOS *qos) { (void)qos; return 0; }
#endif

/* the online service's probe: offline the transport never starts, so
   qos_service_lookup 0x7b5e0 does not call it; if it is called, it fails.
   The native one (online_probes.cpp) answers with a probe that reached no
   one, so the game does not start a new probe every frame */
#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetQosServiceLookup(DWORD zero0, DWORD zero1, XNQOS **result)
{
	(void)zero0; (void)zero1;
	if (result)
		*result = NULL;
	return 1;
}
#endif

/* ---- voice ------------------------------------------------------------- */

#ifndef PORT_ONLINE_NATIVE   /* voice_engine.cpp has the engine */

/* The engine the game drives: any non-NULL object (the game calls its
   methods directly and keeps only the pointer). No headset is ever
   reported, so the game sends and plays no voice. */
namespace
{
XHVEngine port_offline_engine;
}

HRESULT __stdcall XHVEngineCreate(XHV_RUNTIME_PARAMS *parameters, XHVEngine **engine)
{
	(void)parameters;
	*engine = &port_offline_engine;
	return S_OK;
}

HRESULT __stdcall XHVEngine::EnableProcessingMode(XHV_PROCESSING_MODE mode) { (void)mode; return S_OK; }
HRESULT __stdcall XHVEngine::SetCallbackInterface(ITitleXHV *callback) { (void)callback; return S_OK; }
HRESULT __stdcall XHVEngine::SetMaxPlaybackStreamsCount(DWORD count) { (void)count; return S_OK; }
HRESULT __stdcall XHVEngine::RegisterLocalTalker(DWORD port) { (void)port; return S_OK; }
HRESULT __stdcall XHVEngine::UnregisterLocalTalker(DWORD port) { (void)port; return S_OK; }
HRESULT __stdcall XHVEngine::SetProcessingMode(DWORD port, XHV_PROCESSING_MODE mode) { (void)port; (void)mode; return S_OK; }

HRESULT __stdcall XHVEngine::GetLocalTalkerStatus(DWORD port, XHV_LOCAL_TALKER_STATUS *status)
{
	(void)port;
	status->communicatorStatus = XHV_VOICE_COMMUNICATOR_STATUS_REMOVED;
	return S_OK;
}

HRESULT __stdcall XHVEngine::GetRemoteTalkers(DWORD *count, XUID *talkers)
{
	(void)talkers;
	*count = 0;
	return S_OK;
}

HRESULT __stdcall XHVEngine::RegisterRemoteTalker(XUID xuid) { (void)xuid; return S_OK; }
HRESULT __stdcall XHVEngine::UnregisterRemoteTalker(XUID xuid) { (void)xuid; return S_OK; }
BOOL __stdcall XHVEngine::IsTalking(XUID xuid) { (void)xuid; return FALSE; }
HRESULT __stdcall XHVEngine::SetVoiceMask(DWORD port, const XHV_VOICE_MASK *mask) { (void)port; (void)mask; return S_OK; }
HRESULT __stdcall XHVEngine::SetMixBinMapping(XUID xuid, DWORD port, const void *bins) { (void)xuid; (void)port; (void)bins; return S_OK; }
HRESULT __stdcall XHVEngine::SetPlaybackPriority(XUID xuid, DWORD port, XHV_PLAYBACK_PRIORITY priority) { (void)xuid; (void)port; (void)priority; return S_OK; }
HRESULT __stdcall XHVEngine::SubmitIncomingVoicePacket(XUID xuid, void *data, DWORD size) { (void)xuid; (void)data; (void)size; return S_OK; }

/* these two fail: success would set voice_mail_active, and this stand-in
   never makes the callbacks that clear it when voice mail ends */
HRESULT __stdcall XHVEngine::VoiceMailPlay(DWORD port, DWORD size, const BYTE *data, BOOL force) { (void)port; (void)size; (void)data; (void)force; return E_FAIL; }
HRESULT __stdcall XHVEngine::VoiceMailRecord(DWORD port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer) { (void)port; (void)maximum_time; (void)buffer_size; (void)buffer; return E_FAIL; }

HRESULT __stdcall XHVEngine::VoiceMailStop(DWORD port) { (void)port; return S_OK; }
HRESULT __stdcall XHVEngine::DoWork(void) { return S_OK; }
unsigned long __stdcall XHVEngine::Release(void) { return 0; }

#endif /* PORT_ONLINE_NATIVE */
