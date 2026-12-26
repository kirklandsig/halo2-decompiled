// @flags /O2 /Ob1 /Gr
/* The game probes other machines and the online service to measure connection quality.
   One handle in the transport's probe pool tracks all the targets of a lookup. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "network_qos.h"
#include <xtl.h>
#include <string.h>
#include "record_pool.h"

/* The probe count per target and the default bandwidth in bits per second of each kind of lookup. */
static const long g_qos_lookup_probe_counts[k_qos_lookup_kind_count] = { 8, 0 };
static const long g_qos_lookup_bits_per_second[k_qos_lookup_kind_count] = { 16384, 4096 };

/* The original reads the pool pointer again after record_pool_allocate assigns a handle. */
PRIVATE s_record_pool **qos_handle_array(void)
{
	return &g_transport_and_bandwidth_globals.qos_attempts;
}

/* The low 16 bits select a slot. The salt in the high 16 bits rejects handles to reused slots. */
static __forceinline s_qos_handle *qos_handle_get(long handle)
{
	s_record_pool *data = g_transport_and_bandwidth_globals.qos_attempts;
	long index = handle & 0xffff;

	if (index < data->high_water_index)
	{
		s_qos_handle *element = (s_qos_handle *)(data->data + data->size * index);

		if (element->salt && element->salt == (handle >> 16))
		{
			return element;
		}
	}

	return 0;
}

/* Returns NONE on failure. A bandwidth of NONE selects the default of the kind. Results follow the
   order of the targets. */
// @retail 0x7b4c0
long qos_lookup(long kind, long count, long bits_per_second, s_qos_target *targets)
{
	long handle = NONE;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
	{
		long probes = g_qos_lookup_probe_counts[kind];
		long bandwidth = bits_per_second;
		XNQOS *qos;
		const XNKEY *keys[k_qos_maximum_targets];
		const XNKID *kids[k_qos_maximum_targets];
		const XNADDR *addresses[k_qos_maximum_targets];

		if (bits_per_second == NONE)
		{
			bandwidth = g_qos_lookup_bits_per_second[kind];
		}

		if (count > k_qos_maximum_targets)
		{
			count = k_qos_maximum_targets;
		}

		for (long i = 0; i < count; i++)
		{
			kids[i] = &targets[i].session_id;
			keys[i] = &targets[i].key;
			addresses[i] = &targets[i].address;
		}

		if (XNetQosLookup(count, addresses, kids, keys, 0, 0, 0, probes, bandwidth, 0, 0, &qos) == 0)
		{
			handle = record_pool_allocate(g_transport_and_bandwidth_globals.qos_attempts);
			if (handle != NONE)
			{
				s_qos_handle *element = &((s_qos_handle *)g_transport_and_bandwidth_globals.qos_attempts->data)[handle & 0xffff];

				element->state = 1;
				element->qos = qos;
			}
			else
			{
				XNetQosRelease(qos);
			}
		}
	}

	return handle;
}

/* The service probe uses the same handle pool as machine lookups and returns NONE on failure. */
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
				s_qos_handle *element = &((s_qos_handle *)g_transport_and_bandwidth_globals.qos_attempts->data)[handle & 0xffff];

				element->state = 1;
				element->qos = qos;
			}
			else
			{
				XNetQosRelease(qos);
			}
		}
	}

	return handle;
}

/* The slot returns to the pool even if the transport fails to release the probe. */
// @retail 0x7b650
void qos_release(long handle)
{
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_handle *element = qos_handle_get(handle);

		if (element)
		{
			if (XNetQosRelease(element->qos) == 0)
			{
				element->qos = 0;
			}

			record_pool_release(g_transport_and_bandwidth_globals.qos_attempts, handle);
		}
	}
}

/* The lookup finishes when no targets are pending. A missing or stale handle also counts as complete. */
// @retail 0x7b6c0
inline bool qos_is_complete(long handle)
{
	bool result = true;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_handle *element = qos_handle_get(handle);

		if (element)
		{
			result = element->qos->cxnqosPending == 0;
		}
	}

	return result;
}

/* Returns an e_qos_target_status. A missing or stale handle counts as no contact. */
// @retail 0x7b720
long qos_target_status(long handle, long index)
{
	long result = _qos_target_no_contact;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_handle *element = qos_handle_get(handle);

		if (element)
		{
			XNQOSINFO *info = &element->qos->axnqosinfo[index];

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
				result = info->cProbesXmit > 0;
			}
		}
	}

	return result;
}

/* A reply can supply measurements before the lookup finishes. The result points into the
   probe's data, so callers such as online_search_update read the reply before calling qos_release. */
// @retail 0x7b7b0
bool qos_target_result(long handle, long index, s_qos_result *result)
{
	bool success = false;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_handle *element = qos_handle_get(handle);

		if (element)
		{
			XNQOSINFO *info = &element->qos->axnqosinfo[index];

			if ((info->bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) && (info->bFlags & (XNET_XNQOSINFO_COMPLETE | XNET_XNQOSINFO_PARTIAL_COMPLETE)))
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
