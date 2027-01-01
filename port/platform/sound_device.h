/* port: the console's sound device as the game uses it: the sound object,
   its buffers and streams, mix bins, filters, envelopes, low-frequency
   oscillators, 3d and reverb parameters, the effects image, wave formats,
   media packets and the in-memory WMA decoder. Part of the platform
   layer's xtl.h. The calls are implemented in port/sound.

   Start at "the calls" for the C functions or "the objects" for their
   C++ member forms. The sections above them describe the records and
   flags they take. The decoder's virtual methods are under "the
   in-memory decoder".

   The field offsets, sizes and values come from the game's compiled code.
   The comments name the game functions that show them. The game uses the two flush
   flags together, so the port chooses which flag gets which bit.
   Fields the game never touches are padding named for their offset. Argument counts follow
   the game's build, which calls each device call as a C function with the
   object first; the member forms the game also writes (buffer->Play(...))
   forward to those calls, exactly as the build compiles them. Only the
   stream's release, status, process, discontinuity and flush calls, and
   the decoder's release and process calls, go through a table of virtual
   methods, at the slots the build reads. Calls declared void have
   results the game never reads. */
#ifndef PORT_SOUND_DEVICE_H
#define PORT_SOUND_DEVICE_H

#include "system_types.h"

/* sound_driver_voices_and_fades.cpp passes FLT_MAX as a distance with
   no float header of its own (the build pushes 0x7f7fffff) */
#include <float.h>

struct IDirectSound;
struct IDirectSoundBuffer;
struct IDirectSoundStream;
/* the decoder object (below); C files see these four as incomplete types,
   since their bodies are C++ */
struct XWmaFileMediaObject;
typedef struct IDirectSound *LPDIRECTSOUND;
typedef struct IDirectSoundBuffer *LPDIRECTSOUNDBUFFER;
typedef struct IDirectSoundStream *LPDIRECTSOUNDSTREAM;

/* ---- wave formats ---- */

#pragma pack(push, 2)

/* 0x12 bytes: sound_driver_get_stream_format writes tag +0, channels +2, rate +4, byte
   rate +8, block alignment +0xc, sample bits +0xe and extra size +0x10, and
   the ADPCM form's samples per block follows at +0x12 */
typedef struct port_waveformatex
{
	WORD wFormatTag;
	WORD nChannels;
	DWORD nSamplesPerSec;
	DWORD nAvgBytesPerSec;
	WORD nBlockAlign;
	WORD wBitsPerSample;
	WORD cbSize;
} WAVEFORMATEX;

/* 0x14 bytes (sound_driver_get_stream_format writes +0x12) */
typedef struct port_xboxadpcmwaveformat
{
	WAVEFORMATEX wfx;
	WORD wSamplesPerBlock;
} XBOXADPCMWAVEFORMAT;

#pragma pack(pop)

typedef WAVEFORMATEX *LPWAVEFORMATEX;

#define WAVE_FORMAT_PCM 1                       /* sound_driver_get_stream_format: mov word ptr [esi], 1 */
#define WAVE_FORMAT_XBOX_ADPCM 0x69             /* sound_driver_get_stream_format: mov word ptr [esi], 0x69 */

/* ---- mix bins ---- */

/* A mix bin is a destination for sound, such as a speaker or an input
   buffer. Each pair names a bin and sets the volume sent to it, in
   hundredths of a decibel.
   A pair takes 8 bytes. sound_mixbins_add writes [pairs + count * 8]
   and +4. */
typedef struct port_dsmixbinvolumepair
{
	DWORD dwMixBin;
	LONG lVolume;
} DSMIXBINVOLUMEPAIR;

/* the count at +0 (sound_mixbins_add reads s_mixbin_settings +0x40) and the
   pairs at +4 (sound_driver_create_impulse_buffer) */
typedef struct port_dsmixbins
{
	DWORD dwMixBinCount;
	PORT_ADDRESS(DSMIXBINVOLUMEPAIR *) lpMixBinVolumePairs;
} DSMIXBINS;

/* ---- buffer and stream descriptions ---- */

