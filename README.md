# Chordsmith

Chordsmith is a chord, bass, and melody sketchpad that works with Reason. It is a
universal macOS instrument (VST3, Audio Unit, and a standalone app). You
audition a progression on built-in sounds, then drag a MIDI file out of the
window onto a Reason instrument lane and keep editing there.

Reason does not take MIDI from a VST's MIDI output. Chordsmith never turns
MIDI output on. The handoff is a real `.mid` file: drag the handle, or press
**Export .mid**.

Reason is a trademark of Reason Studios. Chordsmith is an independent project and is not affiliated with, endorsed by, or sponsored by Reason Studios.

## Downloads / Testing

Prebuilt macOS universal and Windows x64 builds are on the
[latest GitHub Release](https://github.com/donrelyea/chordsmith/releases/latest).
The downloads are public. A GitHub account is not required.

- `Chordsmith-macOS-universal.zip` — VST3, Audio Unit, and standalone app
- `Chordsmith-Windows-x64.zip` — VST3 and standalone `Chordsmith.exe`

On Windows, copy the `Chordsmith.vst3` folder to
`C:\Program Files\Common Files\VST3\`, then rescan plug-ins in the DAW.
`INSTALL-WINDOWS.txt` in that zip repeats these steps. macOS paths are below.

## Install in Reason 13

1. Copy `Chordsmith.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.
   The system folder `/Library/Audio/Plug-Ins/VST3/` also works.
   The Audio Unit, if you want it in another host, goes in
   `~/Library/Audio/Plug-Ins/Components/`.
2. In Reason, open **Reason > Preferences > Folders** and make sure
   `~/Library/Audio/Plug-Ins/VST3` (or the system VST3 folder) is listed and
   ticked. Reason scans VST3 on launch.
3. Quit and relaunch Reason. Chordsmith shows up on the **Instruments**
   palette under **Relyea**, with a VST3 badge.
4. If it still does not appear, use **Window > Manage Plugins**, or clear
   Reason's plugin cache (`~/Library/Application Support/Propellerhead Software/Reason/Caches/`)
   and launch again so it does a full rescan.

### Unsigned builds

CI uploads an unsigned plugin unless the signing secrets below are set. macOS
will quarantine that download. In Terminal:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Chordsmith.vst3
```

Do the same for the `.component` and the `.app` if you copied those over too.
You only need this for an unsigned zip. A stapled Developer ID build does not.

## Drag parts into Reason

1. Generate a progression. Pick a genre or set the key, scale, bars, chords
   per bar, and tension, then hit **Regenerate** (new seed) or change a
   control (same seed, new settings).
2. Press **Play** to audition. In Reason, Chordsmith follows the host tempo
   and the host transport when Reason is rolling. The Play / Stop / Loop
   buttons are the internal transport for when Reason is stopped. Spacebar
   also starts and pauses.
3. Drag **Drag Chords**, **Drag Bass**, **Drag Melody**, or **Drag All** onto
   an instrument lane in the Reason sequencer. Reason creates a MIDI clip from
   the file. Drop each part on its own lane, then edit the notes as usual.
   **Drag All** is a format-1 MIDI file with separate tracks (chords, bass,
   melody, and drums on channel 10 when the drum loop is on).
4. **Export .mid** writes the multi-track file wherever you choose, if a drag
   is awkward.

![Rock sketch in G major](docs/screenshots/rock.png)

![Synthwave sketch in A minor](docs/screenshots/synthwave.png)

![Cinematic sketch in D dorian](docs/screenshots/cinematic.png)

Chord symbols (`Am7`, `Fmaj9`, `E7/G#`) and Roman numerals sit on the chord
strip. Lock a card to keep that chord. **New** on a card replaces just that
chord. **Lock melody** / **Lock bass** keep those parts when you regenerate
the harmony. The piano roll shows chords, bass, and melody together.

Tension runs from triads up through 7ths, 9ths, sus and add chords, borrowed
chords, and secondary dominants. Voice leading picks smooth inversions. The
seed field is the whole phrase: type a number and press Return to get that
phrase back.

## Audition sounds

The factory set is small on purpose.

- Acoustic guitar, electric clean, electric driven (the power-chord sound)
- Piano
- Pad and saw poly
- Synth bass and a simpler finger bass
- A drum loop (kick, snare, hat) you can toggle per genre

Each part has its own sound, volume, mute, and solo. The drums are preview
and, when enabled, ride along inside **Drag All**.

Every audition sound is synthesized by this project in `Source/Synth/Engine.cpp`.
No third-party samples are bundled. The files in `demos/` are renders of those
same sounds from `ChordsmithRender`, not recordings of anyone else's instruments.
See [LICENSES.md](LICENSES.md).

## License

Chordsmith is free software: you can redistribute it and/or modify it under the
terms of the GNU Affero General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later
version. The full text is in [LICENSE](LICENSE).

JUCE 9.0.6 is used under the [AGPLv3 option](https://juce.com/get-juce/) for
open source. It is not vendored in this repository; CMake downloads it at
configure time. Shipping a build of Chordsmith without offering this source
under the AGPLv3 would not satisfy that option.

## Build

Linux (tests, the renderer, VST3, and the standalone):

```bash
sudo apt-get install -y cmake ninja-build g++ pkg-config \
  libfreetype6-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev \
  libxext-dev libxcomposite-dev libgtk-3-dev libasound2-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/ChordsmithRender --demos demos
```

Pass `-DCHORDSMITH_JUCE_PATH=/path/to/JUCE` to skip the download.

macOS universal (arm64 + x86_64), deployment target 11.0:

```bash
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --parallel
```

Windows x64, with the Visual Studio generator:

```bash
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

On macOS, products land under `build/Chordsmith_artefacts/Release/`:

- `VST3/Chordsmith.vst3`
- `AU/Chordsmith.component`
- `Standalone/Chordsmith.app`

On Windows that folder holds `VST3/Chordsmith.vst3` and `Standalone/Chordsmith.exe`.

## Tests

`ChordsmithTests` covers scale spelling, diatonic triads and sevenths (including
harmonic minor's major V), chord symbols and Roman numerals (`Am7`, `Fmaj9`,
`E7/G#`, `V7/vi`), voice-leading range and chord-tone membership, melody notes
staying in the key with chord tones on strong beats, bass notes on roots,
fifths, or scale tones, locked chords and a locked melody, and a parsed MIDI
file (header, tempo, paired note-ons and note-offs).

## CI

`.github/workflows/macos.yml` runs on every push and pull request. It builds
the universal VST3, AU, and standalone app, runs the unit tests, renders the
audition demos, runs [pluginval](https://github.com/Tracktion/pluginval) 1.0.4
at strictness 5 (GUI fuzzing skipped so the export dialog cannot hang the
job), and uploads `Chordsmith-macOS-universal.zip`.

Download it from the workflow run's **Artifacts** section. The zip contains
the plugin bundles, `demos/`, and this README.

`.github/workflows/windows.yml` builds the Windows x64 VST3 and standalone
with MSVC, runs the same unit tests, runs pluginval 1.0.4 at strictness 5
(GUI tests skipped, in process), and uploads `Chordsmith-Windows-x64.zip`.

`.github/workflows/release.yml` runs when a `v*` tag is pushed, and when
someone dispatches it with a tag. It builds the macOS universal zip and the
Windows x64 zip, signs and notarizes the macOS bundles with the same step and
secrets as the macOS workflow, and publishes both zips on the GitHub Release
for that tag.

JUCE sources are cached between runs. On macOS the compile uses ccache when it
is installed. The macOS job is capped at 45 minutes and builds with three
parallel jobs.

### Signing secrets

The sign-and-notarize step runs only when all of these repository secrets
exist. If any are missing, the artifact is unsigned and still usable after
the `xattr` command above.

| Secret | What it is |
| --- | --- |
| `MACOS_CERT_P12_BASE64` | Base64 of a Developer ID Application `.p12` |
| `MACOS_CERT_PASSWORD` | Password for that `.p12` |
| `APPLE_API_KEY_P8_BASE64` | Base64 of the App Store Connect API `.p8` key |
| `APPLE_API_KEY_ID` | The key's Key ID |
| `APPLE_API_ISSUER_ID` | The issuer ID shown above the keys |
| `APPLE_TEAM_ID` | The 10-character Team ID |

Add them under **GitHub repo > Settings > Secrets and variables > Actions**.

Export the certificate from Keychain Access:

1. Open **Keychain Access**, select the **login** keychain (or wherever the cert lives), and choose **My Certificates**.
2. Find **Developer ID Application: Your Name (TEAMID)**. Expand it so the private key is included.
3. Select the certificate **and** its private key, then **File > Export Items…**.
4. Format: **Personal Information Exchange (.p12)**. Set a password. That password is `MACOS_CERT_PASSWORD`.
5. Base64 it without a line wrap and put the result in `MACOS_CERT_P12_BASE64`:

```bash
base64 -i Certificates.p12 | pbcopy
```

Create the notary key:

1. Go to [App Store Connect > Users and Access > Integrations > App Store Connect API](https://appstoreconnect.apple.com/access/integrations/api).
2. Generate a key with access that can notarize (Admin or App Manager). Download `AuthKey_XXXXXXXXXX.p8`. You can download it once.
3. The **Key ID** is `APPLE_API_KEY_ID`. The **Issuer ID** at the top of the page is `APPLE_API_ISSUER_ID`.
4. Base64 the `.p8`:

```bash
base64 -i AuthKey_XXXXXXXXXX.p8 | pbcopy
```

That clipboard value is `APPLE_API_KEY_P8_BASE64`.

The Team ID is on [developer.apple.com/account](https://developer.apple.com/account) under Membership, and it is also the ten characters in the certificate name. That is `APPLE_TEAM_ID`.

The workflow imports the `.p12` into a temporary keychain, signs the VST3, AU, and app with the Developer ID Application identity and a secure timestamp, submits each bundle to `notarytool` with the API key, then staples the ticket.
