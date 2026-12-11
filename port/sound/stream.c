/* Clocked stream queues, completion callbacks and per-stream voice settings. */
#include "state.h"
#include <math.h>
#include <stdlib.h>

struct sound_packet {
    struct sound_packet *next;
    XMEDIAPACKET packet;
    double played;
    port_dsstream_callback callback;
    void *context;
    DWORD result;
};

/* Completed packets own their callback arguments. A callback can refill a
   stream, flush another stream, or release the stream it came from. */
static struct sound_packet *notifications;
static struct sound_packet **notification_tail = &notifications;

static void finish_first(LPDIRECTSOUNDSTREAM s, DWORD result)
{
    struct sound_packet *p = s->first;
    s->first = p->next;
    if (!s->first)
        s->last = NULL;
    --s->count;
    p->result = result;
    if (p->packet.pdwCompletedSize)
        *p->packet.pdwCompletedSize = (DWORD)p->played;
    if (p->packet.pdwStatus)
        *p->packet.pdwStatus = result;
    if (p->callback) {
        p->next = NULL;
        *notification_tail = p;
        notification_tail = &p->next;
    } else {
        free(p);
    }
}

static void notify_game(void)
{
    while (notifications) {
        struct sound_packet *p = notifications;
        notifications = p->next;
        if (!notifications)
            notification_tail = &notifications;
        p->callback(p->context, p->packet.hCompletionEvent, p->result);
        free(p);
    }
}

static void discard_remaining(LPDIRECTSOUNDSTREAM s)
{
    while (s->first)
        finish_first(s, (DWORD)E_FAIL);
    s->end_of_segment = 1;
    s->flushing = 0;
}

static void advance(LPDIRECTSOUNDSTREAM s, uint64_t now)
{
    uint64_t until = s->flushing && now > s->flush_at ? s->flush_at : now;
    double bytes = 0;
    if (!s->pause && until > s->updated)
        bytes = (double)(until - s->updated) * s->rate / 1000000000.0;
    s->updated = now;
    while (s->first) {
        struct sound_packet *p = s->first;
        double left = p->packet.dwMaxSize - p->played;
        if (bytes < left) {
            p->played += bytes;
            break;
        }
        bytes -= left;
        p->played = p->packet.dwMaxSize;
        finish_first(s, XMEDIAPACKET_STATUS_SUCCESS);
    }
    if (s->flushing && (now >= s->flush_at || !s->first))
        discard_remaining(s);
}

void sound_stream_work(uint64_t now)
{
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next)
        advance(s, now);
    notify_game();
}

/* function_21f8a0 routes a stream to a voice's input buffer. The channel
   allocator reads that buffer's playing bit before reusing the voice. */
int sound_stream_feeds_buffer(LPDIRECTSOUNDBUFFER buffer, uint64_t now)
{
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next) {
        if (s->output == buffer) {
            advance(s, now);
            if (s->count && !s->pause)
                return 1;
        }
    }
    return 0;
}

void sound_stream_sync(uint64_t now)
{
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next) {
        if (s->pause == DSSTREAMPAUSE_SYNCHPLAYBACK) {
            s->updated = now;
            s->pause = DSSTREAMPAUSE_RESUME;
        }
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
    advance(s, sound_now());
    discard_remaining(s);
    notify_game();
    free(s);
}

/* function_21eae0 calls slot 1 before forgetting the stream. */
static void METHOD release(LPDIRECTSOUNDSTREAM s)
{
    sound_lock();
    sound_stream_release(s);
    sound_unlock();
}

/* sound_stream_update needs bit 0 for capacity, sound_stream_flush checks
   bit 17 for pause, and function_21ec00 checks bit 16 while draining. */
static HRESULT METHOD status(LPDIRECTSOUNDSTREAM s, DWORD *out)
{
    if (!out)
        return E_FAIL;
    sound_lock();
    advance(s, sound_now());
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
    if (!in || out || !in->pvBuffer || !in->dwMaxSize)
        return E_FAIL;
    sound_lock();
    advance(s, sound_now());
    if (s->closing || s->flushing || s->count >= s->capacity) {
        sound_unlock();
        return E_FAIL;
    }
    struct sound_packet *p = calloc(1, sizeof(*p));
    if (!p) {
        sound_unlock();
        return E_FAIL;
    }
    p->packet = *in;
    p->context = s->context;
    p->callback = s->callback;
    if (in->pdwCompletedSize)
        *in->pdwCompletedSize = 0;
    if (in->pdwStatus)
        *in->pdwStatus = XMEDIAPACKET_STATUS_PENDING;
    if (s->last)
        s->last->next = p;
    else
        s->first = p;
    s->last = p;
    ++s->count;
    s->end_of_segment = 0;
    sound_unlock();
    return S_OK;
}

/* sound_stream_update marks the end of each submitted batch. Every packet
   up to that boundary still plays, and more data can arrive immediately. */
static void METHOD discontinuity(LPDIRECTSOUNDSTREAM s)
{
    sound_lock();
    advance(s, sound_now());
    s->end_of_segment = 1;
    sound_unlock();
}

