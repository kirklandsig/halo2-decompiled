/* Streamed sounds: a stream of the sound device that is fed with cached chunks of sound data through a codec.
   The codec either decodes WMA data (g_sound_stream_wma_codec) or passes the chunks on as they are
   (g_sound_stream_pcm_codec). */

#ifndef SOUND_STREAM_CODECS_H
#define SOUND_STREAM_CODECS_H

#include "base_definitions.h"
#include <xtl.h>
#include "sound_cache.h"

class c_sound_stream_codec;

enum
{
	k_maximum_stream_chunks = 2
};

/* For each started PCM chunk, mark_cache_usage sets its cache entry bit and increments its count. */
struct s_sound_cache_usage
{
	dword flags[0x90];
	byte counts[1];
};

/* How many chunks a stream has to play. */
enum e_sound_stream_state
{
	_sound_stream_stopped,
	_sound_stream_no_chunks,
	_sound_stream_one_chunk,
	_sound_stream_two_chunks,
	k_sound_stream_state_count
};

/* A streamed sound. The codec has taken the first started_count of its chunks. */
struct s_sound_stream
{
	byte voice_index;
	char state : 3;	/* e_sound_stream_state */
	char channel_count : 3;	/* e_sound_channel_type after decoding, mono or stereo */
	char unknown01_6 : 2;
	char chunk_count : 3;
	char started_count : 3;
	char unknown02_6 : 2;
	byte is_initialized : 2;
	byte flushing : 1;
	byte is_last_chunk : 1;
	byte unknown03_4 : 4;
	byte last_interpolation[4];
	long pitch;
	long gain;	/* a gain in decibels, held as real bits */
	byte unknown10[0xc];
	s_sound_chunk *chunks[k_maximum_stream_chunks];
	IDirectSoundStream *stream;
	long controller_index;
	long offset;
	c_sound_stream_codec *codec;
};

/* When the device is ready and can_submit allows it, get_packet tries to supply a packet.
   The stream reports the result through packet_submitted or packet_failed and repeats on success. */
class c_sound_stream_codec
{
public:
	virtual void attach(s_sound_stream *stream) {}
	virtual void start(s_sound_stream *stream) {}
	virtual void mark_cache_usage(s_sound_stream *stream, s_sound_cache_usage *usage) {}
	virtual bool get_packet(s_sound_stream *stream, XMEDIAPACKET *packet) { return false; }
	virtual void packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet) {}
	virtual void packet_failed(s_sound_stream *stream, XMEDIAPACKET *packet) {}
	virtual void chunk_finished(s_sound_stream *stream, s_sound_chunk *chunk, long unused) {}
	virtual void stop() {}
	virtual bool can_submit(s_sound_stream *stream, bool submitted) { return false; }
};

void sound_stream_flush(s_sound_stream *stream);
void sound_stream_add_chunk(s_sound_stream *stream, s_sound_chunk *chunk);
void sound_stream_release_chunk(s_sound_stream *stream, s_sound_chunk *chunk);
bool sound_stream_create(s_sound_stream *stream, c_sound_stream_codec *codec, DSSTREAMDESC *description, short channel_count);
void sound_stream_stop(s_sound_stream *stream);
void sound_stream_reset(s_sound_stream *stream);
void sound_stream_set_envelope(s_sound_stream *stream, real attack, real release);
void sound_stream_update(s_sound_stream *stream);
void sound_stream_release_chunks(s_sound_stream *stream);

/* The fields of the WMA codec (c_wma_codec in sound_stream_codecs.cpp) that other files use: how much of a
   packet it fills, and the memory for its two packets, NULL while there is none. */
struct s_sound_wma_codec_view
{
	void *vtable;
	long stream;
	long decoder;
	long position;
	long output_capacity;
	void *decoded_samples;
};

#define SOUND_WMA_CODEC ((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)

enum
{
	k_wma_packet_count = 2,
	k_wma_packet_size = 0x10000,
	k_wma_output_capacity = 0x4000,	/* in all games but the main menu, which fills whole packets */
	k_wma_main_menu_output_capacity = k_wma_packet_size
};

class c_wma_codec;
class c_pcm_codec;

extern c_wma_codec g_sound_stream_wma_codec;
extern c_pcm_codec g_sound_stream_pcm_codec;

#endif
