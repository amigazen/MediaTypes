/*
 * svgtext.c - Optional ttengine.library text rendering for svg.mediatype.
 *
 * Copyright (C) 2026 amigazen project.  BSD license.
 *
 * See svgtext.h for the architecture.  In short: <text> elements are
 * parsed during the DOM walk in svg_render.c and appended to a list of
 * SvgTextRun structs; after the vector layer has been painted into the
 * chunky RGB24 buffer, SvgTextRenderRGB24() rasterises each run to an
 * 8-bit coverage pixmap with TT_GetPixmapA() and alpha-blends it into
 * that buffer.
 *
 * Implementation notes
 * --------------------
 *   - This is the ONLY translation unit that touches ttengine.library.
 *     The rest of the plugin builds, links and runs without it: the
 *     library pragmas only generate JSR-via-base code that is never
 *     reached while TTEngineBase is NULL, because every entry point
 *     here short-circuits on SvgTextIsAvailable().
 *
 *   - Only the array (...A) forms of ttengine functions are called.
 *     The SAS/C pragma file provides no tagcall variants, so the
 *     varargs forms (TT_GetPixmap, TT_OpenFont, ...) would not link.
 *
 *   - ttengine keys its per-RastPort rendering environment on the
 *     RastPort ADDRESS.  TT_SetFont, TT_SetAttrsA, TT_GetAttrsA and
 *     TT_TextExtent never dereference anything but rp->BitMap, which
 *     the library tolerates being NULL (it then simply skips its
 *     CyberGraphX destination probing).  So a zeroed stack RastPort is
 *     enough for metrics; no graphics.library call, BitMap or Screen
 *     is involved, and TT_DoneRastPort() releases the environment.
 *
 *   - Parsing is done in place on the XML attribute values, which
 *     xmlparse.c has already entity-decoded and NUL terminated.  The
 *     inline-style parser temporarily patches separators and restores
 *     them, so any string that must outlive that is copied into the
 *     pool first.
 *
 *   - C89 / ANSI C only.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <utility/tagitem.h>

#include <proto/exec.h>

#include <mediatypes/mt_amiga.h>
#include "svgtext.h"
#include "xmlparse.h"

/* The pragma file refers to TTEngineBase, so it must be declared before
 * the pragma header is included.  The definition follows below. */
extern struct Library *TTEngineBase;

#include <libraries/ttengine.h>
#include <clib/ttengine_protos.h>
#include <pragma/ttengine_lib.h>

/* Opened optionally by startup.c, like LowLevelBase for svg_render.c. */
struct Library *TTEngineBase = NULL;

/* ------------------------------------------------------------------ */
/* Small ANSI helpers                                                  */
/* ------------------------------------------------------------------ */

/* Case-insensitive ASCII compare of two NUL-terminated strings.  Kept
 * local so we do not depend on the toolchain's stricmp spelling. */
static int Strieq(const UBYTE *a, const char *b)
{  UBYTE ca, cb;
   while(*a && *b)
   {  ca=*a;
      cb=(UBYTE)*b;
      if(ca>='A' && ca<='Z') ca=(UBYTE)(ca-'A'+'a');
      if(cb>='A' && cb<='Z') cb=(UBYTE)(cb-'A'+'a');
      if(ca!=cb) return 0;
      a++; b++;
   }
   return (*a==0 && *b==0);
}

/* Case-insensitive match of the alen-byte, non-terminated token `a'
 * against the NUL-terminated literal `b'.  Used by the in-place
 * font-family list parser. */
static int StrieqN(const UBYTE *a, long alen, const char *b)
{  long i;
   long blen=0;
   UBYTE ca, cb;
   while(b[blen]) blen++;
   if(alen!=blen) return 0;
   for(i=0;i<alen;i++)
   {  ca=a[i];
      cb=(UBYTE)b[i];
      if(ca>='A' && ca<='Z') ca=(UBYTE)(ca-'A'+'a');
      if(cb>='A' && cb<='Z') cb=(UBYTE)(cb-'A'+'a');
      if(ca!=cb) return 0;
   }
   return 1;
}

/* Parse an optionally signed decimal number with optional fraction and
 * optional CSS unit suffix (px, pt, em, %, ...).  Units are swallowed
 * without interpretation: everything is treated as pixels, the same
 * policy the rest of the SVG plugin uses.
 *
 * Stores the value rounded to the nearest integer in *out and returns
 * the advanced pointer.  If no digits were seen *out is untouched and
 * the input pointer is returned unchanged. */
