# Architecture

How this repository is meant to be built. Where the code differs today is listed under
"Known deviations". Change this file in the PR that changes the structure.

## What it does

Adds what DaVinci Resolve Studio lacks on Linux: VST2 and VST3 plug-ins, AAC sound and
Nikon N-RAW clips, dragging between its windows on two scaled screens, and the Tangent Ripple as
a control panel. A launcher script starts Resolve with a library loaded into its process
(`LD_PRELOAD`); the library changes Resolve in memory only, never its files on disk.

## Building blocks

| Path | Its one task |
|---|---|
| `resolve-linux-vst` | The launcher: links the plug-ins into the folder Resolve scans (a VST3 plug-in as a folder with `bundle` and `class`), writes their categories, starts Resolve with the library and hands it the Wine DPI file, resets the Wine DPI afterwards (through `wine-dpi-restore`), stops processes yabridge plug-in groups left behind (before Resolve, after it and on `restore`). Calls the built tools `vst3-classes`, `resolve-check` and `wine-dpi-restore`. |
| `src/resolve_linux_vst.cpp` | The VST2 loader: loads a plug-in for Resolve. |
| `src/plugin_conf.cpp`, `src/plugin_conf.h` | Settings per plug-in: reads `plugins.conf` and the built-in defaults. |
| `src/editor_size.cpp`, `src/editor_size.h` | Editor size: sits between Resolve and a plug-in's editor, scales its window sizes, fixes yabridge's frame, sends the content scale. |
| `src/editor_frame.cpp`, `src/editor_frame.h` | Editor size: talks to the window system (xcb, loaded at run time) and sets the sub-windows of an editor window to a size; one function out. |
| `src/editor_rect.h` | Editor size: the rounding and scaling of window sizes, pure, so `tests/` can run it. |
| `src/scale.cpp`, `src/scale.h` | Resolve's scale factor (Qt, per window, or `RESOLVE_LINUX_VST_EDITOR_SCALE`); below editor size and Wine DPI, which both use it. |
| `src/scanner.cpp` | Scanner and number format: the categories Resolve's scanner reads and `LC_NUMERIC` at start; a feature of its own. |
| `src/wine_base.h` | Wine DPI: the decision which base DPI a Wine session has and whether to reset first, pure, so `tests/` can run it. |
| `src/wine_dpi.cpp`, `src/wine_dpi.h` | Wine DPI: sets the DPI of a Windows plug-in's Wine prefix before it loads and tells the loader how far Wine scales it. |
| `src/wine_reg.cpp`, `src/wine_reg.h` | Wine DPI: runs Wine to read, write and delete the DPI in a prefix's registry (`queryWineDpi`, `writeWineDpi`, `restoreWineDpi`) and starts a small Wine program that fixes the session's base DPI (`fixWineBaseDpi`); knows neither Resolve nor the decision which value a plug-in gets, so `wine-dpi-restore` builds only this file. |
| `src/wine_restore.h` | Wine DPI: reads the file of previous values, builds the line to add and decides which lines stay after the reset; needs neither Wine nor the rest of the library, so `tests/` can run it. |
| `src/process.cpp`, `src/process.h` | Which program the library runs in (read once); the program names; two questions: is it `resolve` (AAC, N-RAW, dragging, Ripple, VRAM reserve), and does it load plug-ins like Resolve (`resolve`, `VstScanner`, `editor-test`: Wine DPI, number format); also the library's own folder and the one rule for switching a part off with `0`. |
| `src/vst3*.cpp`, `src/vst3*.h` | The VST3 adapter: shows a VST3 plug-in to Resolve as a VST2 plug-in. `vst3.cpp` builds it and runs audio, `vst3_dispatch.cpp` answers Resolve's commands (editor, state, speakers), `vst3_host.cpp` the host objects and event loop a plug-in asks for, `vst3_module.cpp` opens a bundle and lists its classes, `vst3_params.cpp` maps a VST3 parameter to VST2 properties, `vst3_iids.cpp` defines the interface IDs once; `vst3_state.h` packs and reads the saved state (the byte format sits in users' projects; pure, so `tests/` can run it). |
| `src/aac*`, `src/ffmpeg60.h` | AAC: gives Resolve an AAC and an Opus decoder from a second, small FFmpeg library (`aac.cpp`), leads MP4/MOV tracks (also AC-3, E-AC-3) to it (`aac_mov.cpp`), completes rendered tracks (`aac_render.cpp`), and is itself an encoder plug-in for Resolve's export (`aac_export.cpp`, encoding in `aac_encoder.cpp`, the interface's numbers in `dvcp.h`; its paths and sample conversion are pure, in `aac_export_path.h` and `aac_export_pcm.h`, so `tests/` can run them). The numbers that depend on Resolve's FFmpeg 6.0 are in `ffmpeg60.h`, with the two helpers that read and set fields by them (`field`, `storeExtradata`, which also finds FFmpeg's allocator); only the byte pattern in `sites.cpp` (ALAC, FLAC) and the assembler in `aac_mov.cpp` (also AAC) repeat codec numbers (the AudioSpecificConfig arithmetic is pure, in `aac_config.h`, so `tests/` can run it). |
| `src/sound_mkv.*`, `src/sound_rule.h` | Second part of the feature above, sound in MKV/WebM: leads further formats to Resolve's FFmpeg decoder class and repairs its AC-3 path. The format table and the packet arithmetic are pure, in `sound_rule.h`, so `tests/` can run them; `aac_mov.cpp` adds the same formats to the codec table and starts this part. |
| `src/nev.cpp`, `src/nev_names.h` | N-RAW names: shows Resolve every `.NEV` file as `.R3D` (the name arithmetic is pure, in `nev_names.h`, so `tests/` can run it); attaches N-RAW decoding when the first `.NEV` opens. |
| `src/nraw.cpp`, `src/nraw.h`, `src/nraw_curves.h`, `src/nraw_decision.h`, `src/nraw_watch.*`, `src/nraw_probe.*` | N-RAW decoding: takes over the frame decoder (fastticolib) inside the RED SDK, lets our decoder fill the frame, compares check frames with RED and hands every doubtful frame back to RED (on by default); `nraw_curves.h` keeps the tone curves read from RED, pure, so `tests/` can run it; `nraw_decision.h` the pure rule when a frame goes back to RED or a check frame is due; `nraw_watch.*` what both modes share (read foreign memory and the curve, time, watch the call values, compare with RED; `RedCall` holds the nine values of a call and `callRed` is the one place that calls RED's function); `nraw_probe.*` the measuring mode (`RESOLVE_LINUX_VST_NRAW_DECODE=probe`). |
| `src/nraw_decode.*`, `src/nraw_entropy.cpp`, `src/nraw_color.cpp`, `src/nraw_frame.h`, `src/nraw_pool.*` | The N-RAW decoder: one TicoRAW frame into the Bayer frame fastticolib would produce, bit for bit, on its own thread pool; knows neither Resolve nor RED, so `tests/` can run it. |
| `src/nraw_gpu.*` | N-RAW decoder, its GPU part: loads the CUDA library next to the main library and hands it a whole frame (codestream plus the packet positions and truncation levels the decoder read ahead); if the library, the card or the frame is missing, busy or refused, the CPU decodes the whole frame. `nraw_gpu.h` is the only interface to the CUDA library. |
| `src/nraw_cuda.cpp`, `src/nraw_cuda.cu`, `src/nraw_cuda_entropy.cuh` | `libresolve-linux-vst-nraw-cuda.so`: the decoder's GPU path (`nraw_cuda_entropy.cuh` unpacks the packets, `nraw_cuda.cu` does the wavelet, colour transform and tone curve), CUDA driver API through `dlopen`, own context; built only where `nvcc` exists. |
| `src/vram_reserve.cpp`, `src/vram_encoder.*`, `src/vram_ballast.*`, `src/key_service.*`, `src/vram_rule.h`, `src/vram.map` | `libresolve-linux-vst-vram.so`: makes Resolve give back hoarded GPU memory when klecks-key needs room, and keeps a ballast on the card for Resolve's own render encoder (`vram_ballast.*` holds it, `vram_encoder.*` notices when the encoder needs it, `key_service.*` is all of klecks-key: its folder, the reserve file, what it holds on the card, the request to leave it); the rule is pure, in `vram_rule.h`, so `tests/` can run it; `vram.map` lists the functions it replaces. |
| `src/x11.cpp` | Drops window sizes of 0 that would make a plug-in abort Resolve. |
| `src/drag.cpp`, `src/drag_pos.h` | Dragging between Resolve's windows on two scaled screens: corrects the mouse position Qt 5.15.2 computes (the arithmetic is pure, in `drag_pos.h`, so `tests/` can run it); a feature of its own. |
| `src/ripple.cpp`, `src/ripple_panel.*`, `src/ripple_map.h` | Tangent Ripple: `ripple.cpp` finds the device, stands in for Blackmagic's panel service and adds the entry to Resolve's list; `ripple_panel.*` is the loop between device and Resolve; `ripple_map.h` turns a report into packets, pure, so `tests/` can run it. A feature of its own. |
| `udev/` | The rule that lets the user read the Ripple. |
| `src/utf8.h` | One character as UTF-8, pure, so `tests/` can run it; used by the loader and the VST3 adapter. |
| `src/log.cpp`, `src/log.h` | The log: one function that writes a line with time and process; opens the log file when the loader asks, otherwise the caller sets the file. |
| `src/patch.cpp`, `src/patch.h` | Writes a jump into Resolve's code (with a trampoline to the original where needed), redirects the scanner's functions by name (found through `sites`), replaces a function the main program imports, finds the original of a function the library replaces, and reads and inserts into the C++ tables (`std::map`) the scanner and AAC use; no feature. |
| `src/elf_file.cpp`, `src/elf_file.h` | Reads program files: an ELF file through mmap (symbols, imports, GOT slot, code segment) and the code and import table of the objects loaded in the own process; `sites` and `patch` both use it. Writes nothing, no byte patterns, no feature. |
| `src/sites.cpp`, `src/sites.h` | Finds the places in Resolve's code and in its RED SDK library by byte patterns and holds the names of the functions the library redirects in VstScanner, calls in Resolve's Qt or swaps in Resolve's import table. Knows Resolve's binaries, no feature. |
| `src/qt5.h` | What depends on Resolve's Qt 5: the layout of its data, its version, the search for its functions (their names stay in `sites.h`); used by scale, dragging and the Ripple, no feature. |
| `src/exports.map` | The list of functions the library replaces in Resolve. What is not listed here has no effect. |
| `src/vst2.h` | The VST2 interface, shared by loader and adapter: structures, command numbers, the adapter's entry points. |
| `tools/*.cpp` | Programs built from `src/`: `resolve-check` (do the patterns still match?), `vst3-classes` (list the plug-ins of a bundle), `wine-dpi-restore` (set the Wine DPI back from the file of previous values, through `src/wine_reg.cpp`, its log on stderr), `editor-test` (open a plug-in window without Resolve). Also the patch the AAC decoder's FFmpeg is built with. |
| `tests/` | Tests that run without Resolve (`make test`: pattern search, program name, writing a jump, the C++ map, Wine DPI decisions, the order of Wine calls in a new session, editor size arithmetic, the file of previous values, `plugins.conf`, VST3 parameter properties, launcher cleanup, the link folder and the categories the launcher writes, executable scripts, N-RAW decoder on broken input, kept tone curves, the N-RAW hook's fallback rule, the nine values of the call into RED, AAC configuration, the paths and sample conversion of the AAC export, the sound formats of MKV, N-RAW names, the drag position, the Tangent Ripple against a simulated device, the combo boxes of a foreign program with another Qt, the saved VST3 state, the message when Qt functions for the editor scale are missing, UTF-8, the rule of the VRAM reserve, the libraries the launcher preloads, the VRAM hook against a fake CUDA library in `tests/vram-hook-test.sh`) and four local tests: dragging between two screens of an invisible KWin with Resolve's Qt (`make drag-test`, `drag-screens.sh` with `drag-app.cpp`, and `drag-host.cpp` as a foreign program), plug-ins with `wine-dpi.sh` (`make plugin-test`), the AAC encoder with Resolve's libavutil (`make aac-encoder-test`), the N-RAW decoder bit for bit against frames captured from RED (`make nraw-test`, private frames outside the repository). |
| `install.sh`, `start.sh`, `Makefile` | Install, start from the source folder, build, release tarball (`make dist`). |
| `third_party/vst3_pluginterfaces` | The VST3 interface headers (submodule), unchanged. |
| `docs/`, `scripts/`, `tools/structure-check.py` | Landing page and internals; release notes; the structure check (synced copy). |

## Layers

```
 resolve-linux-vst (launcher) ─► Resolve, with libresolve-linux-vst.so and, beside it,
        │                        libresolve-linux-vst-vram.so preloaded
        │ calls the built tools vst3-classes, │
        ▼ resolve-check, wine-dpi-restore     │
        ┌───────────────┬─────────────┬───────┴─────┬─────────────┐
        ▼               ▼             ▼             ▼             ▼
   VST2 loader ─► VST3 adapter       AAC          N-RAW          X11        features
        │        (via vst2.h)         │      names ─► decoding
        ▼                             │                 │
   plugins.conf, editor size,         │          N-RAW decoder       the features' own parts
   Wine DPI                           │       (GPU loader inside)
        │                             │                 ├─► CUDA library (own .so)
        ▼                             │                 │
   scale (Resolve's scale factor)     │                 │            below editor size, Wine DPI
        └──────────────┬──────────────┴─────────────────┘
                       ▼
       shared: sites (find places), writing into Resolve's code,
               log, "which program is this?"                              below all

 three more features beside these five: the changes to Resolve's scanner and number format,
 dragging between screens, and the Tangent Ripple

 tools/, tests/ ─► src/        (never the other way round)
 launcher ◄─► library: two agreed formats (VST3 entry folder, Wine DPI file)
```

- Each feature has its own file and knows no other feature. The one exception: the VST2
  loader hands a VST3 entry to the adapter, through the entry points in `vst2.h`.
- Each feature starts itself, through the functions it replaces (`src/exports.map`) or
  its own start-up hook. No feature starts another; the VST3 adapter, which the loader
  calls, is the same exception.
- N-RAW is one feature in two parts: names (`nev.cpp`) start decoding (`nraw.cpp`, with its
  probe mode and the parts both modes share in files beside it). Below
  decoding sits the N-RAW decoder, which knows neither Resolve nor RED; its GPU loader is part
  of it. Only the loader opens the CUDA library, through `nraw_gpu.h` alone; the CUDA library
  knows nothing of the decoder, and the main library never needs CUDA.
- The loader file only loads plug-ins. What it needs besides lives in files of their own
  below it: the settings per plug-in (`plugins.conf`), the editor size, the Wine DPI. Editor size
  and Wine DPI both use Resolve's scale factor, which lives one level below them (`scale`). The
  changes to Resolve's scanner (categories) and to its number format at start are a
  feature of their own.
- What two features need lives below them, once, in a file that is no feature: the log,
  the question which program the library runs in, writing a jump into Resolve's code.
- The VRAM reserve is a second preloaded library (its functions need a symbol version the main
  export list cannot carry). It knows no other feature and uses only `log`, `process`,
  `elf_file.cpp`, `sites.cpp` and `patch.cpp`. klecks-key and it agree on one file and one question on
  klecks-key's socket (`park`), both described in klecks-key's `PROTOCOL.md`.
- Only `sites.cpp` holds byte patterns. A feature asks it for its places and never
  searches or uses a fixed address itself. A pattern that no longer matches switches off
  its own feature only and logs why.
- `sites.cpp` (with `elf_file.cpp`) builds without the rest of the library, so `resolve-check` and the tests
  run without Resolve.
- The numbers of the VST2 interface stand once, in `vst2.h`.
- Launcher and library agree on two formats and nothing else: the folder of a VST3 entry
  (written by the launcher, read by the adapter, described in `vst2.h`) and the file
  with the Wine DPI to restore (its place and format defined on one side and handed to
  the other).
- `src/` includes nothing from `tools/` or `tests/`.
- `third_party/` is never edited.

## Where new things go

| Change | Touch |
|---|---|
| A new feature inside Resolve (another codec, another fix) | A new `src/<feature>.cpp`, the functions it replaces in `src/exports.map`, `SOURCES` in the `Makefile`, `docs/HOW-IT-WORKS.md`, its switch in the README |
| A new place to find in Resolve, a pattern or a function name after a Resolve update | `src/sites.cpp`, `src/sites.h`, `tests/sites-test.cpp`, `tools/resolve-check.cpp` (it reads the function names from `sites.h`) |
| A new VST2 command Resolve sends | `src/vst2.h` (the number), then loader or adapter |
| Something only VST3 plug-ins need | `src/vst3*.cpp` only |
| A change to N-RAW decoding (format, GPU) | `src/nraw_*`, `src/nraw_cuda.*`, `tests/nraw-test.cpp`, `tests/nraw-guard-test.cpp` |
| A new launcher command | `resolve-linux-vst`, README |
| A new setting per plug-in (`plugins.conf`) | `src/plugin_conf.cpp` (built-in defaults there too), README |
| Logic that can run without Resolve | Its own function, with a test in `tests/` and its name in `TESTS` in the `Makefile` |
| A release | `RELEASE.md`, `CHANGELOG.md`, landing page |

## Known deviations

- No automatic tests for loading plug-ins, the editor size (beyond its arithmetic), the VST3
  adapter (beyond its saved state format), the AAC hooks, the N-RAW hook (beyond its fallback
  rule and the call into RED), and the Ripple's entry in Resolve's list and its stand-in for
  Blackmagic's service (beyond the mapping and the loop between device and Resolve); only the plug-in test checks the Wine DPI with real plug-ins.