/* Describes a sound buffer to create. With DSBCAPS_CTRL3D in dwFlags the
   sound has a place. With DSBCAPS_MIXIN, DSBCAPS_FXIN or DSBCAPS_FXIN2 other
   sounds play into the buffer, and it has no samples of its own.
   0x18 bytes (dwSize is 0x18): sound_driver_create_impulse_buffer and sound_driver_initialize write
   size +0, flags +4, byte count +8, format +0xc, mix bins +0x10 and the
   input mix bin +0x14 */
typedef struct port_dsbufferdesc
{
	DWORD dwSize;
	DWORD dwFlags;
	DWORD dwBufferBytes;
	PORT_ADDRESS(LPWAVEFORMATEX) lpwfxFormat;
	PORT_ADDRESS(DSMIXBINS *) lpMixBins;
	DWORD dwInputMixBin;
} DSBUFFERDESC;

#define DSBCAPS_CTRL3D 0x10                     /* sound_driver_initialize: 0x100010 with DSBCAPS_FXIN2 */
#define DSBCAPS_MIXIN 0x2000                    /* sound_driver_voice_create_buffer: 0x2010 with DSBCAPS_CTRL3D */
#define DSBCAPS_FXIN 0x80000                    /* sound_driver_voice_new */
#define DSBCAPS_FXIN2 0x100000                  /* sound_driver_initialize */

/* the callback for a completed packet (context, packet context, status),
   as sound_driver_stream_callback is written. The port queues callbacks
   and delivers them during DirectSoundDoWork, a synchronous flush or
   a stream release. */
typedef void (WINAPI *port_dsstream_callback)(LPVOID context, LPVOID packet_context, DWORD status);

/* 0x18 bytes, cleared whole by sound_driver_create_channel, which writes flags +0,
   attached packets +4, format +8, callback +0xc and context +0x10;
   sound_stream_create sets 0x20000000 in the flags itself */
typedef struct port_dsstreamdesc
{
	DWORD dwFlags;
	DWORD dwMaxAttachedPackets;
	PORT_ADDRESS(LPWAVEFORMATEX) lpwfxFormat;
	PORT_ADDRESS(port_dsstream_callback) lpfnCallback;
	PORT_ADDRESS(LPVOID) lpvContext;
	DWORD port_unused14;
} DSSTREAMDESC;

/* ---- device capabilities and voice properties ---- */

/* 0x10 bytes: GetCaps fills s_sound_driver_globals +0x2aa0, and the sound
   object follows at +0x2ab0 (sound_driver_initialize); the game reads no field */
typedef struct port_dscaps
{
	DWORD port_unused00[4];
} DSCAPS;

/* 0x5c bytes: sound_driver_channel_update keeps three of them side by side at 0x5c
   apart; the game reads only its first 0x44 bytes, as its own mix bin list
   (a count and eight pairs) */
typedef struct port_dsvoiceprops
{
	DWORD dwMixBinCount;
	DSMIXBINVOLUMEPAIR aMixBinVolumePairs[8];
	DWORD port_unused44[6];
} DSVOICEPROPS;

/* ---- filters, oscillators and envelopes ---- */

/* 0x18 bytes: mode +0, Q coefficient +4, four coefficients from +8
   (sound_driver_voice_environment_set, sound_driver_apply_channel_effects) */
typedef struct port_dsfilterdesc
{
	DWORD dwMode;
	DWORD dwQCoefficient;
	DWORD adwCoefficients[4];
} DSFILTERDESC;

/* sound_driver_apply_channel_effects's four filter cases */
#define DSFILTER_MODE_BYPASS 0
#define DSFILTER_MODE_DLS2 1                    /* also sound_driver_voice_environment_set */
#define DSFILTER_MODE_MULTI 2
#define DSFILTER_MODE_PARAMEQ 3

/* One of a stream's two low-frequency oscillators, each a slow triangle.
   dwLFO 0 moves the filter and the level, dwLFO 1 the pitch. The wave begins
   after dwDelay steps and goes on by dwDelta in each, with 65,536 to a turn.
   A step is 32 output frames in the port.
   0x18 bytes (sound_driver_apply_channel_effects): which oscillator +0, delay +4, delta +8,
   pitch +0xc, filter cut-off +0x10 and amplitude +0x14 */
typedef struct port_dslfodesc
{
	DWORD dwLFO;
	DWORD dwDelay;
	DWORD dwDelta;
	LONG lPitchModulation;
	LONG lFilterCutOffRange;
	LONG lAmplitudeModulation;
} DSLFODESC;