static UBYTE *ParseLongUnits(UBYTE *p, LONG *out)
{  LONG sign=1;
   LONG ipart=0;
   LONG fpart=0;
   LONG fscale=1;
   UBYTE *save=p;
   int   any=0;
   if(!p) return p;
   while(*p==' '||*p=='\t'||*p==',') p++;
   if(*p=='+') p++;
   else if(*p=='-') { sign=-1; p++; }
   while(*p>='0' && *p<='9') { ipart=ipart*10+(*p-'0'); p++; any=1; }
   if(*p=='.')
   {  p++;
      while(*p>='0' && *p<='9' && fscale<10000)
      {  fpart=fpart*10+(*p-'0');
         fscale*=10;
         p++;
         any=1;
      }
      while(*p>='0' && *p<='9') p++;
   }
   if(!any) return save;
   if(fscale>1 && fpart*2>=fscale) ipart++;
   while((*p>='a' && *p<='z') || (*p>='A' && *p<='Z') || *p=='%') p++;
   *out = sign*ipart;
   return p;
}

/* Read the first number of a possibly multi-valued attribute (SVG lets
 * x/y on <text> be a list applying to successive glyphs; we take the
 * first). */
static LONG NumAttr1(struct XmlNode *node, const char *name, LONG def)
{  UBYTE *v=XmlAttrValue(node,name);
   LONG out=def;
   if(!v) return def;
   ParseLongUnits(v,&out);
   return out;
}

/* ------------------------------------------------------------------ */
/* Fixed-point matrix transform                                        */
/* ------------------------------------------------------------------ */

/* 16.16 multiply without 64-bit arithmetic; same algorithm as fmul() in
 * svg_render.c. */
static LONG Fmul1616(LONG a, LONG b)
{  LONG  ah, bh;
   ULONG al, bl;
   ah = a >> 16;
   bh = b >> 16;
   al = (ULONG)a & 0xffffUL;
   bl = (ULONG)b & 0xffffUL;
   return ((ah * bh) << 16)
        + ah * (LONG)bl
        + (LONG)al * bh
        + (LONG)((al * bl) >> 16);
}

/* M is six 16.16 LONGs (a,b,c,d,e,f): (x,y) maps to
 * (a*x + c*y + e, b*x + d*y + f).  Returns integer raster pixels. */
static void Mxform(const LONG *M, LONG x16, LONG y16,
   LONG *rx, LONG *ry)
{  LONG nx, ny;
   if(M[1]==0 && M[2]==0)
   {  nx = Fmul1616(M[0],x16) + M[4];
      ny = Fmul1616(M[3],y16) + M[5];
   }
   else
   {  nx = Fmul1616(M[0],x16) + Fmul1616(M[2],y16) + M[4];
      ny = Fmul1616(M[1],x16) + Fmul1616(M[3],y16) + M[5];
   }
   *rx = nx>>16;
   *ry = ny>>16;
}

/* Approximate the uniform scale of M as the mean of the X and Y axis
 * scales (each the larger magnitude of its two matrix terms).  Exact
 * for axis-aligned CTMs and never zero for a usable matrix, which
 * matters because a zero font size makes TT_OpenFontA fail. */
static LONG MScale1616(const LONG *M)
{  LONG sx, sy, sc;
   sx = M[0]; if(sx<0) sx=-sx;
   sc = M[2]; if(sc<0) sc=-sc;
   if(sc>sx) sx=sc;
   sy = M[3]; if(sy<0) sy=-sy;
   sc = M[1]; if(sc<0) sc=-sc;
   if(sc>sy) sy=sc;
   return (sx+sy)>>1;
}

/* ------------------------------------------------------------------ */
/* Style cascade for font-related properties                           */
/* ------------------------------------------------------------------ */

/* Font style derived from the <text>'s presentation attributes and
 * inline style="...".  family_raw points either at an entity-decoded
 * attribute value (stable for the life of the pool) or at a pool copy
 * made when the value came from an inline style declaration, because
 * the inline-style splitter restores separators in the source buffer
 * on the way out. */
struct FontStyle
{  UBYTE *family_raw;         /* unparsed font-family list           */
   LONG   size_units;         /* font-size in SVG user units, 0=auto */
   UBYTE  bold;
   UBYTE  italic;
   UBYTE  anchor;
   UBYTE  pad;
};

static void FsInit(struct FontStyle *fs)
{  fs->family_raw=NULL;
   fs->size_units=0;
   fs->bold=0;
   fs->italic=0;
   fs->anchor=SVGT_ANCHOR_START;
   fs->pad=0;
}

/* Pool-allocated NUL-terminated copy of n bytes. */
static UBYTE *PoolStrdup(APTR pool, const UBYTE *src, long n)
{  UBYTE *dup;
   if(!src || n<0) return NULL;
   dup=(UBYTE *)AllocPooled(pool,(ULONG)(n+1));
   if(!dup) return NULL;
   if(n>0) CopyMem(src, dup, (ULONG)n);
   dup[n]=0;
   return dup;
}

