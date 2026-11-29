/*
 * mt_music.c - music.mediatype root class (in-library).
 */

#include <exec/types.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <datatypes/datatypes.h>
#include <datatypes/soundclass.h>
#include <libraries/musicclass.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

static Class *MusicClass = NULL;

static MT_BOOPSI_DISPATCH(music_dispatch);

void
MTMusicClassInit(struct MediaTypesLib *mtl)
{
    Class *cl;

    if (mtl == NULL || MusicClass != NULL) {
        return;
    }
    cl = MakeClass(MUSICMEDIATYPECLASS, MEDIATYPESCLASS, NULL,
        sizeof(struct MusicInfo), 0);
    if (cl == NULL) {
        return;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)music_dispatch;
    AddClass(cl);
    MusicClass = cl;
    mtl->mtl_MusicClass = cl;
}

static ULONG
music_trigger(struct MusicInfo *mi, ULONG fn, APTR data)
{
    (void)data;
    if (mi == NULL) {
        return 0;
    }
    /* Use musicclass MTM_* only — STM_* from soundclass collide numerically. */
    switch (fn) {
        case MTM_PLAY:
            mi->mi_Flags |= MUSICF_PLAYING;
            mi->mi_Flags &= ~MUSICF_PAUSED;
            return 1;
        case MTM_PAUSE:
            mi->mi_Flags |= MUSICF_PAUSED;
            return 1;
        case MTM_STOP:
            mi->mi_Flags &= ~(MUSICF_PLAYING | MUSICF_PAUSED);
            mi->mi_CurrentMs = 0;
            return 1;
        case MTM_RESUME:
            mi->mi_Flags |= MUSICF_PLAYING;
            mi->mi_Flags &= ~MUSICF_PAUSED;
            return 1;
        case MTM_SEEK:
            if (data != NULL) {
                mi->mi_CurrentMs = *((ULONG *)data);
            }
            return 1;
        default:
            return 0;
    }
}

static MT_BOOPSI_DISPATCH(music_dispatch)
{
    struct MusicInfo *mi;
    struct mtTrigger *dtt;

    if (msg->MethodID == OM_NEW || msg->MethodID == OM_DISPOSE) {
        return DoSuperMethodA(cl, obj, msg);
    }
    if (msg->MethodID == MTM_TRIGGER) {
        mi = (struct MusicInfo *)INST_DATA(cl, obj);
        dtt = (struct mtTrigger *)msg;
        return music_trigger(mi, dtt->mtt_Function, dtt->mtt_Data);
    }
    return DoSuperMethodA(cl, obj, msg);
}
