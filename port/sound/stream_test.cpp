/* Test the stream calls the game makes. Start with queue_checks for the
   two-packet queue, the callback that submits another packet, pauses and
   both kinds of flush. Then see voice_checks for pitch, voice settings
   and a stream that plays into a buffer. */
#include "checks.h"

/* This bit marks an unpaused stream as playing while it has packets or
   waits for more. Once the last packet finishes, Discontinuity tells
   the device that no more packets follow (stream.c). */
static const DWORD stream_playing = 1ul << 16;

struct completions {
    LPDIRECTSOUNDSTREAM stream;
    unsigned count;
    HANDLE tokens[8];
    DWORD results[8];
    XMEDIAPACKET refill;
    bool refill_ok;
};

/* The game's function for a packet that is over. At the second packet's end it
   hands on another. */
static void WINAPI complete(void *context, void *token, DWORD result)
{
    completions *log = (completions *)context;
    if (log->count < 8) {
        log->tokens[log->count] = token;
        log->results[log->count++] = result;
    }
    if (token == (HANDLE)2 && result == XMEDIAPACKET_STATUS_SUCCESS) {
        log->refill_ok = SUCCEEDED(log->stream->Process(&log->refill, NULL));
        log->stream->Discontinuity();
    }
}

/* A stream of two packets at most, 100 ms each, and what the device wrote of
   them: the third is the one that the callback of the second submits. */
struct queue {
    LPDIRECTSOUNDSTREAM stream;
    completions log;
    BYTE samples[400];
    DWORD done[3], state[3];
    XMEDIAPACKET packet;
};

static void work_after(DWORD ms)
{
    test_advance(ms);
    DirectSoundDoWork();
}

/* Check that the device refuses a stream with no room for a packet.
   Then open the queue's stream and prepare its refill packet. Return
   true if the queue's stream opens. */
static bool open_queue(LPDIRECTSOUND sound, queue *q)
{
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 2, 1000, 4000, 4, 16, 0};
    DSSTREAMDESC invalid = {};
    invalid.lpwfxFormat = &wave;
    LPDIRECTSOUNDSTREAM rejected = (LPDIRECTSOUNDSTREAM)1;
    CHECK(IDirectSound_CreateSoundStream, FAILED(IDirectSound_CreateSoundStream(sound, &invalid, &rejected, NULL)) &&
          !rejected);
    q->stream = q->log.stream = open_stream(sound, &wave, 2, complete, &q->log);
    wave.nAvgBytesPerSec = 100; /* the stream has a copy of its own */
    q->samples[0] = 7;
    for (unsigned i = 0; i < 3; ++i) {
        q->done[i] = 999;
        q->state[i] = 33;
    }
    q->log.refill = (XMEDIAPACKET){q->samples, 400, q->done + 2, q->state + 2, (HANDLE)3, NULL};
    return q->stream != NULL;
}

/* Two packets fill the queue, and the first is over at its 100th
   millisecond. */
static void fill(queue *q)
{
    LPDIRECTSOUNDSTREAM s = q->stream;
    const DWORD *done = q->done, *state = q->state;
    q->packet = (XMEDIAPACKET){q->samples, 400, q->done, q->state, (HANDLE)1, NULL};
    CHECK(stream.GetStatus, stream_status(s) == DSSTREAMSTATUS_READY);
    CHECK(stream.Process, SUCCEEDED(s->Process(&q->packet, NULL)) && !done[0] &&
          state[0] == XMEDIAPACKET_STATUS_PENDING);
    s->Discontinuity();
    q->packet = (XMEDIAPACKET){q->samples, 400, q->done + 1, q->state + 1, (HANDLE)2, NULL};
    CHECK(stream.Process, SUCCEEDED(s->Process(&q->packet, NULL)));
    s->Discontinuity();
    CHECK(stream.Discontinuity, state[0] == XMEDIAPACKET_STATUS_PENDING &&
          state[1] == XMEDIAPACKET_STATUS_PENDING && !q->log.count);
    CHECK(stream.GetStatus, stream_status(s) == stream_playing);
    CHECK(stream.Process, FAILED(s->Process(&q->log.refill, NULL)) && done[2] == 999 && state[2] == 33);
    memset(&q->packet, 0, sizeof(q->packet));   /* the queue has copies of its own */
    work_after(99);
    CHECK(stream.Process, !q->log.count && state[0] == XMEDIAPACKET_STATUS_PENDING);
    work_after(1);
    CHECK(stream.Process, done[0] == 400 && state[0] == XMEDIAPACKET_STATUS_SUCCESS && q->log.count == 1 &&
          q->log.tokens[0] == (HANDLE)1 && q->log.results[0] == XMEDIAPACKET_STATUS_SUCCESS);
    CHECK(stream.GetStatus, stream_status(s) == (DSSTREAMSTATUS_READY | stream_playing));
}

/* A pause of four seconds in the second packet. The callback at its end
   submits the third. */
