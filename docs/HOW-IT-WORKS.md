# How resolve-linux-vst works

resolve-linux-vst is one library, `libresolve-linux-vst.so`, that the launcher `resolve-linux-vst` puts into
`LD_PRELOAD` for Resolve and its plug-in scanner, a small second one for the [room on the graphics
card](#room-on-the-graphics-card), plus the launcher itself. It never changes
Resolve's files. Code comments in `src/` are in German; this document is the English overview.

```
resolve-linux-vst (bash) ── links plug-ins, writes categories, sets Wine DPI back on exit
      │ LD_PRELOAD
      ▼
resolve / VstScanner ──► libresolve-linux-vst.so
                           ├─ VSTPluginLoader::Load/Close    VST2 loader (resolve_linux_vst.cpp)
                           ├─ VST3 adapter                    VST3 as VST2 (vst3*.cpp)
                           ├─ dispatcher / host callback      HiDPI, frame fix (editor_size.cpp)
                           ├─ before a yabridge plug-in       Wine DPI (wine_dpi.cpp)
                           ├─ category tables, LC_NUMERIC     scanner fixes (scanner.cpp)
                           ├─ avcodec_find_decoder, …         AAC decoder (aac.cpp)
                           ├─ avformat_write_header           AAC render fix (aac_render.cpp)
                           ├─ opendir, readdir, dlopen, …     AAC encoder plug-in (aac_export.cpp)
                           ├─ in-memory hooks in resolve      AAC in MP4/MOV (aac_mov.cpp, sites.cpp)
                           ├─ QBasicDrag::eventFilter         dragging between screens (drag.cpp)
                           ├─ BMD_DVP_RunPanelDaemon, …       Tangent Ripple (ripple.cpp)
                           ├─ open, stat, readdir, …          N-RAW as R3D (nev.cpp)
                           └─ fastticolib decode in REDR3D    N-RAW decoding (nraw.cpp)
```

## The missing VST loader

Resolve on Linux contains the full VST2 host of the Windows and macOS versions (`VSTHost`,
`VSTPlugin`, `VSTPluginManager` in `libFairlightPage.so`, and the scanner
`/opt/resolve/bin/VstScanner`). Only `VSTPluginLoader::Load()`, which opens the plug-in library
and calls `VSTPluginMain`, is an empty body that always returns `nullptr`.

`libresolve-linux-vst.so` provides that function with the same mangled name:

- **resolve** calls `Load` through the PLT of `libFairlightPage.so`; the preloaded symbol wins.
- **VstScanner** is a non-PIE executable that calls it directly. At load time the library looks
  the function up in the scanner's symbol table (`/proc/self/exe`) and overwrites its first bytes
  with a jump to its own implementation.

The scanner only accepts entries ending in `.vst` (like macOS bundles), so the launcher creates a
symlink `Name.vst` for every VST2 library in the link folder.

Libraries are never unloaded (`dlclose` is left out on purpose: many plug-ins do not survive it,
and `dlopen` counts references anyway).

## VST3 adapter

Resolve has no VST3 support on Linux at all (`VST3Host` consists of empty bodies). `src/vst3*.cpp`
loads a VST3 plug-in and presents it as a VST2 plug-in to Resolve's host:

- **Entries:** a bundle can contain several plug-ins (classes). The launcher lists them with
  `vst3-classes` (cached in `~/.cache/resolve-linux-vst/vst3`, because listing a yabridge bundle starts
  Wine) and creates a folder `VST3/…/Name.vst` per class, holding `bundle` (symlink to the bundle)
  and `class` (class ID).
- **Audio:** `processReplacing` → `IAudioProcessor::process`, 32-bit. Main bus only (stereo where
  possible, `effSetSpeakerArrangement` for mono and surround); auxiliary buses such as sidechains
  get silence. Resolve's transport goes along as `ProcessContext`.
- **Parameters:** VST2 index = order in the controller, normalized values as in VST3. Editor
  changes go to Resolve as automation, host changes to processor and controller. A bypass
  parameter serves `effSetBypass`.
- **State:** one chunk with component and controller state (tag `R3VS`).
- **restartComponent** (latency, parameter values) is queued and reported to Resolve on the GUI
  thread. yabridge calls it from its own thread, often in the middle of `effMainsChanged`; an
  immediate call back into Resolve froze it (Neoverb).
- **Editor:** `IPlugView` inside Resolve's X11 window, with the same sizing, content scaling
  (`IPlugViewContentScaleSupport` instead of `'PreS'`), frame fix and Wine DPI as VST2.
- **IRunLoop:** Linux editors need timers and file descriptors from the host. Resolve's Qt runs
  on the GLib main loop; the adapter registers them there (`g_timeout_add_full`,
  `g_unix_fd_add_full`), callbacks arrive on the GUI thread.
- **Not supported:** MIDI and instruments with note input, program lists, 64-bit, sidechain, ARA.

The VST2 ID (`uniqueID`) is folded from the class ID. Resolve stores plug-ins as `Name:ID`, so
projects using VST3 plug-ins depend on the adapter.

## Categories

Resolve sorts plug-ins into its own categories, stored as a bit mask `<CategoryMask>` per plug-in
in `~/.local/share/DaVinciResolve/configs/Fairlight/Effects/FXConfiguration.xml` (bit *i* = entry
*i* of `cCategories` in `libFairlightPage.so`: 1 Channel, 2 Delay, 3 Dynamics, 4 EQ, …,
14 Reverb, …). On Linux the scanner never sets them.

The launcher fills them in before every start:

- **VST3:** like Resolve itself (`PluginHost::GetPluginCategoryMask`) from the plug-in's
  subcategories (`Fx|Dynamics`): first Analyzer → Metering, Effects → Multi Effect, Filter → EQ,
  Generator → Tools, Sound Field and Up-Downmix → Surround, then every category whose name occurs.
- **VST2:** from the VST2 category (Synth → Instrument, Analysis → Metering, RoomFx → Reverb, …).

Only masks that are 0, and once per plug-in (remembered with `<FileTime>` in
`~/.local/state/resolve-linux-vst/categorized`), so your own changes in Resolve stay until Resolve
rescans the plug-in. Before the first change the launcher saves
`FXConfiguration.xml.resolve-linux-vst.bak`.

Two Resolve bugs stood in the way:

- Resolve and VstScanner parse the file version (`1.4`) with the locale's number format. With a
  German locale it becomes 1, and below 1.3 they skip `<CategoryMask>`. The library sets
  `LC_NUMERIC=C` in both processes before Qt reads the locale (a set `LC_ALL` moves to `LANG`).
- VstScanner rewrites the file on every start and converts masks through tables
  (`AudioPluginHost::GetPluginCategoryMaskIn/Out`) that only Resolve fills; in the scanner they
  are empty and every mask would become 0. The library redirects both functions in the scanner:
  with an empty table the mask stays as it is.

## Plug-in windows and HiDPI

Resolve runs scaled (`QT_AUTO_SCREEN_SCALE_FACTOR=1`, set by the launcher). Plug-ins report their
editor size in screen pixels, Resolve treats it as logical pixels and multiplies by its factor,
so the window would be too large. The library sits between Resolve and the plug-in (own
dispatcher and host callback) and divides `effEditGetRect` and `audioMasterSizeWindow` by the
editor window's factor.

How large the plug-in draws is up to the plug-in:

- **Qt/Linux plug-ins** such as Carla scale themselves from the environment.
- **JUCE plug-ins** scale as VST2 only when the host says so (`effVendorSpecific` with
  `'PreS'`/`'AeCs'`, as Bitwig and Ableton do). Resolve does not; the library sends Resolve's
  factor before opening the editor.
- **Windows plug-ins through yabridge** also draw with the DPI of their Wine prefix
  (`HKCU\Control Panel\Desktop\LogPixels`).

**Wine DPI.** Before loading a yabridge plug-in the library sets the prefix's DPI (through
`$WINELOADER` like yabridge, only if it differs). Wine has no per-process DPI, so the previous
value is remembered in `~/.local/state/resolve-linux-vst/wine-dpi-restore` and the launcher restores it
(through the tool `wine-dpi-restore`, which runs Wine like the library) when Resolve exits, also after a crash. The launcher hands that path to the library in
`RESOLVE_LINUX_VST_WINE_RESTORE`; without it (Resolve started without the launcher) the DPI stays.

