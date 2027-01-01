/* Plays each stream's queued packets without gaps, with the stream's own
   voice settings. Follow a packet from submit through sound_stream_mix to
   finish_first. The device writes the completed size and status at once.
   It delivers pending callbacks at the game's work call or when a stream
   is flushed or released.
   The comments also name the game's own functions that make these calls,
   such as sound_stream_update and sound_driver_channel_update. Those are in
   src, although some begin with sound_stream_ like the functions here. */
#include "state.h"
#include <stdlib.h>

struct sound_packet {
    struct sound_packet *next;
    XMEDIAPACKET packet;
    struct sound_span samples;
    port_dsstream_callback callback;
    void *context;
    DWORD result;
};

/* The packets that are over and whose function is still to be called. They
   hold all that the call needs, since a function before them may fill, flush
   or release any stream, also their own.
   Flush and release deliver pending callbacks for all streams. */
static struct sound_packet *notifications;
static struct sound_packet **notification_tail = &notifications;

/* Removes the first packet and writes BYTES and RESULT to the game's
   completion fields if supplied. Queues its callback, if any, for
   sound_stream_notify. */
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
    /* The state goes last: a film writes over the packet's samples as soon as it sees it. */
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

/* Calls the game's completion function for one packet. */
static void invoke_completion(struct sound_packet *p)
{
    p->callback(p->context, PORT_LOAD(HANDLE, p->packet.hCompletionEvent), p->result);
}

#ifdef PORT_APP
/* invoke_completion as port_app_callback calls it. */
static void invoke_in_app(void *packet)
{
    struct sound_packet *p = packet;
    PORT_APP_WORD(p->context);
    invoke_completion(p);
}

/* Tells the game that a packet is over. In an app the game's code needs a
   stack whose address fits in four bytes. Where the thread has none,
   port_app_callback supplies one, and leaves the call out if the game is
   ending or there is no memory for the stack. */
static void deliver(struct sound_packet *p)
{
    port_app_callback(invoke_in_app, p);
}
#else
/* Tells the game that a packet is over. */
static void deliver(struct sound_packet *p)
{
    invoke_completion(p);
}
#endif

/* Delivers pending packet callbacks for all streams. The game's work call,
   a synchronous flush and a stream release all call this function. */
void sound_stream_notify(void)
{
    while (notifications) {
        struct sound_packet *p = notifications;
        notifications = p->next;
        if (!notifications)
            notification_tail = &notifications;
        deliver(p);
        free(p);
    }
}

/* The voice starts afresh, after a flush and with a packet that comes later
   than the last one ended. What it plays next has its own gains from its
   first frame and does not glide from what was before (routing.c). The game
   flushes a channel's stream before the channel takes another sound
   (sound_driver_begin_frame) or starts one again (sound_driver_reset_channel). */
static void restart_voice(LPDIRECTSOUNDSTREAM s)
{
    /* A refill on the frame of a flush starts a new sound even if a
       packet ended on that frame. Only play_packets marks a continuation. */
    s->empty_at = UINT64_MAX;
    memset(s->player.past, 0, sizeof(s->player.past));
    s->player.phase = 0;
    s->age = s->envelope_start = s->lfo_start[0] = s->lfo_start[1] = 0;
    s->source_tail = 0;
    memset(&s->filter, 0, sizeof(s->filter));
    s->glide.known = 0;
}

/* Ends what the stream plays now. Gives every packet back as failed, each with
   the bytes that were played, starts the voice afresh and ends a flush that is
   under way. The queue may be empty already. */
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

/* Whether an oscillator changes the stream's pitch as it plays. The present step then does not tell where a packet ends. */
static int pitch_moves(LPDIRECTSOUNDSTREAM s)
{
    return s->lfo[1].dwDelta && s->lfo[1].lPitchModulation;
}

/* The output frames that the first packet still takes, 0 when it is over. Round up as sound_mix_span does. Even a fraction of
   the last sample takes an output frame. */
static uint64_t first_packet_left(LPDIRECTSOUNDSTREAM s)
{
    uint64_t end = s->first->samples.frames * frame_unit;
    return s->player.phase < end ? 1 + (end - s->player.phase - 1) / s->player.step : 0;
}

