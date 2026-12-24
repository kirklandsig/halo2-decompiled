// @flags /O2 /arch:SSE /Gr
/* Streamed sounds: the WMA and PCM codecs, and the functions that give a stream its chunks, feed it packets
   and stop it. Also the effects processor, which chooses the mix bins and levels that a sound is sent to. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "movie_player.h"
#include "voice_memory.h"
#include "sound_cache.h"
#include "sound_stream_codecs.h"
#include "sound_mixbins.h"

// the full level of an effect send and the level of a muted mix bin, in decibels
extern s_decibels const g_sound_effect_send_unity_gain = 0.0f;
extern s_decibels const g_sound_mixbin_muted_level = -64.0f;

/* the globals of the sound driver, viewed for the sound device */
struct s_sound_globals_view
{
	byte unknown0000[0x2ab0];
	IDirectSound *direct_sound;
};

#define WMA_PACKET_SIZE 0x10000
#define k_decibels_muted_bits 0xc2800000ul /* -64.0f */
#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define TEST_FLAG(flags, bit) (((flags) >> (bit)) & 1)

/* Decodes the chunks of a stream into two packets by turns. There is one decoder, so one stream uses it at a
   time. m_position counts the bytes decoded so far. */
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
	dword read(dword offset, dword byte_count, void **data);

	s_sound_stream *m_stream;
	XMediaObject *m_decoder;
	dword m_position;
	dword m_packet_size;
	byte *m_buffer;
	dword m_packet_status[2];
};

/* Hands the chunks of a stream to it as they lie in the sound cache, one packet each. */
class c_pcm_codec : public c_sound_stream_codec
{
public:
	virtual void mark_cache_usage(s_sound_stream *stream, s_sound_cache_usage *usage);
	virtual bool get_packet(s_sound_stream *stream, XMEDIAPACKET *packet);
	virtual void packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet);
	virtual void packet_failed(s_sound_stream *stream, XMEDIAPACKET *packet);
	virtual void chunk_finished(s_sound_stream *stream, s_sound_chunk *chunk, long unused);
	virtual bool can_submit(s_sound_stream *stream, bool submitted);
};

c_wma_codec g_sound_stream_wma_codec;
c_pcm_codec g_sound_stream_pcm_codec;

PRIVATE DWORD CALLBACK wma_codec_read_callback(LPVOID context, DWORD offset, DWORD byte_count, LPVOID *data);

// Ends the decoder, if there is one, and lets go of all chunks of its stream.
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

struct s_sound_wma_codec_view;

// Allocates the two packets of the WMA codec and marks both as free.
// @retail 0x2ae1d0
void sound_wma_allocate_packets(s_sound_wma_codec_view *codec_view)
{
	c_wma_codec *codec = (c_wma_codec *)codec_view;
	long buffer;

	buffer = (long)physical_memory_malloc_fixed(2 * WMA_PACKET_SIZE, PAGE_READWRITE);
	codec->m_buffer = (byte *)buffer;
	long packet = 0;
	do
	{
		codec->m_packet_status[packet] = 0;
		++packet;
	} while (packet < 2);
}

// @retail 0x2ae230
void c_wma_codec::attach(s_sound_stream *stream)
{
	m_stream = stream;
}

// Starts a decoder for the next chunk, after ending the one before.
// @retail 0x2ae240
void c_wma_codec::start(s_sound_stream *stream)
{
	WAVEFORMATEX format;

	release_decoder();
	stream->started_count++;
	WmaCreateInMemoryDecoder(wma_codec_read_callback, this, 1, &format, &m_decoder);
}

