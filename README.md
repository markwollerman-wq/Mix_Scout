# MIX Scout 1.5 (WOLLER)

MIX Scout goes **last on each bus** in Ableton. It listens to the bus, reports it to **MIX Command** on the master, and applies the fixes MIX Command sends.

![MIX Scout](screenshot.png)

## What it reports

- 31-band spectrum before and after its fix, plus **mid, side, left and right** spectra, which MIX Command uses for the mono test.
- A **rhythm fingerprint**: energy per zone on a 1/16 grid locked to Ableton's beat. It tells whether two buses hit together or take turns.
- Short-term loudness, peak, crest, stereo width and correlation, and Ableton's song position.

## What it can apply

| Fix | What it does |
|---|---|
| Trim | ±12 dB (includes Keep loudness make-up) |
| 6 EQ bands | Bell, shelves, 24 dB/oct cuts |
| **Adaptive bands** | A cut that follows a partner Scout: on while that bus plays, eased off when it stops |
| **Smart Duck** | Ducks this bus (or just its low end) on the learned kick pattern, from Ableton's position, starting 2 ms before each hit |
| Mono below | Makes the low end mono below 100–120 Hz |
| Width | Narrows a bus that falls apart in mono |
| Flip R | Inverts the right channel's polarity (for out-of-phase stereo) |
| Section locks | The fix switches off inside sections you locked in MIX Command |

The fix is saved with your Ableton set (partners, duck pattern and locks included), and it keeps working without MIX Command. Fix values are plugin parameters, so Ableton can show and automate them.

## Controls

Name (empty = Ableton track name) · Role (42 roles, incl. Growl/Neuro Bass and Riddim Bass) · Amount (scales the whole fix) · A/B (B = original) · Reset · Allow Command. The red line under the fix shows live adaptive amounts, the duck and whether a section is locked.

## Tips

- Put it **last on the bus** and keep the **bus fader at 0 dB**. Use the trim instead, because the fader comes after the Scout.
- Duplicating a track with a Scout on it is fine. The copy gets its own identity.

## Get the Mac plugin (GitHub build)

1. In your `MixScout` repo, click **Add file → Upload files**, drag in `Source`, `Common`, `CMakeLists.txt`, `README.md` and `screenshot.png`, and commit. This replaces the old files.
2. If the repo has no `.github/workflows/build.yml` yet, create it with **Add file → Create new file** and paste in `build.yml`.
3. Wait for the green check under **Actions**, then download **MixScout-macOS**, or get the zip from **Code → Releases**.
4. Quit Ableton. Unzip twice, replace `MIX Scout.vst3` in `~/Library/Audio/Plug-Ins/VST3/`, then run:
   ```
   xattr -cr ~/Library/Audio/Plug-Ins/VST3/"MIX Scout.vst3"
   ```
5. Open Ableton and Option-click **Rescan**. Your existing Scouts keep their settings.

## Upgrading

MIX Scout and MIX Command talk through **WollerLink** (`Common/WollerLink.h`), now v2. New fields only ever go at the end:
- 1.5 Scout + 1.0 Command: works like Phase 1.
- 1.0 Scout + 1.5 Command: gets static fixes and shows as "basic".

Keep `Common/` identical in both repos.

Built with JUCE (AGPLv3 or JUCE's commercial licences): fine for personal use. Check JUCE's licence before selling it.
