// @flags /O2 /arch:SSE /Gr
/* Two parts of the sound driver. The first feeds the device's streams with the chunks of a sound. One codec passes on
   ADPCM, the device's own packed samples, straight from the sound cache. The other decodes compressed WMA into
   packets first. Start at sound_stream_update for packet submission.
   The second part, c_sound_effects, chooses the mix bins and levels for each sound. A mix bin collects the sound for
   one speaker or effect (sound_mixbins.h), and a send is the share of a sound that goes to one bin. Start at
   add_effect_sends and add_source_mixbins. */

#include "base_definitions.h"
#include "bit_vector.h"
#include "layout_checks.h"
#include <xtl.h>
#include <string.h>
#include "physical_memory_stages.h"
#include "sound_driver.h"
#include "sound_cache.h"
#include "sound_stream_codecs.h"
#include "sound_mixbins.h"
#include "sound_driver_channel_properties.h"
#include "sound_effect_sends.h"
#include "value_limits.h"

// Reference levels in decibels.
extern s_decibels const g_sound_effect_send_unity_gain = 0.0f;
extern s_decibels const g_sound_mixbin_muted_level = k_sound_silence_db;

enum
{
	k_wma_packet_shift = 16,
	k_wma_decoder_yield_rate = 1, // Both decoder creation paths pass this value.
	k_adpcm_bytes_per_channel_block = 36,
	k_smallest_adpcm_packet_size = 2 * k_adpcm_bytes_per_channel_block,
	k_sound_stream_creation_flag = 0x20000000, // Set for every stream. Its effect on the device is unknown.
	k_envelope_full_sustain = 0xff,
	k_speaker_pair_entries = 2,
	k_center_fold_down_entries = 4,
	k_silent_volume = -6400	/* hundredths of a decibel */
};

CHECK_LAYOUT((1 << k_wma_packet_shift) == k_wma_packet_size);

#define k_stream_reset_release_seconds 0.25f

#define k_sound_envelope_steps_per_second 93.75f
#define k_half_gain_decibels 6.0206f
#define TEST_FLAG(flags, bit) (((flags) >> (bit)) & 1)

// One stream at a time uses the WMA decoder. It fills whichever of two buffers is free.
class c_wma_codec : public c_sound_stream_codec
{
public:
	virtual void attach(s_sound_stream *stream);
	virtual void start(s_sound_stream *stream);
	virtual bool get_packet(s_sound_stream *stream, XMEDIAPACKET *packet);
	virtual void packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet);
	virtual void stop();
	virtual bool can_submit(s_sound_stream *stream, bool submitted);

	void release_decoder();
	dword read(dword offset, dword byte_count, void **chunk_bytes);

	s_sound_stream *m_stream;
	XWmaFileMediaObject *m_decoder;
	dword m_decoded_bytes;
	dword m_output_capacity;
	byte *m_buffer;
	dword m_packet_status[k_wma_packet_count];
};

// ADPCM packets point into the sound cache until the device returns the chunk.
class c_adpcm_codec : public c_sound_stream_codec
{
public:
	virtual void mark_cache_usage(s_sound_stream *stream, s_sound_cache_usage *usage);
	virtual bool get_packet(s_sound_stream *stream, XMEDIAPACKET *packet);
	virtual void packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet);
	virtual void packet_failed(s_sound_stream *stream, XMEDIAPACKET *packet);
	virtual void chunk_finished(s_sound_stream *stream, s_sound_chunk *chunk, long completion_status);
	virtual bool can_submit(s_sound_stream *stream, bool submitted);
};

c_wma_codec g_sound_stream_wma_codec;
c_adpcm_codec g_sound_stream_adpcm_codec;

PRIVATE DWORD CALLBACK wma_codec_read_callback(LPVOID context, DWORD offset, DWORD byte_count, LPVOID *chunk_bytes);

// If a decoder exists, releases it and unlocks all queued chunks.
// @retail 0x2ae170
void c_wma_codec::release_decoder()
{
	if (m_decoder)
	{
		m_decoder->Release();
		m_decoder = NULL;
		m_stream->started_count = m_stream->chunk_count;
		while (m_stream->chunk_count > 0)
		{
			sound_stream_release_chunk(m_stream, m_stream->chunks[0]);
		}
	}
}

// Allocates the two packets of the WMA codec and marks both as free.
// The caller must pass a view of a complete c_wma_codec. The packet status words follow
// the last field of s_sound_wma_codec_view.
// @retail 0x2ae1d0
void sound_wma_allocate_packets(s_sound_wma_codec_view *codec_view)
{
	c_wma_codec *codec = (c_wma_codec *)codec_view;
	long buffer;

	buffer = (long)physical_memory_malloc_fixed(k_wma_packet_count * k_wma_packet_size, PAGE_READWRITE);
	codec->m_buffer = (byte *)buffer;
	long packet = 0;
	do
	{
		codec->m_packet_status[packet] = XMEDIAPACKET_STATUS_SUCCESS;
		++packet;
	}
	while (packet < k_wma_packet_count);
}

