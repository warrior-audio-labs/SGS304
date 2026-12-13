# SGS 304

About SGS [Special Synthesis Group]

This is something very special for VCV rack. SGS, [special synthesis group] SGS is a collection of modules inspired by the Buchla synthesis paradigm. These modules cover synthesis itself, effects, and sequencing. They are completely 100% compatible with rack access and they should be 100% usable by those blind users with screen readers. These plugins are vibe-coded with AI, specifically open code. I am not a software developer and I do not claim to be. For a list of the plugins and what they do, please see that in the section below this one. If you are a user, feel free to enjoy these plugins and if you are a developer and feel that you can make a meaningful contribution to these plugins, then please feel free to submit that contribution for review.

Plug-in list with Descriptions.

- **SGS 300**Channel … — Wavetable complex oscillator.
- **SGS 301**Channel … — Analog complex oscillator.
- **SGS 302**Channel … — Quad function generator.
- **SGS 303**Channel … — Dual arbitrary function generator and sequencer.
- **SGS 304**Channel … — Quad sequential voltage source.
- **SGS 305**Channel … — Source of uncertainty.
- **SGS 306**Channel … — Uncertainty source and dual filter.
- **SGS 307**Channel … — Quad control voltage processor.
- **SGS 308**Channel … — Triple envelope tracker and preamplifier.
- **SGS 309**Channel … — Frequency shifter and balanced modulator.
- **SGS 310**Channel … — Quad dynamics manager (lowpass gates).
- **SGS 311**Channel … — Triple morphing filter.
- **SGS 312**Channel … — Spectral processor.
- **SGS 313**Channel … — Combined Music Easel voice.
- **SGS 314**Channel … — Standalone spring reverb.

## About this module

Quad Sequential Voltage Source — four independent 50-stage sequencers with loop markers, in the Buchla 251e manner, accessible for RackAccess.

## Controls

| Control | Range | Default |
|---|---|---|
| Edit sequence | 0. to 3. | 0. |
| Edit stage | 0. to 49. | 0. |
| Selected sequence tempo | 0. to 1. | 0.7646 |
| Selected sequence progress mode | 0. to 4. | 0. |
| Selected sequence init delay | 0.01 to 0.99 | 0.01 |
| Selected sequence sync next | 0. to 1. | 0. |
| Selected sequence reverse | 0. to 1. | 0. |
| Selected stage interval | 0. to 6. | 4. |
| Selected stage dotted | 0. to 1. | 0. |
| Selected stage triplet | 0. to 1. | 0. |
| Selected stage gate length | 0. to 5. | 0. |
| Selected stage CV | 0. to 99. | 0. |
| Selected stage cents | 0. to 99. | 0. |
| Loop marker | 0. to 2. | 0. |
| Loop repeat count | 0. to 9. | 0. |
| End/Cycle | 0. to 2. | 0. |
| Master tempo multiplier | 0. to 1. | 0.5 |
| Master tempo CV attenuverter | -1. to 1. | 1. |
| Sequence %s run | 0. to 1. | 0. | Channel … ## Ports

Inputs: **Master tempo CV input**, **Clock input**, **Sequence %s start pulse input**, **Sequence %s stop pulse input**.

Outputs: **Sequence %s pulse output**, **Sequence %s CV output**.

## Building from source

Requirements: [VCV Rack](https://vcvrack.com/) 2.x and the
[Rack SDK](https://vcvrack.com/downloads/) for your platform, plus GNU Make and a
C++11 compiler. This plugin has no extra dependencies.

```
export RACK_DIR=/path/to/Rack-SDK
make            # build plugin.dylib / plugin.dll / plugin.so
make dist       # create dist/SGS304-<version>-<os>-<cpu>.vcvplugin
make install    # build and install into your Rack user plugins folder
```

On Windows, build inside MSYS2 (mingw64 shell) with the Windows Rack SDK.
GitHub Actions builds all four packages (macOS x64 and ARM64, Windows x64,
Linux x64) on every push; pushing a tag such as `vv2.0.0` publishes them as a
GitHub Release (the tag must match the version in `plugin.json`).

## Installation

Manual install: unzip the `.vcvplugin` package into Rack’s user plugins folder
(`Documents/Rack2/plugins-mac-arm64/` on macOS ARM64, `plugins-win-x64/` on
Windows, `plugins-lin-x64/` on Linux), then restart Rack. Or use `make install`
when building from source.

## Licence and origins

SGS304 is free software under the **GNU General Public License v3.0 or later**Channel … (see the `LICENSE` file). It is an accessible, RackAccess-first module in the
Buchla manner, designed for keyboard and VoiceOver operation with standard
Rack widgets only. Voltage standards align completely with VCV Rack
(1 volt per octave pitch throughout). Design documentation: `docs/` in this
repository.
