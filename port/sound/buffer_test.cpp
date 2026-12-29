/* Tests the game's calls on a sound buffer (buffer.c): making it, locking its samples, playing it on the
   test's clock, and its bins, filter and source settings. Start at main at the end. */
#include "checks.h"

/* Creates a buffer of 1,000 bytes and checks that it keeps its own copy of the list of bins.
   Returns NULL if the device gives no buffer. */
static LPDIRECTSOUNDBUFFER make_buffer(LPDIRECTSOUND sound)
{
    static WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 1, 1000, 2000, 2, 16, 0};
    DSBUFFERDESC desc = buffer_desc(&wave, 1000);
    DSMIXBINVOLUMEPAIR pair = {14, -40};
    DSMIXBINS bins = {1, &pair};
    desc.lpMixBins = &bins;
    LPDIRECTSOUNDBUFFER b = NULL;
    LPDIRECTSOUNDBUFFER rejected = (LPDIRECTSOUNDBUFFER)1;
    CHECK(IDirectSound_CreateSoundBuffer, FAILED(sound->CreateSoundBuffer(NULL, &rejected, NULL)) && !rejected);
    HRESULT hr = sound->CreateSoundBuffer(&desc, &b, NULL);
    CHECK(IDirectSound_CreateSoundBuffer, SUCCEEDED(hr) && b && test_buffer_count() == 1);
    if (!b)
        return NULL;
    DSVOICEPROPS properties;
    pair.lVolume = -1;
    b->GetVoiceProperties(&properties);
    CHECK(IDirectSound_CreateSoundBuffer, properties.aMixBinVolumePairs[0].dwMixBin == 14 &&
          properties.aMixBinVolumePairs[0].lVolume == -40);
    wave.nBlockAlign = 4;  /* A buffer that kept this pointer would advance four bytes per ms instead of two. */
    return b;
}

/* Checks which spans a lock returns, including a lock that wraps around the buffer.
   Writes the low byte of each byte's offset there. Returns the buffer's own memory,
   or NULL if the first lock does not give access to all 1,000 bytes. */
static BYTE *lock_spans(LPDIRECTSOUNDBUFFER b)
{
    void *head, *tail;
    DWORD first = 0, second = ~0ul;
    IDirectSoundBuffer_Lock(b, 0, 1000, &head, &first, &tail, &second, 0);
    CHECK(IDirectSoundBuffer_Lock, first == 1000 && head && !tail && !second);
    if (first != 1000 || !head)
        return NULL;
    BYTE *owned = (BYTE *)head;
    for (DWORD i = 0; i < first; ++i) owned[i] = (BYTE)i;
    IDirectSoundBuffer_Lock(b, 980, 36, &head, &first, &tail, &second, 0);
    CHECK(IDirectSoundBuffer_Lock, head == owned + 980 && first == 20 && tail == owned && second == 16);
    CHECK(IDirectSoundBuffer_Lock, ((BYTE *)head)[19] == (BYTE)999 && ((BYTE *)tail)[15] == 15);
    IDirectSoundBuffer_Lock(b, 1000, 5, &head, &first, NULL, NULL, 0);
    CHECK(IDirectSoundBuffer_Lock, !head && !first);
    IDirectSoundBuffer_Lock(b, 980, ~0ul, &head, &first, &tail, &second, 0);
    CHECK(IDirectSoundBuffer_Lock, head == owned + 980 && first == 20 && tail == owned && second == 980);
    IDirectSoundBuffer_Lock(b, ~0ul, ~0ul, &head, &first, &tail, &second, 0);
    CHECK(IDirectSoundBuffer_Lock, !head && !first && !tail && !second);
    return owned;
}

/* Play, pause, position and stop on the test's clock, at 1,000 samples a
   second. */