/* Returns how many frames the mixer can play before it must check this
   stream again, at most FRAMES. Stop at a packet completion or a flush
   that needs a callback so the game can supply the next packet without
   a gap. If the stream has a callback and a packet and is not paused,
   pitch modulation also limits the interval to the end of the current oscillator step. */
unsigned sound_stream_interval(LPDIRECTSOUNDSTREAM s, unsigned frames)
{
    if (!s->callback || !s->first)
        return frames;
    if (s->flushing && s->flush_at > sound_device.frame && s->flush_at - sound_device.frame < frames)
        frames = (unsigned)(s->flush_at - sound_device.frame);
    if (!s->pause) {
        /* a packet's end is then known for one step of the oscillator at a time */
        if (pitch_moves(s))
            frames = sound_modulate(s, frames);
        uint64_t left = first_packet_left(s);
        if (left < frames)
            frames = (unsigned)left;
    }
    return frames;
}

/* Plays the queued packets into SAMPLES, or only moves on in them when that is
   NULL, and gives back those that are over. AT is the device's frame at the
   first sample. Returns the frames played, fewer than FRAMES when the queue ran
   dry or the stream is paused. */
static unsigned play_packets(LPDIRECTSOUNDSTREAM s, struct sound_pair *samples, unsigned frames, uint64_t at)
{
    unsigned count = 0;
    while (s->first && (!s->pause || !s->first->samples.frames)) {
        struct sound_packet *p = s->first;
        uint64_t end = p->samples.frames * frame_unit;
        if (s->player.phase >= end) {
            /* Save the three preceding samples before the game can
               reuse these bytes, even when a fast step skipped them. */
            unsigned n = p->samples.frames < 3 ? (unsigned)p->samples.frames : 3;
            if (n) {
                memmove(s->player.past, s->player.past + n, (3 - n) * sizeof(*s->player.past));
                sound_samples(&s->format, &p->samples, p->samples.frames - n, n, &s->player.block, s->player.past + 3 - n);
            }
            s->player.phase -= end;
            finish_first(s, XMEDIAPACKET_STATUS_SUCCESS, p->samples.bytes);
            s->player.block.data = NULL;
            if (!s->first)
                s->empty_at = at + count;
        } else {
            if (count == frames)
                break;
            count += sound_mix_span(&s->format, &s->player, &p->samples, p->next ? &p->next->samples : NULL,
                                    samples ? samples + count : NULL, frames - count);
        }
    }
    return count;
}

/* Play one oscillator or envelope step. READY counts samples already
   read for this and later steps. At a fixed pitch the resampler can
   fill the rest of the block at once if the packet lasts that long.
   Keep the original steps for filter settling and envelope rounding.
   At a packet end, play just this step so the callback, a possible
   pause and the start of a filter tail all keep their places. */
static unsigned play_step(LPDIRECTSOUNDSTREAM s, struct sound_pair *samples, unsigned frames, uint64_t at,
                          unsigned left, unsigned *ready)
{
    if (!*ready) {
        unsigned read = frames;
        if (samples && frames < left && !pitch_moves(s) && s->first &&
            s->player.phase + left * s->player.step < s->first->samples.frames * frame_unit)
            read = left;
        *ready = play_packets(s, samples, read, at);
    }
    unsigned count = *ready < frames ? *ready : frames;
    *ready -= count;
    /* a sound that ended here still rings in its filter */
    if (samples && !s->first && !s->pause && !s->flushing && count < frames && s->voice.filter.dwMode) {
        memset(samples + count, 0, (frames - count) * sizeof(*samples));
        count = frames;
    }
    if (samples && count) {
        sound_filter_apply(&s->filter, &s->voice.filter, s->format.wave.nChannels, s->cutoff_shift, samples, count);
        sound_shape(s, samples, count, at);
    }
    if (frames)
        s->source_tail = samples && !s->first && sound_filter_tail(&s->filter);
    s->age += count;
    return count;
}

/* Plays FRAMES frames of the stream into MIX, or moves it on in silence when
   MIX is NULL. With no frames it only gives back what is over by now. */
