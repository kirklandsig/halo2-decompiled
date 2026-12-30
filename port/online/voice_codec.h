/* port: the port's own speech codec, behind the sound headset (voice_sound.c)
   and the speakers (voice_headset.c). It packs PORT_VOICE_CODEC_SAMPLES samples
   of speech at PORT_VOICE_CODEC_RATE, 20 ms, into the nine bytes that a
   headset's frame holds (PORT_VOICE_HEADSET_SIZE, online_host.h). The voice mask
   works on the same blocks. The engine uses port_voice_source below.
   The host handles all sample processing in voice_codec.c. */
#ifndef PORT_ONLINE_VOICE_CODEC_H
#define PORT_ONLINE_VOICE_CODEC_H

#ifdef PORT_ONLINE_NATIVE

#define PORT_VOICE_CODEC_RATE 8000
#define PORT_VOICE_CODEC_SAMPLES 160
#define PORT_VOICE_CODEC_BYTES 9

#define PORT_VOICE_CODEC_ORDER 10     /* the short-term predictor's */
#define PORT_VOICE_CODEC_PART 80      /* samples in each half of a frame */
#define PORT_VOICE_CODEC_LAG_MAX 147  /* the longest pitch period */

/* ---- the encoder: one for each voice that is sent ---- */

struct port_voice_encoder
{
	float high_pass[2];
	float speech[PORT_VOICE_CODEC_PART + PORT_VOICE_CODEC_SAMPLES];
	float angles[PORT_VOICE_CODEC_ORDER];            /* the last frame's predictor, as coded */
	float excitation[PORT_VOICE_CODEC_LAG_MAX + 1];
	float error[PORT_VOICE_CODEC_ORDER];             /* speech less what the far end makes of it */
	float weighted[PORT_VOICE_CODEC_ORDER];          /* the same, weighted */
};

/* makes it ready for a first block */
void port_voice_encoder_start(struct port_voice_encoder *encoder);
/* Encodes the voice's next PORT_VOICE_CODEC_SAMPLES samples into the
   PORT_VOICE_CODEC_BYTES bytes of frame. Give it the blocks of a voice in their
   order: each one builds on what the encoder keeps of those before. */
void port_voice_encode(struct port_voice_encoder *encoder, const short *samples, unsigned char *frame);

/* ---- the decoder: one for each voice that is heard ---- */

struct port_voice_decoder
{
	float angles[PORT_VOICE_CODEC_ORDER];
	float excitation[PORT_VOICE_CODEC_LAG_MAX + 1];
	float synthesis[PORT_VOICE_CODEC_ORDER];
	/* post_: the filter that draws out the sound's peaks after the decoding (sound_of) */
	float post_in[PORT_VOICE_CODEC_ORDER];
	float post_out[PORT_VOICE_CODEC_ORDER];
	float post_tilt;
	float post_gain;
	int lag;                                         /* this and the two gains: the last half's; a lost frame goes on from them */
	float pitch_gain;
	float shape_gain;
	unsigned int noise;
	int lost;                                        /* frames lost in a row */
};

/* makes it ready for a first frame */
void port_voice_decoder_start(struct port_voice_decoder *decoder);
/* Decodes one nine-byte frame into PORT_VOICE_CODEC_SAMPLES samples.
   Pass NULL for a lost frame. The decoder continues the previous sound
   and fades it out as more frames are lost. */
void port_voice_decode(struct port_voice_decoder *decoder, const unsigned char *frame, short *samples);

/* 256 samples per spectrum, 160 new samples at a time. */
#define PORT_VOICE_MASK_OVERLAP (256 - PORT_VOICE_CODEC_SAMPLES)

struct port_voice_mask
{
	int active;
	float previous[PORT_VOICE_MASK_OVERLAP];  /* input held for the next spectrum */
	float tail[PORT_VOICE_MASK_OVERLAP];      /* filtered end to mix with the next output */
	unsigned int noise;
	/* Only the pitch shifter needs older speech. */
	float line[4 * PORT_VOICE_CODEC_SAMPLES];
	float join[PORT_VOICE_CODEC_PART / 2];
};

/* Only two controls can act at once. Across the two-float headset
   interface send the resonance setting and the active source control.
   Nonnegative means the fraction of voice left in a whisper. Negative
   means the negated pitch factor, so -1 leaves the pitch alone. */
static inline float port_voice_source(float pitch, float whisper)
{
	if (whisper >= 0)
		return whisper > 1 ? 1 : whisper;
	if (pitch >= 0)
		return -(0.5f + 3 * (pitch > 1 ? 1 : pitch));
	return -1;
}

/* Start with a zeroed mask and give it successive blocks. Pass the game's
   resonance setting and port_voice_source's result. out may be in. */
void port_voice_mask_block(struct port_voice_mask *mask, float resonances, float source, const short *in, short *out);

#endif

#endif
