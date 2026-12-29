/* port: Tests quality-of-service probes in one process. Start with qos for
   the usual lookups, limits and cleanup. qos_port_taken tests what happens
   when another program holds the probe port.
   Only online_native_test.cpp includes this file. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_PROBES_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_PROBES_H

/* Returns the state of one target of a lookup, as the game's
   qos_target_status 0x7b720 works it out: 0 nothing sent, 1 probing,
   2 partial, 3 complete without contact (the game also gives 3 for an
   unknown lookup), 4 disabled, 5 complete and contacted. The game's names
   for them are in e_qos_target_status (include/network/network_qos.h). */
static long qos_status(const XNQOS *qos, long index)
{
	const XNQOSINFO *info = &qos->axnqosinfo[index];
	if (info->bFlags & XNET_XNQOSINFO_COMPLETE)
	{
		if (info->bFlags & XNET_XNQOSINFO_TARGET_DISABLED)
			return 4;
		return (info->bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) ? 5 : 3;
	}
	if (info->bFlags & XNET_XNQOSINFO_PARTIAL_COMPLETE)
		return 2;
	return info->cProbesXmit > 0;
}

/* Returns true if all targets finish before the wait ends, even if some
   never answer. Returns false for a null result or a timeout.
   Polls the link as transport_update does, with 10 ms between calls.
   The game checks for completion in qos_is_complete 0x7b6c0. */
static bool qos_wait(const XNQOS *qos, int milliseconds)
{
	for (int waited = 0; qos && waited <= milliseconds; waited += 10)
	{
		XNetGetEthernetLinkStatus();
		if (qos->cxnqosPending == 0)
			return true;
		port_test_sleep(10);
	}
	return false;
}

static const char test_description[] = "a session's description";

/* Both lookup targets use this machine's address and the same session key.
   They have different key identifiers. The listener answers only the first. */
static struct
{
	XNKID kid, stranger;
	XNKEY key;
	XNADDR own;
	const XNADDR *addresses[2];
	const XNKID *kids[2];
	const XNKEY *keys[2];
} qos_test;

static void qos_start(void)
{
	/* the QoS port is the game's 1002 plus the base, so not base 0 */
	unsigned base = 0;
	check(port_test_free_base(&base) == 0, "QoS: a base with game ports 1000 and 1002 free");
	/* The last start had port 1002 itself where a program may take it (as
	   root, or in the emulator for ARM programs), and a second start keeps that socket even
	   when the base changes. */
	XNetCleanup();
	set_base(base);
	check(XNetCreateKey(&qos_test.kid, &qos_test.key) == 0 && XNetRegisterKey(&qos_test.kid, &qos_test.key) == 0, "QoS: a session's key");
	memset(&qos_test.stranger, 0x5a, sizeof(qos_test.stranger));
	XNetGetTitleXnAddr(&qos_test.own);
	qos_test.addresses[0] = qos_test.addresses[1] = &qos_test.own;
	qos_test.kids[0] = &qos_test.kid;
	qos_test.kids[1] = &qos_test.stranger;
	qos_test.keys[0] = qos_test.keys[1] = &qos_test.key;
}

/* The game enables the listener with each update. Bits 2 and 3 select
   reply data and rate respectively (online_probes.cpp). */
static const DWORD qos_with_data = XNET_QOS_LISTEN_ENABLE | 4;
static const DWORD qos_with_rate = XNET_QOS_LISTEN_ENABLE | 8;

/* Set the listener's reply to the session description and return the status from XNetQosListen. */
static int qos_set_description(void)
{
	return XNetQosListen(&qos_test.kid, (const BYTE *)test_description, sizeof(test_description), 0, qos_with_data);
}

/* Starts a listener, sets its reply data and rate, and checks the size limit.
   The game sets up the listener in network_session_set_key 0x5fb00 and then
   updates its reply in session_listing_update_probe_reply 0x731d0. */