void sound_stream_mix(LPDIRECTSOUNDSTREAM s, struct sound_mix *mix, unsigned frames)
{
    if (!s->first && !s->source_tail)
        return;
    /* a flush that is due in this block cuts it short */
    int expired = s->flushing && s->flush_at <= sound_device.frame + frames;
    if (expired)
        frames = s->flush_at > sound_device.frame ? (unsigned)(s->flush_at - sound_device.frame) : 0;
    /* The oscillators hold still for one step at a time (sound_modulate), so the block is played in such
       parts. Each stream splits the block for itself so its steps do not cut up every other sound.
       During the game's work call, pitch modulation can also shorten the whole device's block for a
       packet callback (sound_stream_interval). */
    struct sound_pair samples[sound_block_frames];
    unsigned count = 0, ready = 0, step, played;
    do {
        step = sound_modulate(s, frames - count);
        played = play_step(s, mix ? samples + count : NULL, step, sound_device.frame + count, frames - count, &ready);
        count += played;
    } while (played == step && count < frames && (s->first || s->source_tail));
    if (mix && count)
        sound_stream_route(s, mix, samples, count);
    if (expired || (s->flushing && !s->first))
        discard_remaining(s);
}

/* Whether a stream plays into BUFFER. The game takes an explicitly requested
   buffer only when it says that it does not play. Positional sounds can share
   a voice (sound_driver_channel_prepare gives a stream its voice). */
int sound_stream_feeds_buffer(LPDIRECTSOUNDBUFFER buffer)
{
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next) {
        if (s->output == buffer && s->count && !s->pause)
            return 1;
    }
    return 0;
}

/* Starts all streams that wait for a common start. */
void sound_stream_sync(void)
{
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next) {
        if (s->pause == DSSTREAMPAUSE_SYNCHPLAYBACK)
            s->pause = DSSTREAMPAUSE_RESUME;
    }
}

/* Releases the stream and returns its packets to the game. A packet callback
   can release the same stream again. CLOSING makes that second call harmless. */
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

/* Returns the packets and frees the stream under the device lock.
   sound_driver_dispose calls this method in slot 1 before it forgets the stream. */
static void METHOD release(LPDIRECTSOUNDSTREAM s)
{
    sound_lock_and_mix();
    sound_stream_release(s);
    sound_unlock();
}

/* The bit that says that a stream plays, or still waits for more of its sound
   (k_stream_playing_status_bit of the game's). The platform's header has the
   other two. */
enum { stream_playing = 1 << 16 };

/* Returns 1 if a packet or a flush of the stream may end within the frames that are due but not mixed yet, and 0 if none does.
   It is always 1 while a packet plays with an oscillator on its pitch. */
static int may_have_ended(LPDIRECTSOUNDSTREAM s)
{
    uint64_t due = sound_frames_due();
    if (s->flushing && s->flush_at <= sound_device.frame + due)
        return 1;
    return s->first && !s->pause && (pitch_moves(s) || first_packet_left(s) <= due);
}

/* Reports whether the stream can take a packet, is paused or is still playing.
   An unpaused stream waiting for more packets still counts as playing until the game
   marks the end of the batch. The game asks some 25 times a picture, and the answer is
   nearly always the same before and after what is due is mixed. */
static HRESULT METHOD status(LPDIRECTSOUNDSTREAM s, DWORD *out)
{
    if (!out)
        return E_FAIL;
    sound_lock_without_mixing();
    if (may_have_ended(s))
        sound_mix_update(0);
    DWORD flags = !s->closing && !s->flushing && s->count < s->capacity ? DSSTREAMSTATUS_READY : 0;
    if (s->pause)
        flags |= DSSTREAMSTATUS_PAUSED;
    else if (s->count || !s->end_of_segment)
        flags |= stream_playing;
    *out = flags;
    sound_unlock();
    return S_OK;
}

/* Takes a packet into the queue (sound_stream_update). The description is a
   local of the caller's and is copied. The samples and the words for the
   packet's state stay the game's, and are touched only if it is taken.
   Returns S_OK if the packet is taken. Returns E_FAIL if IN or its sample
   buffer is NULL or OUT is not NULL. Only a cached ADPCM chunk may
   contain no whole frame. On refusal the game would keep trying that
   chunk. Queue it so its callback unlocks it in order, even in a pause.
   It also returns E_FAIL if the stream is closing or flushing, the queue
   is full or there is no memory. */