/* CSS font-weight to bold flag.  Numeric weights >= 600 are bold. */
static UBYTE WeightIsBold(const UBYTE *v)
{  long n=0;
   const UBYTE *p=v;
   int any=0;
   if(!v) return 0;
   while(*p==' '||*p=='\t') p++;
   if(Strieq(p,"bold"))  return 1;
   if(Strieq(p,"bolder")) return 1;
   if(Strieq(p,"normal")) return 0;
   if(Strieq(p,"lighter")) return 0;
   while(*p>='0' && *p<='9') { n=n*10+(*p-'0'); p++; any=1; }
   if(!any) return 0;
   return (UBYTE)(n>=600);
}

static UBYTE StyleIsItalic(const UBYTE *v)
{  if(!v) return 0;
   while(*v==' '||*v=='\t') v++;
   if(Strieq(v,"italic")) return 1;
   if(Strieq(v,"oblique")) return 1;
   return 0;
}

static UBYTE ParseAnchor(const UBYTE *v)
{  if(!v) return SVGT_ANCHOR_START;
   while(*v==' '||*v=='\t') v++;
   if(Strieq(v,"middle")) return SVGT_ANCHOR_MIDDLE;
   if(Strieq(v,"end"))    return SVGT_ANCHOR_END;
   return SVGT_ANCHOR_START;
}

/* Apply one `key: value' declaration to fs.  When `stable_pool' is
 * non-NULL any string kept past the caller's separator restore is
 * copied into that pool; when NULL the caller guarantees `value' is
 * already stable storage. */
static void FsApplyPair(struct FontStyle *fs, UBYTE *key, UBYTE *value,
   APTR stable_pool)
{  if(Strieq(key,"font-family"))
   {  if(stable_pool)
      {  long vlen=0;
         while(value[vlen]) vlen++;
         fs->family_raw=PoolStrdup(stable_pool,value,vlen);
      }
      else
      {  fs->family_raw=value;
      }
   }
   else if(Strieq(key,"font-size"))
   {  LONG n=0;
      ParseLongUnits(value,&n);
      if(n>0) fs->size_units=n;
   }
   else if(Strieq(key,"font-weight"))
   {  fs->bold=WeightIsBold(value);
   }
   else if(Strieq(key,"font-style"))
   {  fs->italic=StyleIsItalic(value);
   }
   else if(Strieq(key,"text-anchor"))
   {  fs->anchor=ParseAnchor(value);
   }
   else if(Strieq(key,"font"))
   {  /* CSS shorthand `font: italic bold 12px Family'.  Parsed only far
       * enough to pick out bold/italic, the size token and the family
       * tail; a full shorthand parser is more than real SVG needs. */
      UBYTE *p=value;
      UBYTE *tok;
      UBYTE save;
      LONG nval=0;
      long tlen;
      UBYTE *q;
      while(*p)
      {  while(*p==' '||*p=='\t') p++;
         if(!*p) break;
         tok=p;
         while(*p && *p!=' ' && *p!='\t' && *p!=',') p++;
         save=*p;
         *p=0;
         if(Strieq(tok,"italic")||Strieq(tok,"oblique")) fs->italic=1;
         else if(Strieq(tok,"bold")) fs->bold=1;
         else if(*tok>='0' && *tok<='9')
         {  nval=0;
            ParseLongUnits(tok,&nval);
            if(nval>0) fs->size_units=nval;
         }
         else if(*tok>0)
         {  if(stable_pool)
            {  tlen=0;
               q=tok;
               while(q[tlen]) tlen++;
               fs->family_raw=PoolStrdup(stable_pool,tok,tlen);
            }
            else
            {  fs->family_raw=tok;
            }
         }
         *p=save;
         if(*p) p++;
      }
   }
}

/* Destructive splitter for `key: value; ...' declarations.  Separators
 * are temporarily replaced by NULs and restored after each pair, so the
 * attribute value is intact when this returns.  `pool' is forwarded to
 * FsApplyPair so captured family strings survive the restore. */
static void FsApplyInlineStyle(struct FontStyle *fs, UBYTE *str, APTR pool)
{  UBYTE *p=str;
   UBYTE *key, *val, *pend, *vend;
   UBYTE saveK, saveV;
   if(!p) return;
   while(*p)
   {  while(*p==' '||*p=='\t'||*p==';'||*p=='\n'||*p=='\r') p++;
      if(!*p) break;
      key=p;
      while(*p && *p!=':' && *p!=';') p++;
      if(*p!=':')
      {  while(*p && *p!=';') p++;
         continue;
      }
      pend=p;
      while(pend>key && (pend[-1]==' '||pend[-1]=='\t')) pend--;
      saveK=*pend;
      *pend=0;
      p++;
      while(*p==' '||*p=='\t') p++;
      val=p;
      while(*p && *p!=';') p++;
      vend=p;
      while(vend>val && (vend[-1]==' '||vend[-1]=='\t')) vend--;
      saveV=*vend;
      *vend=0;
      FsApplyPair(fs,key,val,pool);
      *vend=saveV;
      *pend=saveK;
      if(*p==';') p++;
   }
}