// Remembers the stream that the decoder works for.
// @retail 0x2ae230
void c_wma_codec::attach(s_sound_stream *stream)
{
	m_stream = stream;
}

// Starts a decoder for the first queued chunk. Call before any chunk starts
// and with no decoder left, since releasing one empties the queue.
// @retail 0x2ae240
void c_wma_codec::start(s_sound_stream *stream)
{
	WAVEFORMATEX format;

	release_decoder();
	stream->started_count++;
	WmaCreateInMemoryDecoderEx(wma_codec_read_callback, this, k_wma_decoder_yield_rate, &format, &m_decoder);
}

// Decodes into a free packet and returns true if any decoded bytes are ready to submit.
// Returns false if both packets are busy or no bytes are ready. A partial packet can play.
// A successful short read releases the decoder. An error leaves it in place.
// @retail 0x2ae290
bool c_wma_codec::get_packet(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	bool result = false;
	long packet_index = NONE;
	long index;

	// The device owns a buffer until it updates the corresponding status word.
	for (index = 0; index < k_wma_packet_count; index++)
	{
		if (m_packet_status[index] != XMEDIAPACKET_STATUS_PENDING)
		{
			packet_index = index;
			break;
		}
	}

	if (packet_index != NONE)
	{
		dword decoded_bytes = 0;
		byte *buffer = m_buffer + (packet_index << k_wma_packet_shift);

		// The main menu can fill the whole buffer. Gameplay requests smaller packets.
		while (decoded_bytes < m_output_capacity)
		{
			WAVEFORMATEX format;
			XMEDIAPACKET output;
			DWORD bytes_written;

			output.pvBuffer = buffer + decoded_bytes;
			output.dwMaxSize = m_output_capacity - decoded_bytes;
			output.pdwCompletedSize = &bytes_written;
			output.pdwStatus = NULL;
			output.hCompletionEvent = NULL;
			output.prtTimestamp = NULL;
			if (FAILED(m_decoder->Process(NULL, &output)))
			{
				break;
			}

			m_decoded_bytes += bytes_written;
			decoded_bytes += bytes_written;
			// A short read releases the decoder and all its cache locks.
			if (bytes_written < output.dwMaxSize)
			{
				release_decoder();
				m_decoded_bytes = 0;
			}

			// A short read clears both counts, so the loop exits even with a second chunk queued, as in the original.
			// After a full read the chunk still counts as started, so the loop exits too. Neither reaches the restart
			// below.
			if (stream->started_count >= stream->chunk_count || stream->started_count != 0)
			{
				break;
			}

			stream->started_count++;
			WmaCreateInMemoryDecoderEx(wma_codec_read_callback, this, k_wma_decoder_yield_rate, &format, &m_decoder);
		}

		// A partial packet can still play. Give the device its status word.
		result = decoded_bytes > 0;
		if (result)
		{
			packet->pvBuffer = buffer;
			packet->dwMaxSize = decoded_bytes;
			packet->pdwCompletedSize = NULL;
			packet->pdwStatus = &m_packet_status[packet_index];
			packet->hCompletionEvent = NULL;
			packet->prtTimestamp = NULL;
		}
	}

	return result;
}

// Clears the stream's byte offset, which only ADPCM uses.
// @retail 0x2ae3d0
void c_wma_codec::packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	stream->offset = 0;
}

// Ends the decoder because the stream stops.
// @retail 0x2ae3e0
void c_wma_codec::stop()
{
	release_decoder();
}

// Tells whether the codec may supply a packet now: while it has a decoder, and once per stream update.
// @retail 0x2ae3f0
bool c_wma_codec::can_submit(s_sound_stream *stream, bool submitted)
{
	return m_decoder && !submitted;
}

// Gives the decoder the address of the current chunk's data at an offset and returns how many bytes it may read.
// Drops the cache reference at once. The stream's lock still keeps the chunk.
// At 255, sound_cache_chunk_get_data stops raising the reference count. This function still lowers it.
// The byte count is limited to the bytes left. Past the end, *chunk_bytes is null but the unsigned subtraction wraps,
// so the count can still be nonzero.
// @retail 0x2ae410
dword c_wma_codec::read(dword offset, dword byte_count, void **chunk_bytes)
{
	s_sound_chunk *chunk = m_stream->chunks[m_stream->started_count - 1];
	byte *chunk_data = sound_cache_chunk_get_data(chunk);
	*chunk_bytes = offset <= SOUND_CHUNK_SIZE(chunk) ? chunk_data + offset : NULL;

	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);
	if (entry->reference_count)
	{
		entry->reference_count--;
	}

	dword remaining = SOUND_CHUNK_SIZE(chunk) - offset;
	dword count = remaining > byte_count ? byte_count : remaining;
	// Keep the repeated minimum in the return expression for the original compiler.
	return count > 0 ? (remaining > byte_count ? byte_count : remaining) : 0;
}