// Decodes into a packet that the stream does not hold, until it is full or the data ends. Returns false when
// the stream holds both packets or nothing was decoded.
// @retail 0x2ae290
bool c_wma_codec::get_packet(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	bool result = false;
	long packet_index = NONE;
	long index;

	for (index = 0; index < 2; index++)
	{
		if (m_packet_status[index] != XMEDIAPACKET_STATUS_PENDING)
		{
			packet_index = index;
			break;
		}
	}

	if (packet_index != NONE)
	{
		dword total = 0;
		byte *buffer = m_buffer + (packet_index << 16);

		while (total < m_packet_size)
		{
			WAVEFORMATEX format;
			XMEDIAPACKET output;
			DWORD completed;

			output.pvBuffer = buffer + total;
			output.dwMaxSize = m_packet_size - total;
			output.pdwCompletedSize = &completed;
			output.pdwStatus = NULL;
			output.hCompletionEvent = NULL;
			output.prtTimestamp = NULL;
			if (FAILED(m_decoder->Process(NULL, &output)))
			{
				break;
			}

			m_position += completed;
			total += completed;
			if (completed < output.dwMaxSize)
			{
				release_decoder();
				m_position = 0;
			}

			if (stream->started_count >= stream->chunk_count || stream->started_count != 0)
			{
				break;
			}

			stream->started_count++;
			WmaCreateInMemoryDecoder(wma_codec_read_callback, this, 1, &format, &m_decoder);
		}

		result = total > 0;
		if (result)
		{
			packet->pvBuffer = buffer;
			packet->dwMaxSize = total;
			packet->pdwCompletedSize = NULL;
			packet->pdwStatus = &m_packet_status[packet_index];
			packet->hCompletionEvent = NULL;
			packet->prtTimestamp = NULL;
		}
	}

	return result;
}

// @retail 0x2ae3d0
void c_wma_codec::packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	stream->offset = 0;
}

// @retail 0x2ae3e0
void c_wma_codec::stop()
{
	release_decoder();
}

// @retail 0x2ae3f0
bool c_wma_codec::can_submit(s_sound_stream *stream, bool submitted)
{
	return m_decoder && !submitted;
}

// Gives the decoder a part of the current chunk: sets data to its address in the sound cache and returns how
// many of the bytes asked for there are. data is null past the end of the chunk. Undoes the reference that
// sound_cache_chunk_get_data counts.
// @retail 0x2ae410
dword c_wma_codec::read(dword offset, dword byte_count, void **data)
{
	s_sound_chunk *chunk = m_stream->chunks[m_stream->started_count - 1];
	byte *chunk_data = sound_cache_chunk_get_data(chunk);
	*data = offset <= (chunk->size_flags & 0x3fffffff) ? chunk_data + offset : NULL;

	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);
	if (entry->reference_count)
	{
		entry->reference_count--;
	}

	dword remaining = (chunk->size_flags & 0x3fffffff) - offset;
	dword count = remaining > byte_count ? byte_count : remaining;
	return count > 0 ? (remaining > byte_count ? byte_count : remaining) : 0;
}

// @retail 0x2ae490
PRIVATE DWORD CALLBACK wma_codec_read_callback(LPVOID context, DWORD offset, DWORD byte_count, LPVOID *data)
{
	return ((c_wma_codec *)context)->read(offset, byte_count, data);
}

// Adds a chunk to a stream and locks it in the sound cache. A stream that already holds two chunks does not
// take it. The codec is started when it has not taken a chunk yet.
// @retail 0x2ae500
void sound_stream_add_chunk(s_sound_stream *stream, s_sound_chunk *chunk)
{
	stream->is_last_chunk = 0;
	switch (stream->state)
	{
	case 0:
	case 1:
		stream->state = 2;
		break;
	case 2:
		stream->state = 3;
		break;
	case 3:
		goto add_chunk;
	}

add_chunk:
	if (stream->chunk_count < k_maximum_stream_chunks)
	{
		sound_cache_chunk_acquire_page(NONE, chunk, 4);
		stream->chunks[stream->chunk_count] = chunk;
		stream->chunk_count++;
	}

	if (stream->started_count == 0)
	{
		stream->codec->start(stream);
	}
}

// Takes the first chunk from a stream, unlocks it in the sound cache and moves the other one up.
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
		stream->state = 1;
		break;
	case 1:
		stream->state = 2;
		break;
	}
}

// Creates the stream of a channel and attaches its codec. channel_count is the type of the channel: 0 for
// mono, 1 for stereo and 2 for WMA, which the stream keeps as 1.
// @retail 0x2ae660
bool sound_stream_create(s_sound_stream *stream, c_sound_stream_codec *codec, DSSTREAMDESC *description, short channel_count)
{
	stream->codec = codec;
	codec->attach(stream);
	description->dwFlags |= 0x20000000;
	IDirectSound *direct_sound = ((s_sound_globals_view *)g_sound_driver_globals)->direct_sound;
	bool success = false;
	if (SUCCEEDED(IDirectSound_CreateSoundStream(direct_sound, description, &stream->stream, NULL)))
	{
		success = true;
	}
	IDirectSoundStream_SetHeadroom(stream->stream, 0);
	stream->channel_count = channel_count == 2 ? 1 : channel_count;
	stream->chunk_count = 0;
	stream->started_count = 0;
	stream->controller_index = NONE;
	memset(stream->chunks, 0, sizeof(stream->chunks));

	return success;
}