static HRESULT METHOD submit(LPDIRECTSOUNDSTREAM s, XMEDIAPACKET *in, XMEDIAPACKET *out)
{
    if (!in || out || !PORT_LOAD(LPVOID, in->pvBuffer))
        return E_FAIL;
    sound_lock_and_mix();
    struct sound_span samples = sound_span(&s->format, PORT_LOAD(LPVOID, in->pvBuffer), in->dwMaxSize);
    int chunk = s->format.samples_per_block && s->callback && PORT_LOAD(HANDLE, in->hCompletionEvent);
    if (s->closing || s->flushing || s->count >= s->capacity || (!samples.frames && !chunk)) {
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
    if (s->last) {
        s->last->samples.following = &p->samples;
        s->last->next = p;
    } else {
        /* At the very frame where the last packet ended this one goes on from it, with the part of a frame
           that was left over. Later than that it is a new start. */
        if (s->empty_at != sound_device.frame) {
            restart_voice(s);
            /* The buffer that the stream plays into forgets its gains too. The game gives a new sound the voice of
               one that has ended. That voice may still sound for half a second behind a wall, and would glide from
               the old sound's place to the new one's. A buffer that another stream still plays into keeps its gains. */
            if (s->output && !sound_stream_feeds_buffer(s->output))
                s->output->glide.known = 0;
        }
        s->source_tail = 0;
        s->first = p;
    }
    s->last = p;
    ++s->count;
    s->end_of_segment = 0;
    /* A fast voice can already be past the end of a short packet. Return
       it now unless paused. An empty chunk never waits for playback. */
    if (s->player.phase >= samples.frames * frame_unit && s->first == p)
        sound_stream_mix(s, NULL, 0);
    sound_unlock();
    return S_OK;
}

/* Marks the end of what was handed on so far: when that is played the stream
   says that it has played out. More can come at any time (sound_stream_update). */
static void METHOD discontinuity(LPDIRECTSOUNDSTREAM s)
{
    STORE(s->end_of_segment, 1);
}

/* Gives all packets back before it returns. The caller then releases the
   stream's chunks. Failed packets do not prompt sound_driver_stream_callback
   to hand on more. sound_driver_channel_halt also sets the flushing flag
   to prevent refills from pending successful completions. */
static void METHOD flush(LPDIRECTSOUNDSTREAM s)
{
    sound_lock_and_mix();
    discard_remaining(s);
    sound_stream_notify();
    sound_unlock();
}

PORT_MAC_SLOT(void, release, (LPDIRECTSOUNDSTREAM s), (s))
PORT_MAC_SLOT(HRESULT, status, (LPDIRECTSOUNDSTREAM s, DWORD *out), (s, out))
PORT_MAC_SLOT(HRESULT, submit, (LPDIRECTSOUNDSTREAM s, XMEDIAPACKET *in, XMEDIAPACKET *out), (s, in, out))
PORT_MAC_SLOT(void, discontinuity, (LPDIRECTSOUNDSTREAM s), (s))
PORT_MAC_SLOT(void, flush, (LPDIRECTSOUNDSTREAM s), (s))

/* The table of the methods, by the places that the game's compiled calls take
   them from. It calls none at places zero and two. */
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

/* Gives a new stream the methods that the game calls. */
static void set_methods(LPDIRECTSOUNDSTREAM s)
{
#ifdef __aarch64__
    /* The game's table has four bytes for each method. It is complete
       before any other thread can see the stream. */
    s->methods = PORT_STORE(s->slots);
    s->slots[1] = PORT_STORE(PORT_CALL_SLOT(release));
    s->slots[3] = PORT_STORE(PORT_CALL_SLOT(status));
    s->slots[4] = PORT_STORE(PORT_CALL_SLOT(submit));
    s->slots[5] = PORT_STORE(PORT_CALL_SLOT(discontinuity));
    s->slots[6] = PORT_STORE(PORT_CALL_SLOT(flush));
#else
    s->methods = &methods;
#endif
}

/* Creates a stream and puts it in OUT on success. Returns S_OK on success
   or E_FAIL on failure. On failure, OUT holds NULL if supplied.
   sound_driver_create_channel supplies the format, room for two packets
   and a completion callback that receives the channel number. */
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
    set_methods(s);
    sound_copy_format(&s->format, PORT_LOAD(LPWAVEFORMATEX, desc->lpwfxFormat));
    if (!sound_format_supported(&s->format)) {
        free(s);
        return E_FAIL;
    }
    s->pitch = sound_format_pitch(&s->format);
    s->player.step = sound_rate(s->pitch);
    s->previous_amplitude = s->amplitude = 1;
    s->callback = PORT_LOAD(port_dsstream_callback, desc->lpfnCallback);
    s->context = PORT_LOAD(LPVOID, desc->lpvContext);
    s->flags = desc->dwFlags;
    if (!(s->flags & DSBCAPS_CTRL3D))
        s->voice.headroom = 600; /* sound_stream_create sets it to zero */
    s->capacity = desc->dwMaxAttachedPackets;
    s->end_of_segment = 1;
    sound_lock_and_mix();
    s->next = sound->streams;
    sound->streams = s;
    *out = PORT_STORE(s);
    sound_unlock();
    return S_OK;
}