**Base DPI.** Wine scales every window by base DPI / the DPI the plug-in process started with.
The base belongs to the prefix's Wine session. Up to Wine 9.21 it is the DPI when the session
started (wineserver, `explorer.exe`). From 9.22 on, Wine reads it with the first program that uses
the display, and `wine reg` does not use it; so before changing the DPI the library runs
`rundll32.exe user32.dll,GetDesktopWindow`, which opens no window but fixes the base. Later changes
reach only new processes. Measured with Wine 9.21 on Neoverb (factor 3.75, DPI 64): with
180 at session start it filled 75 % of its window, with 240 all of it. The base is the value
before Resolve (from `wine-dpi-restore`, else the current one). When no session runs
(`/tmp/.wine-<uid>/server-<dev>-<inode>/socket` missing) and the DPI differs from the base, the
library first sets it back and waits until that short session ends (a few seconds); otherwise
the next session would start with the last value set and the DPI would sink with each one
(base / factor / factor …). A running session keeps its base.

**Stale group sockets.** Windows processes started inside a yabridge plug-in group inherit the
group's socket. Waves starts `WavesLocalServer.exe`, which outlives the group and keeps listening;
the next group finds the socket taken and does not start ("Another process is already listening
on this group's socket"). Before Resolve starts and when it exits, the launcher stops every
process listening on a group socket that no group process (`yabridge-host.exe.so group`) listens
on any more. Groups still serving another host stay (`tests/launcher-test.sh`).

**Frame fix.** yabridge embeds the Wine window in an intermediate window that gets its size from
`effEditGetRect` at open time and does not grow afterwards. JUCE plug-ins under Wine also report
their base size again after opening but draw scaled, so the editor gets cut off. The library
resizes the child windows of Resolve's editor window to the target size right after opening and
during the first seconds of `effEditIdle`, through xcb (Xlib would end the process on X errors).

**Size 0.** X rejects a window size of 0 with `BadValue`. MiniMeters sets its window to 0×0 when
its state holds no window size (a project saved before the editor was ever open; the Audio-Server
variant never stores one), and its own X error handler then calls `abort()`, taking Resolve with
it. The library replaces `XResizeWindow` and `XMoveResizeWindow` and drops calls with width or
height 0; the window keeps its size (`src/x11.cpp`). Resolve's Qt uses xcb and is not affected.

**Measured plug-in behaviour** (behind the built-in defaults):

- **MPC Beats** (JUCE under Wine 9.21 and 11.11) draws with the screen factor (`Xft.dpi`), not the
  host's. A higher Wine DPI makes it smaller or blank; the host factor only grows the window.
- **Waves** (WaveShell, VST3 through yabridge) scales sharply with the host's content scale and
  reports its size accordingly, so Wine must not scale it: `wine-dpi = prefix` keeps the base
  DPI. A fixed 240 with base 180 drew 75 % of the window, offset to the top left, and clicks
  missed. Built in for `WaveShell*`.
- **iZotope** (Neoverb, Ozone, Neutron, Nectar, RX) has no content scaling and only gets more area
  when the window grows. `wine-zoom` sets the DPI to base / factor, scales the reported size by
  base / DPI and sends no content scale: Wine scales the
  picture up (slightly softer than native scaling). Built in for `iZotope/*`.

## AAC import

Resolve bundles FFmpeg 6.0 (`/opt/resolve/libs/libavcodec.so.60`), built with
`--disable-decoder='aac*' --disable-parser='aac*'`. That library is extended by Blackmagic (AVS3
audio, used by Resolve's `libavformat`) and cannot be swapped for a stock FFmpeg.

`make aac` downloads FFmpeg 6.0 from ffmpeg.org (SHA-256 checked) and builds a `libavcodec` with
only the AAC and Opus decoders, the AAC encoder and the AAC and AC-3 parsers. The library replaces `avcodec_find_decoder`,
`avcodec_find_decoder_by_name` and `av_parser_init`: when Resolve's FFmpeg finds nothing for AAC,
it loads the second library (`RTLD_LOCAL`, it uses Resolve's `libavutil`) and returns its decoder.
Resolve drives it like its own; both are the same version.

For MP4 and MOV that is not enough: Resolve's own QuickTime reader turns `mp4a` into the FourCC
`aac ` and only passes `.mp3`, `flac`, `alac` and `ac-3` on to its FFmpeg decoder class, which
looks the codec up in a table. So at the start of `main` (after Resolve's static constructors
built the table) the library changes three things in memory:

- **Codec table** FourCC → FFmpeg codec (`std::map`): adds `aac ` and `mp4a` → AAC.
- **Track switch:** sends `aac ` and `mp4a` down the path of `.mp3` and `flac`.
- **Decoder open:** like for FLAC and ALAC, it fetches the track description (`esds`) and sets the
  AudioSpecificConfig as `extradata`. It also sets `AV_CODEC_FLAG2_SKIP_MANUAL`: Resolve expects
  one frame per packet and treats a dropped priming frame as an error ("Failed to decode the
  audio samples"). As a result Resolve plays the encoder priming of libfaac files (the first 1024
  samples, near silence) where ffmpeg drops it; from there on the audio is bit-identical (checked
  with a 10-minute clip rendered as PCM), and the position relative to the picture is the same.

Before changing anything it checks the table's contents; if anything does not match it changes
nothing and logs why, and AAC tracks stay silent as without resolve-linux-vst.

## Sound in MKV and WebM

Resolve's MKV reader takes a track only if its CodecID is MP3, AC-3, PCM or FLAC. AC-3 goes to the
FFmpeg decoder class that MP4 and MOV use; all it needs is the same number of samples in every
packet. That holds for AAC, E-AC-3, Opus, DTS, MP2 and ALAC too, so `src/sound_mkv.cpp` sends them
down the AC-3 path:

- **Track selection:** own formats take the AC-3 branch.
- **First packet:** channels, rate and samples per packet come from decoding it once, where Resolve
  reads the AC-3 header.
- **Packet lookup:** corrected for tracks that do not begin at 0.
- **Extradata:** `CodecPrivate` of the track; ALAC gets the atom header FFmpeg expects.

Along that path Resolve had faults that hit its own formats too; all are corrected in memory:

- It read the decoder's float samples as integers, so AC-3 was distorted.
- A packet that starts before 0 (encoder delay) failed an unsigned comparison: the first half
  second was silent.
- It released the buffer of the first packet before reading it. If another thread had filled it
  in between, the track was missing at random.
- After a jump it decoded the packets before only for AC-3 and MP3. AAC and E-AC-3, also in
  MP4/MOV, began each cut with a wrong packet. They now start 16384 samples earlier, which is what
  HE-AAC and Opus need to settle. Reading on without a gap keeps the decoder running; Resolve's own
  check takes that for a jump too.

AC-3 and E-AC-3 in MP4/MOV (`src/aac_mov.cpp`): the track switch marks them as 32-bit float. AAC 5.1
in MP4/MOV is decoded in the order of the file, as Resolve expects there.

Vorbis and TrueHD change the packet length and stay silent.

## AAC render

Resolve Studio takes encoders from `/opt/resolve/IOPlugins`, one bundle (`X.dvcp.bundle`) each.
resolve-linux-vst is such a plug-in itself, without a file there. `src/aac_export.cpp` replaces four
entries in the jump table of the main program (`replaceImport` in `src/patch.cpp`; the calls of its
libraries stay as they are):

| Call | What Resolve gets |
|---|---|
| `opendir`, `readdir` | one more entry in `IOPlugins`, also when the folder does not exist |
| `__xstat` | that entry is a folder |
| `dlopen` | for the file in that bundle, this library; Resolve then calls `pluginInit` |

`src/dvcp.h` holds the numbers of the plug-in interface. Found by measuring:

- Resolve hands over 16- or 24-bit integers, one buffer per video frame.
- At the end it calls twice without a buffer and wants success both times. The SDK's video example
  answers "more data needed"; with that the render fails and its last 0.4 s of sound are missing.
- The encoder starts with 1024 samples of lead-in. Their packet carries a negative time, so the
  muxer writes an edit list and the sound starts exactly with the picture. The last packet's
  duration ends with the last sample.

The encoder is FFmpeg's (`src/aac_encoder.cpp`), from the same second `libavcodec` as the decoder.
A 15-minute render shows no drift, 5.1 keeps its channel order.

### The missing description

With an AAC encoder plug-in Resolve writes MP4, MOV and MKV through its `libavformat`, but gives
the AAC stream no `extradata`, although the plug-in supplies the AudioSpecificConfig as its magic
cookie. FFmpeg's mov muxer then writes an `esds` without DecoderSpecificInfo:

```
Resolve:        03 … 04 [40 15 …]              06 … 02    ffprobe: profile=-1
resolve-linux-vst:    03 … 04 [40 15 …] 05 … 11 90   06 … 02    ffprobe: profile=LC
```

The library replaces `avformat_write_header` (called by Resolve through the PLT): AAC streams
without `extradata` get the AAC-LC AudioSpecificConfig computed from sample rate and channel count
(the same two bytes FDK-AAC produces, `11 90` for 48 kHz stereo). Other profiles (HE-AAC) are
left alone and logged. If Resolve's `libavformat` is not version 60, the call passes through
unchanged (the struct offsets are those of FFmpeg 6.x).

## Nikon N-RAW

Resolve on Linux lacks Nikon's N-RAW decoder (Windows and macOS get it from Nikon), but its RED
decoder reads `.nev` files when they end in `.R3D`. Instead of renaming, the library shows every
`X.NEV` as `X.R3D`:

- in directory listings (`readdir`): media page, import dialog and RED SDK see `X.R3D`;
- on access (`open`, `fopen`, `stat`, `access`, `realpath`): if `X.R3D` does not exist but
  `X.NEV` does, the access goes to `X.NEV`, read-only.

A real `X.R3D` next to it wins; case is kept (`a.nev` ↔ `a.r3d`). Only in the `resolve` process.

### Decoding N-RAW ourselves

N-RAW frames are TicoRAW (intoPIX), a JPEG XS variant. Inside `REDR3D-x64.so` the RED SDK calls a
statically linked fastticolib function that turns one frame's codestream into a 16-bit Bayer
frame (4140×2330 for 4.1K, 8268×4652 for 8.3K); RED's colour processing and the GPU debayer follow. Unless
`RESOLVE_LINUX_VST_NRAW_DECODE=0`, the first time a `.NEV` opens, `nraw.cpp` finds that function
by a byte pattern (`sites.cpp`), writes a jump to its own function and keeps the original
reachable through a trampoline (`patch.cpp`).

Our decoder (`nraw_decode.cpp` and friends) reproduces fastticolib bit for bit:

```
codestream ─► packets (entropy, vertical gcli prediction, uniform dequantisation)
           ─► 5/3 wavelet (5 horizontal levels, 1 vertical) on four components
           ─► inverse Star-Tetrix (CFA colour transform, e1 = e2 = 0)
           ─► tone curve (table taken from fastticolib at run time) ─► Bayer RGGB, 14 bit
```

The tone curve is never shipped: it is read from the decoder context fastticolib already built.
On the GPU (`libresolve-linux-vst-nraw-cuda.so`, driver API through `dlopen`, own context) the
whole frame is unpacked and computed on the card: the CPU only reads the packet positions ahead.
A 4.1K frame takes about 5 ms and 11 ms of CPU time; RED needs about 11 ms on all cores. Without the
library, `libcuda` or a card, with the card busy or when it refuses the frame, the CPU decodes
the whole frame, with the same result bit for bit. Frames 1 to 3 of each picture size and every
500th are decoded by RED too and compared; a difference switches our decoder off for the run and
saves the frame as `nraw-mismatch.*` in `$XDG_STATE_HOME/resolve-linux-vst` (default
`~/.local/state/resolve-linux-vst`). The tone curves are kept per decoder context until Resolve
exits, as another thread may still decode with one.

## Dragging between screens

With Dual Screen on scaled displays, dragging from one Resolve window to the other ends in the
forbidden cursor. The cause is in Resolve's Qt 5.15.2: during a drag, `QBasicDrag::eventFilter`
converts the mouse position to pixels with the screen of the drag icon, not the one under the
mouse. The icon stays registered on one screen, and Qt scales every screen around its own corner.
Example with factor 3 and the second screen at pixel 5760: the mouse at 6720 (pixel 8640) becomes
6720 × 3 = 20160, where there is no window. Without scaling the numbers happen to agree.

`src/drag.cpp` replaces that function (the xcb plug-in calls it through the PLT), shifts the
position in the mouse event so that Qt's conversion hits the pixel under the mouse, and calls
Qt's own function. Programs that inherit the preload from Resolve pass through unchanged. It reads
one private member of `QBasicDrag`, so it works with exactly Qt 5.15.2 and otherwise only logs
`Ziehen: Qt … statt 5.15.2`. `RESOLVE_LINUX_VST_DRAG=0` switches it off.

`make drag-test` drags in both directions in an invisible KWin with two screens, with Resolve's
Qt, with and without the correction and as another program that loads Qt later (local only, needs Resolve, KWin, Xwayland, xdotool and the
Qt 5 headers; skipped otherwise).

## Tangent Ripple

Resolve talks to Blackmagic's panels through a service in `libDaVinciPanels.so`. For the Micro Color
Panel it calls `BMD_DVP_RunPanelDaemon("-t", "BMDL", "-p", …, "-L", …)` in a thread of its own. The
service listens at `/var/tmp/davinci_socket`, Resolve connects there and exchanges packets;
`BMD_DVP_StopPanelDaemon` ends it.

```
Tangent Ripple ──hidraw──► ripple_panel.cpp ──socket──► Resolve
                 11 bytes   (ripple_map.h)    packets
```

`src/ripple.cpp` replaces both functions. If a Ripple (`04d8:fa0f`) is plugged in and no real panel
(`1edb:da0f`), its own loop runs, otherwise Blackmagic's service.

**Report of the Ripple**, all movement relative, signed 8 bit:

| Byte | Meaning |
|---|---|
| 0 | Keys: `01` A, `80` B, `02` `04` left pair, `08` `10` middle, `20` `40` right |
| 1–3, 4–6, 7–9 | Left, middle, right: ball x (right +), ball y (up +), dial |
| 10 | always 0 |

**Packet**, little endian: destination (0), command, control, 0 (16 bit each), length of the data
(32 bit), data.

| Command | Control | Data |
|---|---|---|
| 1024 | 0 | after connecting: 0, number of panels (32 bit each) |
| 3 key | code of the key | 1; releasing sends nothing |
| 4 dial | `0x1310` + ball | movement (16 bit) |
| 5 ball | `0x1300` + ball | x (left +), y (up +), 16 bit each |
| 10 status | `0x3000` | Resolve asks, the panel answers with four 16-bit values, 0 = fine |

The **entry in the preferences** comes from `QComboBox::insertItem`, which Resolve calls for every
panel. The library swaps it in Resolve's import table only, so other programs that inherit the preload
keep Qt's own. After "Tangent Devices Element" the library inserts "Tangent Devices Ripple" with the number
of the Micro Color Panel, because Resolve stores only that number. So that Resolve shows the Ripple as
the stored one, the Micro Color Panel gets the number plus a quarter: not equal, but rounded to the
same number when chosen.

## Room on the graphics card

Resolve's GPU code keeps freed buffers in a pool, so its share of the card only grows. When an
allocation fails, it frees a part of the pool and tries again after about 10 ms. `libresolve-linux-vst-vram.so`
(`src/vram_reserve.cpp`) uses that: it replaces three `cudaMalloc…` functions Resolve calls and
answers "out of memory" when less would stay free than another program needs.

```
klecks-key ──► $XDG_RUNTIME_DIR/klecks-key/reserve   "PID MiB card", locked while it lives
                              │
resolve ── cudaMalloc… ──► libresolve-linux-vst-vram.so ──► libcudart.so.12
```

- **What has to stay free** is the number in the file minus what that process already occupies
  (NVML). A file nobody holds locked belongs to a dead process and counts for nothing.
- **Whom it refuses** (`findVramSites` in `src/sites.cpp`): only Resolve's own memory class, three calls
  found by the instructions after them. It always asks again. Others do not: the memory Resolve gives the RED
  decoder passes an error straight on, and so may a plug-in, so they are never refused.
- **When it refuses** (`src/vram_rule.h`): at most every 20 ms, and never twice in a row
  for the same thread. What Resolve still asks for then, it needs and gets.
- **Resolve's own encoder** (`src/vram_encoder.cpp`) needs memory beside Resolve's memory class, and on a
  full card Resolve gives the render job up. Refusing helps only while Resolve asks for memory, and here it
  often does not: up to 37 finished frames fill the card and wait for the encoder. So the library keeps a
  **ballast** (`src/vram_ballast.cpp`), a sixteenth of the card in pieces of 32 MiB, and gives it up when the
  encoder needs it. Measured need for H.265: 520 MiB at 4128×3096, 1360 MiB at 8K, for the setup and 18 picture
  buffers. The library learns of both through its own version of three functions, handed to Resolve through `dlsym`:
  - `nvEncOpenEncodeSessionEx` gets 32 MiB before it runs; on a full card it fails although it needs 10 at most.
  - `nvEncInitializeEncoder` gets 128 MiB plus 32 bytes per pixel before it runs, because a failed call breaks
    the session. Resolve's memory class waits for that moment, or it would take the room first.
  - `cuMemAllocPitch` gets more pieces and further tries for as long as it fails.

  If the ballast is not enough, the library asks klecks-key to leave the card (`park` in its `PROTOCOL.md`,
  `src/key_service.cpp`) and refuses the memory class as above, for 10 seconds at most. One second after the last
  use the ballast fills again, in steps of 20 ms, because Resolve takes freed memory back at once. It leaves free what
  klecks-key still needs; what is missing counts as room Resolve should leave. It lies on the card Resolve first
  asked on, and only where the library sees Resolve's encoder.
  When Resolve itself gets nothing on its second try, it would stop: then klecks-key is asked the same, at most
  every 30 seconds, whatever it answers. The ballast stays the encoder's: Resolve empties its store itself then
  and mostly gets what it asked for on the next try.
- **Why a library of its own:** its functions carry the version `libcudart.so.12`. A library in
  Resolve uses `libcudart.so.11.0`; its calls must not end up in the newer one. Version names do not
  mix with the main library's plain export list.

With other programs holding 12 of 24 GB, 7 of 24 renders (4128×3096 and 8K from an 8K timeline) stopped without the
ballast and none of 24 with it; with 14 GB, 6 of 18 and none of 8. With klecks-key's idle model (9.8 GB after a 4K
frame) and 4 GB of other programs on the card, 3 of 24 stopped before and none of 8 now.

Measured in Resolve Studio 21.2.2 on an RTX 3090: an 8K timeline went from 8.3 GB to 6.2 GB when
more was asked for than Resolve could give, and the exported frames stayed identical. In 1125
refusals with Fusion effects, noise reduction, the depth map, super scale and stabilizing, the same
call came again every time. A second refusal in a row would free about 5 GB more, but Resolve then
asks for something else, so it has taken another path: that is why there is only one.

## Finding the hooks again

| Hook | Found by | Breaks when |
|---|---|---|
| `VSTPluginLoader::Load/Close` in `libFairlightPage.so` | dynamic symbol (PLT) | Blackmagic renames the class or changes the signature |
| the same and `AudioPluginHost::GetPluginCategoryMaskIn/Out` in `VstScanner` | the executable's symbol table | as above, or the scanner ships stripped |
| AAC track switch, decoder open, codec table in `resolve` (stripped) | byte patterns in `src/sites.cpp` | the compiler generates that code differently |
| `avcodec_find_decoder`, `av_parser_init`, `avformat_write_header` | dynamic symbols, versions `LIBAVCODEC_60` / `LIBAVFORMAT_60` | Resolve ships another FFmpeg major version or stops calling them itself |
| `QBasicDrag::eventFilter` in `libQt5XcbQpa.so.5` | dynamic symbol (PLT), Qt version 5.15.2 | Resolve ships another Qt |
| Qt functions for the editor scale and for dragging (names in `sites.h`, layout of the data in `qt5.h`) | dynamic symbols in `libQt5Core`, `libQt5Gui`, `libQt5Widgets` | Resolve ships another Qt; the log then says `Skalierung: Qt-Funktionen fehlen` (editor scale and automatic Wine DPI then use the main screen, or 1) or `Ziehen: Qt-Funktionen fehlen` (dragging is not corrected) |
| `BMD_DVP_RunPanelDaemon`, `BMD_DVP_StopPanelDaemon` | dynamic symbols (PLT) | Blackmagic renames them or changes the protocol; the Ripple then does nothing |
| `QComboBox::insertItem` | import table of `resolve` | Resolve ships Qt 6 or renames the Micro Color Panel or Tangent's Element; "Tangent Devices Ripple" is then not listed |
| `cudaMalloc`, `cudaMallocArray`, `cudaMalloc3DArray` | dynamic symbols, version `libcudart.so.12`, and the instructions after their calls in `resolve` (`findVramSites`) | Resolve ships another CUDA major version (the log then says `VRAM: Resolve benutzt libcudart.so.12 nicht`) or the compiler generates that code differently (`VRAM: Aufruf in Resolve nicht gefunden`); then nothing is refused and the card stays full |
| `dlsym` in `resolve`, and through it `NvEncodeAPICreateInstance` and `cuMemAllocPitch_v2` (room for the encoder) | dynamic symbol (PLT); positions of `nvEncOpenEncodeSessionEx` and `nvEncInitializeEncoder` in NVIDIA's list | Resolve links NVIDIA's libraries directly (the log then says `VRAM: Resolve bindet dlsym nicht ein`) or asks for other names; renders on a full card then stop as before |
| fastticolib decode function in `REDR3D-x64.so` (N-RAW decoding) | byte pattern in `src/sites.cpp` (its 48 first bytes) | Resolve ships another RED SDK; the log then says `N-RAW: Muster … passt nicht` and RED decodes as before |

`resolve-linux-vst check` (`build/resolve-check`) checks all of them without starting Resolve. At start
the library runs the same pattern search (about 50 ms over Resolve's 160 MB of code) and logs the
result (`AAC: Resolve angepasst …`).

The patterns anchor on the instructions themselves, and every jump target is computed from the
instructions (not from fixed distances); each pattern must match exactly once. When one stops
matching, `check` prints the pattern and the addresses of the constants it hangs on (`'alac'`,
`'flac'`, `AV_CODEC_ID_ALAC` 0x15010, `AV_CODEC_ID_FLAC` 0x1500c):

- the **track switch** is the `cmp r12d, 0x616c6163` followed by `setne`/`or`/`jne`;
- the **decoder open** is the comparison with 0x15010 and 0x1500c right after
  `avcodec_alloc_context3`.

Look there with `objdump -d -M intel --start-address=… --stop-address=… /opt/resolve/bin/resolve`,
adapt the patterns in `findAacSites` and, if registers changed, the replacement stubs
`resolveVstSwitch` and `resolveVstCodec` in `src/aac_mov.cpp`. The comments there and in `sites.cpp`
quote the instructions of 21.1.1. `make test` checks the search against synthetic code.

The **N-RAW decode function** is the C wrapper fastticolib's decoder is called through
(`0x237170` in RED SDK 9.2.2), called from the RED reader's "decode frame". Its first 17 bytes
must be free of RIP-relative operands, as the trampoline copies them. With a new SDK, find it
again from the call in that reader, check its arguments with `RESOLVE_LINUX_VST_NRAW_DECODE=probe`
and run `make nraw-test` on frames captured from the new version before enabling it.

## Testing without Resolve

`make editor-test` builds `build/editor-test`. It loads a plug-in the way Resolve does (through
`libresolve-linux-vst.so`), runs some blocks of audio, reads a parameter, writes the state back, opens
the editor and takes a screenshot. VST3 plug-ins go through their entry in the link folder.

```sh
RESOLVE_LINUX_VST_EDITOR_SCALE=3.75 build/editor-test ~/.vst/yabridge/'MPC Beats64.so' mpc.png
build/editor-test ~/.local/share/resolve-linux-vst/vst/VST3/TB/TB_Compressor_v4.vst tb.png
```

Start it with `LD_PRELOAD=build/libresolve-linux-vst.so` to get the library first in the symbol
order as in Resolve; otherwise the plug-in's calls into libX11 bypass it (size 0, above). The
library sets the Wine DPI as in Resolve only with `RESOLVE_LINUX_VST_WINE_RESTORE` set (the launcher's
default is `~/.local/state/resolve-linux-vst/wine-dpi-restore`); `resolve-linux-vst restore` sets it back.

`make plugin-test` runs `tests/wine-dpi.sh`: it opens iZotope Neoverb, then Waves Butch Vig, in its
own X server with the built-in settings and checks that each fills its editor window (local
only, needs them through yabridge, Xvfb and python3-PIL; skipped otherwise).

`EDITOR_TEST_OFFSCREEN=1` opens the test window outside all screens (override-redirect, no window
manager involved) and takes the screenshot from the window with `XGetImage`. Plug-ins drawing
with Vulkan or OpenGL (MiniMeters) come out as an empty frame then. Under KWin (Wayland) the
on-screen window is not always shown; record it in its own X server instead
(`Xvfb :97 -screen 0 3840x2400x24 &`, `DISPLAY=:97 build/editor-test …`). Without a window manager
some plug-ins fail on missing X atoms (MiniMeters aborts).

## Status

- Scanner: Carla and yabridge plug-ins are recognized with name, vendor and channels; broken
  plug-ins are marked as failed cleanly.
- In Resolve: plug-ins appear, go on buses, and editors open in their own Resolve window (X11
  window via `QWidget::winId()` passed to `effEditOpen`).
- HiDPI: MPC Beats fills its window without border (3200×1920 at factor 3.75); Carla unchanged.
- VST3: native (ToneBoosters, MiniMeters) and yabridge plug-ins (iZotope, Waves 14.12 and later):
  scan, audio, parameters, state, editor in the right size.
- AAC: import of MP4/MOV/M4A from phones, cameras and Nikon proxies; renders with the
  built-in encoder and with FDK-AAC play in
  Firefox, those of the built-in encoder also in Chromium.