/* Stops a stream that has run out of chunks. */
static inline void sound_stream_halt(s_sound_stream *stream)
{
	if (stream->state == 1)
	{
		DWORD status;
		stream->stream->GetStatus(&status);
		stream->stream->Flush();
		stream->codec->stop();
		stream->state = 0;
		sound_stream_release_chunks(stream);
		stream->flushing = 0;
	}
}

// Stops a stream that has run out of chunks, and forgets the chunks of any other without unlocking them.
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

// Ends a stream with a release of a quarter of a second.
// @retail 0x2ae750
void sound_stream_reset(s_sound_stream *stream)
{
	sound_stream_set_envelope(stream, 0.0f, 0.25f);
	sound_stream_halt(stream);
	sound_stream_flush(stream);
}

// Sets how long a stream takes to rise when it starts and to fall when it is released, in seconds. The
// envelope counts 93.75 steps a second.
// @retail 0x2ae7a0
void sound_stream_set_envelope(s_sound_stream *stream, real attack, real release)
{
	DSENVELOPEDESC envelope = { 0 };

	envelope.dwEG = DSEG_AMPLITUDE;
	envelope.dwMode = DSEG_MODE_ATTACK;
	envelope.dwAttack = (DWORD)(attack * 93.75f);
	envelope.dwRelease = (DWORD)(release * 93.75f);
	envelope.dwSustain = 0xff;
	IDirectSoundStream_SetEG(stream->stream, &envelope);
}

// Gives a stream packets until it is full or its codec has no more, and then marks the end of the data.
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
		if (((1 << stream->state) & ((1 << 2) | (1 << 3))) &&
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

// Unlocks all chunks of a stream in the sound cache.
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

static inline void bit_vector_or_flag(dword *vector, long index)
{
	vector[index >> 5] |= 1 << (index & 0x1f);
}

// Marks the cache entries of the chunks that the stream is playing from.
// @retail 0x2ae940
void c_pcm_codec::mark_cache_usage(s_sound_stream *stream, s_sound_cache_usage *usage)
{
	for (long index = 0; index < stream->chunk_count; index++)
	{
		if (index < stream->started_count)
		{
			s_sound_chunk *chunk = stream->chunks[index];
			usage->counts[chunk->cache_index & 0xffff]++;
			bit_vector_or_flag(usage->flags, chunk->cache_index & 0xffff);
		}
	}
}

// Makes a packet of the next chunk, from the stream's offset on, but always with at least 0x48 bytes if the
// chunk has them. The packet carries the chunk, which chunk_finished gets back when it has been played.
// @retail 0x2ae9d0
bool c_pcm_codec::get_packet(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	s_sound_chunk *chunk = stream->chunks[stream->started_count];
	byte *data = sound_cache_chunk_get_data(chunk);

	long offset = MIN(stream->offset, MAX((long)(chunk->size_flags & 0x3fffffff) - 0x48, 0));

	packet->pdwCompletedSize = NULL;
	packet->pdwStatus = NULL;
	packet->prtTimestamp = NULL;
	packet->pvBuffer = data + offset;
	packet->hCompletionEvent = (HANDLE)chunk;
	packet->dwMaxSize = (chunk->size_flags & 0x3fffffff) - offset;

	return true;
}

// @retail 0x2aea50
void c_pcm_codec::packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	stream->started_count++;
	stream->offset = 0;
}

// Undoes the reference that get_packet counted on the chunk.
// @retail 0x2aea80
void c_pcm_codec::packet_failed(s_sound_stream *stream, XMEDIAPACKET *packet)
{
	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(stream->chunks[stream->started_count]->cache_index);
	if (entry->reference_count)
	{
		entry->reference_count--;
	}
}