static void pause_and_refill(queue *q)
{
    LPDIRECTSOUNDSTREAM s = q->stream;
    const DWORD *done = q->done, *state = q->state;
    s->Pause(DSSTREAMPAUSE_PAUSE);
    work_after(4000);
    CHECK(IDirectSoundStream_Pause, stream_status(s) == (DSSTREAMSTATUS_PAUSED | DSSTREAMSTATUS_READY) && !done[1]);
    s->Pause(DSSTREAMPAUSE_RESUME);
    work_after(99);
    CHECK(IDirectSoundStream_Pause, q->log.count == 1);
    work_after(1);
    CHECK(stream.Process, q->log.count == 2 && q->log.tokens[1] == (HANDLE)2 && q->log.refill_ok &&
          state[2] == XMEDIAPACKET_STATUS_PENDING && state[1] == XMEDIAPACKET_STATUS_SUCCESS && done[1] == 400);
    work_after(100);
    CHECK(stream.Discontinuity, q->log.count == 3 && q->log.tokens[2] == (HANDLE)3 && done[2] == 400 &&
          state[2] == XMEDIAPACKET_STATUS_SUCCESS && stream_status(s) == DSSTREAMSTATUS_READY && q->samples[0] == 7);
}

/* A flush gives the packet back at once with what it played. */
static void flush_at_once(queue *q)
{
    LPDIRECTSOUNDSTREAM s = q->stream;
    q->packet = (XMEDIAPACKET){q->samples, 400, q->done, q->state, (HANDLE)4, NULL};
    s->Process(&q->packet, NULL);
    test_advance(25);
    s->Flush();
    CHECK(stream.Flush, q->log.count == 4 && q->log.tokens[3] == (HANDLE)4 && (LONG)q->state[0] < 0 &&
          q->state[0] != XMEDIAPACKET_STATUS_PENDING && q->done[0] == 100 && q->log.results[3] == q->state[0]);
    s->Flush();
    CHECK(stream.Flush, q->log.count == 4 && stream_status(s) == DSSTREAMSTATUS_READY);
}

/* A flush with the envelope plays the release first: 3 steps of 512 frames,
   which are 32 ms. */
