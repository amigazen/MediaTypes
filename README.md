# MediaTypes

This is **mediatypes.library**, a modern media framework for Amiga.

MediaTypes is a next-generation replacement for the classic **datatypes.library**: 
* .mediatype BOOPSI codecs for runtime expansion of media file type support, just like DataTypes
* Progressive loading from streaming sources
* Encode/Decode features allowing file conversion, a standard API for metadata extraction
* Zero-copy shared buffers with futureproof memory-grant style ownership management
* Backwards compatibility with DataTypes, and a familiar API
* In-memory decoding
* MIMEtype recognition

Also included are _MediaView_, a **MultiView** tool for MediaTypes and both _mediatype.datatype_ and _pictdt.mediatype_ to allow DataTypes aware application to load MediaTypes, and vice versa.

In the current versions, MediaTypes includes full support for:
* JPEG (encode/decode)
* PNG (encode/decode)
* WebP (decode)
* GIF (encode/decode) including AnimGIF
* MP3 audio (decode)
* SVG (decode)
* _pictdt.mediatype_ - a picture.datatype backend for support IFF, BMP and other classic bitmap picture formats
* _mediatype.datatype_ - let's DataTypes aware application load using MediaTypes

Additionally, MediaTypes includes provisional support for these multimedia container formats (but not for the multimedia streams within them):
* MP4
* Matroska MKV
* MPEG-TS
* OGG


## [amigazen project](http://www.amigazen.com)

*A web, suddenly*

*Forty years meditation*

*Minds awaken, free*

**amigazen project** is using modern software development tools and methods to update and rerelease classic Amiga open source software. Projects include a new AWeb, a new Amiga Python 2, and the ToolKit project - a universal SDK for Amiga.

Key to the amigazen project approach is ensuring every project can be built with the same common set of development tools and configurations, so the ToolKit project was created to provide a standard configuration for Amiga development. All *amigazen project* releases will be guaranteed to build against the ToolKit standard so that anyone can download and begin contributing straightaway without having to tailor the toolchain for their own setup.

The amigazen project philosophy is based on openness:

*Open* to anyone and everyone	- *Open* source and free for all	- *Open* your mind and create!

