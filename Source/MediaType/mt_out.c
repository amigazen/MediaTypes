/*
 * mt_out.c - MediaType CLI printers (MIME / DT / structured / meta).
 */

#include <exec/types.h>
#include <exec/lists.h>
#include <dos/dos.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <mediatypes/mt_amiga.h>
#include <proto/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/metadataclass.h>
#include "mediadtype.h"

static UBYTE g_line[MTCLI_LINE_MAX];
static UBYTE g_idBuf[MTCLI_ID_MAX];
static UBYTE g_valBuf[MTCLI_VAL_MAX];

VOID
MTOutError(ULONG modes, STRPTR msg)
{
    if ((modes & MTMODE_QUIET) != 0) {
        return;
    }
    if (msg != NULL) {
        Printf("%s\n", msg);
    }
}

VOID
MTOutMime(STRPTR mime, ULONG modes)
{
    (void)modes;
    if (mime != NULL && mime[0] != '\0') {
        Printf("%s\n", mime);
    } else {
        Printf("\n");
    }
}

VOID
MTOutDt(STRPTR basename, ULONG modes)
{
    (void)modes;
    if (basename != NULL && basename[0] != '\0') {
        Printf("%s\n", basename);
    } else {
        Printf("\n");
    }
}

static VOID
mt_id_to_str(ULONG id, STRPTR buf)
{
    buf[0] = (UBYTE)((id >> 24) & 0xFF);
    buf[1] = (UBYTE)((id >> 16) & 0xFF);
    buf[2] = (UBYTE)((id >> 8) & 0xFF);
    buf[3] = (UBYTE)(id & 0xFF);
    buf[4] = '\0';
}

static VOID
mt_format_meta_value(struct MTMetadata *m)
{
    struct MTRational *rat;

    g_valBuf[0] = '\0';
    if (m == NULL) {
        return;
    }
    switch (m->mm_Type) {
    case MMVT_STRING:
        if (m->mm_Data != NULL) {
            Strncpy((char *)g_valBuf, (char *)m->mm_Data, MTCLI_VAL_MAX - 1);
            g_valBuf[MTCLI_VAL_MAX - 1] = '\0';
        }
        break;
    case MMVT_LONG:
        if (m->mm_Data != NULL) {
            {
                APTR _mt_fmt_args[1];
                _mt_fmt_args[0] = (APTR)(*((ULONG *)m->mm_Data));
                VSNPrintf((char *)g_valBuf, sizeof(g_valBuf), "%lu", _mt_fmt_args);
            }
        }
        break;
    case MMVT_SLONG:
        if (m->mm_Data != NULL) {
            {
                APTR _mt_fmt_args[1];
                _mt_fmt_args[0] = (APTR)(*((LONG *)m->mm_Data));
                VSNPrintf((char *)g_valBuf, sizeof(g_valBuf), "%ld", _mt_fmt_args);
            }
        }
        break;
    case MMVT_RATIONAL:
        rat = (struct MTRational *)m->mm_Data;
        if (rat != NULL) {
            {
                APTR _mt_fmt_args[2];
                _mt_fmt_args[0] = (APTR)(rat->mr_Num);
                _mt_fmt_args[1] = (APTR)(rat->mr_Den);
                VSNPrintf((char *)g_valBuf, sizeof(g_valBuf), "%ld/%ld", _mt_fmt_args);
            }
        }
        break;
    case MMVT_DATE:
        if (m->mm_Data != NULL) {
            {
                APTR _mt_fmt_args[1];
                _mt_fmt_args[0] = (APTR)(*((ULONG *)m->mm_Data));
                VSNPrintf((char *)g_valBuf, sizeof(g_valBuf), "date %lu", _mt_fmt_args);
            }
        }
        break;
    case MMVT_BINARY:
        {
                APTR _mt_fmt_args[3];
                _mt_fmt_args[0] = (APTR)(m->mm_Length);
                _mt_fmt_args[1] = (APTR)(m->mm_MIME ? " " : "");
                _mt_fmt_args[2] = (APTR)(m->mm_MIME ? (char *)m->mm_MIME : "");
                VSNPrintf((char *)g_valBuf, sizeof(g_valBuf), "<%lu bytes%s%s>", _mt_fmt_args);
            }
        break;
    case MMVT_FLAGS:
        if (m->mm_Data != NULL) {
            {
                APTR _mt_fmt_args[1];
                _mt_fmt_args[0] = (APTR)(*((ULONG *)m->mm_Data));
                VSNPrintf((char *)g_valBuf, sizeof(g_valBuf), "0x%08lx", _mt_fmt_args);
            }
        }
        break;
    default:
        {
                APTR _mt_fmt_args[2];
                _mt_fmt_args[0] = (APTR)(m->mm_Type);
                _mt_fmt_args[1] = (APTR)(m->mm_Length);
                VSNPrintf((char *)g_valBuf, sizeof(g_valBuf), "type %lu len %lu", _mt_fmt_args);
            }
        break;
    }
}

