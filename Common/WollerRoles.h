// The 42 MIX Scout roles. IDs are PERMANENT: never renumber, only add.
// Family is also implied by the ID range, so an older MIX Command can fall back
// to family rules for a role it has never heard of:
//   Low End 10-29 · Drums 30-49 · Music 50-79 · Vocals 80-99 · FX 100-129
#pragma once
#include <cstdint>

namespace woller
{
enum Family : uint8_t { FamLowEnd = 0, FamDrums = 1, FamMusic = 2, FamVocals = 3, FamFX = 4 };
inline const char* familyName (int f)
{
    static const char* n[] = { "Low End", "Drums", "Music", "Vocals", "FX" };
    return (f >= 0 && f < 5) ? n[f] : "FX";
}

// Zones: Sub 20-60 · Low 60-250 · Low-mid 250-800 · Mid 0.8-2.5k · Presence 2.5-6k · Air 6-20k
constexpr int kNumZones = 6;
inline const char* zoneName (int z)
{
    static const char* n[] = { "SUB", "LOW", "LOW-MID", "MID", "PRESENCE", "AIR" };
    return (z >= 0 && z < kNumZones) ? n[z] : "?";
}

struct RoleInfo
{
    uint16_t    id;
    const char* name;
    uint8_t     family;
    uint8_t     own[kNumZones];   // who "owns" each zone, 0-10 (higher keeps its energy in a clash)
    float       lowCutHz;         // clean-up low cut this role usually wants (0 = none)
    float       levelVsKick;      // typical short-term loudness vs the Kick bus, dB
};

enum RoleIds : uint16_t
{
    RoleKick = 10, RoleKickTop = 11, RoleKickTail = 12, RoleSubBass = 13, RoleMidBass = 14,
    RoleReese = 15, RoleRollingBass = 16, Role808 = 17, RoleGrowl = 18, RoleRiddimBass = 19,
    RoleDrumBus = 30, RoleClap = 31, RoleHats = 32, RoleOpenHats = 33, RolePerc = 34, RoleToms = 35,
    RoleShakers = 36, RoleDrumLoop = 37, RoleCrash = 38,
    RoleSynthBus = 50, RoleLead = 51, RoleAcid = 52, RoleScreech = 53, RoleStab = 54, RolePad = 55,
    RoleArp = 56, RoleMelody = 57, RoleHoover = 58, RoleKeys = 59, RoleAtmos = 60,
    RoleVocalBus = 80, RoleLeadVocal = 81, RoleVocalChop = 82, RoleVoxFX = 83, RoleSpoken = 84, RoleBackingVox = 85,
    RoleFXBus = 100, RoleRiser = 101, RoleImpact = 102, RoleNoise = 103, RoleReverb = 104, RoleCustom = 105
};

inline const RoleInfo* roleTable (int& count)
{
    static const RoleInfo t[] = {
        //  id               name                 fam         Sub Low LMd Mid Pre Air   lowCut  vsKick
        { RoleKick,        "Kick",              FamLowEnd, { 10, 9,  4,  2,  3,  1 },   0.0f,   0.0f },
        { RoleKickTop,     "Kick Top/Click",    FamLowEnd, {  2, 3,  3,  5,  7,  4 }, 120.0f,  -8.0f },
        { RoleKickTail,    "Kick Tail/Rumble",  FamLowEnd, {  9, 8,  2,  0,  0,  0 },   0.0f,  -4.0f },
        { RoleSubBass,     "Sub Bass",          FamLowEnd, {  9, 7,  2,  0,  0,  0 },   0.0f,  -3.0f },
        { RoleMidBass,     "Mid Bass",          FamLowEnd, {  4, 8,  7,  5,  3,  1 },   0.0f,  -4.0f },
        { RoleReese,       "Reese/Wobble Bass", FamLowEnd, {  4, 8,  7,  6,  4,  2 },   0.0f,  -4.0f },
        { RoleRollingBass, "Rolling Bass",      FamLowEnd, {  6, 8,  6,  4,  2,  1 },   0.0f,  -4.0f },
        { Role808,         "808/Sub Layer",     FamLowEnd, {  9, 7,  2,  0,  0,  0 },   0.0f,  -3.0f },
        { RoleGrowl,       "Growl/Neuro Bass",  FamLowEnd, {  3, 7,  9,  8,  5,  2 },   0.0f,  -3.0f },
        { RoleRiddimBass,  "Riddim Bass",       FamLowEnd, {  4, 8,  9,  8,  5,  2 },   0.0f,  -3.0f },

        { RoleDrumBus,     "Drum Bus",          FamDrums,  {  8, 8,  5,  5,  6,  7 },   0.0f,  -2.0f },
        { RoleClap,        "Clap/Snare",        FamDrums,  {  0, 2,  4,  6,  7,  6 }, 150.0f,  -6.0f },
        { RoleHats,        "Hi-Hats",           FamDrums,  {  0, 0,  1,  3,  6,  9 }, 300.0f, -12.0f },
        { RoleOpenHats,    "Open Hats/Rides",   FamDrums,  {  0, 0,  1,  3,  6,  9 }, 250.0f, -13.0f },
        { RolePerc,        "Percussion",        FamDrums,  {  0, 2,  4,  6,  6,  5 }, 120.0f, -10.0f },
        { RoleToms,        "Toms",              FamDrums,  {  1, 5,  5,  4,  3,  2 },  60.0f,  -9.0f },
        { RoleShakers,     "Shakers/Tops",      FamDrums,  {  0, 0,  0,  2,  5,  8 }, 400.0f, -14.0f },
        { RoleDrumLoop,    "Drum Loop",         FamDrums,  {  3, 5,  5,  5,  6,  6 },   0.0f,  -7.0f },
        { RoleCrash,       "Crash/Cymbals",     FamDrums,  {  0, 0,  1,  2,  5,  8 }, 300.0f, -14.0f },

        { RoleSynthBus,    "Synth Bus",         FamMusic,  {  1, 4,  6,  7,  7,  5 }, 100.0f,  -4.0f },
        { RoleLead,        "Lead",              FamMusic,  {  0, 2,  5,  8,  8,  5 }, 150.0f,  -5.0f },
        { RoleAcid,        "Acid (303)",        FamMusic,  {  0, 3,  7,  8,  7,  4 },  80.0f,  -5.0f },
        { RoleScreech,     "Screech",           FamMusic,  {  0, 1,  3,  7,  9,  6 }, 200.0f,  -5.0f },
        { RoleStab,        "Stab/Chord",        FamMusic,  {  0, 3,  6,  7,  6,  4 }, 120.0f,  -6.0f },
        { RolePad,         "Pad",               FamMusic,  {  0, 2,  5,  5,  4,  4 }, 150.0f, -10.0f },
        { RoleArp,         "Arp/Pluck",         FamMusic,  {  0, 1,  4,  7,  7,  5 }, 180.0f,  -8.0f },
        { RoleMelody,      "Melody",            FamMusic,  {  0, 2,  5,  8,  7,  4 }, 150.0f,  -6.0f },
        { RoleHoover,      "Hoover/Rave Synth", FamMusic,  {  1, 5,  7,  7,  6,  4 },  60.0f,  -5.0f },
        { RoleKeys,        "Keys/Piano",        FamMusic,  {  0, 3,  6,  7,  5,  3 }, 100.0f,  -8.0f },
        { RoleAtmos,       "Atmos/Drone",       FamMusic,  {  0, 1,  3,  4,  4,  5 }, 150.0f, -14.0f },

        { RoleVocalBus,    "Vocal Bus",         FamVocals, {  0, 1,  5,  9,  9,  6 }, 120.0f,  -4.0f },
        { RoleLeadVocal,   "Lead Vocal",        FamVocals, {  0, 1,  5, 10,  9,  6 }, 100.0f,  -4.0f },
        { RoleVocalChop,   "Vocal Chop",        FamVocals, {  0, 1,  4,  8,  8,  5 }, 150.0f,  -6.0f },
        { RoleVoxFX,       "Vox FX/Shout",      FamVocals, {  0, 1,  4,  7,  8,  6 }, 150.0f,  -6.0f },
        { RoleSpoken,      "Spoken/Sample",     FamVocals, {  0, 1,  5,  9,  8,  5 }, 100.0f,  -6.0f },
        { RoleBackingVox,  "Backing Vox",       FamVocals, {  0, 1,  3,  6,  6,  4 }, 150.0f, -10.0f },

        { RoleFXBus,       "FX Bus",            FamFX,     {  0, 1,  2,  3,  4,  5 }, 120.0f, -10.0f },
        { RoleRiser,       "Riser/Sweep",       FamFX,     {  0, 1,  2,  3,  4,  5 }, 150.0f, -10.0f },
        { RoleImpact,      "Impact/Downlifter", FamFX,     {  3, 4,  3,  3,  3,  3 },   0.0f,  -8.0f },
        { RoleNoise,       "Noise/White Noise", FamFX,     {  0, 0,  1,  2,  4,  6 }, 200.0f, -14.0f },
        { RoleReverb,      "Reverb/Return",     FamFX,     {  0, 0,  1,  2,  3,  4 }, 200.0f, -14.0f },
        { RoleCustom,      "Custom/Other",      FamFX,     {  2, 3,  4,  4,  4,  4 },   0.0f,  -8.0f },
    };
    count = (int) (sizeof (t) / sizeof (t[0]));
    return t;
}

inline uint8_t familyForId (int id)
{
    if (id < 30) return FamLowEnd;
    if (id < 50) return FamDrums;
    if (id < 80) return FamMusic;
    if (id < 100) return FamVocals;
    return FamFX;
}

// Unknown role IDs (from a newer Scout) fall back to their family's generic role.
inline const RoleInfo& roleInfo (int id)
{
    int n = 0;
    auto* t = roleTable (n);
    for (int i = 0; i < n; ++i)
        if (t[i].id == id) return t[i];
    const uint16_t fallback[] = { RoleMidBass, RoleDrumBus, RoleSynthBus, RoleVocalBus, RoleFXBus };
    const uint16_t fb = fallback[familyForId (id)];
    for (int i = 0; i < n; ++i)
        if (t[i].id == fb) return t[i];
    return t[0];
}

inline bool isKnownRole (int id)
{
    int n = 0;
    auto* t = roleTable (n);
    for (int i = 0; i < n; ++i)
        if (t[i].id == id) return true;
    return false;
}
} // namespace woller
