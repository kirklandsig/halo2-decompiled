/* Clocked stream queues, completion callbacks and per-stream voice settings. */
#include "state.h"
#include <stdlib.h>
#ifdef __APPLE__
#include "../macos/sound/game_calls.h"
#endif

struct sound_packet {
    struct sound_packet *next;
    XMEDIAPACKET packet;
    struct sound_span samples;
    port_dsstream_callback callback;
    void *context;
    DWORD result;
};

/* Completed packets own their callback arguments. A callback can refill a
   stream, flush another stream, or release the stream it came from. */
static struct sound_packet *notifications;
static struct sound_packet **notification_tail = &notifications;

static void finish_first(LPDIRECTSOUNDSTREAM s, DWORD result, DWORD bytes)
{
    struct sound_packet *p = s->first;
    s->first = p->next;
    if (!s->first)
        s->last = NULL;
    --s->count;
    p->result = result;
    if (PORT_LOAD(DWORD *, p->packet.pdwCompletedSize))
        *PORT_LOAD(DWORD *, p->packet.pdwCompletedSize) = bytes;
    /* A film reuses the packet's samples as soon as it sees completion. */
    if (PORT_LOAD(DWORD *, p->packet.pdwStatus))
        __atomic_store_n(PORT_LOAD(DWORD *, p->packet.pdwStatus), result, __ATOMIC_RELEASE);
    if (p->callback) {
        p->next = NULL;
        *notification_tail = p;
        notification_tail = &p->next;
    } else {
        free(p);
    }
}

#ifdef PORT_APP
static void port_notify(void *argument)
{
	struct sound_packet *p = argument;
	PORT_APP_WORD(p->context);
	p->callback(p->context, PORT_LOAD(HANDLE, p->packet.hCompletionEvent), p->result);
}
#endif

void sound_stream_notify(void)
{
    while (notifications) {
        struct sound_packet *p = notifications;
        notifications = p->next;
        if (!notifications)
            notification_tail = &notifications;
#ifdef PORT_APP
		port_app_callback(port_notify, p);
#else
        p->callback(p->context, PORT_LOAD(HANDLE, p->packet.hCompletionEvent), p->result);
#endif
        free(p);
    }
}

/* The voice starts afresh: after a flush, and with a packet that comes
   after the last one's frame. What it plays next is a start, with its own
   gains from its first frame: no glide from what was cut off (routing.c),
   whether or not a frame was rendered in between. The game flushes a
   channel's stream once it has played out, before the channel takes
   another sound (sound_driver_begin_frame), and before it starts a sound again
   where it was reset (sound_driver_reset_channel). */
static void restart_voice(LPDIRECTSOUNDSTREAM s)
{
    s->player.phase = 0;
    s->age = s->envelope_start = s->lfo_start[0] = s->lfo_start[1] = 0;
    s->source_tail = 0;
    memset(&s->filter, 0, sizeof(s->filter));
    s->glide.known = 0;
}

static void discard_remaining(LPDIRECTSOUNDSTREAM s)
{
    while (s->first) {
        DWORD bytes = sound_cursor(&s->format, s->player.phase, &s->first->samples);
        finish_first(s, (DWORD)E_FAIL, bytes);
        s->player.phase = 0;
    }
    restart_voice(s);
    s->player.block.data = NULL;
    s->end_of_segment = 1;
    s->flushing = 0;
}

unsigned sound_stream_interval(LPDIRECTSOUNDSTREAM s, unsigned frames)
{
    if (!s->callback || !s->first)
        return frames;
    if (s->flushing && s->flush_at > sound_device.frame && s->flush_at - sound_device.frame < frames)
        frames = (unsigned)(s->flush_at - sound_device.frame);
    uint64_t end = s->first->samples.frames * frame_unit;
    if (!s->pause) {
        if (end <= s->player.phase)
            return 0;
        uint64_t until = 1 + (end - s->player.phase - 1) / s->player.step;
        if (until < frames)
            frames = (unsigned)until;
    }
    return frames;
}

