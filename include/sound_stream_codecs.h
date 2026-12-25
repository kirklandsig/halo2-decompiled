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

/* A streamed sound. state is 0 when it is stopped, 1 when it has no chunks, 2 when it has one and 3 when it
   has two. The codec has taken the first started_count of its chunks. */
struct s_sound_stream
{
	byte voice_index;
	char state : 3;
	char channel_count : 3;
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

class c_wma_codec;
class c_pcm_codec;

extern c_wma_codec g_sound_stream_wma_codec;
extern c_pcm_codec g_sound_stream_pcm_codec;

#endif
