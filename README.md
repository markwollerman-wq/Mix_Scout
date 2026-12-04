# MIX Scout (WOLLER)

MIX Scout goes **last on each bus** in Ableton. It listens to the bus, reports it to **MIX Command** on the master, and applies the fix MIX Command sends when you click Apply.

![MIX Scout](screenshot.png)

## What it does

- **Listens and reports**, about 30 times a second: 31-band spectrum before and after its fix, short-term loudness, peak, crest, and stereo width in the sub, low and full range.
- **Passes audio through untouched** until a fix is applied. With no fix it is bit-for-bit transparent.
- **Applies the fix on its output**: a gain trim (±12 dB), up to 6 EQ bands (bell, shelves, 24 dB/oct low and high cuts) and mono-below for the low end.
- **The fix is saved with your Ableton set**, so it keeps working even with MIX Command removed. The fix values are normal plugin parameters, so you can see and automate them.

## Controls

| Control | What it does |
|---|---|
| Name | Leave it empty to use the Ableton track name |
| Role | 40 roles in 5 families (Low End, Drums, Music, Vocals, FX). MIX Command judges the bus by its role |
| Amount | Scales the whole fix, 0–100% |
| A/B | B = hear the original sound (fix bypassed) |
| Reset | Clears the fix |
| Allow Command | Off = this Scout ignores fixes from MIX Command |

## Tips

- **Put it last on the bus** and **keep the bus fader at 0 dB**. Use the Scout's trim for level changes. MIX Command compares buses as the Scouts hear them, and the fader comes after the plugin.
- Duplicating a track with a Scout on it is fine. The copy gets its own identity.

## Get the Mac plugin (GitHub build)

1. Create a new **private** repo, for example `MixScout`.
2. Click **uploading an existing file** and drag in `Source`, `Common`, `CMakeLists.txt`, `README.md` and `screenshot.png` (the items inside this folder, not the folder itself). Commit.
3. Click **Add file → Create new file**, name it `.github/workflows/build.yml`, paste in the contents of `build.yml` and commit.
4. Wait for the green check under **Actions** (about 10–15 minutes). Download **MixScout-macOS**, or get the zip from **Code → Releases**.
5. Unzip twice and move `MIX Scout.vst3` into `~/Library/Audio/Plug-Ins/VST3/`, then run:
   ```
   xattr -cr ~/Library/Audio/Plug-Ins/VST3/"MIX Scout.vst3"
   ```
6. Quit and reopen Ableton. In **Settings → Plug-Ins**, hold **Option** and click **Rescan**. It appears under **Plug-Ins → WOLLER → MIX Scout**.

The build is universal (Apple Silicon + Intel).

## Upgrading

MIX Scout and MIX Command talk through **WollerLink v1** (`Common/WollerLink.h`), a small block of shared memory on your Mac. The format only ever grows at the end, and every message carries its version and size. So you can update MIX Scout without updating MIX Command, and the other way round. Keep `Common/` identical in both repos.

## Build locally

CMake 3.22+ and Xcode. JUCE downloads automatically.
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Built with JUCE (AGPLv3 or JUCE's commercial licences): fine for personal use. Check JUCE's licence before selling it.