static void play_on_the_clock(LPDIRECTSOUNDBUFFER b)
{
    CHECK(IDirectSoundBuffer_GetStatus, buffer_status(b) == 0);
    b->Play(0, 0, 0);
    CHECK(IDirectSoundBuffer_Play, buffer_status(b) == DSBSTATUS_PLAYING);
    test_advance(125);
    CHECK(IDirectSoundBuffer_GetStatus, buffer_status(b) == DSBSTATUS_PLAYING && test_cursor(b) == 250);
    IDirectSoundBuffer_Pause(b, DSBPAUSE_PAUSE);
    test_advance(2000);
    CHECK(IDirectSoundBuffer_Pause, !buffer_status(b) && test_cursor(b) == 250);
    IDirectSoundBuffer_Pause(b, DSBPAUSE_RESUME);
    test_advance(374);
    CHECK(IDirectSoundBuffer_Pause, buffer_status(b) == DSBSTATUS_PLAYING && test_cursor(b) == 998);
    test_advance(1);
    CHECK(IDirectSoundBuffer_Play, !buffer_status(b) && test_cursor(b) == 1000);
    b->Play(0, 0, play_looping);
    test_advance(1600);
    CHECK(IDirectSoundBuffer_Play, buffer_status(b) == DSBSTATUS_PLAYING && test_cursor(b) == 200);
    IDirectSoundBuffer_SetCurrentPosition(b, 948);
    test_advance(30);
    CHECK(IDirectSoundBuffer_SetCurrentPosition, buffer_status(b) == DSBSTATUS_PLAYING && test_cursor(b) == 8);
    b->StopEx(0, 0);
    test_advance(300);
    CHECK(IDirectSoundBuffer_StopEx, !buffer_status(b) && test_cursor(b) == 8);
}

/* Gives the buffer 1,000 bytes of the game's memory in place of its own and checks that a lock writes
   there and nowhere else. GAME_MEMORY has a spare byte at each end to show a write outside. Then takes
   the memory away and checks that playback stops and a lock gives nothing. */
static void play_game_memory(LPDIRECTSOUNDBUFFER b, const BYTE *owned, BYTE (&game_memory)[1002])
{
    void *head;
    DWORD first = 0;
    IDirectSoundBuffer_SetBufferData(b, game_memory + 1, 1000);
    IDirectSoundBuffer_Lock(b, 0, 1000, &head, &first, NULL, NULL, 0);
    CHECK(IDirectSoundBuffer_SetBufferData, head == game_memory + 1 && first == 1000);
    memset(head, 0x81, first);
    CHECK(IDirectSoundBuffer_SetBufferData, game_memory[1000] == 0x81 && game_memory[1001] == 0 &&
          game_memory[0] == 0 && owned[1] == 1);
    b->Play(0, 0, play_looping);
    IDirectSoundBuffer_SetBufferData(b, NULL, 0);
    CHECK(IDirectSoundBuffer_SetBufferData, !buffer_status(b) && owned[999] == (BYTE)999);
    IDirectSoundBuffer_Lock(b, 0, 1, &head, &first, NULL, NULL, 0);
    CHECK(IDirectSoundBuffer_Lock, !head && !first);
}

static void set_voice(LPDIRECTSOUNDBUFFER b)
{
    DSMIXBINVOLUMEPAIR pairs[] = {{6, -100}, {7, -500}, {6, -300}};
    DSMIXBINS bins = {3, pairs};
    DSVOICEPROPS properties;
    b->SetMixBins(&bins);
    pairs[0].dwMixBin = 0;
    b->GetVoiceProperties(&properties);
    CHECK(IDirectSoundBuffer_SetMixBins, properties.dwMixBinCount == 3 &&
          properties.aMixBinVolumePairs[0].dwMixBin == 6 && properties.aMixBinVolumePairs[2].dwMixBin == 6);
    DSMIXBINVOLUMEPAIR pair = {6, -321};
    bins = (DSMIXBINS){1, &pair};
    IDirectSoundBuffer_SetMixBinVolumes(b, &bins);
    memset(&properties, 0xff, sizeof(properties));
    b->GetVoiceProperties(&properties);
    CHECK(IDirectSoundBuffer_SetMixBinVolumes, properties.aMixBinVolumePairs[0].lVolume == -321 &&
          properties.aMixBinVolumePairs[2].lVolume == -321 &&
          properties.aMixBinVolumePairs[1].lVolume == -500);
    CHECK(IDirectSoundBuffer_GetVoiceProperties, properties.dwMixBinCount == 3 &&
          properties.aMixBinVolumePairs[1].dwMixBin == 7 && properties.port_unused44[5] == 0);
    b->SetVolume(-10000);
    CHECK(IDirectSoundBuffer_SetVolume, test_buffer_voice(b)->volume == -10000);
    IDirectSoundBuffer_SetHeadroom(b, 3);
    CHECK(IDirectSoundBuffer_SetHeadroom, test_buffer_voice(b)->headroom == 3);
    DSFILTERDESC filter = {DSFILTER_MODE_DLS2, 6, {41, 42, 43, 44}};
    IDirectSoundBuffer_SetFilter(b, &filter);
    CHECK(IDirectSoundBuffer_SetFilter, !memcmp(&test_buffer_voice(b)->filter, &filter, sizeof(filter)));
}