/* Read every font-related presentation attribute and the inline
 * style="..." off `node'.  Presentation attributes apply first and
 * style="..." overrides them, matching the SVG/CSS cascade. */
static void FsReadFromNode(struct FontStyle *fs, struct XmlNode *node,
   APTR pool)
{  UBYTE *v;
   LONG n;
   v=XmlAttrValue(node,"font-family"); if(v) fs->family_raw=v;
   v=XmlAttrValue(node,"font-size");
   if(v)
   {  n=0;
      ParseLongUnits(v,&n);
      if(n>0) fs->size_units=n;
   }
   v=XmlAttrValue(node,"font-weight"); if(v) fs->bold=WeightIsBold(v);
   v=XmlAttrValue(node,"font-style");  if(v) fs->italic=StyleIsItalic(v);
   v=XmlAttrValue(node,"text-anchor"); if(v) fs->anchor=ParseAnchor(v);
   v=XmlAttrValue(node,"style");       if(v) FsApplyInlineStyle(fs,v,pool);
}

/* ------------------------------------------------------------------ */
/* Font-family list -> primary family + generic fallback               */
/* ------------------------------------------------------------------ */

/* Pick the first concrete (non-generic) family from a CSS list and a
 * ttengine generic fallback from any generic keyword in the list.  Both
 * results are pool-allocated NUL-terminated copies.
 *
 * CSS generics recognised: serif, sans-serif, monospace, cursive,
 * fantasy.  "monospace" maps to the ttengine/AWeb spelling
 * "monospaced".  A list holding only generics yields the generic as
 * primary, which ttengine resolves through its family table. */
static void FamilyPick(APTR pool, const UBYTE *raw,
   UBYTE **out_primary, UBYTE **out_generic)
{  const UBYTE *p=raw;
   const UBYTE *tok_start;
   const UBYTE *tok_end;
   const char *generic_seen=NULL;
   const UBYTE *primary_start=NULL;
   int primary_is_generic=0;
   long primary_len=0;
   long len;
   long gl;
   UBYTE quote;
   UBYTE *dup;
   *out_primary=NULL;
   *out_generic=NULL;
   if(!raw) return;
   while(*p)
   {  quote=0;
      while(*p==',' || *p==' ' || *p=='\t' || *p=='\n' || *p=='\r') p++;
      if(!*p) break;
      if(*p=='"' || *p=='\'') { quote=*p; p++; }
      tok_start=p;
      if(quote)
      {  while(*p && *p!=quote) p++;
         tok_end=p;
         if(*p==quote) p++;
      }
      else
      {  while(*p && *p!=',') p++;
         tok_end=p;
         while(tok_end>tok_start
            && (tok_end[-1]==' '||tok_end[-1]=='\t')) tok_end--;
      }
      len=(long)(tok_end-tok_start);
      if(len<=0) continue;
      if(StrieqN(tok_start,len,"serif"))
      {  if(!generic_seen) generic_seen="serif";
         if(!primary_start)
         {  primary_start=(const UBYTE *)"serif";
            primary_len=5;
            primary_is_generic=1;
         }
         continue;
      }
      if(StrieqN(tok_start,len,"sans-serif"))
      {  if(!generic_seen) generic_seen="sans-serif";
         if(!primary_start)
         {  primary_start=(const UBYTE *)"sans-serif";
            primary_len=10;
            primary_is_generic=1;
         }
         continue;
      }
      if(StrieqN(tok_start,len,"monospace")
      || StrieqN(tok_start,len,"monospaced"))
      {  if(!generic_seen) generic_seen="monospaced";
         if(!primary_start)
         {  primary_start=(const UBYTE *)"monospaced";
            primary_len=10;
            primary_is_generic=1;
         }
         continue;
      }
      if(StrieqN(tok_start,len,"cursive")
      || StrieqN(tok_start,len,"fantasy"))
      {  if(!generic_seen) generic_seen="default";
         continue;
      }
      /* A concrete family beats a generic placeholder; among concrete
       * names the first wins. */
      if(!primary_start || primary_is_generic)
      {  primary_start=tok_start;
         primary_len=len;
         primary_is_generic=0;
      }
   }
   if(primary_start && primary_len>0)
   {  dup=(UBYTE *)AllocPooled(pool,(ULONG)(primary_len+1));
      if(dup)
      {  CopyMem(primary_start, dup, (ULONG)primary_len);
         dup[primary_len]=0;
         *out_primary=dup;
      }
   }
   if(generic_seen)
   {  gl=(long)MT_StrLen(generic_seen);
      dup=(UBYTE *)AllocPooled(pool,(ULONG)(gl+1));
      if(dup)
      {  CopyMem(generic_seen, dup, (ULONG)gl);
         dup[gl]=0;
         *out_generic=dup;
      }
   }
}

