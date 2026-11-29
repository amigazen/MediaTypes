/*
 * documentclass.h - document.mediatype root class contract.
 */

#ifndef LIBRARIES_DOCUMENTCLASS_H
#define LIBRARIES_DOCUMENTCLASS_H

#ifndef LIBRARIES_MEDIATYPESCLASS_H
#include <libraries/mediatypesclass.h>
#endif

#define DOCUMENTMEDIATYPECLASS  "document.mediatype"

#define CHAR_ENC_LATIN1   0
#define CHAR_ENC_ASCII    1
#define CHAR_ENC_UTF8     2
#define CHAR_ENC_UNICODE  3
#define CHAR_ENC_CUSTOM   4

#define DDTA_Document      (MTA_Dummy+300)
#define DDTA_PageCount     (MTA_Dummy+301)
#define DDTA_CurrentPage   (MTA_Dummy+302)
#define DDTA_Title         (MTA_Dummy+303)
#define DDTA_Author        (MTA_Dummy+304)
#define DDTA_Subject       (MTA_Dummy+305)
#define DDTA_Keywords      (MTA_Dummy+306)
#define DDTA_Scale         (MTA_Dummy+307)
#define DDTA_Rotation      (MTA_Dummy+308)
#define DDTA_ViewBox       (MTA_Dummy+309)
#define DDTA_ScrollX       (MTA_Dummy+310)
#define DDTA_ScrollY       (MTA_Dummy+311)
#define DDTA_NativeDPI     (MTA_Dummy+312)
#define DDTA_OutputDPI     (MTA_Dummy+313)
#define DDTA_Flags         (MTA_Dummy+314)
#define DDTA_Bookmark      (MTA_Dummy+315)
#define DDTA_FontList      (MTA_Dummy+316)
#define DDTA_DefaultFont   (MTA_Dummy+317)
#define DDTA_RenderQuality (MTA_Dummy+318)
#define DDTA_RenderFlags   (MTA_Dummy+319)

#define MTM_GOTO_PAGE      (MTM_Dummy+0x70)
#define MTM_NEXT_PAGE      (MTM_Dummy+0x71)
#define MTM_PREV_PAGE      (MTM_Dummy+0x72)
#define MTM_GOTO_BOOKMARK  (MTM_Dummy+0x73)
#define MTM_DRAW_PAGE      (MTM_Dummy+0x74)

#define DOCF_PAGINATED     (1<<0)
#define DOCF_BOOKMARKS     (1<<1)
#define DOCF_READONLY      (1<<3)
#define DOCF_LINKS         (1<<7)

struct FontResource
{
    struct MinNode  fr_Node;
    STRPTR          fr_Name;
    STRPTR          fr_Family;
    UBYTE           fr_Style;
    UBYTE           fr_Type;
    UWORD           fr_Size;
    APTR            fr_DiskFont;
    APTR            fr_FontData;
    ULONG           fr_FontDataSize;
    BOOL            fr_Installed;
    STRPTR          fr_Path;
};

struct Document
{
    ULONG         doc_NumPages;
    ULONG         doc_CurrentPage;
    struct List   doc_Pages;
    struct List   doc_FontResources;
    struct List   doc_Bookmarks;
    STRPTR        doc_Title;
    STRPTR        doc_Author;
    STRPTR        doc_Subject;
    UWORD         doc_Width;
    UWORD         doc_Height;
    ULONG         doc_Flags;
    struct IBox   doc_ViewBox;
    FLOAT         doc_Scale;
    ULONG         doc_Rotation;
    UBYTE         doc_CharEncoding;
    struct TextAttr doc_DefaultFont;
    struct Library *doc_CodesetBase;
    APTR          doc_FormatData;
};

struct Page
{
    struct MinNode  pg_Node;
    ULONG           pg_PageNum;
    UWORD           pg_Width;
    UWORD           pg_Height;
    struct List     pg_Elements;
    ULONG           pg_Flags;
    struct IBox     pg_Margins;
    APTR            pg_FormatData;
};

struct Element
{
    struct MinNode  el_Node;
    UWORD           el_Type;
    struct IBox     el_Bounds;
    ULONG           el_Flags;
    APTR            el_FormatData;
};

struct mtGotoPage
{
    ULONG MethodID;
    ULONG PageNum;
};

struct mtGotoBookmark
{
    ULONG MethodID;
    STRPTR BookmarkName;
};

#endif /* LIBRARIES_DOCUMENTCLASS_H */