// Gives the decoder a pointer into the current chunk and returns the number of bytes it can read.
// context is the codec. Past the end, read can return a nonzero count with a null pointer.
// @retail 0x2ae490
PRIVATE DWORD CALLBACK wma_codec_read_callback(LPVOID context, DWORD offset, DWORD byte_count, LPVOID *chunk_bytes)
{
	return ((c_wma_codec *)context)->read(offset, byte_count, chunk_bytes);
}

// Adds a chunk to the stream's two slots and locks its existing cache entry without waiting for the read.
// A full queue rejects the chunk but still clears is_last_chunk. The codec starts if no chunk has started.
// @retail 0x2ae500
void sound_stream_add_chunk(s_sound_stream *stream, s_sound_chunk *chunk)
{
	stream->is_last_chunk = 0;
	switch (stream->state)
	{
	case _sound_stream_stopped:
	case _sound_stream_no_chunks:
		stream->state = _sound_stream_one_chunk;
		break;
	case _sound_stream_one_chunk:
		stream->state = _sound_stream_two_chunks;
		break;
	case _sound_stream_two_chunks:
		goto add_chunk;
	}

add_chunk:
	if (stream->chunk_count < k_maximum_stream_chunks)
	{
		sound_cache_chunk_acquire_page(NONE, chunk, _sound_cache_lock_flag);
		stream->chunks[stream->chunk_count] = chunk;
		stream->chunk_count++;
	}

	if (stream->started_count == 0)
	{
		stream->codec->start(stream);
	}
}

// Removes the first chunk, unlocks it in the sound cache and moves the next chunk up.
// Pass the first chunk only after the stream counts it as started.
// @retail 0x2ae590
void sound_stream_release_chunk(s_sound_stream *stream, s_sound_chunk *chunk)
{
	stream->started_count--;
	stream->chunk_count--;
	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);
	entry->lock_count--;
	memmove(&stream->chunks[0], &stream->chunks[1], stream->chunk_count * sizeof(s_sound_chunk *));
	memset(&stream->chunks[stream->chunk_count], 0, (k_maximum_stream_chunks - stream->chunk_count) * sizeof(s_sound_chunk *));

	switch (stream->chunk_count)
	{
	case 0:
		stream->state = _sound_stream_no_chunks;
		break;
	case 1:
		stream->state = _sound_stream_one_chunk;
		break;
	}
}

// Attaches the codec and returns true if the device creates the stream. WMA decodes to stereo.
// Requests zero headroom, the margin against clipping, even if creation fails.
// @retail 0x2ae660
bool sound_stream_create(s_sound_stream *stream, c_sound_stream_codec *codec, DSSTREAMDESC *description, short channel_type)
{
	stream->codec = codec;
	codec->attach(stream);
	description->dwFlags |= (long)k_sound_stream_creation_flag;
	IDirectSound *direct_sound = SOUND_DRIVER_GLOBALS->direct_sound;
	bool success = false;
	if (SUCCEEDED(IDirectSound_CreateSoundStream(direct_sound, description, &stream->stream, NULL)))
	{
		success = true;
	}
	IDirectSoundStream_SetHeadroom(stream->stream, 0);
	stream->channel_type = channel_type == _sound_channel_type_wma ? _sound_channel_type_stereo : channel_type;
	stream->chunk_count = 0;
	stream->started_count = 0;
	stream->controller_index = NONE;
	memset(stream->chunks, 0, sizeof(stream->chunks));

	return success;
}

/* Stops a stream that has run out of chunks. */
static inline void sound_stream_halt(s_sound_stream *stream)
{
	if (stream->state == _sound_stream_no_chunks)
	{
		DWORD status;
		// The device status is queried before flushing even though its value is discarded.
		stream->stream->GetStatus(&status);
		stream->stream->Flush();
		stream->codec->stop();
		stream->state = _sound_stream_stopped;
		sound_stream_release_chunks(stream);
		stream->flushing = 0;
	}
}

// Clears both chunk counts in every state. Halts playback only in the no-chunks state.
// The driver calls sound_driver_channel_halt first to stop playback and release the chunks.
// Clearing the counts alone releases no locks.
// @retail 0x2ae6f0
void sound_stream_stop(s_sound_stream *stream)
{
	sound_stream_halt(stream);
	if (stream->started_count != 0)
	{
		stream->started_count = 0;
	}
	if (stream->chunk_count != 0)
	{
		stream->chunk_count = 0;
	}
}

// Ends a stream with a quarter-second release. An empty stream stops immediately.
// @retail 0x2ae750
void sound_stream_reset(s_sound_stream *stream)
{
	sound_stream_set_envelope(stream, 0.0f, k_stream_reset_release_seconds);
	sound_stream_halt(stream);
	sound_stream_flush(stream);
}