/* A stream's envelope: how its level rises at the start, and how it falls
   to zero after a flush with DSSTREAMFLUSHEX_ENVELOPE. The port counts attack
   in steps of 512 output frames and release in steps of 480. A sustain of 255 is the full level.
   0x28 bytes, cleared whole by sound_stream_set_envelope, which writes
   what the envelope controls +0 (DSEG_AMPLITUDE), its mode +4
   (DSEG_MODE_ATTACK), attack +0xc, release +0x18 and sustain +0x1c */
typedef struct port_dsenvelopedesc
{
	DWORD dwEG;
	DWORD dwMode;
	DWORD port_unused08;
	DWORD dwAttack;
	DWORD port_unused10;
	DWORD port_unused14;
	DWORD dwRelease;
	DWORD dwSustain;
	DWORD port_unused20;
	DWORD port_unused24;
} DSENVELOPEDESC;

#define DSEG_AMPLITUDE 1                        /* sound_stream_set_envelope: mov [esp], 1 */
#define DSEG_MODE_ATTACK 2                      /* sound_stream_set_envelope: mov [esp + 4], 2 */

/* ---- 3d and reverb parameters ---- */

#define DS3D_IMMEDIATE 0                        /* sound_driver_initialize: SetDistanceFactor's last push */
#define DS3D_DEFERRED 1                         /* sound_driver_initialize: SetDopplerFactor's last push */

/* an obstruction or occlusion level: 8 bytes */
typedef struct port_dsi3dl2obstruction
{
	LONG lHFLevel;
	float flLFRatio;
} port_dsi3dl2obstruction;

/* The surroundings of a sound: the levels of its direct path and of the
   room, and what stands between it and the listener. HF in a name is the
   level of the high frequencies.
   0x24 bytes, cleared whole by sound_driver_voice_environment_set, which
   writes direct +0, direct high +4, room +8, room high +0xc, roll-off
   +0x10, obstruction +0x14 and occlusion +0x1c (its low ratio, 0.25, at
   +0x20) */
typedef struct port_dsi3dl2buffer
{
	LONG lDirect;
	LONG lDirectHF;
	LONG lRoom;
	LONG lRoomHF;
	float flRoomRolloffFactor;
	port_dsi3dl2obstruction Obstruction;
	port_dsi3dl2obstruction Occlusion;
} DSI3DL2BUFFER;

/* sound_driver_set_reverb's reverb: 0x30 bytes after the effect type */
typedef struct port_dsi3dl2reverb
{
	LONG lRoom;                     /* +0 */
	LONG lRoomHF;                   /* +4 */
	float flRoomRolloffFactor;      /* +8 */
	float flDecayTime;              /* +0xc */
	float flDecayHFRatio;           /* +0x10 */
	LONG lReflections;              /* +0x14 */
	float flReflectionsDelay;       /* +0x18 */
	LONG lReverb;                   /* +0x1c */
	float flReverbDelay;            /* +0x20 */
	float flDiffusion;              /* +0x24 */
	float flDensity;                /* +0x28 */
	float flHFReference;            /* +0x2c */
} port_dsi3dl2reverb;

/* 0x34 bytes: the effect type +0, the reverb +4 (sound_driver_set_reverb) */
typedef struct port_dsfx_high_level_effect_description
{
	DWORD effectType;
	port_dsi3dl2reverb I3DL2Reverb;
} DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION;
typedef const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *LPCDSFX_HIGH_LEVEL_EFFECT_DESCRIPTION;

#define DSFX_EFFECT_TYPE_I3DL2REVERB 0xc        /* sound_driver_set_reverb: mov [esp + 8], 0xc */
#define DSFX_IMMEDIATE 0                        /* sound_effects_restore_defaults: SetEffectData's last push */

/* ---- the effects image ---- */

/* where the image's reverb and crosstalk effects are: 8 bytes, +0 = 9 and
   +4 = 10 (sound_effects_reload_image) */
typedef struct port_dseffectimageloc
{
	DWORD dwI3DL2ReverbIndex;
	DWORD dwCrosstalkIndex;
} DSEFFECTIMAGELOC;

/* one effect of the downloaded image: 0x20 bytes each; sound_driver_apply_effect_blocks
   reads the state segment at +0xc and its size in dwords at +0x10 */