/* ------------------------------------------------------------------ */
/* Whitespace-collapsing UTF-8 buffer                                  */
/* ------------------------------------------------------------------ */

/* Append n bytes of src to *buf (capacity *cap, length *len), growing
 * geometrically.  Pool memory cannot be resized, so growth allocates a
 * new block and abandons the old one to the pool.  Returns FALSE on
 * allocation failure. */
static BOOL TbufAppend(APTR pool, UBYTE **buf, long *cap, long *len,
   const UBYTE *src, long n)
{  long need=*len+n+1;
   long ncap;
   UBYTE *nb;
   if(need>*cap)
   {  ncap=*cap? *cap*2 : 64;
      while(ncap<need) ncap*=2;
      nb=(UBYTE *)AllocPooled(pool,(ULONG)ncap);
      if(!nb) return FALSE;
      if(*len>0) CopyMem(*buf, nb, (ULONG)*len);
      *buf=nb;
      *cap=ncap;
   }
   CopyMem(src, *buf+*len, (ULONG)n);
   *len+=n;
   (*buf)[*len]=0;
   return TRUE;
}

/* Append one space unless the buffer already ends in one. */
static BOOL TbufAppendSpace(APTR pool, UBYTE **buf, long *cap, long *len)
{  const UBYTE sp=(UBYTE)' ';
   if(*len>0 && (*buf)[*len-1]==' ') return TRUE;
   return TbufAppend(pool,buf,cap,len,&sp,1);
}

/* Append the text of an XMLN_TEXT node with whitespace runs collapsed
 * to a single space (the default xml:space behaviour; "preserve" is not
 * supported). */
static BOOL TbufAppendTextCollapsed(APTR pool, UBYTE **buf, long *cap,
   long *len, const UBYTE *src, long n)
{  long i;
   long start;
   int prev_was_ws;
   int is_ws;
   UBYTE c;
   if(!src || n<=0) return TRUE;
   prev_was_ws=0;
   start=-1;
   for(i=0;i<n;i++)
   {  c=src[i];
      is_ws=(c==' '||c=='\t'||c=='\n'||c=='\r');
      if(is_ws)
      {  if(start>=0)
         {  if(!TbufAppend(pool,buf,cap,len,src+start,i-start)) return FALSE;
            start=-1;
         }
         if(!prev_was_ws)
         {  if(!TbufAppendSpace(pool,buf,cap,len)) return FALSE;
         }
         prev_was_ws=1;
      }
      else
      {  if(start<0) start=i;
         prev_was_ws=0;
      }
   }
   if(start>=0)
   {  if(!TbufAppend(pool,buf,cap,len,src+start,n-start)) return FALSE;
   }
   return TRUE;
}

/* Recurse into a <text>/<tspan> subtree collecting UTF-8 text.  Element
 * kinds other than tspan/textPath/a are skipped, so <title>, <desc> and
 * other non-rendering content never leak into the output. */
static BOOL TbufCollect(APTR pool, UBYTE **buf, long *cap, long *len,
   struct XmlNode *node)
{  struct XmlNode *child;
   if(!node) return TRUE;
   for(child=node->firstchild; child; child=child->nextsibling)
   {  if(child->type==XMLN_TEXT)
      {  if(child->text && child->textlen>0)
         {  if(!TbufAppendTextCollapsed(pool,buf,cap,len,
               child->text,child->textlen)) return FALSE;
         }
      }
      else if(child->type==XMLN_ELEMENT)
      {  if(XmlNameIs(child,"tspan") || XmlNameIs(child,"textPath")
          || XmlNameIs(child,"a"))
         {  if(!TbufCollect(pool,buf,cap,len,child)) return FALSE;
         }
      }
   }
   return TRUE;
}

/* Count Unicode codepoints in a UTF-8 string: every byte that is not a
 * continuation byte (10xxxxxx) starts a codepoint.  Malformed input is
 * tolerated; ttengine substitutes a replacement glyph. */
static LONG Utf8CountGlyphs(const UBYTE *s, LONG n)
{  LONG i;
   LONG g=0;
   for(i=0;i<n;i++)
   {  if((s[i] & 0xC0) != 0x80) g++;
   }
   return g;
}

/* ------------------------------------------------------------------ */
/* Public: SvgTextListInit / SvgTextIsAvailable                        */
/* ------------------------------------------------------------------ */

void SvgTextListInit(struct SvgTextList *list)
{  if(!list) return;
   list->head=NULL;
   list->tail=NULL;
   list->count=0;
}

BOOL SvgTextIsAvailable(void)
{  return (BOOL)(TTEngineBase!=NULL);
}