/* Checks when the source settings take effect. The Doppler factor changes
   immediately. The other settings wait for CommitDeferredSettings. */
static void set_source(LPDIRECTSOUND sound, LPDIRECTSOUNDBUFFER b)
{
    DSI3DL2BUFFER environment = {};
    environment.lDirect = -600;
    environment.Occlusion.flLFRatio = 0.25f;
    IDirectSoundBuffer_SetI3DL2Source(b, &environment, DS3D_DEFERRED);
    IDirectSoundBuffer_SetPosition(b, 3, 5, 4, DS3D_DEFERRED);
    b->SetMaxDistance(FLT_MAX, DS3D_DEFERRED);
    b->SetMinDistance(4, DS3D_DEFERRED);
    IDirectSoundBuffer_SetRolloffFactor(b, 0.5f, DS3D_DEFERRED);
    IDirectSoundBuffer_SetDopplerFactor(b, 0.125f, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetConeOutsideVolume(b, -3000, DS3D_DEFERRED);
    const source_settings *source = test_source(b);
    CHECK(IDirectSound_CommitDeferredSettings, source->maximum == 0 && source->position.y == 0 &&
          source->environment.lDirect == 0 && source->doppler == 0.125f);
    sound->CommitDeferredSettings();
    CHECK(IDirectSoundBuffer_SetI3DL2Source, !memcmp(&source->environment, &environment, sizeof(environment)));
    CHECK(IDirectSoundBuffer_SetPosition, source->position.x == 3 && source->position.y == 5 && source->position.z == 4);
    CHECK(IDirectSoundBuffer_SetMaxDistance, source->maximum == FLT_MAX);
    CHECK(IDirectSoundBuffer_SetMinDistance, source->minimum == 4);
    CHECK(IDirectSoundBuffer_SetRolloffFactor, source->rolloff == 0.5f);
    CHECK(IDirectSoundBuffer_SetDopplerFactor, source->doppler == 0.125f);
    CHECK(IDirectSoundBuffer_SetConeOutsideVolume, source->cone_volume == -3000);
}

/* A buffer without samples, which other sounds play into, never ends. */
static void play_input()
{
    LPDIRECTSOUNDBUFFER routing = NULL;
    DSBUFFERDESC desc = buffer_desc(NULL, 0);
    desc.dwFlags = DSBCAPS_FXIN2;
    DirectSoundCreateBuffer(&desc, &routing);
    CHECK(DirectSoundCreateBuffer, routing && test_buffer_count() == 2);
    routing->Play(0, 0, 0);
    test_advance(30000);
    CHECK(IDirectSoundBuffer_Play, buffer_status(routing) == DSBSTATUS_PLAYING);
}

int main()
{
    test_clock(1000);
    LPDIRECTSOUND sound = open_device();
    LPDIRECTSOUNDBUFFER b = make_buffer(sound);
    const BYTE *owned = b ? lock_spans(b) : NULL;
    if (!owned)
        return finish();
    BYTE game_memory[1002] = {};
    play_on_the_clock(b);
    play_game_memory(b, owned, game_memory);
    set_voice(b);
    set_source(sound, b);
    play_input();
    IDirectSoundBuffer_Release(b);
    CHECK(IDirectSoundBuffer_Release, test_buffer_count() == 1 && game_memory[512] == 0x81);
    IDirectSound_Release(sound);
    CHECK(IDirectSound_Release, !test_buffer_count());
    return finish();
}