static VOID
mt_print_meta_list(struct List *list)
{
    struct Node *n;
    struct MTMetadata *m;
    STRPTR key;

    if (list == NULL) {
        return;
    }
    Printf("--- metadata ---\n");
    for (n = list->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        m = (struct MTMetadata *)n;
        mt_id_to_str(m->mm_ID, (STRPTR)g_idBuf);
        key = m->mm_NativeKey;
        mt_format_meta_value(m);
        if (key != NULL && key[0] != '\0') {
            Printf("%s  %s  %s\n", g_idBuf, key, g_valBuf);
        } else {
            Printf("%s  %s\n", g_idBuf, g_valBuf);
        }
    }
}

VOID
MTOutStructured(struct MTProbeResult *pr, Object *o, ULONG modes)
{
    STRPTR basename;
    STRPTR name;
    STRPTR mime;
    ULONG groupID;
    ULONG interfaces;
    ULONG flags;
    struct TagItem gtags[6];
    struct List *metaList;
    Object *obj;

    if (pr == NULL) {
        return;
    }

    basename = pr->basename;
    name = pr->name;
    mime = pr->mime;
    groupID = pr->groupID;
    interfaces = pr->interfaces;
    flags = pr->flags;
    obj = o;

    /* Prefer live object attrs when open. */
    if (obj != NULL) {
        gtags[0].ti_Tag = MTA_BaseName;
        gtags[0].ti_Data = (ULONG)&basename;
        gtags[1].ti_Tag = MTA_Name;
        gtags[1].ti_Data = (ULONG)&name;
        gtags[2].ti_Tag = MTA_SupportedInterfaces;
        gtags[2].ti_Data = (ULONG)&interfaces;
        gtags[3].ti_Tag = TAG_DONE;
        GetMTAttrsA(obj, gtags);
    }

    Printf("Path: %s\n", pr->path != NULL ? pr->path : (STRPTR)"");
    Printf("Size: %lu\n", pr->size);
    Printf("BaseName: %s\n", basename != NULL ? basename : (STRPTR)"");
    Printf("Name: %s\n", name != NULL ? name : (STRPTR)"");
    if (groupID != 0) {
        mt_id_to_str(groupID, (STRPTR)g_idBuf);
        Printf("Group: %s\n", g_idBuf);
    } else {
        Printf("Group:\n");
    }
    Printf("MIME: %s\n", mime != NULL ? mime : (STRPTR)"");

    if ((modes & MTMODE_VERBOSE) != 0) {
        Printf("Plugin: %s\n",
            (flags & MTNF_PLUGIN_PRESENT) ? "present" : "absent");
        {
                APTR _mt_fmt_args[1];
                _mt_fmt_args[0] = (APTR)(interfaces);
                VSNPrintf((char *)g_line, sizeof(g_line), "0x%08lx", _mt_fmt_args);
            }
        Printf("Interfaces: %s\n", g_line);
    }

    if ((modes & MTMODE_META) != 0 && obj != NULL) {
        metaList = ListMTMetadataA(obj, NULL);
        if (metaList != NULL) {
            mt_print_meta_list(metaList);
            FreeMTMetadataList(metaList);
        } else {
            Printf("--- metadata ---\n");
            Printf("(none)\n");
        }
    }
}