/* Pauses the stream, resumes it or has it wait for a common start (sound_stream_sync).
   PAUSE is one of the DSSTREAMPAUSE_ values. sound_driver_reset_channel pauses a stream, and
   sound_driver_synchronize_controller_streams has some wait for the common start. */
ENTRY(IDirectSoundStream_Pause, 8);
void WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM s, DWORD pause)
{
    /* not a STORE: the sound stops or goes on at this very frame */
    sound_lock_without_mixing();
    if (s->pause != pause) {
        sound_mix_update(0);
        s->pause = pause;
    }
    sound_unlock();
}

/* Schedules a flush that lets the envelope fall while queued packets play.
   sound_stream_flush always supplies time zero and both flags.
   Packets that finish during the fall complete normally. The flush ends
   when the queue empties or the fall ends, whichever comes first.
   Any packets left at the end of the fall come back as failed. With
   no fall, the next mix returns them. The game's work call delivers
   pending callbacks. A release of R units holds the initial level
   in chip frame zero. The gain glides in each following frame until
   the flush cuts the sound at 15 R (sound_stream_set_envelope, modulation.c). */
ENTRY(IDirectSoundStream_FlushEx, 16);
void WINAPI IDirectSoundStream_FlushEx(LPDIRECTSOUNDSTREAM s, __int64 time, DWORD flags)
{
    sound_lock_and_mix();
    s->end_of_segment = 1;
    if (s->first && !s->flushing) {
        uint64_t ticks = flags & DSSTREAMFLUSHEX_ENVELOPE ? s->envelope.dwRelease : 0;
        s->release_gain = sound_attack_gain(s, s->age);
        s->release_frames = ticks * sound_release_frames;
        s->flush_at = sound_device.frame + s->release_frames;
        s->flushing = 1;
        if (!ticks)
            sound_device.flush_due = 1;
    } else if (!s->first) {
        restart_voice(s);
    }
    sound_unlock();
}

/* Writes the number of bins and each bin with its level into OUT. The rest of the record is zero.
   sound_driver_channel_update looks at the present list of bins before it changes the levels. */
ENTRY(IDirectSoundStream_GetVoiceProperties, 8);
void WINAPI IDirectSoundStream_GetVoiceProperties(LPDIRECTSOUNDSTREAM s, DSVOICEPROPS *out)
{
    sound_voice_properties(&s->voice, out);
}

/* The stream's own volume, beside those of its bins (sound_driver_channel_update). */
ENTRY(IDirectSoundStream_SetVolume, 8);
void WINAPI IDirectSoundStream_SetVolume(LPDIRECTSOUNDSTREAM s, LONG value)
{
    sound_set_volume(&s->voice, value);
}

/* Sets the stream's pitch and the rate at which it reads samples.
   Pitch zero means 48,000 samples a second regardless of the format's
   own rate. An octave takes 4,096 steps (sound_driver_channel_update
   and sound_driver_channel_playback_rate). */