void sound_stream_mix(LPDIRECTSOUNDSTREAM s, struct sound_mix *mix, unsigned frames)
{
    if (!s->first && !s->source_tail)
        return;
    int expired = s->flushing && s->flush_at <= sound_device.frame + frames;
    if (expired)
        frames = s->flush_at > sound_device.frame ? (unsigned)(s->flush_at - sound_device.frame) : 0;
    unsigned available = frames;
    struct sound_pair samples[sound_block_frames];
    while (!s->pause && s->first) {
        struct sound_packet *p = s->first;
        uint64_t end = p->samples.frames * frame_unit;
        if (s->player.phase >= end) {
            s->player.phase -= end;
            finish_first(s, XMEDIAPACKET_STATUS_SUCCESS, p->samples.bytes);
            s->player.block.data = NULL;
            if (!s->first)
                s->empty_at = sound_device.frame + available - frames;
        } else {
            if (!frames)
                break;
            unsigned used = sound_mix_span(&s->format, &s->player, &p->samples,
                                           p->next ? &p->next->samples : NULL,
                                           mix ? samples + (available - frames) : NULL, frames);
            frames -= used;
        }
    }
    unsigned count = available - frames;
    if (mix && !s->first && !s->pause && !s->flushing && count < available && s->voice.filter.dwMode) {
        memset(samples + count, 0, (available - count) * sizeof(*samples));
        count = available;
    }
    if (mix && count) {
        unsigned channels = s->format.wave.nChannels;
        sound_filter_apply(&s->filter, &s->voice.filter, channels, s->cutoff_shift, samples, count);
        sound_shape(s, samples, count);
        sound_stream_route(s, mix, samples, count);
    }
    if (available)
        s->source_tail = mix && !s->first && sound_filter_tail(&s->filter);
    s->age += count;
    if (expired || (s->flushing && !s->first))
        discard_remaining(s);
}

/* sound_driver_channel_prepare routes a stream to a voice's input buffer. The channel
   allocator reads that buffer's playing bit before reusing the voice. */
int sound_stream_feeds_buffer(LPDIRECTSOUNDBUFFER buffer)
{
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next) {
        if (s->output == buffer && s->count && !s->pause)
            return 1;
    }
    return 0;
}

void sound_stream_sync(void)
{
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next) {
        if (s->pause == DSSTREAMPAUSE_SYNCHPLAYBACK)
            s->pause = DSSTREAMPAUSE_RESUME;
    }
}

void sound_stream_release(LPDIRECTSOUNDSTREAM s)
{
    if (s->closing)
        return;
    s->closing = 1;
    LPDIRECTSOUNDSTREAM *link = &sound_device.streams;
    while (*link != s)
        link = &(*link)->next;
    *link = s->next;
    discard_remaining(s);
    sound_stream_notify();
    free(s);
}

/* sound_driver_dispose calls slot 1 before forgetting the stream. */
static void METHOD release(LPDIRECTSOUNDSTREAM s)
{
    sound_lock();
    sound_stream_release(s);
    sound_unlock();
}

/* sound_stream_update needs bit 0 for capacity, sound_stream_flush checks
   bit 17 for pause, and sound_driver_begin_frame checks bit 16 while draining. */
static HRESULT METHOD status(LPDIRECTSOUNDSTREAM s, DWORD *out)
{
    if (!out)
        return E_FAIL;
    sound_lock();
    DWORD flags = !s->closing && !s->flushing && s->count < s->capacity ? DSSTREAMSTATUS_READY : 0;
    if (s->pause)
        flags |= DSSTREAMSTATUS_PAUSED;
    else if (s->count || !s->end_of_segment)
        flags |= 1u << 16;
    *out = flags;
    sound_unlock();
    return S_OK;
}

/* sound_stream_update submits a stack packet. The codec retains the data
   and optional completion words. Only accepted packets become pending. */