// Takes a chunk that has been played from the stream and undoes the reference that get_packet counted.
// @retail 0x2aeac0
void c_pcm_codec::chunk_finished(s_sound_stream *stream, s_sound_chunk *chunk, long unused)
{
	sound_stream_release_chunk(stream, chunk);

	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);
	if (entry->reference_count)
	{
		entry->reference_count--;
	}
}

// @retail 0x2aeb00
bool c_pcm_codec::can_submit(s_sound_stream *stream, bool submitted)
{
	return stream->chunk_count > stream->started_count;
}

/* ---- the effects processor, g_sound_driver_effects ---- */

/* The mix bins: 6, 7, 8 and 9 are the front left, front right, rear left and rear right speakers, and 0, 1, 4
   and 5 are the same speakers for sounds with use_alternate_mixbins. 2 is the center speaker and 10 the
   reverb. A mode of 0 is a mono sound. In mode 1, stereo, a level that both channels share is added twice. */

/* The three effect sends: left, right and reverb. Each has a mix bin, and two buffers that play what comes
   into it, one plain and one spatial. mixbin00 is that of the left send. */
struct s_sound_effect_buffers
{
	long mixbin00;
	long right_mixbin;
	long reverb_mixbin;
	IDirectSoundBuffer *left_buffer;
	IDirectSoundBuffer *right_buffer;
	IDirectSoundBuffer *reverb_buffer;
	IDirectSoundBuffer *left_spatial_buffer;
	IDirectSoundBuffer *right_spatial_buffer;
	IDirectSoundBuffer *reverb_spatial_buffer;
};

/* The levels of the sends, in decibels. level00 is the direct front level. */
struct s_sound_effect_settings
{
	s_decibels level00;
	s_decibels direct_rear_level;
	s_decibels split_front_level;
	s_decibels split_rear_level;
	s_decibels mono_send_level;
	s_decibels gain;
	real unknown18;
	s_decibels surround_front_level;
	s_decibels surround_center_level;
	s_decibels stereo_front_level;
	s_decibels stereo_center_level;
	s_decibels stereo_send_level;
	byte unknown30[0x10];
};

/* the reverb, and the filter of the left and right sends: its cutoff, and its gain in decibels */
struct s_sound_i3dl2_parameters
{
	DSI3DL2BUFFER i3dl2;
	long cutoff;
	real gain;
};

/* The levels at which a sound is sent, in decibels. Bit 2 of the flags, which has no name, sends it to the
   front speakers and the center at levels of their own. */
struct s_sound_send_parameters
{
	union
	{
		dword flags;
		struct
		{
			dword effect_sends : 1;
			dword : 2;
			dword use_alternate_mixbins : 1;
			dword use_split_sends : 1;
			dword : 1;
			dword use_unity_send_gain : 1;
			dword : 25;
		};
	};
	s_decibels level;
	s_decibels level_offset;
	s_decibels left_send_gain;
	s_decibels right_send_gain;
	byte unknown14[4];
	s_decibels left_gain;
	s_decibels right_gain;
	s_decibels rear_left_gain;
	s_decibels rear_right_gain;
};

/* the properties of a channel, viewed for the mix bins of the sound itself */
struct s_sound_mixbin_source
{
	byte unknown00[0x12];
	short mixbin;
	byte unknown14[0x1c];
	dword flags;
	word speaker_mode;
};

/* chooses the mix bins and levels of a sound from the settings of the sound mix */
class c_sound_effects
{
public:
	virtual void initialize(s_sound_effect_settings *settings, s_sound_effect_buffers *buffers, bool rear);
	virtual void v1() {}
	virtual void set_i3dl2(s_sound_i3dl2_parameters *parameters, long unused);
	virtual void add_effect_sends(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);
	virtual void add_send(long mixbin, long mode, s_decibels gain, s_mixbin_settings *mixbins);
	virtual void add_source_mixbins(s_sound_mixbin_source *source, bool rear, long mode, s_mixbin_settings *mixbins);
	virtual void add_sends(s_sound_send_parameters *parameters, long unused, long mode, s_mixbin_settings *mixbins);

	void add_effect_sends_direct(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);
	void add_effect_sends_split(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);

	s_sound_effect_settings m_settings;
	s_sound_effect_buffers *m_buffers;
};

struct s_mixbin_list;

