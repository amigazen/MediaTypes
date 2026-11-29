/*
 * xmlparse.h - Small DOM-style XML parser for svg.mediatype.
 *
 * Copyright (C) 2026 amigazen project
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted under the terms of the BSD license.
 *
 * Design notes:
 *   - Destructive: separator bytes in the input become NULs so names
 *     are usable as C strings.  Attribute values and text are
 *     entity-decoded into the caller's pool.
 *   - All nodes/attrs come from a CreatePool(); DeletePool() frees the
 *     whole tree.
 *   - Lenient: malformed XML skips forward to the next '<'.
 */

#ifndef XMLPARSE_H
#define XMLPARSE_H

#include <exec/types.h>

/* Node types */
#define XMLN_ELEMENT   1
#define XMLN_TEXT      2

struct XmlAttr
{  struct XmlAttr *next;
   UBYTE *name;            /* NUL-terminated (in-place in buffer) */
   UBYTE *value;           /* NUL-terminated, pool allocated */
   LONG namelen;
   LONG valuelen;
};

struct XmlNode
{  USHORT type;
   USHORT pad;
   UBYTE *name;            /* element name, NUL-terminated */
   UBYTE *text;            /* text content for XMLN_TEXT, pool allocated */
   LONG namelen;
   LONG textlen;
   struct XmlAttr *attrs;
   struct XmlNode *parent;
   struct XmlNode *firstchild;
   struct XmlNode *lastchild;
   struct XmlNode *nextsibling;
};

/* Parse a buffer in place.  pool must be a valid memory pool created
 * with CreatePool().  Returns the root element node (the outermost
 * tag, e.g. <svg>), or NULL on out-of-memory or completely-empty
 * input.  The buffer is modified during parsing. */
struct XmlNode *XmlParse(APTR pool, UBYTE *buffer, LONG length);

/* Find an attribute by name (case-insensitive).  Returns NULL if no
 * such attribute exists.  Returns a NUL-terminated string owned by the
 * parser pool. */
UBYTE *XmlAttrValue(struct XmlNode *node, const char *name);

/* Same, but also returns the length. */
UBYTE *XmlAttrValueLen(struct XmlNode *node, const char *name, LONG *length);

/* Case-insensitive name match (n bytes of element name vs. literal). */
BOOL XmlNameIs(struct XmlNode *node, const char *name);

#endif