static HRESULT METHOD submit(LPDIRECTSOUNDSTREAM s, XMEDIAPACKET *in, XMEDIAPACKET *out)
{
    if (!in || out || !PORT_LOAD(LPVOID, in->pvBuffer) || !in->dwMaxSize)
        return E_FAIL;
    sound_lock();
    struct sound_span samples = sound_span(&s->format, PORT_LOAD(LPVOID, in->pvBuffer), in->dwMaxSize);
    if (s->closing || s->flushing || s->count >= s->capacity || !samples.frames) {
        sound_unlock();
        return E_FAIL;
    }
    struct sound_packet *p = calloc(1, sizeof(*p));
    if (!p) {
        sound_unlock();
        return E_FAIL;
    }
    p->packet = *in;
    p->samples = samples;
    p->context = s->context;
    p->callback = s->callback;
    if (PORT_LOAD(DWORD *, in->pdwCompletedSize))
        *PORT_LOAD(DWORD *, in->pdwCompletedSize) = 0;
    if (PORT_LOAD(DWORD *, in->pdwStatus))
        __atomic_store_n(PORT_LOAD(DWORD *, in->pdwStatus), XMEDIAPACKET_STATUS_PENDING, __ATOMIC_RELEASE);
    if (s->last)
        s->last->next = p;
    else {
        /* A refill at the same output frame inherits any fractional overrun.
           A later submission starts a fresh source after the silent interval. */
        if (s->empty_at != sound_device.frame)
            restart_voice(s);
        s->source_tail = 0;
        s->first = p;
    }
    s->last = p;
    ++s->count;
    s->end_of_segment = 0;
    if (s->player.phase >= samples.frames * frame_unit && s->first == p)
        sound_stream_mix(s, NULL, 0);
    sound_unlock();
    return S_OK;
}

/* sound_stream_update marks the end of each submitted batch. Every packet
   up to that boundary still plays, and more data can arrive immediately. */
static void METHOD discontinuity(LPDIRECTSOUNDSTREAM s)
{
    sound_lock();
    s->end_of_segment = 1;
    sound_unlock();
}

/* sound_stream_stop needs the old chunks returned before it clears its list.
   Nonzero completion status keeps sound_driver_stream_callback from refilling. */
static void METHOD flush(LPDIRECTSOUNDSTREAM s)
{
    sound_lock();
    discard_remaining(s);
    sound_stream_notify();
    sound_unlock();
}

#if defined(__APPLE__) && defined(__aarch64__)
PORT_MAC_SLOT(void, release, (LPDIRECTSOUNDSTREAM s), (s))
PORT_MAC_SLOT(HRESULT, status, (LPDIRECTSOUNDSTREAM s, DWORD *out), (s, out))
PORT_MAC_SLOT(HRESULT, submit, (LPDIRECTSOUNDSTREAM s, XMEDIAPACKET *in, XMEDIAPACKET *out), (s, in, out))
PORT_MAC_SLOT(void, discontinuity, (LPDIRECTSOUNDSTREAM s), (s))
PORT_MAC_SLOT(void, flush, (LPDIRECTSOUNDSTREAM s), (s))
#endif

/* The compiled callers put the receiver in ecx and the other arguments on
   the stack. Slots zero and two have no caller. */
#ifndef __aarch64__
struct stream_methods {
    void *unused0;
    void (METHOD *release)(LPDIRECTSOUNDSTREAM);
    void *unused2;
    HRESULT (METHOD *status)(LPDIRECTSOUNDSTREAM, DWORD *);
    HRESULT (METHOD *submit)(LPDIRECTSOUNDSTREAM, XMEDIAPACKET *, XMEDIAPACKET *);
    void (METHOD *discontinuity)(LPDIRECTSOUNDSTREAM);
    void (METHOD *flush)(LPDIRECTSOUNDSTREAM);
};
static const struct stream_methods methods = {NULL, release, NULL, status, submit, discontinuity, flush};
#endif

/* sound_driver_create_channel gives the channel index, completion function, two queue
   slots and a stack format. sound_stream_create checks the signed result. */