typedef struct port_dseffectmap
{
	DWORD port_unused00[3];
	PORT_ADDRESS(LPVOID) lpvStateSegment;
	DWORD dwStateSize;
	DWORD port_unused14[3];
} port_dseffectmap;

/* the effect count at +0 (sound_effects_create_input_voices compares it with 15) and the
   effects from +4, as many as the count says */
typedef struct port_dseffectimagedesc
{
	DWORD dwEffectCount;
	port_dseffectmap aEffectMaps[1];
} DSEFFECTIMAGEDESC;
typedef DSEFFECTIMAGEDESC *LPDSEFFECTIMAGEDESC;

#define XAUDIO_DOWNLOADFX_XBESECTION 1          /* sound_effects_reload_image: push 1 */

/* ---- media packets ---- */

/* 0x18 bytes (c_wma_codec::get_packet and c_adpcm_codec::get_packet): the
   data +0, its size +4, the completed size +8, the status +0xc, the
   completion handle +0x10 (the ADPCM codec keeps its chunk there) and a time
   stamp +0x14 (always null) */
typedef struct port_xmediapacket
{
	PORT_ADDRESS(LPVOID) pvBuffer;
	DWORD dwMaxSize;
	PORT_ADDRESS(DWORD *) pdwCompletedSize;
	PORT_ADDRESS(DWORD *) pdwStatus;
	PORT_ADDRESS(HANDLE) hCompletionEvent;
	PORT_ADDRESS(void *) prtTimestamp;
} XMEDIAPACKET;

#define XMEDIAPACKET_STATUS_SUCCESS 0           /* sound_driver_stream_callback: test edi, edi */
#define XMEDIAPACKET_STATUS_PENDING 0x8000000a  /* c_wma_codec::get_packet */

/* ---- statuses, pausing and flushing ---- */

#define DSBSTATUS_PLAYING 1                     /* sound_voice_ensure_channel, sound_driver_channel_update: test 1 */
#define DSBPAUSE_RESUME 0                       /* sound_driver_resume_impulses: push 0 */
#define DSBPAUSE_PAUSE 1                        /* sound_driver_pause_impulses: push 1 */
#define DSSTREAMSTATUS_READY 1                  /* sound_stream_update: and al, 1 */
#define DSSTREAMSTATUS_PAUSED 0x20000           /* sound_stream_flush: test 0x20000 */
#define DSSTREAMPAUSE_RESUME 0                  /* sound_stream_flush: push 0 */
#define DSSTREAMPAUSE_PAUSE 1                   /* sound_driver_reset_channel: push 1 */
#define DSSTREAMPAUSE_SYNCHPLAYBACK 2           /* sound_driver_synchronize_controller_streams: push 2 */
/* sound_stream_flush passes these two only together, as 3; which of the two
   bits is which is not visible in the game's code */
#define DSSTREAMFLUSHEX_ASYNC 1
#define DSSTREAMFLUSHEX_ENVELOPE 2

/* ---- the in-memory decoder ---- */

/* the decoder object the WMA codec holds: the build calls its release
   through slot 1 and its process through slot 4 (c_wma_codec) */
#ifdef __cplusplus
struct XWmaFileMediaObject
{
	virtual void port_slot0() = 0;
	virtual void Release() = 0;
	virtual void port_slot2() = 0;
	virtual void port_slot3() = 0;
	virtual HRESULT Process(XMEDIAPACKET *input, XMEDIAPACKET *output) = 0;
};
#endif

/* wma_codec_read_callback gives the decoder a pointer to compressed
   data at the requested offset and returns the number of bytes it
   can read, up to byte_count. The context is the codec. The callback
   writes the pointer to *data. Past the end of the chunk it writes
   NULL but can return a nonzero count. */
typedef DWORD (CALLBACK *port_wma_read_callback)(LPVOID context, DWORD offset, DWORD byte_count, PORT_ADDRESS(LPVOID) *data);

/* ---- the calls (C linkage; argument counts as in the game's build) ---- */

/* - Volumes are in hundredths of a decibel. Buffers and streams use
     the same unit for headroom.
   - Mix bin headroom runs from 0 to 7. Each step halves the bin's level.
   - A 3d setting with DS3D_DEFERRED in apply waits for
     IDirectSound_CommitDeferredSettings. With DS3D_IMMEDIATE it counts at once.
   - IDirectSoundBuffer_SetBufferData plays from the caller's memory and
     makes no copy.
   - Flag 1 of IDirectSoundBuffer_Play repeats the buffer. */

