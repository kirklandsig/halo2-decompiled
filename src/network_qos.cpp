// @flags /O2 /Ob1 /Gr
/* The game probes other machines and the online service to measure quality of service (QoS).
   Start with qos_lookup for machines or qos_service_lookup for the online service.
   One handle in the transport's probe pool tracks all the targets of a lookup.
   Use qos_target_status and qos_target_result to check individual targets, even before
   qos_is_complete reports that the lookup has finished. Call qos_release when done. */

#include "base_definitions.h"
#include "transport_and_bandwidth.h"
#include "data_array.h"
#include "network_qos.h"
#include <string.h>

/* A new lookup gets this value in its state field. Nothing reads it. Target status comes from the probe results. */
enum { k_qos_initial_state = 1 };

/* Probe count per target and default bandwidth in bits per second, indexed by e_qos_lookup_kind.
   A zero count lets the console choose how many probes to send. */
static const long g_qos_lookup_probe_counts[k_qos_lookup_kind_count] = { 8, 0 };
static const long g_qos_lookup_bits_per_second[k_qos_lookup_kind_count] = { 16384, 4096 };

// Returns the address of the transport's lookup pool pointer. Nothing calls it.
PRIVATE s_record_pool **qos_handle_array(void)
{
	return &g_transport_and_bandwidth_globals.qos_attempts;
}

// Find the lookup for a handle or return null if the handle is stale. The caller has already rejected NONE.
// The salt in the high 16 bits identifies the current use of the slot. A different salt means
// the handle refers to an earlier use of that slot.
static __forceinline s_qos_lookup *qos_lookup_get(long handle)
{
	s_record_pool *pool = g_transport_and_bandwidth_globals.qos_attempts;
	long index = handle & k_record_pool_index_mask;

	if (index < pool->high_water_index)
	{
		s_qos_lookup *lookup = (s_qos_lookup *)(pool->data + pool->size * index);

		if (lookup->salt && lookup->salt == (handle >> k_record_pool_salt_shift))
		{
			return lookup;
		}
	}

	return 0;
}

/* Starts probing the target machines and returns a lookup handle or NONE on failure.
   A bandwidth of NONE selects the default for this kind of lookup. Results follow the order of the targets. */
// @retail 0x7b4c0
long qos_lookup(long kind, long target_count, long bits_per_second, s_qos_target *targets)
{
	long handle = NONE;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
	{
		long probes = g_qos_lookup_probe_counts[kind];
		long bandwidth = bits_per_second;
		XNQOS *qos;
		const XNKEY *keys[k_qos_maximum_targets];
		const XNKID *session_ids[k_qos_maximum_targets];
		const XNADDR *addresses[k_qos_maximum_targets];

		if (bits_per_second == NONE)
		{
			bandwidth = g_qos_lookup_bits_per_second[kind];
		}

		if (target_count > k_qos_maximum_targets)
		{
			target_count = k_qos_maximum_targets;
		}

		for (long i = 0; i < target_count; i++)
		{
			session_ids[i] = &targets[i].session_id;
			keys[i] = &targets[i].key;
			addresses[i] = &targets[i].address;
		}

		if (XNetQosLookup(target_count, addresses, session_ids, keys, 0, 0, 0,
			probes, bandwidth, 0, 0, &qos) == 0)
		{
			handle = record_pool_allocate(g_transport_and_bandwidth_globals.qos_attempts);
			if (handle != NONE)
			{
				// The original reads the pool pointer again after record_pool_allocate assigns a handle.
				s_qos_lookup *lookup =
					&((s_qos_lookup *)g_transport_and_bandwidth_globals.qos_attempts->data)[handle & k_record_pool_index_mask];

				lookup->state = k_qos_initial_state;
				lookup->qos = qos;
			}
			else
			{
				XNetQosRelease(qos);
			}
		}
	}

	return handle;
}

/* Starts probing the online service and returns a lookup handle or NONE on failure.
   The service probe uses the same handle pool as machine lookups. */