static void qos_listen(void)
{
	check(XNetQosListen(&qos_test.kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0, "listen under the key (1)");
	check(qos_set_description() == 0, "the data to answer with (5)");
	check(XNetQosListen(&qos_test.kid, NULL, 0, 20000, qos_with_rate) == 0, "the rate (9)");
	static BYTE big[0x3fd];
	check(XNetQosListen(&qos_test.kid, big, 0x3fc, 0, qos_with_data) == 0 &&
		XNetQosListen(&qos_test.kid, big, sizeof(big), 0, qos_with_data) != 0,
		"0x3fc bytes of data (cfgQosDataLimitDiv4 0xff), not 0x3fd");
	check(qos_set_description() == 0, "the data again");
	check(XNetQosListen(&qos_test.stranger, big, sizeof(big), 0, qos_with_data) != 0, "a new listener refuses too much data");
	check(XNetQosListen(&qos_test.stranger, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) != 0, "no listener to stop for a key not listened under");
}

/* Checks a lookup of two targets and returns the result for the caller to
   release. One target answers. The other has no listener for its key
   identifier and finishes when its time runs out. Like
   network_observer_channel_update_qos_lookup 0x77480, the test asks for 8 probes at
   16384 bits a second, the rate qos_lookup uses for NONE. */
static XNQOS *qos_two_targets(void)
{
	XNQOS *probe = NULL;
	const unsigned start = port_net_milliseconds();
	check(XNetQosLookup(2, qos_test.addresses, qos_test.kids, qos_test.keys, 0, 0, 0, 8, 16384, 0, 0, &probe) == 0 && probe &&
		probe->cxnqos == 2 && probe->axnqosinfo[0].cProbesXmit == 1, "a lookup of two targets: 0, a result, one probe out");
	check(qos_wait(probe, 4000), "it completes (qos_is_complete), the unanswered target too");
	const unsigned elapsed = port_net_milliseconds() - start;
	check(elapsed >= 1900 && elapsed < 3000, "after 2 seconds");
	if (probe && probe->cxnqosPending == 0)
	{
		const XNQOSINFO *info = &probe->axnqosinfo[0];
		check(qos_status(probe, 0) == 5 && qos_status(probe, 1) == 3, "contacted (5); the other complete, not contacted (3)");
		check(info->cProbesXmit == 8 && info->cProbesRecv == 8, "8 probes sent, 8 answered");
		check((info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED) && info->cbData == sizeof(test_description) &&
			info->pbData && memcmp(info->pbData, test_description, sizeof(test_description)) == 0,
			"the listener's data (qos_target_result)");
		check(info->wRttMinInMsecs <= info->wRttMedInMsecs && info->wRttMedInMsecs < 2000, "round trips: minimum, median");
		check(info->dwUpBitsPerSec == 16384 && info->dwDnBitsPerSec == 20000, "rates: the lookup's up, the listener's down");
		check(probe->axnqosinfo[1].cProbesRecv == 0 && !(probe->axnqosinfo[1].bFlags & XNET_XNQOSINFO_DATA_RECEIVED),
			"nothing from the other");
	}
	return probe;
}

/* Checks a lookup for data alone and returns the result for the caller to
   release. session_state_joining_update_lookup 0x6f4b0 asks for zero probes. */
static XNQOS *qos_data_only(void)
{
	XNQOS *data_only = NULL;
	check(XNetQosLookup(1, qos_test.addresses, qos_test.kids, qos_test.keys, 0, 0, 0, 0, 4096, 0, 0, &data_only) == 0 && qos_wait(data_only, 3000) &&
		qos_status(data_only, 0) == 5 && data_only->axnqosinfo[0].cbData == sizeof(test_description),
		"a lookup with no probes: the data");
	return data_only;
}

/* Checks that a probe of the absent online service finishes immediately
   without contacting its one target. Each call gives a separate result
   that the caller can release once.
   While a sign-in task has status 1, online_logon_update_qos_probe
   0x2bb04e starts the probe through qos_service_lookup 0x7b5e0.
   The game counts it as done and takes no measurement from it.
   online_logon_finish_qos_probe 0x2bb0e9 releases the result.
   The completion flag tells the caller to finish handling sign-in. */
static void qos_of_the_service(void)
{
	XNQOS *service = NULL, *service_again = NULL;
	check(XNetQosServiceLookup(0, 0, &service) == 0 && service && service->cxnqos == 1 && service->cxnqosPending == 0,
		"the service's probe: 0, a result with nothing pending (qos_is_complete)");
	check(service && qos_status(service, 0) == 3 && !(service->axnqosinfo[0].bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) &&
		service->axnqosinfo[0].cProbesXmit == 0 && service->axnqosinfo[0].cbData == 0,
		"its target complete, not contacted (3): no measurement (qos_target_result)");
	check(XNetQosServiceLookup(0, 0, &service_again) == 0 && service_again && service_again != service,
		"a second call: a result of its own");
	check(XNetQosRelease(service) == 0 && XNetQosRelease(service_again) == 0 && XNetQosRelease(service) != 0,
		"both released, each once");
}

/* Check that eight listeners can run at once, one per key. A ninth
   can start only after another listener stops. */
static void qos_most_listeners(void)
{
	XNKID listened[9];
	bool all = true;
	for (int i = 0; i < 9; i++)
	{
		memset(&listened[i], 0x60 + i, sizeof(listened[i]));
		if (i < 8)
			all = all && XNetQosListen(&listened[i], NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0;
	}
	check(all, "8 listeners");
	check(XNetQosListen(&listened[8], NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) != 0, "a 9th is refused");
	check(XNetQosListen(&listened[3], NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) == 0 &&
		XNetQosListen(&listened[8], NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0, "one stopped, and the 9th listens");
	all = true;
	for (int i = 0; i < 9; i++)
		all = (XNetQosListen(&listened[i], NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) == 0) == (i != 3) && all;
	check(all, "every listener stopped");
}

/* Request eight probes of this machine using the session key identifier.
   On success return 0 and leave the result for the caller to release. */
static int lookup_own_machine(XNQOS **result)
{
	return XNetQosLookup(1, qos_test.addresses, qos_test.kids, qos_test.keys, 0, 0, 0, 8, 16384, 0, 0, result);
}

/* Request one probe with a key identifier that has no listener.
   Return 0 if the lookup starts and 1 if it fails to start.
   On success, the caller must release the result with XNetQosRelease.
   On failure, the lookup clears the result pointer. */
static int lookup_without_listener(XNQOS **result)
{
	const XNKID *nobody[] = { &qos_test.stranger };
	return XNetQosLookup(1, qos_test.addresses, nobody, qos_test.keys, 0, 0, 0, 1, 16384, 0, 0, result);
}

/* Check that 32 lookups can run at once. Another can start only after
   one is released. This matches the game's pool of handles
   (qos_attempts_initialize 0x7b3e0). */
static void qos_most_lookups(void)
{
	static XNQOS *lookups[33];
	bool all = true;
	for (int i = 0; i < 32; i++)
		all = lookup_without_listener(&lookups[i]) == 0 && lookups[i] && all;
	check(all, "32 lookups at once");
	check(lookup_without_listener(&lookups[32]) != 0 && !lookups[32],
		"a 33rd is refused, with no result");
	check(XNetQosRelease(lookups[5]) == 0 && lookup_without_listener(&lookups[5]) == 0,
		"one released, and the next has room");
	all = true;
	for (int i = 0; i < 32; i++)
		all = XNetQosRelease(lookups[i]) == 0 && all;
	check(all, "every lookup released");
}

/* Check that a lookup accepts 64 targets and refuses 65. Also check
   that a request for 20 probes sends 16 to the last target. */
static void qos_most_targets(void)
{
	static const XNADDR *many_addresses[65];
	static const XNKID *many_kids[65];
	static const XNKEY *many_keys[65];
	for (int i = 0; i < 65; i++)
	{
		many_addresses[i] = &qos_test.own;
		many_kids[i] = &qos_test.stranger;
		many_keys[i] = &qos_test.key;
	}
	XNQOS *many = NULL;
	check(XNetQosLookup(65, many_addresses, many_kids, many_keys, 0, 0, 0, 1, 16384, 0, 0, &many) != 0 && !many,
		"65 targets in a lookup are refused");
	check(XNetQosLookup(64, many_addresses, many_kids, many_keys, 0, 0, 0, 20, 16384, 0, 0, &many) == 0 && many &&
		many->cxnqos == 64 && qos_wait(many, 4000) && many->axnqosinfo[63].cProbesXmit == 16,
		"64 are not; of 20 probes to each, 16 are sent");
	check(XNetQosRelease(many) == 0, "and the lookup is released");
}

static void qos(void)
{
	qos_start();
	qos_listen();
	XNQOS *probe = qos_two_targets(), *data_only = qos_data_only();

	/* network_session_release_key 0x5fb60 */
	check(XNetQosListen(&qos_test.kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) == 0, "listening stops (0x10)");
	check(XNetQosRelease(probe) == 0 && XNetQosRelease(data_only) == 0, "XNetQosRelease: 0 (qos_release forgets them)");
	check(XNetQosRelease(probe) != 0, "a result released twice: 1");
	qos_of_the_service();
	qos_most_listeners();
	qos_most_lookups();
	qos_most_targets();

	/* clean-up completes what is pending */
	XNQOS *pending = NULL;
	check(lookup_own_machine(&pending) == 0 && pending && pending->cxnqosPending == 1, "a lookup nobody answers now");
	check(XNetCleanup() == 0 && pending && pending->cxnqosPending == 0 && qos_status(pending, 0) == 3,
		"XNetCleanup completes it, not contacted");
	check(XNetQosRelease(pending) == 0, "and it is released after");
	set_base(0);
}

/* another socket in this process has the probe port when a session begins to listen
   (network_session_set_key 0x5fb00 does not read whether it could): the key
   is listened under all the same, and answered once the port is free */
static void qos_port_taken(void)
{
	qos_start();
	XNetCleanup();
	long other = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address probe_port = test_ipv4(0, 1002);
	check(other != -1 && bind(other, (const sockaddr *)&probe_port, test_ipv4_size) == 0, "another socket has the probe port");
	restart_xnet();
	check(XNetRegisterKey(&qos_test.kid, &qos_test.key) == 0 &&
		XNetQosListen(&qos_test.kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0 &&
		qos_set_description() == 0,
		"a session's key is listened under all the same");
	closesocket(other);
	XNetGetEthernetLinkStatus();           /* a frame, in which the port is asked for again */
	XNQOS *probe = NULL;
	check(lookup_own_machine(&probe) == 0 && qos_wait(probe, 4000) &&
		probe->axnqosinfo[0].cProbesRecv == 8 && probe->axnqosinfo[0].cbData == sizeof(test_description),
		"and answers all 8 probes, with its data, once the port is free");
	XNetQosRelease(probe);
	XNetCleanup();
	set_base(0);
}

#endif
