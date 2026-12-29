// @flags /O2 /arch:SSE /Gr /Ob1
/* Ends a streamed sound with a fade. The function has its own file so that it is not inlined, to match the original's
   code. */

#include "base_definitions.h"
#include <xtl.h>
#include "sound_stream_codecs.h"

// Lets a stream fade out through its envelope without waiting for the fade to finish. Resumes a paused
// stream first and stops the codec immediately. The flushing flag keeps sound_driver_stream_callback
// from submitting another packet during the fade.
// @retail 0x2ae4b0
void sound_stream_flush(s_sound_stream *stream)
{
	if (stream->state != _sound_stream_stopped)
	{
		DWORD status;
		stream->stream->GetStatus(&status);
		if (status & DSSTREAMSTATUS_PAUSED)
		{
			IDirectSoundStream_Pause(stream->stream, DSSTREAMPAUSE_RESUME);
		}
		IDirectSoundStream_FlushEx(stream->stream, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
		stream->codec->stop();
		stream->flushing = true;
	}
}
