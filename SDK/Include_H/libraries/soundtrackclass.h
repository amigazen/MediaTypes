/*
 * soundtrackclass.h - soundtrack.mediatype root (PCM / compressed audio).
 *
 * Waveform audio (MP3, FLAC, WAV, 8SVX…).  MIDI / modules stay under
 * music.mediatype.  Duration/position tags reuse the music MDTA_* values
 * so catalog code can treat both timeline domains uniformly.
 */

#ifndef LIBRARIES_SOUNDTRACKCLASS_H
#define LIBRARIES_SOUNDTRACKCLASS_H

#ifndef LIBRARIES_MUSICCLASS_H
#include <libraries/musicclass.h>
#endif

#define SOUNDTRACKMEDIATYPECLASS  "soundtrack.mediatype"

/* Alias music timeline tags for soundtrack objects. */
#define SDTA_Duration         MDTA_Duration
#define SDTA_CurrentPosition  MDTA_CurrentPosition
#define SDTA_Loop             MDTA_Loop
#define SDTA_Volume           MDTA_Volume
#define SDTA_Title            MDTA_Title
#define SDTA_Author           MDTA_Author
#define SDTA_Flags            MDTA_Flags

/* Soundtrack-specific (after music +600 block). */
#define SDTA_SampleRate       (MTA_Dummy+620)
#define SDTA_Channels         (MTA_Dummy+621)
#define SDTA_Bitrate          (MTA_Dummy+622)
#define SDTA_Layer            (MTA_Dummy+623)

#define SOUNDTRACKF_PLAYING   MUSICF_PLAYING
#define SOUNDTRACKF_PAUSED    MUSICF_PAUSED
#define SOUNDTRACKF_STREAMING MUSICF_STREAMING

/*
 * Data plane: MTIID_SOUNDTRACK / MTSoundtrackIface in mtinterface.h,
 * buffers in mtpcm.h.  Plugins implement GetInfo / Seek / DecodeFrames /
 * PreviewStart; hosts pull PCM to AHI for simple preview.
 */

#endif /* LIBRARIES_SOUNDTRACKCLASS_H */
