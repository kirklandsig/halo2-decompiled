/* port: the port's own speech codec, behind the sound headset
   (voice_sound.c): PORT_VOICE_CODEC_SAMPLES samples of speech at
   PORT_VOICE_CODEC_RATE, 20 ms, in the nine bytes a headset's frame holds
   (PORT_VOICE_HEADSET_SIZE, online_host.h), 3,600 bits a second.
   voice_codec.c says how. Host code; only the port's host side uses it. */
#ifndef PORT_ONLINE_VOICE_CODEC_H
#define PORT_ONLINE_VOICE_CODEC_H

#ifdef PORT_ONLINE_NATIVE

#define PORT_VOICE_CODEC_RATE 8000
#define PORT_VOICE_CODEC_SAMPLES 160
#define PORT_VOICE_CODEC_BYTES 9

#define PORT_VOICE_CODEC_ORDER 10     /* the short-term predictor's */
#define PORT_VOICE_CODEC_PART 80      /* samples in each half of a frame */
#define PORT_VOICE_CODEC_LAG_MAX 147  /* the longest pitch period */

/* both start from zeroes (port_voice_encoder_start, port_voice_decoder_start) */
struct port_voice_encoder
{
	float high_pass[2];
	float speech[PORT_VOICE_CODEC_PART + PORT_VOICE_CODEC_SAMPLES];
	float angles[PORT_VOICE_CODEC_ORDER];            /* the last frame's predictor, as coded */
	float excitation[PORT_VOICE_CODEC_LAG_MAX + 1];
	float error[PORT_VOICE_CODEC_ORDER];             /* speech less what the far end makes of it */
	float weighted[PORT_VOICE_CODEC_ORDER];          /* the same, weighted */
};

struct port_voice_decoder
{
	float angles[PORT_VOICE_CODEC_ORDER];
	float excitation[PORT_VOICE_CODEC_LAG_MAX + 1];
	float synthesis[PORT_VOICE_CODEC_ORDER];
	float post_in[PORT_VOICE_CODEC_ORDER];
	float post_out[PORT_VOICE_CODEC_ORDER];
	float post_tilt;
	float post_gain;
	int lag;                                         /* the last frame's, for a lost one */
	float pitch_gain;
	float shape_gain;
	unsigned int noise;
	int lost;                                        /* frames lost in a row */
};

void port_voice_encoder_start(struct port_voice_encoder *encoder);
void port_voice_encode(struct port_voice_encoder *encoder, const short *samples, unsigned char *frame);

void port_voice_decoder_start(struct port_voice_decoder *decoder);
/* frame NULL: the frame was lost; the samples then go on from the last
   one's, and fade out over the next lost ones */
void port_voice_decode(struct port_voice_decoder *decoder, const unsigned char *frame, short *samples);

#endif

#endif