#ifdef __cplusplus
extern "C" {
#endif

HRESULT WINAPI DirectSoundCreate(void *device, PORT_ADDRESS(LPDIRECTSOUND) *sound, void *outer);
void WINAPI DirectSoundCreateBuffer(DSBUFFERDESC const *description, PORT_ADDRESS(LPDIRECTSOUNDBUFFER) *buffer);
void WINAPI DirectSoundDoWork(void);
void WINAPI DirectSoundUseLightHRTF4Channel(void);

HRESULT WINAPI IDirectSound_GetCaps(LPDIRECTSOUND sound, DSCAPS *caps);
HRESULT WINAPI IDirectSound_GetSpeakerConfig(LPDIRECTSOUND sound, DWORD *config);
HRESULT WINAPI IDirectSound_SetDistanceFactor(LPDIRECTSOUND sound, float factor, DWORD apply);
HRESULT WINAPI IDirectSound_SetDopplerFactor(LPDIRECTSOUND sound, float factor, DWORD apply);
HRESULT WINAPI IDirectSound_SetRolloffFactor(LPDIRECTSOUND sound, float factor, DWORD apply);
void WINAPI IDirectSound_SetMixBinHeadroom(LPDIRECTSOUND sound, DWORD mixbin, DWORD headroom);
void WINAPI IDirectSound_SetPosition(LPDIRECTSOUND sound, float x, float y, float z, DWORD apply);
void WINAPI IDirectSound_SetOrientation(LPDIRECTSOUND sound, float forward_x, float forward_y, float forward_z,
	float up_x, float up_y, float up_z, DWORD apply);
HRESULT WINAPI IDirectSound_CreateSoundBuffer(LPDIRECTSOUND sound, DSBUFFERDESC const *description,
	PORT_ADDRESS(LPDIRECTSOUNDBUFFER) *buffer, void *outer);
HRESULT WINAPI IDirectSound_CreateSoundStream(LPDIRECTSOUND sound, DSSTREAMDESC const *description,
	PORT_ADDRESS(LPDIRECTSOUNDSTREAM) *stream, void *outer);
void WINAPI IDirectSound_CommitDeferredSettings(LPDIRECTSOUND sound);
void WINAPI IDirectSound_SynchPlayback(LPDIRECTSOUND sound);
void WINAPI IDirectSound_GetEffectData(LPDIRECTSOUND sound, DWORD effect, DWORD offset, LPVOID data, DWORD size);
void WINAPI IDirectSound_SetEffectData(LPDIRECTSOUND sound, DWORD effect, DWORD offset, void const *data,
	DWORD size, DWORD apply);
void WINAPI IDirectSound_Release(LPDIRECTSOUND sound);

void WINAPI IDirectSoundBuffer_GetStatus(LPDIRECTSOUNDBUFFER buffer, DWORD *status);
void WINAPI IDirectSoundBuffer_GetVoiceProperties(LPDIRECTSOUNDBUFFER buffer, DSVOICEPROPS *properties);
void WINAPI IDirectSoundBuffer_Lock(LPDIRECTSOUNDBUFFER buffer, DWORD offset, DWORD byte_count,
	PORT_ADDRESS(LPVOID) *data1, DWORD *size1, PORT_ADDRESS(LPVOID) *data2, DWORD *size2, DWORD flags);
void WINAPI IDirectSoundBuffer_Play(LPDIRECTSOUNDBUFFER buffer, DWORD unused0, DWORD unused1, DWORD flags);
void WINAPI IDirectSoundBuffer_StopEx(LPDIRECTSOUNDBUFFER buffer, __int64 time, DWORD flags);
void WINAPI IDirectSoundBuffer_Pause(LPDIRECTSOUNDBUFFER buffer, DWORD pause);
void WINAPI IDirectSoundBuffer_Release(LPDIRECTSOUNDBUFFER buffer);
void WINAPI IDirectSoundBuffer_SetBufferData(LPDIRECTSOUNDBUFFER buffer, LPVOID data, DWORD byte_count);
void WINAPI IDirectSoundBuffer_SetCurrentPosition(LPDIRECTSOUNDBUFFER buffer, DWORD position);
void WINAPI IDirectSoundBuffer_SetVolume(LPDIRECTSOUNDBUFFER buffer, LONG volume);
void WINAPI IDirectSoundBuffer_SetHeadroom(LPDIRECTSOUNDBUFFER buffer, DWORD headroom);
void WINAPI IDirectSoundBuffer_SetMixBins(LPDIRECTSOUNDBUFFER buffer, DSMIXBINS const *mixbins);
void WINAPI IDirectSoundBuffer_SetMixBinVolumes(LPDIRECTSOUNDBUFFER buffer, DSMIXBINS const *mixbins);
void WINAPI IDirectSoundBuffer_SetFilter(LPDIRECTSOUNDBUFFER buffer, DSFILTERDESC const *filter);
void WINAPI IDirectSoundBuffer_SetI3DL2Source(LPDIRECTSOUNDBUFFER buffer, DSI3DL2BUFFER const *parameters, DWORD apply);
void WINAPI IDirectSoundBuffer_SetPosition(LPDIRECTSOUNDBUFFER buffer, float x, float y, float z, DWORD apply);
void WINAPI IDirectSoundBuffer_SetMaxDistance(LPDIRECTSOUNDBUFFER buffer, float distance, DWORD apply);
void WINAPI IDirectSoundBuffer_SetMinDistance(LPDIRECTSOUNDBUFFER buffer, float distance, DWORD apply);
void WINAPI IDirectSoundBuffer_SetRolloffFactor(LPDIRECTSOUNDBUFFER buffer, float factor, DWORD apply);
void WINAPI IDirectSoundBuffer_SetDopplerFactor(LPDIRECTSOUNDBUFFER buffer, float factor, DWORD apply);
void WINAPI IDirectSoundBuffer_SetConeOutsideVolume(LPDIRECTSOUNDBUFFER buffer, LONG volume, DWORD apply);

void WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM stream, DWORD pause);
void WINAPI IDirectSoundStream_FlushEx(LPDIRECTSOUNDSTREAM stream, __int64 time, DWORD flags);
void WINAPI IDirectSoundStream_GetVoiceProperties(LPDIRECTSOUNDSTREAM stream, DSVOICEPROPS *properties);
void WINAPI IDirectSoundStream_SetVolume(LPDIRECTSOUNDSTREAM stream, LONG volume);
void WINAPI IDirectSoundStream_SetPitch(LPDIRECTSOUNDSTREAM stream, LONG pitch);
void WINAPI IDirectSoundStream_SetHeadroom(LPDIRECTSOUNDSTREAM stream, DWORD headroom);
void WINAPI IDirectSoundStream_SetMixBins(LPDIRECTSOUNDSTREAM stream, DSMIXBINS const *mixbins);
void WINAPI IDirectSoundStream_SetMixBinVolumes(LPDIRECTSOUNDSTREAM stream, DSMIXBINS const *mixbins);
void WINAPI IDirectSoundStream_SetFilter(LPDIRECTSOUNDSTREAM stream, DSFILTERDESC const *filter);
void WINAPI IDirectSoundStream_SetLFO(LPDIRECTSOUNDSTREAM stream, DSLFODESC const *lfo);
void WINAPI IDirectSoundStream_SetEG(LPDIRECTSOUNDSTREAM stream, DSENVELOPEDESC const *envelope);
void WINAPI IDirectSoundStream_SetOutputBuffer(LPDIRECTSOUNDSTREAM stream, LPDIRECTSOUNDBUFFER buffer);

