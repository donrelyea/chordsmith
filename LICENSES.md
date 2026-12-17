# Licences

## Chordsmith

Copyright (C) 2026 Don Relyea.

Chordsmith is licensed under the GNU Affero General Public License, version 3.
The full text is in [LICENSE](LICENSE). You can redistribute it and/or modify
it under the terms of that license, or (at your option) any later version.

## JUCE

Chordsmith is built with [JUCE 9.0.6](https://juce.com). JUCE is not copied
into this repository. CMake downloads it at configure time, or you can pass
`-DCHORDSMITH_JUCE_PATH` to a local checkout.

JUCE is dual-licensed. This open-source release uses the **AGPLv3 option**.
That is the licence that applies to JUCE when it is combined with Chordsmith
and the result is published under the AGPL. A separate commercial JUCE licence
is only relevant if you stop distributing the combined work under the AGPL and
comply with JUCE's commercial terms yourself.

## Audition sounds and demo audio

Every factory sound is synthesized in `Source/Synth/Engine.cpp`. There are no
sampled waveforms in the plugin.

The MP3s in `demos/` are encodes of WAVs rendered by `ChordsmithRender` from
those same synthesizers. They are project-generated audio, not third-party
recordings or sample libraries. The screenshots in `docs/screenshots/` are
renders of this program's own window.

| Sound | How it is made |
| --- | --- |
| Acoustic guitar | Extended Karplus-Strong string with a pick-position comb, a one-pole loop filter, and a bank of body resonances |
| Electric clean | The same string model, a mild overdrive, a cabinet filter, and a short chorus |
| Electric driven | The same string model into a harder asymmetric overdrive and a darker cabinet, which is what the power-chord rhythm is meant to hit |
| Piano | Additive partials with inharmonic stretch, two or three unison strings, a hammer-noise burst, and a faster release |
| Pad | Three detuned band-limited saws, a lowpass, chorus, and reverb |
| Saw poly | Two detuned band-limited saws with a filter envelope |
| Synth bass | Saw plus a sine sub-octave, a filter envelope, and light saturation |
| Finger bass | Sine plus a short burst of the second and third harmonics |
| Drums | Sine sweep kick, tone-plus-noise snare, and filtered-noise hats |

The oscillators use the public polyBLEP band-limiting technique. The filter is
a TPT state-variable filter. The reverb is an original Schroeder-style comb
and allpass network, not a copy of Freeverb's source. Chorus is a modulated
delay written for this plugin.

## Other tools

- pluginval, used only in CI, is GPL. It is downloaded at build time and is
  not linked into Chordsmith.
- The macOS workflow uses GitHub Actions, CMake, Ninja, and ccache.
- The Windows workflow uses GitHub Actions, CMake, and MSVC.