/* The same as sound_mixbins_add, expanded in place to match the original's code. */
__forceinline void sound_stream_append_mixbin(s_mixbin_settings *settings, long mixbin, s_decibels decibels)
{
	settings->pairs[settings->mixbins.dwMixBinCount].dwMixBin = mixbin;
	settings->pairs[settings->mixbins.dwMixBinCount].lVolume = sound_decibels_to_volume(decibels);
	settings->mixbins.dwMixBinCount++;
}

// Takes the settings and sets up the sends. The left and right sends play at their front speaker, and at the
// rear one if rear is set, through their plain buffers. The reverb plays through its spatial buffer. The
// other buffer of each send is silent.
// @retail 0x2aeb20
void c_sound_effects::initialize(s_sound_effect_settings *settings, s_sound_effect_buffers *buffers, bool rear)
{
	s_mixbin_settings mixbins;

	m_buffers = buffers;
	m_settings = *settings;
	s_decibels front_level = m_settings.level00;
	s_decibels rear_level = m_settings.direct_rear_level;

	sound_mixbins_initialize(&mixbins);
	sound_stream_append_mixbin(&mixbins, 6, front_level);
	if (rear)
		sound_stream_append_mixbin(&mixbins, 8, rear_level);
	else
		sound_stream_append_mixbin(&mixbins, 8, s_decibels(k_decibels_muted_bits));
	sound_stream_append_mixbin(&mixbins, 7, s_decibels(k_decibels_muted_bits));
	sound_stream_append_mixbin(&mixbins, 9, s_decibels(k_decibels_muted_bits));
	mixbins.set_on_buffer(NULL, m_buffers->left_buffer);
	IDirectSoundBuffer_SetVolume(m_buffers->left_buffer, 0);
	IDirectSoundBuffer_SetVolume(m_buffers->left_spatial_buffer, -6400);

	sound_mixbins_initialize(&mixbins);
	sound_stream_append_mixbin(&mixbins, 6, s_decibels(k_decibels_muted_bits));
	sound_stream_append_mixbin(&mixbins, 8, s_decibels(k_decibels_muted_bits));
	sound_stream_append_mixbin(&mixbins, 7, front_level);
	if (rear)
		sound_stream_append_mixbin(&mixbins, 9, rear_level);
	else
		sound_stream_append_mixbin(&mixbins, 9, s_decibels(k_decibels_muted_bits));
	mixbins.set_on_buffer(NULL, m_buffers->right_buffer);
	IDirectSoundBuffer_SetVolume(m_buffers->right_buffer, 0);
	IDirectSoundBuffer_SetVolume(m_buffers->right_spatial_buffer, -6400);

	sound_mixbins_initialize(&mixbins);
	sound_stream_append_mixbin(&mixbins, 6, s_decibels(k_decibels_muted_bits));
	sound_stream_append_mixbin(&mixbins, 8, s_decibels(k_decibels_muted_bits));
	sound_stream_append_mixbin(&mixbins, 7, s_decibels(k_decibels_muted_bits));
	sound_stream_append_mixbin(&mixbins, 9, s_decibels(k_decibels_muted_bits));
	sound_stream_append_mixbin(&mixbins, 10, s_decibels(0ul));
	mixbins.set_on_buffer(NULL, m_buffers->reverb_spatial_buffer);
	IDirectSoundBuffer_SetVolume(m_buffers->reverb_spatial_buffer, 0);
	IDirectSoundBuffer_SetVolume(m_buffers->reverb_buffer, -6400);
}

/* the level of the left and right sends for a mono or a stereo sound */
inline s_decibels sound_effects_send_level(c_sound_effects *effects, s_sound_send_parameters *parameters, long mode)
{
	return mode == 1 ? (TEST_FIELD_BIT(parameters->use_unity_send_gain) ? g_sound_effect_send_unity_gain : effects->m_settings.stereo_send_level) : effects->m_settings.mono_send_level;
}