// Sets how long a stream takes to rise when it starts and to fall when it is released, in seconds.
// @retail 0x2ae7a0
void sound_stream_set_envelope(s_sound_stream *stream, real attack, real release)
{
	DSENVELOPEDESC envelope = { 0 };

	envelope.dwEG = DSEG_AMPLITUDE;
	envelope.dwMode = DSEG_MODE_ATTACK;
	envelope.dwAttack = (DWORD)(attack * k_sound_envelope_steps_per_second);
	envelope.dwRelease = (DWORD)(release * k_sound_envelope_steps_per_second);
	envelope.dwSustain = k_envelope_full_sustain;
	IDirectSoundStream_SetEG(stream->stream, &envelope);
}

// Submits packets while the stream is ready and the codec allows it. WMA allows one packet per
// update. Only a successful submission causes the stream to mark a break after the last packet.
// @retail 0x2ae820
void sound_stream_update(s_sound_stream *stream)
{
	/* The references are written this way to match the original's code. */
	bool submitted = false;
	bool const *submitted_reference = &submitted;
	bool success;
	bool ready;
	bool const *ready_reference = &ready;

	do
	{
		DWORD status;
		XMEDIAPACKET packet;

		success = false;
		if (((1 << stream->state) & ((1 << _sound_stream_one_chunk) | (1 << _sound_stream_two_chunks))) &&
			SUCCEEDED(stream->stream->GetStatus(&status)))
		{
			ready = (status & DSSTREAMSTATUS_READY) != 0;
			if (*ready_reference &&
				stream->codec->can_submit(stream, *submitted_reference) &&
				stream->codec->get_packet(stream, &packet))
			{
				success = SUCCEEDED(stream->stream->Process(&packet, NULL));
				if (success)
					stream->codec->packet_submitted(stream, &packet);
				else
					stream->codec->packet_failed(stream, &packet);
				if (success)
					submitted = true;
			}
		}
	}
	while (success);

	if (submitted)
		stream->stream->Discontinuity();
}

// Unlocks all chunks of a stream in the sound cache. Leaves started_count and the stream state unchanged.
// @retail 0x2ae8e0
void sound_stream_release_chunks(s_sound_stream *stream)
{
	while (stream->chunk_count > 0)
	{
		s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(stream->chunks[stream->chunk_count - 1]->cache_index);
		entry->lock_count--;
		stream->chunk_count--;
	}
}

/* Sets a bit by its number, 32 to a dword. */
static inline void bit_vector_or_flag(dword *vector, long index)
{
	vector[index >> k_bit_vector_dword_shift] |= 1 << (index & k_bit_vector_dword_mask);
}

// Records in usage the cache entries of the chunks that this stream has given to the device. Marks the entry and
// increments its count for each submitted chunk still queued, even one waiting to play. Nothing in this source calls
// it.
// @retail 0x2ae940
void c_adpcm_codec::mark_cache_usage(s_sound_stream *stream, s_sound_cache_usage *usage)
{
	for (long index = 0; index < stream->chunk_count; index++)
	{
		if (index < stream->started_count)
		{
			s_sound_chunk *chunk = stream->chunks[index];
			usage->counts[chunk->cache_index & k_record_pool_index_mask]++;
			bit_vector_or_flag(usage->flags, chunk->cache_index & k_record_pool_index_mask);
		}
	}
}

// Makes a packet from the next cached ADPCM chunk and always returns true. Check availability first.
// Backs up the stream offset if needed to leave room for one stereo block or two mono blocks (72 bytes).
// A shorter chunk supplies all its bytes from offset zero.
// The offset need not be block-aligned. The completion callback gets the chunk through hCompletionEvent.
// @retail 0x2ae9d0
bool c_adpcm_codec::get_packet(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	s_sound_chunk *chunk = stream->chunks[stream->started_count];
	byte *chunk_bytes = sound_cache_chunk_get_data(chunk);

	long offset = MIN(stream->offset, MAX((long)SOUND_CHUNK_SIZE(chunk) - k_smallest_adpcm_packet_size, 0));

	packet->pdwCompletedSize = NULL;
	packet->pdwStatus = NULL;
	packet->prtTimestamp = NULL;
	packet->pvBuffer = chunk_bytes + offset;
	packet->hCompletionEvent = (HANDLE)chunk;
	packet->dwMaxSize = SOUND_CHUNK_SIZE(chunk) - offset;

	return true;
}

// Counts the chunk as started. The first accepted packet clears the restart offset in bytes.
// @retail 0x2aea50
void c_adpcm_codec::packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	stream->started_count++;
	stream->offset = 0;
}

// Lowers the chunk's reference count after the device refused the packet, for the reference that get_packet took.
// The count stops at 255, but it is lowered each time unless it is zero. Past the limit it can thus fall short.
// @retail 0x2aea80
void c_adpcm_codec::packet_failed(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(stream->chunks[stream->started_count]->cache_index);
	if (entry->reference_count)
	{
		entry->reference_count--;
	}
}

