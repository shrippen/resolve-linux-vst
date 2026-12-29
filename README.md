<p align="center"><img src="docs/icon.svg" width="96" alt=""></p>

<h1 align="center">resolve-linux-vst</h1>

<p align="center">
  <b>VST2 and VST3 plug-ins, AAC audio and Nikon N-RAW for DaVinci Resolve on Linux.</b><br>
  One small preload library. No changes to Resolve's files.
</p>

<p align="center">
  <a href="https://shrippen.github.io/resolve-linux-vst/">Website</a> ·
  <a href="#install">Install</a> ·
  <a href="#quick-start">Quick start</a> ·
  <a href="docs/HOW-IT-WORKS.md">How it works</a> ·
  <a href="#after-a-resolve-update">After a Resolve update</a>
</p>

---

DaVinci Resolve on Linux ships the complete VST host of the Windows and macOS versions, but the
one function that loads a plug-in is an empty stub, so Resolve never finds a single plug-in. It
also refuses AAC audio (phones, cameras, screen recordings) and Nikon's N-RAW video, and it cannot
render AAC.

resolve-linux-vst fills those gaps at run time:

| | What you get |
|---|---|
| **VST2** | Native Linux VST2 plug-ins and Windows VST2 plug-ins through [yabridge](https://github.com/robbert-vdh/yabridge) show up in the Fairlight effects library. |
| **VST3** | A built-in VST3-to-VST2 adapter: native and yabridge VST3 plug-ins (iZotope, Waves, ToneBoosters, …), with editors, automation and state. |
| **LV2, CLAP** | Through [Carla](https://kx.studio/Applications:Carla), which is a VST2 plug-in itself. |
| **Categories** | Plug-ins land in Resolve's categories (Dynamics, EQ, Reverb, …) instead of "Uncategorized". |
| **HiDPI** | Plug-in editors get the right size and scale on scaled displays, including Wine plug-ins. |
| **AAC import** | MP4, MOV and M4A clips with AAC audio play with sound. |
| **More sound formats** | MKV and WebM clips with AAC, Opus, AC-3, E-AC-3, DTS, MP2 or ALAC, and MP4/MOV clips with AC-3 or E-AC-3, play with sound. |
| **AAC render** | Resolve Studio offers AAC as audio codec for MP4 and MOV; browsers and phones play the files. |
| **Dual Screen** | Effects, sounds and clips can be dragged from one Resolve window to the other on scaled displays. |
| **Tangent Ripple** | The three trackballs, dials and keys grade in the Color page; Resolve itself does not know the Ripple on Linux. |
| **N-RAW** | Nikon `.nev` clips open through Resolve's own RED decoder; resolve-linux-vst decodes their frames itself, on an NVIDIA GPU, bit-exact to RED and much lighter on the CPU. |
| **Room on the graphics card** | Resolve gives back GPU memory it only hoards when the keying service [klecks-key](https://github.com/shrippen/Klecks-Key) needs room for its OFX plug-in, and when its own hardware encoder does at the start of a render. |

Tested with DaVinci Resolve Studio 21.1.1, 21.2 and 21.2.2 on Arch Linux.

> [!NOTE]
> resolve-linux-vst is an independent project. It is not affiliated with or endorsed by Blackmagic
> Design. It relies on Resolve internals, so a Resolve update can break parts of it;
> `resolve-linux-vst check` tells you which (see [After a Resolve update](#after-a-resolve-update)).

## Install

```sh
curl -fsSL https://raw.githubusercontent.com/shrippen/resolve-linux-vst/main/install.sh | bash
```

The installer downloads the latest release from GitHub (checksum verified), installs it into
`~/.local` (no root needed), adds a menu entry **DaVinci Resolve (VST)** and checks your Resolve
installation with `resolve-linux-vst check`.

Requirements: Linux on x86_64, DaVinci Resolve in `/opt/resolve` (otherwise set `RESOLVE_BIN`),
`nm` (binutils), `awk` and `sha1sum`. Optional: [yabridge](https://github.com/robbert-vdh/yabridge) for
Windows plug-ins, [Carla](https://kx.studio/Applications:Carla) for LV2 and CLAP.

Options: `install.sh --version 2.2.0`, `--prefix DIR`, `--uninstall`.

<details>
<summary>Build from source</summary>

Needs `g++` (C++17), `make`, `curl` and `nasm` or `yasm` (for the AAC and Opus decoders). For the N-RAW GPU
library also `nvcc` (CUDA 12 or newer; default `/opt/cuda/bin/nvcc`, else `make NVCC=…`); without it
the N-RAW decoder runs on the CPU only.

```sh
git clone --recursive https://github.com/shrippen/resolve-linux-vst.git
cd resolve-linux-vst
./install.sh --source        # make, make aac, make install into ~/.local
```

Or run it straight from the checkout without installing: `./start.sh` builds what is missing and
starts Resolve. Make targets: `all`, `aac` (downloads FFmpeg 6.0 and builds the AAC and Opus library),
`test`, `install`/`uninstall` (`PREFIX=…`), `dist`, `editor-test`, `plugin-test` (iZotope and
Waves through yabridge, local only). Parts and layers: [ARCHITECTURE.md](ARCHITECTURE.md).

</details>

## Quick start

1. Start Resolve with **DaVinci Resolve (VST)** from your application menu, or run `resolve-linux-vst`.
2. In Resolve: **Preferences → User → Audio Plugins → VST Plugin Paths**, add
   `~/.local/share/resolve-linux-vst/vst` and let Resolve scan.
3. Your plug-ins appear in the **Effects Library → Audio FX**, sorted into categories after the
   next start.

Always start Resolve through `resolve-linux-vst` (or the menu entry). Started without it, Resolve's
scanner finds nothing and marks every plug-in as failed; run `resolve-linux-vst rescan` afterwards.

AAC and N-RAW need no setup: import the clips as usual, and pick **AAC** as audio codec in the
Deliver page to render it.

## Plug-ins

`resolve-linux-vst` collects plug-ins from these places and links them into
`~/.local/share/resolve-linux-vst/vst`, the one folder Resolve scans:

| Kind | Searched in |
|---|---|
| VST2 (native) | `~/.vst`, `~/.lxvst`, `/usr/local/lib/vst`, `/usr/local/lib/lxvst`, `/usr/lib/vst`, `/usr/lib/lxvst` (or `$VST_PATH`) |
| VST2 (Windows, yabridge) | `~/.vst/yabridge` (yabridge's default VST2 target) |
| VST3 (native and yabridge) | `~/.vst3`, `/usr/local/lib/vst3`, `/usr/lib/vst3` (or `$VST3_PATH`) |

Not supported: instruments with MIDI input, sidechain inputs, ARA, 64-bit processing.

### Commands

```text
resolve-linux-vst [Resolve arguments]   refresh the plug-in links, start Resolve
resolve-linux-vst list                  list the plug-ins found (VST3 with their classes)
resolve-linux-vst rescan                make Resolve rescan all plug-ins on the next start
resolve-linux-vst check                 check the hooks against the installed Resolve
resolve-linux-vst categories            write categories of new plug-ins (done on every start)
resolve-linux-vst restore               reset a changed Wine DPI, stop leftovers of yabridge groups
                                        (done when Resolve exits)
resolve-linux-vst link                  only refresh the links
```

### Hide plug-ins

Resolve scans every plug-in on its own; a big Waves shell (600+ plug-ins) takes about ten minutes
the first time. List what you do not need in `~/.config/resolve-linux-vst/ignore`, one shell pattern
per line, matched against the paths in the link folder:

```text
carla/CarlaPatchbay[0-9]*
VST3/yabridge/WaveShell1-VST3 14.12_x64/Abbey Road*
```

### Waves: load faster

Put all WaveShells into one [yabridge plug-in group](https://github.com/robbert-vdh/yabridge#plugin-groups)
so Wine starts once and stays warm (a further Waves plug-in then opens in 30 ms instead of
0.5–1 s). In `~/.vst3/yabridge/yabridge.toml`:

```toml
["WaveShell*.vst3"]
group = "waves"
```

## Plug-in windows on HiDPI screens

On a scaled display resolve-linux-vst sizes plug-in editors to Resolve's scale factor and tells
plug-ins that support it (JUCE, VST3 content scaling) to draw at that scale. Windows plug-ins
under Wine draw with the DPI of their Wine prefix, which resolve-linux-vst sets per plug-in before
loading it and restores when Resolve exits.

Built-in defaults cover Waves (`wine-dpi = prefix`) and iZotope (`wine-zoom`, Wine scales the editor
up). Everything else can be set per plug-in in `~/.config/resolve-linux-vst/plugins.conf`
(`$XDG_CONFIG_HOME/resolve-linux-vst/plugins.conf` when that is set). A section is
the plug-in's file name without extension, the VST3 plug-in or bundle name, or `Vendor/Name`;
shell patterns work, the first match wins:

```ini
[MPC Beats64]
wine-dpi = 96          # number, auto (96 × Resolve's factor), prefix (its own DPI), 0 = leave alone
content-scale = 0      # number, auto (Resolve's factor), 0 = do not send

[WaveShell*]           # all Waves plug-ins
wine-dpi = prefix

[iZotope/*]            # all iZotope plug-ins
wine-zoom = auto       # number, auto (Resolve's factor), 0 = off
```

Details and the measurements behind these defaults: [How it works](docs/HOW-IT-WORKS.md#plug-in-windows-and-hidpi).

## Codecs

### AAC import

Resolve's bundled FFmpeg is built without the AAC decoder. resolve-linux-vst brings a small
`libavcodec` 6.0 with only the AAC and Opus decoders and the AAC encoder (built from the official FFmpeg sources) and hands it
to Resolve when it asks for AAC. For MP4 and MOV it also teaches Resolve's QuickTime reader to
pass AAC tracks on. The audio is bit-identical to `ffmpeg`'s output except for the encoder
priming at the very start of some files (the first 1024 samples, 21 ms of near silence). HE-AACv2 in
MP4 and MOV is the exception: Resolve reads it as mono, and it sounds wrong.

### Sound in MKV, WebM and MP4

Resolve's MKV reader knows only MP3, AC-3, PCM and FLAC, and plays AC-3 distorted; AC-3 in MP4 and
MOV is silent. resolve-linux-vst makes these play, decoded by FFmpeg:

| | AAC | Opus | AC-3, E-AC-3 | DTS, MP2, ALAC |
|---|---|---|---|---|
| MKV, WebM | added | added | added, AC-3 repaired | added |
| MP4, MOV | added | Resolve | added | ALAC: Resolve |

5.1 tracks arrive with their channels in the right places; 7.1 tracks in MKV have no channel
assignment in Resolve.

Not covered: Vorbis and TrueHD in MKV, and bare sound files (`.aac`, `.ac3`, `.dts`, `.ogg`,
`.opus`, `.mka`).

### AAC render

Resolve cannot encode AAC on Linux, but Resolve Studio accepts encoder plug-ins. resolve-linux-vst
brings one, without a file in `/opt`: in the Deliver page choose MP4 or QuickTime, then **AAC** under
Audio → Codec. It writes AAC-LC, mono, stereo or 5.1, at 44.1, 48 or 96 kHz; **Bit Rate** goes from 64 to
512 kb/s (256 unless you change it; take 384 or more for 5.1). A mono track holds at most 288 kb/s
at 48 kHz. The sound starts exactly with the picture.

Resolve's scripting cannot choose a plug-in's codec. Choose it once in the Deliver page; scripts
that add and start render jobs then use it.

A separate plug-in such as
[FDK-AAC](https://github.com/hexitnz/Resolve-Linux-Studio-AAC-FDK-Encoder-plugin) keeps working
beside it. Resolve writes the AAC track of any of them without its AudioSpecificConfig: `ffprobe`
shows `profile=-1`, and browsers play the file silently. resolve-linux-vst adds the missing AAC-LC
description before Resolve writes the file. Files rendered before cannot be repaired with
`ffmpeg -c copy`; render them again.

### Nikon N-RAW

Resolve on Linux has no N-RAW decoder, but its RED decoder reads `.nev` files when they are
called `.R3D`. resolve-linux-vst shows every `X.NEV` to Resolve as `X.R3D` (read-only, a real `X.R3D`
next to it wins). Resolve then knows these clips under the `.R3D` name: started without
resolve-linux-vst, they are offline.

N-RAW is heavy for the CPU: the RED decoder unpacks every frame on all cores. resolve-linux-vst
decodes the frames itself instead, on an NVIDIA GPU (Turing or newer, driver 525 or newer),
otherwise on the CPU. The result is identical to RED's, bit for bit (8.3K is tested against another
decoder); RED's colour processing and the Camera RAW settings stay as they are. The first frames of
each picture size and every 500th are decoded by RED as well and compared; on any difference or
error RED takes over again. Measured on a Ryzen 9 3900X with an RTX 3090, 4.1K N-RAW to ProRes 422
UHD: 45-55 fps instead of 35-40.
`RESOLVE_LINUX_VST_NRAW_DECODE=0` leaves decoding to RED.

### Tangent Ripple

Resolve on Linux knows Tangent's Element and Wave, but not the Ripple. resolve-linux-vst reads it and
gives it to Resolve in the place of Blackmagic's Micro Color Panel.

1. Let your user read the Ripple (once, then unplug it and plug it in again):

   ```sh
   sudo cp ~/.local/lib/resolve-linux-vst/70-tangent-ripple.rules /etc/udev/rules.d/
   sudo udevadm control --reload
   ```

   In a checkout the file is `udev/70-tangent-ripple.rules`.
2. Plug the Ripple in, start Resolve, and choose **Tangent Devices Ripple** in Preferences → System →
   Control Panels. The entry is listed only while the Ripple is plugged in.

| On the Ripple | In Resolve |
|---|---|
| Trackballs | Lift, gamma, gain: colour |
| Dials above them | Lift, gamma, gain: master |
| Left / right key of each pair | Reset that ball / that dial |
| A | Current node on and off |
| B | Undo |

Unplugged while Resolve runs, it works again once it is back. If it was missing when Resolve
started, choose the entry again or restart Resolve. Both entries, Tangent Devices Ripple and Micro Color
Panel, lead to the Ripple while it is plugged in; with a real Micro Color Panel on USB, Resolve uses that one and
the Ripple is not listed. `RESOLVE_LINUX_VST_RIPPLE=0` switches this off.

### Room on the graphics card

Resolve keeps the GPU memory it once used, so over time it fills the card, and a plug-in that
calculates in another process finds no room. While [klecks-key](https://github.com/shrippen/Klecks-Key),
the service behind the CorridorKey OFX plug-in, runs, it says how much it needs; resolve-linux-vst then
tells Resolve that the card is full, and Resolve gives back a part of its store. What Resolve
really needs it always gets, and the RED decoder is never refused. The first frame after a start
may still be refused a few times, because Resolve gives memory back only when it asks for more.

Resolve's own renders can run into the same problem. With a hardware encoder (H.264 or H.265 NVIDIA)
and a full card they stop with "Cannot find appropriate codec for encoding the video frame" or
"Failed to encode the video frame". So resolve-linux-vst keeps a sixteenth of the card (1.5 GB of 24) for the
encoder and gives it up when a render starts. klecks-key's idle model leaves the card when
Resolve runs short.

NVIDIA only; `RESOLVE_LINUX_VST_VRAM=0` switches it off.

## Configuration

| Variable | Meaning |
|---|---|
| `RESOLVE_BIN` | Resolve executable (default `/opt/resolve/bin/resolve`) |
| `RESOLVE_FX_CONFIG` | Resolve's plug-in list `FXConfiguration.xml` (default `~/.local/share/DaVinciResolve/configs/Fairlight/Effects/FXConfiguration.xml`) |
| `VST_PATH`, `VST3_PATH` | Plug-in search paths, separated by `:` |
| `RESOLVE_LINUX_VST_LINKS` | Link folder for Resolve (default `~/.local/share/resolve-linux-vst/vst`); must be empty or made by the launcher, which rebuilds it when the plug-ins change |
| `RESOLVE_LINUX_VST_LIB` | Path of another `libresolve-linux-vst.so` for the launcher to load (default: the installed or built one); the AAC decoder, the CUDA library and `libresolve-linux-vst-vram.so` are looked up next to it |
| `RESOLVE_LINUX_VST_LOG` | Log file (default `~/.local/state/resolve-linux-vst/resolve-linux-vst.log`, `-` = stderr) |
| `RESOLVE_LINUX_VST_EDITOR_SCALE` | Fixed editor scale (default: Resolve's window factor, `1` = off) |
| `RESOLVE_LINUX_VST_CONTENT_SCALE` | Scale sent to plug-ins: `auto`, a number, `0` = do not send |
| `RESOLVE_LINUX_VST_WINE_RESTORE` | File with the Wine DPI to restore (default `~/.local/state/resolve-linux-vst/wine-dpi-restore`); the launcher passes it to Resolve, without it the library leaves the Wine DPI alone |
| `RESOLVE_LINUX_VST_WINE_DPI` | Wine DPI for yabridge prefixes: `auto` (96 × factor), a number, `prefix` (its own DPI), `0` = leave alone |
| `RESOLVE_LINUX_VST_FIX_FRAME=0` | Do not resize yabridge's embedding window |
| `RESOLVE_LINUX_VST_AAC` | `0` = no AAC import and render and no further sound formats, or the path of another `libavcodec.so.60` (FFmpeg 6.x) |
| `RESOLVE_LINUX_VST_NEV=0` | Do not show `.nev` as `.R3D` |
| `RESOLVE_LINUX_VST_DRAG=0` | Do not correct dragging between screens |
| `RESOLVE_LINUX_VST_RIPPLE=0` | Do not offer the Tangent Ripple as a control panel |
| `RESOLVE_LINUX_VST_NRAW_DECODE=0` | Let the RED decoder decode N-RAW frames instead of resolve-linux-vst's own decoder; `probe` only measures |
| `RESOLVE_LINUX_VST_VRAM=0` | Do not make Resolve leave room on the graphics card |
| `RESOLVE_LINUX_VST_NRAW_THREADS` | Threads of the N-RAW decoder (default 12, `1` = none) |
| `RESOLVE_LINUX_VST_DEEPBIND=1` | Load plug-ins with `RTLD_DEEPBIND` (symbol clashes with Resolve) |

## After a Resolve update

resolve-linux-vst hooks into Resolve in a few places that a new version can move or change. Before
you start the new version, run:

```text
$ resolve-linux-vst check
/opt/resolve/libs/libFairlightPage.so
  ok       _ZN15VSTPluginLoader4LoadEPKwPFlP7AEffectiilPvfERb 0x15b2300
  …
/opt/resolve/bin/resolve
  ok       AAC track switch 0x5deaecf (alac 0x5deaedd, FFmpeg 0x5deaf15, discard 0x5deaf36)
  ok       AAC decoder open 0x5ddfdeb (extradata 0x5ddfe03, other 0x5ddff24)
  ok       AAC codec table 0x297ed7f0 (contents are checked at startup)
/opt/resolve/libs/REDR3D-x64.so
  ok       N-RAW decode function 0x237170
```

A missing hook switches off only its feature; Resolve itself keeps working, and the log says what
was skipped. Code sites without symbols are found by byte patterns, not fixed addresses, so they
usually survive updates. When one does not, `check` names the pattern and where its constants
are; [How it works](docs/HOW-IT-WORKS.md#finding-the-hooks-again) explains how to adapt it.

## Troubleshooting

- **Mouse clicks land in the wrong place in Windows plug-ins:** yabridge 5.1.1 does not work with
  Wine 9.22 or later; use Wine 9.21 until a fixed yabridge is out. With 9.21, iZotope editors
  ignore the mouse on screens left of or above the main one.
- **Log:** `~/.local/state/resolve-linux-vst/resolve-linux-vst.log` lists every plug-in load, editor size,
  Wine DPI change and codec hook.
- **All plug-ins failed after starting Resolve without resolve-linux-vst:** quit Resolve,
  `resolve-linux-vst rescan`, start it through `resolve-linux-vst`.
- **A plug-in editor hangs after Resolve crashed:** yabridge plug-in groups still serve the dead
  host; `resolve-linux-vst` stops them after a crash, by hand: `pkill -f 'yabridge-host.exe.so group'`.
- **Waves plug-ins do not load ("Another process is already listening on this group's socket"):**
  `WavesLocalServer.exe` outlived the Waves group and holds its socket. `resolve-linux-vst` stops such
  processes before Resolve starts and when it exits; by hand: `resolve-linux-vst restore`.
- **Test a plug-in without Resolve:** `make editor-test`, then
  `build/editor-test <plugin.so | link-folder entry> out.png` loads it like Resolve, runs audio,
  parameters and state through it and screenshots the editor. With
  `RESOLVE_LINUX_VST_WINE_RESTORE=~/.local/state/resolve-linux-vst/wine-dpi-restore` it sets the Wine
  DPI of yabridge plug-ins like Resolve, and `resolve-linux-vst restore` sets it back.

## Uninstall

```sh
curl -fsSL https://raw.githubusercontent.com/shrippen/resolve-linux-vst/main/install.sh | bash -s -- --uninstall
```

Your settings stay in `~/.config/resolve-linux-vst`, `~/.local/share/resolve-linux-vst` and
`~/.local/state/resolve-linux-vst`. Remove the VST path from Resolve's preferences.

## Changes

Release notes: [CHANGELOG.md](CHANGELOG.md).

## License

MIT, see [LICENSE](LICENSE). Release archives include an LGPL build of FFmpeg's AAC and Opus code and
Steinberg's VST3 interfaces (MIT): [THIRD-PARTY.md](THIRD-PARTY.md). DaVinci Resolve is a
trademark of Blackmagic Design; VST is a trademark of Steinberg Media Technologies.