HRESULT WINAPI XAudioDownloadEffectsImage(char const *name, DSEFFECTIMAGELOC const *location, DWORD flags,
	PORT_ADDRESS(LPDSEFFECTIMAGEDESC) *description);
void WINAPI XAudioSetEffectData(DWORD effect, LPCDSFX_HIGH_LEVEL_EFFECT_DESCRIPTION description, void *reserved);

/* the third argument of the game's two calls (k_wma_decoder_yield_rate). The port's decoder ignores it */
#define PORT_WMA_YIELD_RATE 1
void WINAPI WmaCreateInMemoryDecoderEx(port_wma_read_callback callback, LPVOID context, DWORD yield_rate,
	WAVEFORMATEX *format, PORT_ADDRESS(struct XWmaFileMediaObject *) *decoder);

#ifdef __cplusplus
}
#endif

/* ---- the objects ---- */

/* member calls and virtual slots are C++; C sees the tags only */
#ifdef __cplusplus
/* the sound object: every member call the game writes compiles to the
   matching C call above */
struct IDirectSound
{
	HRESULT GetCaps(DSCAPS *caps) { return IDirectSound_GetCaps(this, caps); }
	HRESULT GetSpeakerConfig(DWORD *config) { return IDirectSound_GetSpeakerConfig(this, config); }
	HRESULT SetDistanceFactor(float factor, DWORD apply) { return IDirectSound_SetDistanceFactor(this, factor, apply); }
	HRESULT SetDopplerFactor(float factor, DWORD apply) { return IDirectSound_SetDopplerFactor(this, factor, apply); }
	HRESULT SetRolloffFactor(float factor, DWORD apply) { return IDirectSound_SetRolloffFactor(this, factor, apply); }
	void SetMixBinHeadroom(DWORD mixbin, DWORD headroom) { IDirectSound_SetMixBinHeadroom(this, mixbin, headroom); }
	HRESULT CreateSoundBuffer(DSBUFFERDESC const *description, PORT_ADDRESS(LPDIRECTSOUNDBUFFER) *buffer, void *outer)
	{
		return IDirectSound_CreateSoundBuffer(this, description, buffer, outer);
	}
	void CommitDeferredSettings() { IDirectSound_CommitDeferredSettings(this); }
};

