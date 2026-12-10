# BB1 2.4

BB1 combines two drum layers, sampled kits, a synthesised 808 and Dillo bass,
with effects, browser editing, per-song effects recall, retrospective capture,
Screen companion and Sideman USB transmission. This package targets the M-VAVE
FM-1 and identifies as `FM-1_922002400`.

## What changed since 2.3.1

- **Drum machine first.** BB1 powers on at drum machine A's step row. The
  sixteen white keys are the steps; the eleven black keys choose and play the
  eleven drums. HOME returns to the step row from any page, and HOME on the
  step row steps through the three instruments (drums, Dillo, Rhythm Conductor).
- **Kits and rhythms in one gesture.** PRESETS loads a kit as soon as the knob
  comes to rest, under the beat that is playing. ALGORITHM loads a rhythm at
  rest, on the bar while playing.
- **The drum's own knobs.** On the step row the four knobs are the chosen
  drum's level, tune, decay and tone on 808 kits, and the four group levels on
  sampled kits. The step row names the drums and the rhythm.
- **Step level.** Hold a step and turn knob 1: ghost, soft, normal or accent.
  The step's key is drawn lower for a softer stroke.
- **Fills and step conditions.** A step can play every time, on the first
  pass only, every second or fourth pass, only in a fill, only outside one, or
  half the time.
- **Mutes.** REC with a drum's key mutes its group.
- **Recording keeps how hard a drum was played.** A hit recorded with REC or
  kept with TAKE is stored as the step key would store it; in 2.3.1 TAKE stored
  a plain hit as an accent. Drums played from MIDI are kept at the nearest of
  the four levels.
- **MIDI Song Position.** While stopped and following an external clock's
  transport, BB1 goes to the place the sender names, and Continue plays from
  there. Start still begins at the top. A SONG arrangement is not moved.
- **External clock.** BB1 holds its bar against the incoming MIDI clock, so a
  long run no longer slides against the sender.
- **Newer FM-1 screens.** The panel is set up in full at power-on, as the
  FM-1's own firmware does.
- **Fixed:** HOME then SEQ on the Dillo could stop the instrument.
- The installer accepts any FM-1 on any starting firmware.

Scenes and projects saved by 2.4 remain readable by 2.3 unless they use a step
condition or a ghost stroke. The sound library is unchanged from 2.3
(`bb1-sounds-2.3.bin`); an FM-1 that already holds it keeps it.

The installer resumes a sound-library transfer from the cursor accepted by the
firmware, verifies the complete bank before restart, confirms the returned
product identity and checks the running application's seven-kit admission
receipt. For sound-library transfer, stop playback and turn MASTER fully down.
Keep USB connected until the installer finishes.

[Install BB1](https://thebigbeat.app/fm1/install/) · [Browser editor](https://thebigbeat.app/editor/) · [Player’s guide](https://thebigbeat.app/fm1/guide/) · [Browse source](https://github.com/TexasRADIO/bb1-firmware/tree/v2.4)

## Downloads and source

- `bb1-2.4.fwsc`: application and matching RAM update loader. The loader is the
  one 2.3.1 shipped, byte for byte.
- `bb1-sounds-2.3.bin`: matching sampled-kit library.
- `bb1-source-2.4.tar.gz`: corresponding source, build instructions and licence notices.
- `RELEASE.json` and `SHA256SUMS`: download identities and checksums.

Use `RELEASE-BUILD-PINS.json` for the active application build. `BUILD-INPUTS.json`
records the source, compiler commands, recipes and generated inputs
for the pinned application, loader and package. Firmware is GPL-3.0-only;
component and sound-library terms remain in `LICENSING.md`,
`BIG-BEAT-LICENSING.md` and `LICENSES/`.