// Adds the sends of a sound that does not use the split levels: to the two front speakers and the center, or
// to the mix bins of the three sends, or straight to the speakers with use_alternate_mixbins. The reverb
// comes last.
// @retail 0x2aefe0
void c_sound_effects::add_effect_sends_direct(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins)
{
	if ((bool)((parameters->flags >> 2) & 1))
	{
		bool alternate = (bool)((parameters->flags >> 3) & 1);
		long left = alternate ? 0 : 6;
		long right = alternate ? 1 : 7;
		s_decibels level = rear ? m_settings.surround_front_level : m_settings.stereo_front_level;
		s_decibels level2 = rear ? m_settings.surround_center_level : m_settings.stereo_center_level;
		sound_stream_append_mixbin(mixbins, left, level + parameters->level);
		sound_stream_append_mixbin(mixbins, right, level + parameters->level);
		add_send(2, mode, level2 + parameters->level, mixbins);
		add_send(10, mode, parameters->level_offset, mixbins);
	}
	else
	{
		s_decibels send_level = sound_effects_send_level(this, parameters, mode);
		if (!TEST_FIELD_BIT(parameters->use_alternate_mixbins))
		{
			s_decibels level = parameters->level;
			s_decibels offset = level;
			offset += parameters->level_offset;
			long mixbin00 = m_buffers->mixbin00;
			long mixbin04 = m_buffers->right_mixbin;
			long mixbin08 = m_buffers->reverb_mixbin;
			sound_stream_append_mixbin(mixbins, mixbin00, parameters->left_send_gain + (send_level + level));
			sound_stream_append_mixbin(mixbins, mixbin04, parameters->right_send_gain + (send_level + level));
			switch (mode)
			{
			case 0:
				sound_mixbins_add(mixbins, mixbin08, offset);
				break;
			case 1:
				sound_mixbins_add(mixbins, mixbin08, m_settings.gain + offset);
				sound_mixbins_add(mixbins, mixbin08, m_settings.gain + offset);
				break;
			}
		}
		else
		{
			s_decibels level = parameters->level;
			s_decibels offset = parameters->level_offset + level;
			if (m_settings.level00 > -64.0f)
			{
				s_decibels const &front_level = m_settings.level00;
				sound_mixbins_add(mixbins, 0, parameters->left_send_gain + (front_level + (send_level + level)));
				sound_mixbins_add(mixbins, 1, parameters->right_send_gain + (front_level + (send_level + level)));
			}
			if (rear && m_settings.direct_rear_level > -64.0f)
			{
				sound_mixbins_add(mixbins, 4, parameters->left_send_gain + (m_settings.direct_rear_level + (send_level + level)));
				sound_mixbins_add(mixbins, 5, parameters->right_send_gain + (m_settings.direct_rear_level + (send_level + level)));
			}
			switch (mode)
			{
			case 0:
				sound_mixbins_add(mixbins, 10, offset);
				break;
			case 1:
				sound_mixbins_add(mixbins, 10, parameters->left_send_gain + offset);
				sound_mixbins_add(mixbins, 10, parameters->right_send_gain + offset);
				break;
			}
		}
	}
}

// Adds the sends of a sound straight to the speakers, at the split levels, and to the reverb.
// @retail 0x2af450
void c_sound_effects::add_effect_sends_split(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins)
{
	s_decibels send_level = sound_effects_send_level(this, parameters, mode);
	s_decibels offset = parameters->level_offset;
	bool alternate = TEST_FIELD_BIT(parameters->use_alternate_mixbins);
	long left = alternate ? 0 : 6;
	long right = alternate ? 1 : 7;
	long rear_left = alternate ? 4 : 8;
	long rear_right = alternate ? 5 : 9;
	s_decibels level = parameters->level;

	if (m_settings.split_front_level > -64.0f)
	{
		sound_stream_append_mixbin(mixbins, left, parameters->left_send_gain + (m_settings.split_front_level + (send_level + level)));
		sound_stream_append_mixbin(mixbins, right, parameters->right_send_gain + (m_settings.split_front_level + (send_level + level)));
	}
	if (rear && m_settings.split_rear_level > -64.0f)
	{
		s_decibels const &rear_level = m_settings.split_rear_level;
		sound_stream_append_mixbin(mixbins, rear_left, parameters->left_send_gain + (rear_level + (send_level + level)));
		sound_stream_append_mixbin(mixbins, rear_right, parameters->right_send_gain + (rear_level + (send_level + level)));
	}
	switch (mode)
	{
	case 0:
		sound_stream_append_mixbin(mixbins, 10, offset);
		break;
	case 1:
		sound_stream_append_mixbin(mixbins, 10, parameters->left_send_gain + offset);
		sound_stream_append_mixbin(mixbins, 10, parameters->right_send_gain + offset);
		break;
	}
}