/* ------------------------------------------------------------------ */
/* Public: SvgTextAccumulate                                           */
/* ------------------------------------------------------------------ */

void SvgTextAccumulate(APTR pool, struct SvgTextList *list,
   struct XmlNode *node, const LONG *M,
   ULONG fillrgb, BOOL fillvalid)
{  struct FontStyle fs;
   UBYTE *buf=NULL;
   long   buflen=0;
   long   bufcap=0;
   long   lead;
   long   dl;
   UBYTE *primary=NULL;
   UBYTE *generic=NULL;
   LONG   x_user, y_user;
   LONG   raster_x=0, raster_y=0;
   LONG   pix_size;
   LONG   scale16;
   LONG   glyphs;
   struct SvgTextRun *run;
   const char *def;

   if(!pool || !list || !node || !M) return;
   if(!SvgTextIsAvailable()) return;
   if(!fillvalid) return;

   FsInit(&fs);
   FsReadFromNode(&fs,node,pool);
   x_user = (NumAttr1(node,"x",0)) << 16;
   y_user = (NumAttr1(node,"y",0)) << 16;

   /* Map font-size from user units to raster pixels through the CTM
    * scale.  A missing size falls back to CSS medium (16px); dropping
    * every styleless <text> would erase too much real content. */
   if(fs.size_units<=0) fs.size_units=16;
   scale16=MScale1616(M);
   if(scale16<=0) scale16=0x10000L;
   pix_size = Fmul1616((fs.size_units<<16),scale16) >> 16;
   if(pix_size<6) pix_size=6;
   if(pix_size>1024) pix_size=1024;

   /* SVG y on <text> is the baseline. */
   Mxform(M,x_user,y_user,&raster_x,&raster_y);

   FamilyPick(pool,fs.family_raw,&primary,&generic);
   if(!primary)
   {  def="sans-serif";
      dl=(long)MT_StrLen(def);
      primary=(UBYTE *)AllocPooled(pool,(ULONG)(dl+1));
      if(primary)
      {  CopyMem(def, primary, (ULONG)dl);
         primary[dl]=0;
      }
   }

   if(!TbufCollect(pool,&buf,&bufcap,&buflen,node)) return;
   if(buflen<=0 || !buf) return;

   /* Trim whitespace left over from the collapse rule. */
   while(buflen>0 && buf[buflen-1]==' ')
   {  buflen--;
      buf[buflen]=0;
   }
   if(buflen<=0) return;
   lead=0;
   while(lead<buflen && buf[lead]==' ') lead++;
   if(lead>0)
   {  MT_MemMove(buf, buf+lead, (ULONG)(buflen-lead));
      buflen-=lead;
      buf[buflen]=0;
   }
   if(buflen<=0) return;

   glyphs=Utf8CountGlyphs(buf,buflen);
   if(glyphs<=0) return;

   run=(struct SvgTextRun *)AllocPooled(pool,sizeof(struct SvgTextRun));
   if(!run) return;
   run->next=NULL;
   run->family=primary;
   run->family2=generic;
   run->utf8=buf;
   run->utf8len=buflen;
   run->glyphs=glyphs;
   run->raster_x=raster_x;
   run->raster_y=raster_y;
   run->pix_size=pix_size;
   run->rgb=fillrgb;
   run->bold=fs.bold;
   run->italic=fs.italic;
   run->anchor=fs.anchor;
   run->pad=0;

   if(list->tail) list->tail->next=run;
   else           list->head=run;
   list->tail=run;
   list->count++;
}

/* ------------------------------------------------------------------ */
/* Font opening                                                        */
/* ------------------------------------------------------------------ */

/* Map CSS-ish family names onto names that commonly exist in a
 * ttengine font database. */
static UBYTE *MapFamilyAlias(UBYTE *family)
{  if(!family) return NULL;
   if(Strieq(family,"serif")) return (UBYTE *)"Times New Roman";
   if(Strieq(family,"sans-serif")) return (UBYTE *)"Arial";
   if(Strieq(family,"sans")) return (UBYTE *)"Arial";
   if(Strieq(family,"monospace")) return (UBYTE *)"Courier New";
   if(Strieq(family,"monospaced")) return (UBYTE *)"Courier New";
   if(Strieq(family,"courier")) return (UBYTE *)"Courier New";
   return family;
}

static APTR TryOpenFontFamilyTable(UBYTE **familytable, LONG pix_size,
   ULONG weight, ULONG style)
{  struct TagItem tags[5];
   tags[0].ti_Tag=TT_FamilyTable;
   tags[0].ti_Data=(ULONG)familytable;
   tags[1].ti_Tag=TT_FontSize;
   tags[1].ti_Data=(ULONG)pix_size;
   tags[2].ti_Tag=TT_FontWeight;
   tags[2].ti_Data=weight;
   tags[3].ti_Tag=TT_FontStyle;
   tags[3].ti_Data=style;
   tags[4].ti_Tag=TAG_END;
   tags[4].ti_Data=0;
   return TT_OpenFontA(tags);
}