static void flush_with_release(queue *q)
{
    LPDIRECTSOUNDSTREAM s = q->stream;
    const DWORD *done = q->done, *state = q->state;
    DSENVELOPEDESC env = {};
    env.dwEG = DSEG_AMPLITUDE;
    env.dwMode = DSEG_MODE_ATTACK;
    env.dwSustain = 255;
    env.dwRelease = 3;
    IDirectSoundStream_SetEG(s, &env);
    CHECK(IDirectSoundStream_SetEG, !memcmp(test_envelope(s), &env, sizeof(env)));
    s->Process(&q->packet, NULL);
    IDirectSoundStream_FlushEx(s, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    CHECK(IDirectSoundStream_FlushEx, state[0] == XMEDIAPACKET_STATUS_PENDING && q->log.count == 4);
    work_after(31);
    CHECK(IDirectSoundStream_FlushEx, !(stream_status(s) & DSSTREAMSTATUS_READY) && q->log.count == 4);
    work_after(1);
    CHECK(IDirectSoundStream_FlushEx, q->log.count == 5 && done[0] == 128 && (LONG)state[0] < 0 &&
          state[0] != XMEDIAPACKET_STATUS_PENDING && stream_status(s) == DSSTREAMSTATUS_READY);
}

static void queue_checks(LPDIRECTSOUND sound)
{
    queue q = {};
    test_clock(5);
    if (!open_queue(sound, &q))
        return;
    fill(&q);
    pause_and_refill(&q);
    flush_at_once(&q);
    flush_with_release(&q);
    q.stream->Process(&q.packet, NULL);
    q.stream->Release();
    CHECK(stream.Release, test_stream_count() == 0 && q.log.count == 6 && !q.done[0] && q.log.results[5] == q.state[0]);
}

/* The game's packed samples, whose pitch changes in the middle. */
static void change_pitch(LPDIRECTSOUNDSTREAM s)
{
    BYTE samples[3600] = {};
    DWORD size = 0, state = 99;
    XMEDIAPACKET p = {samples, sizeof(samples), &size, &state, NULL, NULL};
    s->Process(&p, NULL);
    test_advance(100);
    /* An octave above 48,000: the 1,990 samples left of 6,400 take 995 frames, 20.7 ms. */
    s->SetPitch(4096);
    CHECK(IDirectSoundStream_SetPitch, test_pitch(s) == 4096);
    work_after(20);
    CHECK(IDirectSoundStream_SetPitch, !size && state == XMEDIAPACKET_STATUS_PENDING);
    work_after(1);
    CHECK(IDirectSoundStream_SetPitch, size == sizeof(samples) && state == XMEDIAPACKET_STATUS_SUCCESS);

    CHECK(stream.GetStatus, stream_status(s) == (DSSTREAMSTATUS_READY | stream_playing));
    s->Discontinuity();
    CHECK(stream.Discontinuity, stream_status(s) == DSSTREAMSTATUS_READY);
}

/* The voice's settings, each read back. */
static void set_voice(LPDIRECTSOUNDSTREAM s)
{
    DSMIXBINVOLUMEPAIR pairs[] = {{11, 0}, {4, -600}, {11, -3}};
    DSMIXBINS bins = {3, pairs};
    s->SetMixBins(&bins);
    pairs[2].dwMixBin = 5;
    DSVOICEPROPS props;
    enum { pair_count, first_bin, first_volume, second_bin, second_volume, third_bin, third_volume,
           last_word = sizeof(props.port_unknown00) / sizeof(props.port_unknown00[0]) - 1 };
    s->GetVoiceProperties(&props);
    CHECK(IDirectSoundStream_SetMixBins, props.port_unknown00[pair_count] == 3 && props.port_unknown00[third_bin] == 11 &&
          (LONG)props.port_unknown00[third_volume] == -3);
    DSMIXBINVOLUMEPAIR level = {11, -7200};
    bins = (DSMIXBINS){1, &level};
    IDirectSoundStream_SetMixBinVolumes(s, &bins);
    memset(&props, 0xff, sizeof(props));
    s->GetVoiceProperties(&props);
    CHECK(IDirectSoundStream_SetMixBinVolumes, (LONG)props.port_unknown00[first_volume] == -7200 &&
          (LONG)props.port_unknown00[third_volume] == -7200 && (LONG)props.port_unknown00[second_volume] == -600);
    CHECK(IDirectSoundStream_GetVoiceProperties, props.port_unknown00[pair_count] == 3 &&
          props.port_unknown00[second_bin] == 4 && props.port_unknown00[last_word] == 0);
    s->SetVolume(-6400);
    CHECK(IDirectSoundStream_SetVolume, test_stream_voice(s)->volume == -6400);
    IDirectSoundStream_SetHeadroom(s, 5);
    CHECK(IDirectSoundStream_SetHeadroom, test_stream_voice(s)->headroom == 5);
    DSFILTERDESC filter = {DSFILTER_MODE_PARAMEQ, 6, {1, 2, 3, 4}};
    s->SetFilter(&filter);
    CHECK(IDirectSoundStream_SetFilter, !memcmp(&filter, &test_stream_voice(s)->filter, sizeof(filter)));
    DSLFODESC lfo0 = {0, 7, 11, 0, -21, 20}, lfo1 = {1, 2, 3, -30, 0, 0};
    s->SetLFO(&lfo0);
    s->SetLFO(&lfo1);
    CHECK(IDirectSoundStream_SetLFO, !memcmp(&lfo0, test_lfo(s, 0), sizeof(lfo0)) &&
          !memcmp(&lfo1, test_lfo(s, 1), sizeof(lfo1)));
}

/* A buffer that a stream plays into goes on as long as the stream does. The
   stream lets go of it when the buffer is given back. */
static void play_into_buffer(LPDIRECTSOUND sound, LPDIRECTSOUNDSTREAM s)
{
    static BYTE samples[3600];
    DWORD size = 0;
    XMEDIAPACKET p = {samples, sizeof(samples), &size, NULL, NULL, NULL};
    DSBUFFERDESC desc = buffer_desc(NULL, 0);
    desc.dwFlags = DSBCAPS_MIXIN;
    LPDIRECTSOUNDBUFFER b;
    sound->CreateSoundBuffer(&desc, &b, NULL);
    s->SetOutputBuffer(b);
    CHECK(IDirectSoundStream_SetOutputBuffer, test_output(s) == b);
    s->Pause(DSSTREAMPAUSE_PAUSE);
    s->Process(&p, NULL);
    CHECK(IDirectSoundBuffer_GetStatus, !buffer_status(b));
    s->Pause(DSSTREAMPAUSE_RESUME);
    CHECK(IDirectSoundStream_SetOutputBuffer, buffer_status(b) == DSBSTATUS_PLAYING);
    test_advance(1000);
    CHECK(IDirectSoundBuffer_GetStatus, !buffer_status(b) && size == sizeof(samples));
    IDirectSoundStream_FlushEx(s, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    CHECK(IDirectSoundStream_FlushEx, stream_status(s) == DSSTREAMSTATUS_READY);
    s->SetOutputBuffer(NULL);
    CHECK(IDirectSoundStream_SetOutputBuffer, !test_output(s));
    s->SetOutputBuffer(b);
    IDirectSoundBuffer_Release(b);
    CHECK(IDirectSoundBuffer_Release, !test_output(s));
}

static void voice_checks(LPDIRECTSOUND sound)
{
    enum { rate = 44100, frames_per_block = 64, block_bytes = 36 };
    XBOXADPCMWAVEFORMAT format = {{WAVE_FORMAT_XBOX_ADPCM, 1, rate, block_bytes * (rate / frames_per_block),
                                   block_bytes, 4, sizeof(WORD)}, frames_per_block};
    LPDIRECTSOUNDSTREAM s = open_stream(sound, &format.wfx, 2);
    if (!s)
        return;
    change_pitch(s);
    set_voice(s);
    play_into_buffer(sound, s);
    s->Release();
}

int main()
{
    LPDIRECTSOUND sound = open_device();
    if (!sound)
        return finish();
    queue_checks(sound);
    voice_checks(sound);
    IDirectSound_Release(sound);
    return finish();
}