// Takes a completed chunk from the stream, even on failure, and lowers its reference count as packet_failed does.
// @retail 0x2aeac0
void c_adpcm_codec::chunk_finished(s_sound_stream *stream, s_sound_chunk *chunk, long completion_status)
{
	sound_stream_release_chunk(stream, chunk);

	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);
	if (entry->reference_count)
	{
		entry->reference_count--;
	}
}

// Tells whether the stream has a chunk that the device has not been given yet.
// @retail 0x2aeb00
bool c_adpcm_codec::can_submit(s_sound_stream *stream, bool submitted)
{
	return stream->chunk_count > stream->started_count;
}

/* The three effect sends: left, right and reverb. Each has a mix bin, and two buffers that play what comes
   into it, one plain and one spatial. */
struct s_sound_effect_buffers
{
	long left_mixbin;
	long right_mixbin;
	long reverb_mixbin;
	IDirectSoundBuffer *left_buffer;
	IDirectSoundBuffer *right_buffer;
	IDirectSoundBuffer *reverb_buffer;
	IDirectSoundBuffer *left_spatial_buffer;
	IDirectSoundBuffer *right_spatial_buffer;
	IDirectSoundBuffer *reverb_spatial_buffer;
};

// Reverb source settings and the shared filter for the left and right sends. cutoff is in hertz. gain is in decibels,
// and a positive gain lowers the level. The driver passes the end of its s_sound_effect_parameters, from direct on.
struct s_sound_i3dl2_parameters
{
	DSI3DL2BUFFER i3dl2;
	long cutoff;
	real gain;
};

// The part of a channel's properties (s_driver_channel_properties) that add_source_mixbins reads. A sound can name a
// mix bin and speakers of its own there.
struct s_sound_mixbin_source
{
	byte unknown00[0x12];
	short mixbin;
	byte unknown14[0x1c];
	dword flags;	/* e_channel_property_flag */
	word speaker_mode;	/* e_sound_speaker_mode */
};

/* Appends a mix bin and its volume to the list. The caller must leave room for one entry.
   This is sound_mixbins_add expanded in place to match the original's code. */
__forceinline void sound_stream_append_mixbin(s_mixbin_settings *settings, long mixbin, s_decibels decibels)
{
	settings->pairs[settings->mixbins.dwMixBinCount].dwMixBin = mixbin;
	settings->pairs[settings->mixbins.dwMixBinCount].lVolume = sound_decibels_to_volume(decibels);
	settings->mixbins.dwMixBinCount++;
}

// Sets up the left, right and reverb sends from the effect settings. The plain buffers feed the front
// speakers and optionally the rear speakers. Reverb uses its spatial buffer. The other buffers are muted.
// @retail 0x2aeb20
void c_sound_effects::initialize(s_sound_effect_settings *settings, s_sound_effect_buffers *buffers, bool rear)
{
	s_mixbin_settings mixbins;

	m_buffers = buffers;
	m_settings = *settings;
	s_decibels front_level = m_settings.direct_front_level;
	s_decibels rear_level = m_settings.direct_rear_level;

	// Feed the left speakers and silence the right pair.
	sound_mixbins_initialize(&mixbins);
	sound_stream_append_mixbin(&mixbins, _mixbin_front_left, front_level);
	if (rear)
		sound_stream_append_mixbin(&mixbins, _mixbin_rear_left, rear_level);
	else
		sound_stream_append_mixbin(&mixbins, _mixbin_rear_left, s_decibels(k_sound_silence_dword));
	sound_stream_append_mixbin(&mixbins, _mixbin_front_right, s_decibels(k_sound_silence_dword));
	sound_stream_append_mixbin(&mixbins, _mixbin_rear_right, s_decibels(k_sound_silence_dword));
	mixbins.set_on_buffer(NULL, m_buffers->left_buffer);
	IDirectSoundBuffer_SetVolume(m_buffers->left_buffer, 0);
	IDirectSoundBuffer_SetVolume(m_buffers->left_spatial_buffer, k_silent_volume);

	// Mirror the routing for the right speakers.
	sound_mixbins_initialize(&mixbins);
	sound_stream_append_mixbin(&mixbins, _mixbin_front_left, s_decibels(k_sound_silence_dword));
	sound_stream_append_mixbin(&mixbins, _mixbin_rear_left, s_decibels(k_sound_silence_dword));
	sound_stream_append_mixbin(&mixbins, _mixbin_front_right, front_level);
	if (rear)
		sound_stream_append_mixbin(&mixbins, _mixbin_rear_right, rear_level);
	else
		sound_stream_append_mixbin(&mixbins, _mixbin_rear_right, s_decibels(k_sound_silence_dword));
	mixbins.set_on_buffer(NULL, m_buffers->right_buffer);
	IDirectSoundBuffer_SetVolume(m_buffers->right_buffer, 0);
	IDirectSoundBuffer_SetVolume(m_buffers->right_spatial_buffer, k_silent_volume);

	// Send the spatial buffer to the reverb bin alone.
	sound_mixbins_initialize(&mixbins);
	sound_stream_append_mixbin(&mixbins, _mixbin_front_left, s_decibels(k_sound_silence_dword));
	sound_stream_append_mixbin(&mixbins, _mixbin_rear_left, s_decibels(k_sound_silence_dword));
	sound_stream_append_mixbin(&mixbins, _mixbin_front_right, s_decibels(k_sound_silence_dword));
	sound_stream_append_mixbin(&mixbins, _mixbin_rear_right, s_decibels(k_sound_silence_dword));
	sound_stream_append_mixbin(&mixbins, _mixbin_reverb, s_decibels(0ul));
	mixbins.set_on_buffer(NULL, m_buffers->reverb_spatial_buffer);
	IDirectSoundBuffer_SetVolume(m_buffers->reverb_spatial_buffer, 0);
	IDirectSoundBuffer_SetVolume(m_buffers->reverb_buffer, k_silent_volume);
}

