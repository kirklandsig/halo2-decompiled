/* port: the sound headset (voice_sound.c), the one that captures and plays
   sound, behind online_host.c's headset calls; online_host.h says which
   settings turn it on. Host code; only online_host.c uses it. */
#ifndef PORT_ONLINE_VOICE_SOUND_H
#define PORT_ONLINE_VOICE_SOUND_H

#ifdef PORT_ONLINE_NATIVE

/* opens what the two settings name, or closes what they no longer do:
   1 when the headsets are sound ones, 0 when they are the scripted ones */
int port_voice_sound_settings(void);

/* the microphone's next frame, if there is one to send: 1 with the
   PORT_VOICE_HEADSET_SIZE bytes filled, 0 with none. talking: the port's
   push to talk (a microphone that is a file speaks only then). Also keeps
   an earpiece that is a file going, so it is called all the time */
int port_voice_sound_capture(int talking, unsigned char *frame);

/* a frame for the earpiece from a talker (an ear of online_host.c's:
   the game's talkers 0 to 15, then the ports' voice mail); frame NULL: the
   talker's next frame was lost */
void port_voice_sound_play(unsigned int ear, const unsigned char *frame);

/* the milliseconds of sound the earpiece still has to play from an ear's
   talk, or -1 when no talk of it is playing */
int port_voice_sound_left(unsigned int ear);

#endif

#endif