ENTRY(IDirectSound_CreateSoundStream, 16);
HRESULT WINAPI IDirectSound_CreateSoundStream(LPDIRECTSOUND sound, const DSSTREAMDESC *desc,
                                              PORT_ADDRESS(LPDIRECTSOUNDSTREAM) *out, void *outer)
{
    if (!out)
        return E_FAIL;
    *out = PORT_STORE(NULL);
    if (!sound || !desc || !PORT_LOAD(LPWAVEFORMATEX, desc->lpwfxFormat) || !desc->dwMaxAttachedPackets)
        return E_FAIL;
    LPDIRECTSOUNDSTREAM s = calloc(1, sizeof(*s));
    if (!s)
        return E_FAIL;
#if defined(__APPLE__) && defined(__aarch64__)
    s->methods = PORT_STORE(s->slots);
    s->slots[1] = PORT_STORE(release_slot);
    s->slots[3] = PORT_STORE(status_slot);
    s->slots[4] = PORT_STORE(submit_slot);
    s->slots[5] = PORT_STORE(discontinuity_slot);
    s->slots[6] = PORT_STORE(flush_slot);
#elif defined(__aarch64__)
	/* The game reads four bytes per slot. Make the table before
	   publishing the object so another thread can call it at once. */
	s->methods = PORT_STORE(s->slots);
	s->slots[1] = PORT_STORE(release);
	s->slots[3] = PORT_STORE(status);
	s->slots[4] = PORT_STORE(submit);
	s->slots[5] = PORT_STORE(discontinuity);
	s->slots[6] = PORT_STORE(flush);
#else
    s->methods = &methods;
#endif
    sound_copy_format(&s->format, PORT_LOAD(LPWAVEFORMATEX, desc->lpwfxFormat));
    if (!sound_format_supported(&s->format)) {
        free(s);
        return E_FAIL;
    }
    s->pitch = sound_format_pitch(&s->format);
    s->player.step = sound_rate(s->pitch);
    s->amplitude = 1;
    s->callback = PORT_LOAD(port_dsstream_callback, desc->lpfnCallback);
    s->context = PORT_LOAD(LPVOID, desc->lpvContext);
    s->flags = desc->dwFlags;
    s->capacity = desc->dwMaxAttachedPackets;
    s->end_of_segment = 1;
    sound_lock();
    s->next = sound->streams;
    sound->streams = s;
    *out = PORT_STORE(s);
    sound_unlock();
    return S_OK;
}

/* sound_driver_reset_channel pauses; sound_driver_synchronize_controller_streams arms selected streams for a shared start. */
ENTRY(IDirectSoundStream_Pause, 8);
void WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM s, DWORD pause)
{
    sound_lock();
    s->pause = pause;
    sound_unlock();
}

/* sound_stream_flush requests time zero and flags 3, then sets its flushing
   flag. Leave callbacks to a later pump. sound_stream_set_envelope encodes
   the release in ticks of 1/93.75 second. */
ENTRY(IDirectSoundStream_FlushEx, 16);
void WINAPI IDirectSoundStream_FlushEx(LPDIRECTSOUNDSTREAM s, __int64 time, DWORD flags)
{
    sound_lock();
    s->end_of_segment = 1;
    if (s->first && !s->flushing) {
        uint64_t ticks = flags & DSSTREAMFLUSHEX_ENVELOPE ? s->envelope.dwRelease : 0;
        s->release_gain = sound_attack_gain(s, s->age);
        s->release_frames = ticks * 512;
        s->flush_at = sound_device.frame + s->release_frames;
        s->flushing = 1;
        if (!ticks)
            sound_device.flush_due = 1;
    } else if (!s->first) {
        restart_voice(s);
    }
    sound_unlock();
}

/* sound_driver_channel_update compares the stream's actual bin list before updating its levels. */
ENTRY(IDirectSoundStream_GetVoiceProperties, 8);
void WINAPI IDirectSoundStream_GetVoiceProperties(LPDIRECTSOUNDSTREAM s, DSVOICEPROPS *out)
{
    sound_voice_properties(&s->voice, out);
}