ENTRY(IDirectSoundStream_SetPitch, 8);
void WINAPI IDirectSoundStream_SetPitch(LPDIRECTSOUNDSTREAM s, LONG pitch)
{
    sound_lock_and_mix_if_step_due();
    s->pitch = pitch;
    s->player.step = sound_rate(pitch);
    sound_unlock();
}

/* Sets the stream's headroom. A NULL stream is allowed because
   sound_stream_create makes this call even when stream creation fails. */
ENTRY(IDirectSoundStream_SetHeadroom, 8);
void WINAPI IDirectSoundStream_SetHeadroom(LPDIRECTSOUNDSTREAM s, DWORD value)
{
    if (s)
        STORE(s->voice.headroom, value);
}

/* The whole list anew, when a bin or its place in the list changes. */
ENTRY(IDirectSoundStream_SetMixBins, 8);
void WINAPI IDirectSoundStream_SetMixBins(LPDIRECTSOUNDSTREAM s, const DSMIXBINS *bins)
{
    sound_set_bins(&s->voice, bins);
}

/* New levels for the bins that are in the list. */
ENTRY(IDirectSoundStream_SetMixBinVolumes, 8);
void WINAPI IDirectSoundStream_SetMixBinVolumes(LPDIRECTSOUNDSTREAM s, const DSMIXBINS *bins)
{
    sound_set_levels(&s->voice, bins);
}

/* Sets the voice's filter, or none: its mode, its Q and its four coefficients
   (sound_driver_apply_channel_effects). A change of mode clears what the filter
   keeps of the samples before. */
ENTRY(IDirectSoundStream_SetFilter, 8);
void WINAPI IDirectSoundStream_SetFilter(LPDIRECTSOUNDSTREAM s, const DSFILTERDESC *filter)
{
    sound_lock_without_mixing();
    if (memcmp(&s->voice.filter, filter, sizeof(*filter))) {
        sound_mix_if_step_due();
        if (filter->dwMode != s->voice.filter.dwMode)
            memset(&s->filter, 0, sizeof(s->filter));
        s->voice.filter = *filter;
    }
    sound_unlock();
}

/* Sets and restarts the selected oscillator (sound_driver_apply_channel_effects).
   Oscillator 0 changes the filter's cutoff frequency and the level.
   Oscillator 1 changes the pitch. Restarting oscillator 1 restores the pitch
   the game set until the oscillator changes it again. */
ENTRY(IDirectSoundStream_SetLFO, 8);
void WINAPI IDirectSoundStream_SetLFO(LPDIRECTSOUNDSTREAM s, const DSLFODESC *lfo)
{
    if (lfo->dwLFO < 2) {
        sound_lock_and_mix_if_step_due();
        s->lfo[lfo->dwLFO] = *lfo;
        s->lfo_start[lfo->dwLFO] = s->age;
        if (lfo->dwLFO == 1)
            s->player.step = sound_rate(s->pitch);
        sound_unlock();
    }
}

/* Sets the stream's envelope (sound_stream_set_envelope). The rise starts
   again when its length or the envelope mode changes. A change to the
   release alone leaves the rise in progress. */
ENTRY(IDirectSoundStream_SetEG, 8);
void WINAPI IDirectSoundStream_SetEG(LPDIRECTSOUNDSTREAM s, const DSENVELOPEDESC *envelope)
{
    sound_lock_without_mixing();
    if (memcmp(&s->envelope, envelope, sizeof(*envelope))) {
        sound_mix_if_step_due();
        if (envelope->dwAttack != s->envelope.dwAttack || envelope->dwMode != s->envelope.dwMode)
            s->envelope_start = s->age;
        s->envelope = *envelope;
    }
    sound_unlock();
}

/* The voice's buffer that the stream plays into, or NULL for none
   (sound_driver_channel_prepare). */
ENTRY(IDirectSoundStream_SetOutputBuffer, 8);
void WINAPI IDirectSoundStream_SetOutputBuffer(LPDIRECTSOUNDSTREAM s, LPDIRECTSOUNDBUFFER b)
{
    b = PORT_MAC_OBJECT(b);
    STORE(s->output, b);
}