/* Open a ttengine font for a run: family table (primary, generic, then
 * common fallbacks), size, weight and style.  Returns NULL on failure;
 * the caller owns TT_CloseFont.  TT_Encoding is NOT an open tag (it is
 * get/set/pixmap only) and passing it makes the open fail, so encoding
 * is applied later via TT_SetAttrsA / the pixmap taglist. */
static APTR OpenFontForRun(struct SvgTextRun *run)
{  UBYTE *familytable[8];
   UBYTE *mapped_primary;
   UBYTE *mapped_fallback;
   ULONG weight;
   ULONG style;
   APTR font;
   long fi=0;

   if(!TTEngineBase || !run) return NULL;

   mapped_primary=MapFamilyAlias(run->family);
   mapped_fallback=MapFamilyAlias(run->family2);
   if(mapped_primary) familytable[fi++]=mapped_primary;
   if(mapped_fallback && (!mapped_primary
      || MT_StrCmp((char *)mapped_primary,(char *)mapped_fallback)!=0))
      familytable[fi++]=mapped_fallback;
   if(!mapped_fallback && run->family2) familytable[fi++]=run->family2;
   if(fi<7) familytable[fi++]=(UBYTE *)"Arial";
   if(fi<7) familytable[fi++]=(UBYTE *)"Times New Roman";
   if(fi<7) familytable[fi++]=(UBYTE *)"Courier New";
   if(fi<7) familytable[fi++]=(UBYTE *)"default";
   familytable[fi]=NULL;

   weight=(ULONG)(run->bold? TT_FontWeight_Bold : TT_FontWeight_Normal);
   style=(ULONG)(run->italic? TT_FontStyle_Italic : TT_FontStyle_Regular);

   font=TryOpenFontFamilyTable(familytable,run->pix_size,weight,style);
   if(font) return font;

   /* Some font databases lack separate bold/italic faces.  Text in a
    * regular face beats no text. */
   if(weight!=TT_FontWeight_Normal || style!=TT_FontStyle_Regular)
      font=TryOpenFontFamilyTable(familytable,run->pix_size,
         TT_FontWeight_Normal,TT_FontStyle_Regular);
   return font;
}

/* ------------------------------------------------------------------ */
/* Compositing                                                         */
/* ------------------------------------------------------------------ */

/* Alpha-blend an 8-bit coverage pixmap into the RGB24 buffer in colour
 * `color' (0xRRGGBB), with the pixmap's top-left corner at (ox,oy).
 * Coverage 0 leaves the destination alone, 255 overwrites it, anything
 * between is dst = (dst*(255-a) + src*a) / 255 with exact rounding.
 * Rows and columns outside the buffer are clipped. */
static void BlendPixmap(UBYTE *rgb, LONG width, LONG height, LONG bpr,
   const struct TT_Pixmap *pm, LONG ox, LONG oy, ULONG color)
{  LONG pw, ph;
   LONG x0, x1, y0, y1;
   LONG x, y;
   ULONG sr, sg, sb;
   ULONG a, t;
   const UBYTE *src;
   UBYTE *dst;

   pw=(LONG)pm->ttp_Width;
   ph=(LONG)pm->ttp_Height;
   if(pw<=0 || ph<=0 || !pm->ttp_Data) return;

   sr=(color>>16)&0xff;
   sg=(color>>8)&0xff;
   sb=color&0xff;

   y0=0;
   y1=ph;
   if(oy<0) y0=-oy;
   if(oy+ph>height) y1=height-oy;
   x0=0;
   x1=pw;
   if(ox<0) x0=-ox;
   if(ox+pw>width) x1=width-ox;
   if(x0>=x1 || y0>=y1) return;

   for(y=y0;y<y1;y++)
   {  src=pm->ttp_Data+(ULONG)y*(ULONG)pw+(ULONG)x0;
      dst=rgb+(ULONG)(oy+y)*(ULONG)bpr+(ULONG)(ox+x0)*3UL;
      for(x=x0;x<x1;x++)
      {  a=*src++;
         if(a==255UL)
         {  dst[0]=(UBYTE)sr;
            dst[1]=(UBYTE)sg;
            dst[2]=(UBYTE)sb;
         }
         else if(a)
         {  t=(ULONG)dst[0]*(255UL-a)+sr*a+128UL;
            dst[0]=(UBYTE)((t+(t>>8))>>8);
            t=(ULONG)dst[1]*(255UL-a)+sg*a+128UL;
            dst[1]=(UBYTE)((t+(t>>8))>>8);
            t=(ULONG)dst[2]*(255UL-a)+sb*a+128UL;
            dst[2]=(UBYTE)((t+(t>>8))>>8);
         }
         dst+=3;
      }
   }
}