PRs for all projects are gratefully received at [GitHub](https://github.com/amigazen/). While the focus now is on classic 68k software, it is intended that all amigazen project releases can be ported to other Amiga-like systems including AROS and MorphOS where feasible.

## About MediaTypes

**datatypes.library** gave Amiga a single, elegant way to open and view or play pictures, sounds, and other media files from Workbench and applications without each application needing it's own file format decoders. 

**mediatypes.library** keeps the Amiga idea (sniff → open → use) and applies lessons learned since:

- **Performance** — contiguous `MTSource` Peek/Consume/Wait instead of byte-at-a-time methods; banded `MTImage` / interleaved `MTPcm`; worker jobs with coalesced progress events; optional CGX-aware blit paths
- **Compatibility** — familiar BOOPSI-style objects and group/MIME sniffing; datatype bridges where useful (`pictdt`); hosts such as AWebGo and MediaView can adopt MIME by MIME
- **Modularity** — one format ≈ one `.mediatype` plugin (`png`, `jpeg`, `gif`, `webp`, `svg`, `mp3`, `mp4`, …), loadable without rebuilding the library
- **Reliability** — explicit memory grants and residency under shared-memory AmigaOS; honest partial features instead of empty stubs that only pass feature tests; bounded workers and abortable jobs
- **Architectural separation of concerns** — MediaTypes owns **asset** workflows (identify, metadata, decode/encode, simple preview); **fastforward.library** owns clocked multiplex playback, A/V sync, and streaming graphs; soundtrack vs music roots keep PCM streams distinct from MIDI/sequencer scores

Headline capabilities in V51:

- **Picture path** — RGB masters, progressive decode jobs, multi-frame GIF + Pulse animation, SVG layout-box scaling, WebP/JPEG/PNG plugins
- **Soundtrack path** — `soundtrack.mediatype` + `MTPcm` / `MTIID_SOUNDTRACK`; `mp3.mediatype` via `mpega.library` (preview = host drains PCM; gapless/mix → FastForward later)
- **Containers** — `mp4` / `mkv` / `ogg` / `mpegts` enumerate tracks (`MCHF_ELEMENTARY`); demux clocks deferred to FastForward
- **Catalog / metadata** — identify, tags, thumbnails without forcing a full player
- **SDK & hosts** — headers/SFD, `mediatype.gadget` / `.image`, MediaView / ReView examples, `MediaType` CLI, `mttest`

MediaTypes targets AmigaOS 3.2 and AmigaOS 4.1 (68k), SAS/C + smake, and ToolKit-standard SDKs.

## Simple vs complex use

| Domain | Simple (on the object) | Complex in MediaTypes | Outside (FF / apps) |
|--------|------------------------|------------------------|---------------------|
| Picture | view, thumb, metadata | decode, convert, encode, write | full paint app |
| Sound sample | one-shot play, metadata | resample, trim, convert, encode | DAW / mixer |
| Soundtrack | preview play, metadata | Seek + DecodeFrames → PCM, remaster, encode | gapless, scrub, mix, net radio |
| Multiplex | track list, poster | catalog / stills | demux clocks, A/V sync |
| Document | page preview, text | page render, print, extract | full office app |

## Documentation

Normative design and API notes live under [`Doc/`](Doc/):

| Document | Role |
|----------|------|
| [Doc/mediatypes-architecture.md](Doc/mediatypes-architecture.md) | Layers, LVO map, contracts |
| [Doc/mediatypes-memory.md](Doc/mediatypes-memory.md) | Buffers, grants, residency |
| [Doc/mediatypes-image.md](Doc/mediatypes-image.md) | Picture domain, draw, progressive |
| [Doc/mediatypes-domains.md](Doc/mediatypes-domains.md) | Soundtrack / music / container / document |
| [Doc/mediatypes-containers.md](Doc/mediatypes-containers.md) | Multiplex & archive map |
| [Doc/mediatypes-catalog.md](Doc/mediatypes-catalog.md) | Library-style identify / metadata / thumbs |
| [Doc/mediatypes-codec-guide.md](Doc/mediatypes-codec-guide.md) | Writing `.mediatype` plugins |
| [Doc/mediatypes-aweb.md](Doc/mediatypes-aweb.md) | AWebGo imgsource integration |
| [SDK/Autodocs/mediatypes.doc](SDK/Autodocs/mediatypes.doc) | Public library autodoc |
| [SDK/Autodocs/mediatype_cl.doc](SDK/Autodocs/mediatype_cl.doc) | Plugin class autodoc |

## Building

Requires ToolKit / NDK 3.2-style includes and SAS/C with smake. Typical layout:

```
Source/library/          → mediatypes.library
Source/*.mediatype/      → smake per plugin → LIBS:MediaTypes/
SDK/                     → public headers, SFD, examples
```

Picture plugins need their engines on the Amiga (`png`/`jpeg`/`webp` trees include vendored sources). `mp3.mediatype` requires `LIBS:mpega.library`.

## Roadmap

### Lineage

MediaTypes continues the Amiga media-object idea that began with datatypes, rebuilt for networked progressive media, modular codecs, and a clear split from clocked players.

### V51

- Ship usable picture + soundtrack + container-enumerate paths for AWebGo, MediaView, and tools
- Grow encode/write and catalog APIs without turning the library into a video editor
- Keep FastForward as the home for multiplex demux clocks and mixed A/V transport
- Prefer absent or honestly partial features over feature-detect stubs

## Frequently Asked Questions

### Why not just extend datatypes.library?

Classic datatypes remain valuable for Workbench and existing apps. MediaTypes is free to choose new I/O, job, and plugin contracts without breaking decades of datatype subclasses. Bridges (`pictdt`, datatype shim) keep a migration path.

### Is MediaTypes only for browsers?

No. The same objects serve viewers, converters, cataloguers, and (via FastForward) players. 

### Where does playback “really” live?

Simple preview (draw a picture, one-shot sample, drain MP3 PCM to AHI) can sit on the mediatype or a thin host player. Clocked multiplex A/V, gapless albums, and streaming graphs belong in **fastforward.library**.

### Can I contribute?

Yes please! Code, testing, documentation, and new `.mediatype` plugins are welcome. See also CONTRIBUTING.md where present. PRs gratefully received at [GitHub](https://github.com/amigazen/).

## Contact

- At GitHub https://github.com/amigazen/MediaTypes
- on the web at http://www.amigazen.com/ (Amiga browser compatible)
- or email toolkit@amigazen.com

## Acknowledgements

*Amiga* is a trademark of **Amiga Corporation**.

MediaTypes Copyright (c) 2025–2026 amigazen project.