/* Returns the mix's send level for a mono or stereo sound. Returns 0 dB if a stereo sound requests unity gain. */
inline s_decibels sound_effects_send_level(c_sound_effects *effects, s_sound_send_parameters *parameters, long channel_type)
{
	return channel_type == _sound_channel_type_stereo ?
		(TEST_FIELD_BIT(parameters->use_unity_send_gain) ? g_sound_effect_send_unity_gain : effects->m_settings.stereo_send_level) :
		effects->m_settings.mono_send_level;
}

// Adds the sends of a sound that does not use the split levels of the mix (use_split_sends), by one of three routes.
// With equal_front_levels, the two front speakers share one level, the center has its own, and reverb starts at
// level_offset. Otherwise use_direct_speaker_bins sends the sound straight to the speakers. Without either flag, it goes
// through the left, right and reverb buffers. The last two routes start reverb at level plus level_offset.
// On every route, stereo adds a further gain to the reverb.
// @retail 0x2aefe0
void c_sound_effects::add_effect_sends_direct(s_sound_send_parameters *parameters, bool rear, long channel_type, s_mixbin_settings *mixbins)
{
	// With equal front levels the center has its own gain.
	if ((bool)((parameters->flags >> _sound_send_equal_front_levels_bit) & 1))
	{
		bool alternate = (bool)((parameters->flags >> _sound_send_direct_speaker_bins_bit) & 1);
		long left = alternate ? _mixbin_direct_front_left : _mixbin_front_left;
		long right = alternate ? _mixbin_direct_front_right : _mixbin_front_right;
		s_decibels front_level = rear ? m_settings.surround_speakers_front_level : m_settings.stereo_speakers_front_level;
		s_decibels center_level = rear ? m_settings.surround_speakers_center_level : m_settings.stereo_speakers_center_level;
		sound_stream_append_mixbin(mixbins, left, front_level + parameters->level);
		sound_stream_append_mixbin(mixbins, right, front_level + parameters->level);
		add_send(_mixbin_center, channel_type, center_level + parameters->level, mixbins);
		add_send(_mixbin_reverb, channel_type, parameters->level_offset, mixbins);
	}
	else
	{
		s_decibels send_level = sound_effects_send_level(this, parameters, channel_type);
		if (!TEST_FIELD_BIT(parameters->use_direct_speaker_bins))
		{
			// Route through the three effect buffers, sharing the reverb level across channels.
			s_decibels level = parameters->level;
			s_decibels reverb_level = level;
			reverb_level += parameters->level_offset;
			long left_mixbin = m_buffers->left_mixbin;
			long right_mixbin = m_buffers->right_mixbin;
			long reverb_mixbin = m_buffers->reverb_mixbin;
			sound_stream_append_mixbin(mixbins, left_mixbin, parameters->left_send_gain + (send_level + level));
			sound_stream_append_mixbin(mixbins, right_mixbin, parameters->right_send_gain + (send_level + level));
			switch (channel_type)
			{
			case _sound_channel_type_mono:
				sound_mixbins_add(mixbins, reverb_mixbin, reverb_level);
				break;
			case _sound_channel_type_stereo:
				sound_mixbins_add(mixbins, reverb_mixbin, m_settings.stereo_pair_gain_adjustment + reverb_level);
				sound_mixbins_add(mixbins, reverb_mixbin, m_settings.stereo_pair_gain_adjustment + reverb_level);
				break;
			}
		}
		else
		{
			// Direct speaker routing keeps the two stereo gains separate even for reverb.
			s_decibels level = parameters->level;
			s_decibels reverb_level = parameters->level_offset + level;
			if (m_settings.direct_front_level > k_sound_silence_db)
			{
				// Keep references to the stored levels so the compiler does not copy them.
				s_decibels const &front_level = m_settings.direct_front_level;
				sound_mixbins_add(mixbins, _mixbin_direct_front_left, parameters->left_send_gain + (front_level + (send_level + level)));
				sound_mixbins_add(mixbins, _mixbin_direct_front_right, parameters->right_send_gain + (front_level + (send_level + level)));
			}
			if (rear && m_settings.direct_rear_level > k_sound_silence_db)
			{
				sound_mixbins_add(mixbins, _mixbin_direct_rear_left,
					parameters->left_send_gain + (m_settings.direct_rear_level + (send_level + level)));
				sound_mixbins_add(mixbins, _mixbin_direct_rear_right,
					parameters->right_send_gain + (m_settings.direct_rear_level + (send_level + level)));
			}
			switch (channel_type)
			{
			case _sound_channel_type_mono:
				sound_mixbins_add(mixbins, _mixbin_reverb, reverb_level);
				break;
			case _sound_channel_type_stereo:
				sound_mixbins_add(mixbins, _mixbin_reverb, parameters->left_send_gain + reverb_level);
				sound_mixbins_add(mixbins, _mixbin_reverb, parameters->right_send_gain + reverb_level);
				break;
			}
		}
	}
}