/* sound_driver_channel_update sets a signed volume independent of the stream's routes. */
ENTRY(IDirectSoundStream_SetVolume, 8);
void WINAPI IDirectSoundStream_SetVolume(LPDIRECTSOUNDSTREAM s, LONG value)
{
    sound_set_volume(&s->voice, value);
}

/* sound_driver_channel_update clamps pitch and gives it from 48,000 samples a second, not from the format's
   own rate. sound_driver_channel_playback_rate uses 4096 units per octave. */
ENTRY(IDirectSoundStream_SetPitch, 8);
void WINAPI IDirectSoundStream_SetPitch(LPDIRECTSOUNDSTREAM s, LONG pitch)
{
    sound_lock();
    s->pitch = pitch;
    s->player.step = sound_rate(pitch);
    sound_unlock();
}

/* sound_stream_create sets zero headroom even on its creation failure path. */
ENTRY(IDirectSoundStream_SetHeadroom, 8);
void WINAPI IDirectSoundStream_SetHeadroom(LPDIRECTSOUNDSTREAM s, DWORD value)
{
    if (s)
        STORE(s->voice.headroom, value);
}

/* function_2215d0 replaces this list when a bin or its position changes. */
ENTRY(IDirectSoundStream_SetMixBins, 8);
void WINAPI IDirectSoundStream_SetMixBins(LPDIRECTSOUNDSTREAM s, const DSMIXBINS *bins)
{
    sound_set_bins(&s->voice, bins);
}

/* function_2215d0 can update levels while preserving repeated bins. */
ENTRY(IDirectSoundStream_SetMixBinVolumes, 8);
void WINAPI IDirectSoundStream_SetMixBinVolumes(LPDIRECTSOUNDSTREAM s, const DSMIXBINS *bins)
{
    sound_set_levels(&s->voice, bins);
}

/* sound_driver_apply_channel_effects sends four coefficients and a mode, or selects bypass. */
ENTRY(IDirectSoundStream_SetFilter, 8);
void WINAPI IDirectSoundStream_SetFilter(LPDIRECTSOUNDSTREAM s, const DSFILTERDESC *filter)
{
    sound_lock();
    if (filter->dwMode != s->voice.filter.dwMode)
        memset(&s->filter, 0, sizeof(s->filter));
    s->voice.filter = *filter;
    sound_unlock();
}

/* sound_driver_apply_channel_effects programs oscillators 0 and 1 independently, including their resets. */
ENTRY(IDirectSoundStream_SetLFO, 8);
void WINAPI IDirectSoundStream_SetLFO(LPDIRECTSOUNDSTREAM s, const DSLFODESC *lfo)
{
    if (lfo->dwLFO < 2) {
        sound_lock();
        s->lfo[lfo->dwLFO] = *lfo;
        s->lfo_start[lfo->dwLFO] = s->age;
        if (lfo->dwLFO == 1)
            s->player.step = sound_rate(s->pitch);
        sound_unlock();
    }
}

/* sound_stream_set_envelope passes a temporary with separate attack, release and sustain. */
ENTRY(IDirectSoundStream_SetEG, 8);
void WINAPI IDirectSoundStream_SetEG(LPDIRECTSOUNDSTREAM s, const DSENVELOPEDESC *envelope)
{
    sound_lock();
    if (envelope->dwAttack != s->envelope.dwAttack || envelope->dwMode != s->envelope.dwMode)
        s->envelope_start = s->age;
    s->envelope = *envelope;
    sound_unlock();
}

/* sound_driver_channel_prepare selects a voice buffer or clears the route with a null pointer. */
ENTRY(IDirectSoundStream_SetOutputBuffer, 8);
void WINAPI IDirectSoundStream_SetOutputBuffer(LPDIRECTSOUNDSTREAM s, LPDIRECTSOUNDBUFFER b)
{
#ifdef __APPLE__
    b = PORT_MAC_OBJECT(b);
#endif
    STORE(s->output, b);
}
