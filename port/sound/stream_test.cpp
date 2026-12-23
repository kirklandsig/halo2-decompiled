/* Game-side packet queue, callback reentry, clock rate, flush and setting checks. */
#include "checks.h"

struct completions {
    LPDIRECTSOUNDSTREAM stream;
    unsigned count;
    HANDLE tokens[8];
    DWORD results[8];
    XMEDIAPACKET refill;
    bool refill_ok;
};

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

static void queue_checks(LPDIRECTSOUND sound)
{
    test_clock(5);
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 2, 1000, 4000, 4, 16, 0};
    completions log = {};
    DSSTREAMDESC invalid = {};
    invalid.lpwfxFormat = &wave;
    LPDIRECTSOUNDSTREAM rejected = (LPDIRECTSOUNDSTREAM)1;
    CHECK(IDirectSound_CreateSoundStream, FAILED(IDirectSound_CreateSoundStream(sound, &invalid, &rejected, NULL)) &&
          !rejected);
    LPDIRECTSOUNDSTREAM s = open_stream(sound, &wave, 2, complete, &log);
    if (!s) return;
    log.stream = s;
    wave.nAvgBytesPerSec = 100;
    BYTE samples[400] = {7};
    DWORD done[3] = {999, 999, 999}, state[3] = {33, 33, 33};
    XMEDIAPACKET packet = {samples, 400, done, state, (HANDLE)1, NULL};
    log.refill = (XMEDIAPACKET){samples, 400, done + 2, state + 2, (HANDLE)3, NULL};
    CHECK(stream.GetStatus, stream_status(s) == DSSTREAMSTATUS_READY);
    CHECK(stream.Process, SUCCEEDED(s->Process(&packet, NULL)) && !done[0] &&
          state[0] == XMEDIAPACKET_STATUS_PENDING);
    s->Discontinuity();
    packet.pdwStatus = state + 1;
    packet.pdwCompletedSize = done + 1;
    packet.hCompletionEvent = (HANDLE)2;
    CHECK(stream.Process, SUCCEEDED(s->Process(&packet, NULL)));
    s->Discontinuity();
    CHECK(stream.Discontinuity, state[0] == XMEDIAPACKET_STATUS_PENDING &&
          state[1] == XMEDIAPACKET_STATUS_PENDING && !log.count);
    CHECK(stream.GetStatus, stream_status(s) == (1ul << 16));
    CHECK(stream.Process, FAILED(s->Process(&log.refill, NULL)) && done[2] == 999 && state[2] == 33);
    memset(&packet, 0, sizeof(packet));
    test_advance(99);
    DirectSoundDoWork();
    CHECK(stream.Process, !log.count && state[0] == XMEDIAPACKET_STATUS_PENDING);
    test_advance(1);
    DirectSoundDoWork();
    CHECK(stream.Process, done[0] == 400 && state[0] == XMEDIAPACKET_STATUS_SUCCESS && log.count == 1 &&
          log.tokens[0] == (HANDLE)1 && log.results[0] == XMEDIAPACKET_STATUS_SUCCESS);
    CHECK(stream.GetStatus, stream_status(s) == (DSSTREAMSTATUS_READY | (1ul << 16)));

    s->Pause(DSSTREAMPAUSE_PAUSE);
    test_advance(4000);
    DirectSoundDoWork();
    CHECK(IDirectSoundStream_Pause, stream_status(s) == (DSSTREAMSTATUS_PAUSED | DSSTREAMSTATUS_READY) && !done[1]);
    s->Pause(DSSTREAMPAUSE_RESUME);
    test_advance(99);
    DirectSoundDoWork();
    CHECK(IDirectSoundStream_Pause, log.count == 1);
    test_advance(1);
    DirectSoundDoWork();
    CHECK(stream.Process, log.count == 2 && log.tokens[1] == (HANDLE)2 && log.refill_ok &&
          state[2] == XMEDIAPACKET_STATUS_PENDING && state[1] == 0 && done[1] == 400);
    test_advance(100);
    DirectSoundDoWork();
    CHECK(stream.Discontinuity, log.count == 3 && log.tokens[2] == (HANDLE)3 && done[2] == 400 &&
          state[2] == 0 && stream_status(s) == DSSTREAMSTATUS_READY && samples[0] == 7);

    packet = (XMEDIAPACKET){samples, 400, done, state, (HANDLE)4, NULL};
    s->Process(&packet, NULL);
    test_advance(25);
    s->Flush();
    CHECK(stream.Flush, log.count == 4 && log.tokens[3] == (HANDLE)4 && (LONG)state[0] < 0 &&
          state[0] != XMEDIAPACKET_STATUS_PENDING && done[0] == 100 && log.results[3] == state[0]);
    s->Flush();
    CHECK(stream.Flush, log.count == 4 && stream_status(s) == DSSTREAMSTATUS_READY);

    DSENVELOPEDESC env = {};
    env.dwEG = DSEG_AMPLITUDE;
    env.dwMode = DSEG_MODE_ATTACK;
    env.dwSustain = 255;
    env.dwRelease = 3;
    IDirectSoundStream_SetEG(s, &env);
    CHECK(IDirectSoundStream_SetEG, !memcmp(test_envelope(s), &env, sizeof(env)));
    s->Process(&packet, NULL);
    IDirectSoundStream_FlushEx(s, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    CHECK(IDirectSoundStream_FlushEx, state[0] == XMEDIAPACKET_STATUS_PENDING && log.count == 4);
    test_advance(31);
    DirectSoundDoWork();
    CHECK(IDirectSoundStream_FlushEx, !(stream_status(s) & DSSTREAMSTATUS_READY) && log.count == 4);
    test_advance(1);
    DirectSoundDoWork();
    CHECK(IDirectSoundStream_FlushEx, log.count == 5 && done[0] == 128 && (LONG)state[0] < 0 &&
          state[0] != XMEDIAPACKET_STATUS_PENDING && stream_status(s) == DSSTREAMSTATUS_READY);
    s->Process(&packet, NULL);
    s->Release();
    CHECK(stream.Release, test_stream_count() == 0 && log.count == 6 && !done[0] && log.results[5] == state[0]);
}