/* a sound buffer: every member call compiles to the matching C call */
struct IDirectSoundBuffer
{
	void GetStatus(DWORD *status) { IDirectSoundBuffer_GetStatus(this, status); }
	void GetVoiceProperties(DSVOICEPROPS *properties) { IDirectSoundBuffer_GetVoiceProperties(this, properties); }
	void Play(DWORD unused0, DWORD unused1, DWORD flags) { IDirectSoundBuffer_Play(this, unused0, unused1, flags); }
	void StopEx(__int64 time, DWORD flags) { IDirectSoundBuffer_StopEx(this, time, flags); }
	void SetVolume(LONG volume) { IDirectSoundBuffer_SetVolume(this, volume); }
	void SetMixBins(DSMIXBINS const *mixbins) { IDirectSoundBuffer_SetMixBins(this, mixbins); }
	void SetMaxDistance(float distance, DWORD apply) { IDirectSoundBuffer_SetMaxDistance(this, distance, apply); }
	void SetMinDistance(float distance, DWORD apply) { IDirectSoundBuffer_SetMinDistance(this, distance, apply); }
};

/* a sound stream: release, status, process, discontinuity and flush are
   virtual (slot 1 in sound_driver_dispose, slots 3 to 6 in sound_stream_update
   and sound_stream_stop); the other member calls compile to the matching C
   call */
struct IDirectSoundStream
{
	virtual void port_slot0() = 0;
	virtual void Release() = 0;
	virtual void port_slot2() = 0;
	virtual HRESULT GetStatus(DWORD *status) = 0;
	virtual HRESULT Process(XMEDIAPACKET *input, XMEDIAPACKET *output) = 0;
	virtual void Discontinuity() = 0;
	virtual void Flush() = 0;

	void Pause(DWORD pause) { IDirectSoundStream_Pause(this, pause); }
	void GetVoiceProperties(DSVOICEPROPS *properties) { IDirectSoundStream_GetVoiceProperties(this, properties); }
	void SetVolume(LONG volume) { IDirectSoundStream_SetVolume(this, volume); }
	void SetPitch(LONG pitch) { IDirectSoundStream_SetPitch(this, pitch); }
	void SetMixBins(DSMIXBINS const *mixbins) { IDirectSoundStream_SetMixBins(this, mixbins); }
	void SetFilter(DSFILTERDESC const *filter) { IDirectSoundStream_SetFilter(this, filter); }
	void SetLFO(DSLFODESC const *lfo) { IDirectSoundStream_SetLFO(this, lfo); }
	void SetOutputBuffer(LPDIRECTSOUNDBUFFER buffer) { IDirectSoundStream_SetOutputBuffer(this, buffer); }
};
#endif

#endif
