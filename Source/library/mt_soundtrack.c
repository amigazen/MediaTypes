/*
 * mt_soundtrack.c - soundtrack.mediatype root class (in-library).
 *
 * PCM / compressed waveform audio.  Sequencer formats use music.mediatype.
 */

#include <exec/types.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <libraries/soundtrackclass.h>
#include <libraries/mediatypesclass.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

static Class *SoundtrackClass = NULL;

static MT_BOOPSI_DISPATCH(soundtrack_dispatch);

void
MTSoundtrackClassInit(struct MediaTypesLib *mtl)
{
    Class *cl;

    if (mtl == NULL || SoundtrackClass != NULL) {
        return;
    }
    cl = MakeClass(SOUNDTRACKMEDIATYPECLASS, MEDIATYPESCLASS, NULL, 0, 0);
    if (cl == NULL) {
        return;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)soundtrack_dispatch;
    AddClass(cl);
    SoundtrackClass = cl;
    mtl->mtl_SoundtrackClass = cl;
}

static MT_BOOPSI_DISPATCH(soundtrack_dispatch)
{
    /*
     * Concrete soundtrack plugins (mp3.mediatype, …) implement
     * MTM_TRIGGER / OM_GET.  Root only exists so MakeClass can derive.
     */
    return DoSuperMethodA(cl, obj, msg);
}