// Adds the sends of a sound that uses the split levels of the mix (use_split_sends): straight to the speakers, at
// separate front and rear levels, and to the reverb. Reverb starts at level_offset even without speaker sends. Stereo
// adds the left and right gains.
// @retail 0x2af450
void c_sound_effects::add_effect_sends_split(s_sound_send_parameters *parameters, bool rear, long channel_type, s_mixbin_settings *mixbins)
{
	s_decibels send_level = sound_effects_send_level(this, parameters, channel_type);
	s_decibels reverb_level = parameters->level_offset;
	bool alternate = TEST_FIELD_BIT(parameters->use_direct_speaker_bins);
	long left = alternate ? _mixbin_direct_front_left : _mixbin_front_left;
	long right = alternate ? _mixbin_direct_front_right : _mixbin_front_right;
	long rear_left = alternate ? _mixbin_direct_rear_left : _mixbin_rear_left;
	long rear_right = alternate ? _mixbin_direct_rear_right : _mixbin_rear_right;
	s_decibels level = parameters->level;

	if (m_settings.split_front_level > k_sound_silence_db)
	{
		sound_stream_append_mixbin(mixbins, left, parameters->left_send_gain + (m_settings.split_front_level + (send_level + level)));
		sound_stream_append_mixbin(mixbins, right, parameters->right_send_gain + (m_settings.split_front_level + (send_level + level)));
	}
	if (rear && m_settings.split_rear_level > k_sound_silence_db)
	{
		s_decibels const &rear_level = m_settings.split_rear_level;
		sound_stream_append_mixbin(mixbins, rear_left, parameters->left_send_gain + (rear_level + (send_level + level)));
		sound_stream_append_mixbin(mixbins, rear_right, parameters->right_send_gain + (rear_level + (send_level + level)));
	}
	switch (channel_type)
	{
	case _sound_channel_type_mono:
		sound_stream_append_mixbin(mixbins, _mixbin_reverb, reverb_level);
		break;
	case _sound_channel_type_stereo:
		sound_stream_append_mixbin(mixbins, _mixbin_reverb, parameters->left_send_gain + reverb_level);
		sound_stream_append_mixbin(mixbins, _mixbin_reverb, parameters->right_send_gain + reverb_level);
		break;
	}
}

// Adds the sends of a sound to a list of mix bins, if it has any.
// @retail 0x2af7b0
void c_sound_effects::add_effect_sends(s_sound_send_parameters *parameters, bool rear, long channel_type, s_mixbin_settings *mixbins)
{
	if (TEST_FIELD_BIT(parameters->effect_sends))
	{
		if (!TEST_FIELD_BIT(parameters->use_split_sends))
			add_effect_sends_direct(parameters, rear, channel_type, mixbins);
		else
			add_effect_sends_split(parameters, rear, channel_type, mixbins);
	}
}

// Sets the reverb buffer's I3DL2 source properties and the shared filter for both sends.
// The driver commits the source changes at frame end.
// @retail 0x2aef50
void c_sound_effects::set_i3dl2(s_sound_i3dl2_parameters *parameters, long unused_surround)
{
	DSFILTERDESC filter;

	IDirectSoundBuffer_SetI3DL2Source(m_buffers->reverb_spatial_buffer, &parameters->i3dl2, DS3D_DEFERRED);
	filter.dwMode = DSFILTER_MODE_DLS2;
	filter.dwQCoefficient = 0;
	filter.adwCoefficients[0] = sound_filter_frequency_coefficient((real)parameters->cutoff);
	filter.adwCoefficients[1] = sound_filter_gain_coefficient(parameters->gain);
	filter.adwCoefficients[2] = 0;
	filter.adwCoefficients[3] = 0;
	IDirectSoundBuffer_SetFilter(m_buffers->left_buffer, &filter);
	IDirectSoundBuffer_SetFilter(m_buffers->right_buffer, &filter);
}