/* sound_stream_stop needs the old chunks returned before it clears its list.
   Nonzero completion status keeps sound_driver_stream_callback from refilling. */
static void METHOD flush(LPDIRECTSOUNDSTREAM s)
{
    sound_lock();
    advance(s, sound_now());
    discard_remaining(s);
    notify_game();
    sound_unlock();
}

/* The compiled callers put the receiver in ecx and the other arguments on
   the stack. Slots zero and two have no caller. */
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

/* function_21f4e0 gives the channel index, completion function, two queue
   slots and a stack format. sound_stream_create checks the signed result. */
ENTRY(IDirectSound_CreateSoundStream, 16);
HRESULT WINAPI IDirectSound_CreateSoundStream(LPDIRECTSOUND sound, const DSSTREAMDESC *desc,
                                              LPDIRECTSOUNDSTREAM *out, void *outer)
{
    if (!out)
        return E_FAIL;
    *out = NULL;
    if (!sound || !desc || !desc->lpwfxFormat || !desc->dwMaxAttachedPackets)
        return E_FAIL;
    LPDIRECTSOUNDSTREAM s = calloc(1, sizeof(*s));
    if (!s)
        return E_FAIL;
    s->methods = &methods;
    sound_copy_format(&s->format, desc->lpwfxFormat);
    s->rate = sound_byte_rate(&s->format);
    if (s->rate <= 0) {
        free(s);
        return E_FAIL;
    }
    s->callback = desc->lpfnCallback;
    s->context = desc->lpvContext;
    s->flags = desc->dwFlags;
    s->capacity = desc->dwMaxAttachedPackets;
    s->end_of_segment = 1;
    s->updated = sound_now();
    sound_lock();
    s->next = sound->streams;
    sound->streams = s;
    *out = s;
    sound_unlock();
    return S_OK;
}

/* function_21f5d0 pauses; function_21f430 arms selected streams for a shared start. */
ENTRY(IDirectSoundStream_Pause, 8);
void WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM s, DWORD pause)
{
    sound_lock();
    advance(s, sound_now());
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
    uint64_t now = sound_now();
    advance(s, now);
    s->end_of_segment = 1;
    if (s->first && !s->flushing) {
        uint64_t ticks = flags & DSSTREAMFLUSHEX_ENVELOPE ? s->envelope.dwRelease : 0;
        s->flush_at = now + (ticks * 32000000 + 2) / 3;
        s->flushing = 1;
    }
    sound_unlock();
}

/* function_21fa80 compares the stream's actual bin list before updating its levels. */
ENTRY(IDirectSoundStream_GetVoiceProperties, 8);
void WINAPI IDirectSoundStream_GetVoiceProperties(LPDIRECTSOUNDSTREAM s, DSVOICEPROPS *out)
{
    sound_voice_properties(&s->voice, out);
}

/* function_21fa80 sets a signed volume independent of the stream's routes. */
ENTRY(IDirectSoundStream_SetVolume, 8);
void WINAPI IDirectSoundStream_SetVolume(LPDIRECTSOUNDSTREAM s, LONG value)
{
    STORE(s->voice.volume, value);
}

/* function_21fa80 clamps pitch. function_21f650 uses 4096 units per octave. */
ENTRY(IDirectSoundStream_SetPitch, 8);
void WINAPI IDirectSoundStream_SetPitch(LPDIRECTSOUNDSTREAM s, LONG pitch)
{
    sound_lock();
    advance(s, sound_now());
    s->pitch = pitch;
    s->rate = sound_byte_rate(&s->format) * exp2((double)pitch / 4096.0);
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

/* function_2201f0 sends four coefficients and a mode, or selects bypass. */
ENTRY(IDirectSoundStream_SetFilter, 8);
void WINAPI IDirectSoundStream_SetFilter(LPDIRECTSOUNDSTREAM s, const DSFILTERDESC *filter)
{
    STORE(s->voice.filter, *filter);
}

/* function_2201f0 programs oscillators 0 and 1 independently, including their resets. */
ENTRY(IDirectSoundStream_SetLFO, 8);
void WINAPI IDirectSoundStream_SetLFO(LPDIRECTSOUNDSTREAM s, const DSLFODESC *lfo)
{
    if (lfo->dwLFO < 2)
        STORE(s->lfo[lfo->dwLFO], *lfo);
}

/* sound_stream_set_envelope passes a temporary with separate attack, release and sustain. */
ENTRY(IDirectSoundStream_SetEG, 8);
void WINAPI IDirectSoundStream_SetEG(LPDIRECTSOUNDSTREAM s, const DSENVELOPEDESC *envelope)
{
    STORE(s->envelope, *envelope);
}

/* function_21f8a0 selects a voice buffer or clears the route with a null pointer. */
ENTRY(IDirectSoundStream_SetOutputBuffer, 8);
void WINAPI IDirectSoundStream_SetOutputBuffer(LPDIRECTSOUNDSTREAM s, LPDIRECTSOUNDBUFFER b)
{
    STORE(s->output, b);
}