// @retail 0x7b5e0
long qos_service_lookup(void)
{
	long handle = NONE;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
	{
		XNQOS *qos;

		if (XNetQosServiceLookup(0, 0, &qos) == 0)
		{
			handle = record_pool_allocate(g_transport_and_bandwidth_globals.qos_attempts);
			if (handle != NONE)
			{
				// The original reads the pool pointer again after record_pool_allocate assigns a handle.
				s_qos_lookup *lookup =
					&((s_qos_lookup *)g_transport_and_bandwidth_globals.qos_attempts->data)[handle & k_record_pool_index_mask];

				lookup->state = k_qos_initial_state;
				lookup->qos = qos;
			}
			else
			{
				XNetQosRelease(qos);
			}
		}
	}

	return handle;
}

/* Ends a lookup and frees its handle. The slot returns to the pool even if the transport fails to
   release the probe. */
// @retail 0x7b650
void qos_release(long handle)
{
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_lookup *lookup = qos_lookup_get(handle);

		if (lookup)
		{
			if (XNetQosRelease(lookup->qos) == 0)
			{
				lookup->qos = 0;
			}

			record_pool_release(g_transport_and_bandwidth_globals.qos_attempts, handle);
		}
	}
}

/* Tells whether a lookup has finished, which it has when no targets are pending.
   A missing or stale handle also counts as complete. */
// @retail 0x7b6c0
inline bool qos_is_complete(long handle)
{
	bool result = true;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_lookup *lookup = qos_lookup_get(handle);

		if (lookup)
		{
			result = lookup->qos->cxnqosPending == 0;
		}
	}

	return result;
}

/* Returns an e_qos_target_status. A missing or stale handle counts as no contact. */
// @retail 0x7b720
long qos_target_status(long handle, long target_index)
{
	long result = _qos_target_no_contact;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_lookup *lookup = qos_lookup_get(handle);

		if (lookup)
		{
			XNQOSINFO *info = &lookup->qos->axnqosinfo[target_index];

			if (info->bFlags & XNET_XNQOSINFO_COMPLETE)
			{
				if (info->bFlags & XNET_XNQOSINFO_TARGET_DISABLED)
				{
					result = _qos_target_disabled;
				}
				else
				{
					result = (info->bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) ? _qos_target_answered : _qos_target_no_contact;
				}
			}
			else if (info->bFlags & XNET_XNQOSINFO_PARTIAL_COMPLETE)
			{
				result = _qos_target_partial;
			}
			else
			{
				// The comparison gives _qos_target_waiting or _qos_target_probing.
				result = info->cProbesXmit > 0;
			}
		}
	}

	return result;
}

/* Copies the measurements for one target and returns true if the target answered and its results are at least
   partial, which can happen before the lookup finishes. Otherwise it returns false and leaves result alone.
   Only the reply data belongs to the probe, so callers such as online_search_update read it before calling
   qos_release. */
// @retail 0x7b7b0
bool qos_target_result(long handle, long target_index, s_qos_result *result)
{
	bool success = false;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_lookup *lookup = qos_lookup_get(handle);

		if (lookup)
		{
			XNQOSINFO *info = &lookup->qos->axnqosinfo[target_index];

			if ((info->bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) &&
				(info->bFlags & (XNET_XNQOSINFO_COMPLETE | XNET_XNQOSINFO_PARTIAL_COMPLETE)))
			{
				memset(result, 0, sizeof(*result));

				result->probes_sent = info->cProbesXmit;
				result->probes_received = info->cProbesRecv;
				result->rtt_minimum = info->wRttMinInMsecs;
				result->rtt_median = info->wRttMedInMsecs;
				result->upstream_bits_per_second = info->dwUpBitsPerSec;
				result->downstream_bits_per_second = info->dwDnBitsPerSec;
				if (info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED)
				{
					result->data_size = info->cbData;
					result->data = info->pbData;
				}
				success = true;
			}
		}
	}

	return success;
}