// Adds a send to one mix bin. Mono uses the requested gain. Stereo uses two entries in the same bin,
// both with the mix settings' gain added to the requested gain.
// @retail 0x2af800
__forceinline void c_sound_effects::add_send(long mixbin, long channel_type, s_decibels gain, s_mixbin_settings *mixbins)
{
	switch (channel_type)
	{
	case _sound_channel_type_mono:
		sound_stream_append_mixbin(mixbins, mixbin, gain);
		break;
	case _sound_channel_type_stereo:
	{
		s_decibels const &settings_gain = m_settings.stereo_pair_gain_adjustment;
		sound_stream_append_mixbin(mixbins, mixbin, settings_gain + gain);
		sound_stream_append_mixbin(mixbins, mixbin, settings_gain + gain);
		break;
	}
	}
}

// Adds the speakers selected by the source and then its own mix bin, if any.
// Without surround, rear sounds use the front pair at full gain and center sounds at half gain.
// Only the speaker entries check the remaining space.
// @retail 0x2afb80
void c_sound_effects::add_source_mixbins(s_sound_mixbin_source *source, bool rear, long channel_type, s_mixbin_settings *mixbins)
{
	long remaining = k_maximum_mixbin_pairs - mixbins->mixbins.dwMixBinCount;
	s_decibels attenuation(0ul);
	bool alternate = ((source->flags >> _channel_direct_speaker_bins_bit) & 1) != 0;
	long left = alternate ? _mixbin_direct_front_left : _mixbin_front_left;
	long right = alternate ? _mixbin_direct_front_right : _mixbin_front_right;
	long rear_left = alternate ? _mixbin_direct_rear_left : _mixbin_rear_left;
	long rear_right = alternate ? _mixbin_direct_rear_right : _mixbin_rear_right;

	switch (source->speaker_mode)
	{
	case _sound_speakers_from_sends:
		remaining = 0;
		break;
	case _sound_speakers_front:
		if (remaining >= k_speaker_pair_entries)
		{
			sound_mixbins_add(mixbins, left, attenuation);
			sound_mixbins_add(mixbins, right, attenuation);
		}
		break;
	case _sound_speakers_rear:
		if (remaining >= k_speaker_pair_entries)
		{
			if (rear)
			{
				sound_mixbins_add(mixbins, rear_left, attenuation);
				sound_mixbins_add(mixbins, rear_right, attenuation);
			}
			else
			{
				sound_mixbins_add(mixbins, left, attenuation);
				sound_mixbins_add(mixbins, right, attenuation);
			}
		}
		break;
	case _sound_speakers_center:
		if (rear)
		{
			if (remaining >= k_speaker_pair_entries)
			{
				sound_mixbins_add(mixbins, _mixbin_center, attenuation);
				sound_mixbins_add(mixbins, _mixbin_low_frequency, attenuation);
			}
		}
		else if (remaining >= k_center_fold_down_entries)
		{
			// Give each front speaker one half-gain entry and one silent entry.
			s_decibels level = attenuation;
			level.value -= k_half_gain_decibels;
			sound_mixbins_add(mixbins, left, level);
			sound_mixbins_add(mixbins, left, g_sound_mixbin_muted_level);
			level = attenuation;
			level.value -= k_half_gain_decibels;
			sound_mixbins_add(mixbins, right, level);
			sound_mixbins_add(mixbins, right, g_sound_mixbin_muted_level);
		}
		break;
	}

	if (source->mixbin != NONE)
	{
		add_send(source->mixbin, channel_type, attenuation, mixbins);
	}
}

// Adds a sound at a given level for each of the four speakers, and to the reverb.
// @retail 0x2af920
void c_sound_effects::add_sends(s_sound_send_parameters *parameters, long unused_surround, long channel_type, s_mixbin_settings *mixbins)
{
	bool alternate = TEST_FLAG(parameters->flags, _sound_send_direct_speaker_bins_bit) != 0;
	s_decibels reverb_level = parameters->level_offset + parameters->level;

	sound_stream_append_mixbin(mixbins, alternate ? _mixbin_direct_front_left : _mixbin_front_left, parameters->speaker_gains[_sound_speaker_front_left]);
	sound_stream_append_mixbin(mixbins, alternate ? _mixbin_direct_front_right : _mixbin_front_right, parameters->speaker_gains[_sound_speaker_front_right]);
	sound_stream_append_mixbin(mixbins, alternate ? _mixbin_direct_rear_left : _mixbin_rear_left, parameters->speaker_gains[_sound_speaker_rear_left]);
	sound_stream_append_mixbin(mixbins, alternate ? _mixbin_direct_rear_right : _mixbin_rear_right, parameters->speaker_gains[_sound_speaker_rear_right]);
	c_sound_effects::add_send(_mixbin_reverb, channel_type, reverb_level, mixbins);
}