/* Render one run.  Returns TRUE when something was composited.
 *
 * Placement.  Preferred path: TT_GetPixmapA with TT_DiskFontMetrics.
 * The pixmap then spans exactly TT_FontMaxTop rows above the baseline
 * plus TT_FontMaxBottom below, and starts at the pen x, so the glyph
 * origin is (bx, by - MaxTop) with no dependence on per-glyph extents.
 * Fallback (TT_GetAttrsA refuses TT_FontMaxTop): plain pixmap, whose
 * top-left lies at the baseline plus te_Extent.MinX/MinY from
 * TT_TextExtent.  Antialiasing is forced on for both so the extent and
 * the pixmap are rendered in the same mode. */
static BOOL RenderRun(struct SvgTextRun *run, UBYTE *rgb,
   LONG width, LONG height, LONG bpr)
{  struct RastPort rp;
   struct TextExtent te;
   struct TagItem tags[4];
   struct TT_Pixmap *pm;
   APTR font;
   ULONG maxtop=0;
   BOOL metrics=FALSE;
   BOOL drawn=FALSE;
   LONG bx, by, ox, oy;

   if(!run->utf8 || run->utf8len<=0 || run->glyphs<=0) return FALSE;

   font=OpenFontForRun(run);
   if(!font) return FALSE;

   /* Zeroed RastPort: only its address (and a NULL BitMap) matter. */
   MT_Clear(&rp, sizeof(rp));
   if(!TT_SetFont(&rp,font))
   {  TT_DoneRastPort(&rp);
      TT_CloseFont(font);
      return FALSE;
   }

   tags[0].ti_Tag=TT_Encoding;
   tags[0].ti_Data=(ULONG)TT_Encoding_UTF8;
   tags[1].ti_Tag=TT_Antialias;
   tags[1].ti_Data=(ULONG)TT_Antialias_On;
   tags[2].ti_Tag=TAG_END;
   tags[2].ti_Data=0;
   TT_SetAttrsA(&rp,tags);

   tags[0].ti_Tag=TT_FontMaxTop;
   tags[0].ti_Data=(ULONG)&maxtop;
   tags[1].ti_Tag=TAG_END;
   tags[1].ti_Data=0;
   if(TT_GetAttrsA(&rp,tags)>=1 && maxtop>0) metrics=TRUE;

   te.te_Width=0;
   te.te_Height=0;
   te.te_Extent.MinX=0;
   te.te_Extent.MinY=0;
   te.te_Extent.MaxX=0;
   te.te_Extent.MaxY=0;
   TT_TextExtent(&rp,run->utf8,(LONG)run->glyphs,&te);

   bx=run->raster_x;
   by=run->raster_y;
   if(run->anchor==SVGT_ANCHOR_MIDDLE) bx-=(LONG)(te.te_Width>>1);
   else if(run->anchor==SVGT_ANCHOR_END) bx-=(LONG)te.te_Width;

   tags[0].ti_Tag=TT_Encoding;
   tags[0].ti_Data=(ULONG)TT_Encoding_UTF8;
   tags[1].ti_Tag=TT_Antialias;
   tags[1].ti_Data=(ULONG)TT_Antialias_On;
   tags[2].ti_Tag=TT_DiskFontMetrics;
   tags[2].ti_Data=(ULONG)(metrics? TRUE : FALSE);
   tags[3].ti_Tag=TAG_END;
   tags[3].ti_Data=0;
   pm=TT_GetPixmapA(font,run->utf8,(ULONG)run->glyphs,tags);
   if(pm)
   {  if(metrics)
      {  ox=bx;
         oy=by-(LONG)maxtop;
      }
      else
      {  ox=bx+(LONG)te.te_Extent.MinX;
         oy=by+(LONG)te.te_Extent.MinY;
      }
      BlendPixmap(rgb,width,height,bpr,pm,ox,oy,run->rgb);
      TT_FreePixmap(pm);
      drawn=TRUE;
   }

   /* Release the environment before the font it references. */
   TT_DoneRastPort(&rp);
   TT_CloseFont(font);
   return drawn;
}

/* ------------------------------------------------------------------ */
/* Public: SvgTextRenderRGB24                                          */
/* ------------------------------------------------------------------ */

BOOL SvgTextRenderRGB24(UBYTE *rgb, LONG width, LONG height, LONG bpr,
   struct SvgTextList *list)
{  struct SvgTextRun *run;
   BOOL any=FALSE;

   if(!TTEngineBase) return FALSE;
   if(!rgb || width<=0 || height<=0 || bpr<width*3) return FALSE;
   if(!list || list->count<=0) return FALSE;

   for(run=list->head; run; run=run->next)
   {  if(RenderRun(run,rgb,width,height,bpr)) any=TRUE;
   }
   return any;
}