static void format_and_voice_checks(LPDIRECTSOUND sound)
{
    XBOXADPCMWAVEFORMAT format = {{WAVE_FORMAT_XBOX_ADPCM, 1, 44100, 36 * 689, 36, 4, 2}, 64};
    LPDIRECTSOUNDSTREAM s = open_stream(sound, &format.wfx, 2);
    if (!s) return;
    BYTE samples[3600] = {};
    DWORD size = 0, state = 99;
    XMEDIAPACKET p = {samples, sizeof(samples), &size, &state, NULL, NULL};
    s->Process(&p, NULL);
    test_advance(100);
    /* An octave above 48,000: the 1,990 samples left of 6,400 take 995 frames, 20.7 ms. */
    s->SetPitch(4096);
    CHECK(IDirectSoundStream_SetPitch, test_pitch(s) == 4096);
    test_advance(20);
    DirectSoundDoWork();
    CHECK(IDirectSoundStream_SetPitch, !size && state == XMEDIAPACKET_STATUS_PENDING);
    test_advance(1);
    DirectSoundDoWork();
    CHECK(IDirectSoundStream_SetPitch, size == 3600 && state == 0);

    CHECK(stream.GetStatus, stream_status(s) == (DSSTREAMSTATUS_READY | (1ul << 16)));
    s->Discontinuity();
    CHECK(stream.Discontinuity, stream_status(s) == DSSTREAMSTATUS_READY);

    DSMIXBINVOLUMEPAIR pairs[] = {{11, 0}, {4, -600}, {11, -3}};
    DSMIXBINS bins = {3, pairs};
    s->SetMixBins(&bins);
    pairs[2].dwMixBin = 5;
    DSVOICEPROPS props;
    s->GetVoiceProperties(&props);
    CHECK(IDirectSoundStream_SetMixBins, props.port_unknown00[0] == 3 && props.port_unknown00[5] == 11 &&
          (LONG)props.port_unknown00[6] == -3);
    DSMIXBINVOLUMEPAIR level = {11, -7200};
    bins = (DSMIXBINS){1, &level};
    IDirectSoundStream_SetMixBinVolumes(s, &bins);
    memset(&props, 0xff, sizeof(props));
    s->GetVoiceProperties(&props);
    CHECK(IDirectSoundStream_SetMixBinVolumes, (LONG)props.port_unknown00[2] == -7200 &&
          (LONG)props.port_unknown00[6] == -7200 && (LONG)props.port_unknown00[4] == -600);
    CHECK(IDirectSoundStream_GetVoiceProperties, props.port_unknown00[0] == 3 &&
          props.port_unknown00[3] == 4 && props.port_unknown00[22] == 0);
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
    s->Release();
}

int main()
{
    LPDIRECTSOUND sound = open_device();
    if (!sound) return finish();
    queue_checks(sound);
    format_and_voice_checks(sound);
    IDirectSound_Release(sound);
    return finish();
}