// Adds the sends of a sound to a list of mix bins, if it has any.
// @retail 0x2af7b0
void c_sound_effects::add_effect_sends(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins)
{
	if (TEST_FIELD_BIT(parameters->effect_sends))
	{
		if (!TEST_FIELD_BIT(parameters->use_split_sends))
			add_effect_sends_direct(parameters, rear, mode, mixbins);
		else
			add_effect_sends_split(parameters, rear, mode, mixbins);
	}
}

// Sets the reverb, and the filter of the left and right sends.
// @retail 0x2aef50
void c_sound_effects::set_i3dl2(s_sound_i3dl2_parameters *parameters, long unused)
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

// Adds a sound to one mix bin: once in mono, and in stereo twice, changed by the gain in the settings.
// @retail 0x2af800
__forceinline void c_sound_effects::add_send(long mixbin, long mode, s_decibels gain, s_mixbin_settings *mixbins)
{
	switch (mode)
	{
	case 0:
		sound_stream_append_mixbin(mixbins, mixbin, gain);
		break;
	case 1:
	{
		s_decibels const &settings_gain = m_settings.gain;
		sound_stream_append_mixbin(mixbins, mixbin, settings_gain + gain);
		sound_stream_append_mixbin(mixbins, mixbin, settings_gain + gain);
		break;
	}
	}
}

// Adds the mix bins of a sound's speaker mode, if the list of eight has room: 1 is front, 2 rear, and 3 the
// bins 2 and 3. Without rear speakers, mode 2 plays at the front, and mode 3 plays one channel at both front
// speakers, 6 decibels down. The sound's own mix bin comes last.
// @retail 0x2afb80
void c_sound_effects::add_source_mixbins(s_sound_mixbin_source *source, bool rear, long mode, s_mixbin_settings *mixbins)
{
	long remaining = 8 - mixbins->mixbins.dwMixBinCount;
	s_decibels attenuation(0ul);
	bool alternate = ((source->flags >> 3) & 1) != 0;
	long left = alternate ? 0 : 6;
	long right = alternate ? 1 : 7;
	long rear_left = alternate ? 4 : 8;
	long rear_right = alternate ? 5 : 9;

	switch (source->speaker_mode)
	{
	case 0:
		remaining = 0;
		break;
	case 1:
		if (remaining >= 2)
		{
			sound_mixbins_add(mixbins, left, attenuation);
			sound_mixbins_add(mixbins, right, attenuation);
		}
		break;
	case 2:
		if (remaining >= 2)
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
	case 3:
		if (rear)
		{
			if (remaining >= 2)
			{
				sound_mixbins_add(mixbins, 2, attenuation);
				sound_mixbins_add(mixbins, 3, attenuation);
			}
		}
		else if (remaining >= 4)
		{
			s_decibels level = attenuation;
			level.value -= 6.0206f;
			sound_mixbins_add(mixbins, left, level);
			sound_mixbins_add(mixbins, left, g_sound_mixbin_muted_level);
			level = attenuation;
			level.value -= 6.0206f;
			sound_mixbins_add(mixbins, right, level);
			sound_mixbins_add(mixbins, right, g_sound_mixbin_muted_level);
		}
		break;
	}

	if (source->mixbin != NONE)
	{
		add_send(source->mixbin, mode, attenuation, mixbins);
	}
}

// Adds a sound at a given level for each of the four speakers, and to the reverb.
// @retail 0x2af920
void c_sound_effects::add_sends(s_sound_send_parameters *parameters, long unused, long mode, s_mixbin_settings *mixbins)
{
	bool alternate = TEST_FLAG(parameters->flags, 3) != 0;
	s_decibels sum = parameters->level_offset + parameters->level;

	sound_stream_append_mixbin(mixbins, alternate ? 0 : 6, parameters->left_gain);
	sound_stream_append_mixbin(mixbins, alternate ? 1 : 7, parameters->right_gain);
	sound_stream_append_mixbin(mixbins, alternate ? 4 : 8, parameters->rear_left_gain);
	sound_stream_append_mixbin(mixbins, alternate ? 5 : 9, parameters->rear_right_gain);
	c_sound_effects::add_send(10, mode, sum, mixbins);
}
