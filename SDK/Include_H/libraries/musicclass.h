/*
 * musicclass.h - music.mediatype root class contract.
 */

#ifndef LIBRARIES_MUSICCLASS_H
#define LIBRARIES_MUSICCLASS_H

#ifndef LIBRARIES_MEDIATYPESCLASS_H
#include <libraries/mediatypesclass.h>
#endif

#define MUSICMEDIATYPECLASS  "music.mediatype"

/* Domain attrs start at MTA_Dummy+600 (image uses +400). */
#define MDTA_Duration         (MTA_Dummy+600)
#define MDTA_CurrentPosition  (MTA_Dummy+601)
#define MDTA_Tempo            (MTA_Dummy+602)
#define MDTA_Speed            (MTA_Dummy+603)
#define MDTA_Loop             (MTA_Dummy+604)
#define MDTA_LoopStart        (MTA_Dummy+605)
#define MDTA_LoopEnd          (MTA_Dummy+606)
#define MDTA_NumTracks        (MTA_Dummy+607)
#define MDTA_TrackList        (MTA_Dummy+608)
#define MDTA_Title            (MTA_Dummy+609)
#define MDTA_Author           (MTA_Dummy+610)
#define MDTA_MusicInfo        (MTA_Dummy+611)
#define MDTA_Flags            (MTA_Dummy+612)
#define MDTA_Volume           (MTA_Dummy+613)

#define MTM_PLAY    1
#define MTM_PAUSE   2
#define MTM_RESUME  3
#define MTM_STOP    4
#define MTM_SEEK    5

#ifndef STM_RESUME
#define STM_RESUME  15
#endif

#define MUSICF_LOOP       (1<<0)
#define MUSICF_PLAYING    (1<<1)
#define MUSICF_PAUSED     (1<<2)
#define MUSICF_STREAMING  (1<<3)
#define MUSICF_MULTITRACK (1<<4)

struct MusicInfo
{
    ULONG    mi_DurationMs;
    ULONG    mi_CurrentMs;
    ULONG    mi_Tempo;
    ULONG    mi_TicksPerBeat;
    UWORD    mi_NumTracks;
    UWORD    mi_NumInstruments;
    ULONG    mi_Flags;
    STRPTR   mi_Title;
    STRPTR   mi_Author;
    APTR     mi_FormatData;
};

struct MusicTrackInfo
{
    struct MinNode  mti_Node;
    UWORD           mti_Index;
    STRPTR          mti_Name;
    UWORD           mti_Channel;
    ULONG           mti_Flags;
};

#endif /* LIBRARIES_MUSICCLASS_H */
