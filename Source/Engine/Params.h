// Dubplay - every automatable parameter, in the order Push shows them (8 per bank)
#pragma once
#include <array>
#include <cstddef>

namespace dp {

enum class PType { Float, Int, Bool, Choice };

struct ParamDef
{
    const char* id;
    const char* name;
    const char* group;
    PType type;
    float min, max, def;
    float centre;          // value shown at the middle of the knob (log-like skew); 0 = linear
    const char* unit;
    const char* choices;   // "A|B|C" for Choice
};

enum P : int
{
    // MIX
    kKickLvl, kSubLvl, kChordLvl, kEchoLvl, kRoomLvl, kHatsLvl, kMasterLvl, kCeiling,
    // PERFORM
    kCutoff, kRes, kLfoDepth, kFeedback, kWobble, kDubDrive, kSwing, kTapeStop,
    // KICK / SUB
    kKickTune, kSweep, kKickDec, kKnock, kSubNote, kDrive, kDuck, kDuckTime,
    // CHORD / FILTER
    kRoot, kDetune, kStabDec, kLfoRate, kLfoShape,
    // ECHO / ROOM
    kEchoTime, kEchoLC, kEchoHC, kRoomDec, kRoomLP, kPreDelay, kRoomLC,
    // HATS + HISS
    kOpenDec, kClosedDec, kOpenLvl, kClosedLvl, kHatDuck, kHDuckTime, kHissLvl, kHissColour, kHissMotion,
    // DUB
    kEchoHats, kEchoHiss, kRoomHats, kRoomHiss, kWobRate,
    // CHORD PATH
    kChordMode, kEvolve, kDrift, kHome, kKeep, kProgLen, kChordInput,
    // MASTER
    kGlueThr, kRatio, kAttack, kRelease, kMakeup, kTilt, kSaturate, kWidth, kLimit,
    // TAPE
    kTapeOn, kTapeDrive, kSpeed, kKickLean, kTapeOut, kWow, kFlutter, kGrain, kStopTime,
    // RUMBLE
    kRumbleOn, kRumbleAmt, kRumbleLen, kRumbleTone, kRumbleDuck,
    // LANES
    kLenKick, kLenSub, kLenChord, kLenPitch, kLenOpen, kLenClosed,
    kDirKick, kDirSub, kDirChord, kDirPitch, kDirOpen, kDirClosed, kPitchRate,
    // MUTES
    kMuteKick, kMuteSub, kMuteChord, kMutePitch, kMuteOpen, kMuteClosed, kMuteHiss,
    kNumParams
};

enum Lane : int { LKick, LSub, LChord, LPitch, LOpen, LClosed, kNumLanes };

#define DIRS "FWD|REV|PING"
inline const std::array<ParamDef, kNumParams>& paramDefs()
{
    static const std::array<ParamDef, kNumParams> defs { {
        { "kickLvl",  "Kick",        "Mix", PType::Float, -60, 6, -6, -12, "dB", nullptr },
        { "subLvl",   "Sub",         "Mix", PType::Float, -60, 6, -10, -12, "dB", nullptr },
        { "chordLvl", "Chord",       "Mix", PType::Float, -60, 6, 2, -12, "dB", nullptr },
        { "echoLvl",  "Echo",        "Mix", PType::Float, -60, 6, -6, -12, "dB", nullptr },
        { "roomLvl",  "Room",        "Mix", PType::Float, -60, 6, -8, -12, "dB", nullptr },
        { "hatsLvl",  "Hats",        "Mix", PType::Float, -60, 6, -2, -12, "dB", nullptr },
        { "masterLvl","Master",      "Mix", PType::Float, -60, 6, 0, -12, "dB", nullptr },
        { "ceiling",  "Ceiling",     "Mix", PType::Float, -6, 0, -0.3f, 0, "dB", nullptr },

        { "cutoff",   "Cutoff",      "Perform", PType::Float, 40, 12000, 900, 800, "Hz", nullptr },
        { "res",      "Res",         "Perform", PType::Float, 0, 1, 0.35f, 0, "", nullptr },
        { "lfoDepth", "LFO Depth",   "Perform", PType::Float, 0, 1, 0.35f, 0, "", nullptr },
        { "feedback", "Feedback",    "Perform", PType::Float, 0, 0.95f, 0.55f, 0, "", nullptr },
        { "wobble",   "Wobble",      "Perform", PType::Float, 0, 1, 0.0f, 0, "", nullptr },
        { "dubDrive", "Drive",       "Perform", PType::Float, 0, 1, 0.2f, 0, "", nullptr },
        { "swing",    "Swing",       "Perform", PType::Float, 0, 0.5f, 0.12f, 0, "", nullptr },
        { "tapeStop", "Stop",        "Perform", PType::Bool, 0, 1, 0, 0, "", nullptr },

        { "kickTune", "Kick Tune",   "Kick/Sub", PType::Float, 35, 90, 50, 0, "Hz", nullptr },
        { "sweep",    "Sweep",       "Kick/Sub", PType::Float, 0, 48, 26, 0, "st", nullptr },
        { "kickDec",  "Kick Dec",    "Kick/Sub", PType::Float, 50, 1500, 420, 400, "ms", nullptr },
        { "knock",    "Knock",       "Kick/Sub", PType::Float, 0, 1, 0.3f, 0, "", nullptr },
        { "subNote",  "Sub Note",    "Kick/Sub", PType::Int, 24, 48, 29, 0, "", nullptr },
        { "drive",    "Drive",       "Kick/Sub", PType::Float, 0, 24, 3, 0, "dB", nullptr },
        { "duck",     "Duck",        "Kick/Sub", PType::Float, 0, 1, 0.7f, 0, "", nullptr },
        { "duckTime", "Duck Time",   "Kick/Sub", PType::Float, 20, 500, 160, 150, "ms", nullptr },

        { "root",     "Root",        "Chord/Filter", PType::Choice, 0, 11, 5, 0, "", "C|C#|D|D#|E|F|F#|G|G#|A|A#|B" },
        { "detune",   "Detune",      "Chord/Filter", PType::Float, 0, 50, 12, 0, "ct", nullptr },
        { "stabDec",  "Stab Dec",    "Chord/Filter", PType::Float, 20, 2000, 260, 300, "ms", nullptr },
        { "lfoRate",  "LFO Rate",    "Chord/Filter", PType::Float, 0.02f, 10, 0.15f, 0.5f, "Hz", nullptr },
        { "lfoShape", "LFO Shape",   "Chord/Filter", PType::Choice, 0, 3, 0, 0, "", "Tri|Sine|Ramp|S&H" },

        { "echoTime", "Echo Time",   "Echo/Room", PType::Choice, 0, 10, 6, 0, "", "1/16T|1/16|1/8T|1/16D|1/8|1/4T|1/8D|1/4|1/2T|1/4D|1/2" },
        { "echoLC",   "Echo LC",     "Echo/Room", PType::Float, 20, 1000, 250, 200, "Hz", nullptr },
        { "echoHC",   "Echo HC",     "Echo/Room", PType::Float, 1000, 16000, 3500, 4000, "Hz", nullptr },
        { "roomDec",  "Room Dec",    "Echo/Room", PType::Float, 0.2f, 12, 3.0f, 2.5f, "s", nullptr },
        { "roomLP",   "Room LP",     "Echo/Room", PType::Float, 1000, 16000, 5000, 5000, "Hz", nullptr },
        { "preDelay", "Pre-Delay",   "Echo/Room", PType::Float, 0, 200, 20, 0, "ms", nullptr },
        { "roomLC",   "Room LC",     "Echo/Room", PType::Float, 20, 1000, 200, 200, "Hz", nullptr },

        { "openDec",  "Open Dec",    "Hats", PType::Float, 20, 800, 180, 200, "ms", nullptr },
        { "closedDec","Closed Dec",  "Hats", PType::Float, 5, 200, 35, 40, "ms", nullptr },
        { "openLvl",  "Open Lvl",    "Hats", PType::Float, -60, 6, -6, -12, "dB", nullptr },
        { "closedLvl","Closed Lvl",  "Hats", PType::Float, -60, 6, -4, -12, "dB", nullptr },
        { "hatDuck",  "Hat Duck",    "Hats", PType::Float, 0, 1, 0.3f, 0, "", nullptr },
        { "hDuckTime","HDuck Time",  "Hats", PType::Float, 20, 500, 120, 150, "ms", nullptr },
        { "hissLvl",  "Hiss",        "Hats", PType::Float, -70, -30, -46, 0, "dB", nullptr },
        { "hissColour","Hiss Colour","Hats", PType::Choice, 0, 2, 1, 0, "", "AIR|DUST|DARK" },
        { "hissMotion","Hiss Motion","Hats", PType::Choice, 0, 3, 1, 0, "", "STEADY|BREATH|PUMP|CRACKLE" },

        { "echoHats", "To Echo Hats","Dub", PType::Float, 0, 1, 0.25f, 0, "", nullptr },
        { "echoHiss", "To Echo Hiss","Dub", PType::Float, 0, 1, 0.0f, 0, "", nullptr },
        { "roomHats", "To Room Hats","Dub", PType::Float, 0, 1, 0.2f, 0, "", nullptr },
        { "roomHiss", "To Room Hiss","Dub", PType::Float, 0, 1, 0.3f, 0, "", nullptr },
        { "wobRate",  "Wobble Rate", "Dub", PType::Float, 0.1f, 6, 0.5f, 1.0f, "Hz", nullptr },

        { "chordMode","Chord Mode",  "Chord Path", PType::Choice, 0, 1, 0, 0, "", "DIATONIC|PARALLEL MINOR" },
        { "evolve",   "Bars per Chord","Chord Path", PType::Choice, 0, 7, 3, 0, "", "Hold|1|2|4|8|16|32|PROG" },
        { "drift",    "Drift",       "Chord Path", PType::Float, 0, 1, 0.0f, 0, "", nullptr },
        { "home",     "Home",        "Chord Path", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "keep",     "Keep",        "Chord Path", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "progLen",  "Prog Length", "Chord Path", PType::Int, 1, 8, 4, 0, "", nullptr },
        { "chordInput","Chord Input","Chord Path", PType::Choice, 0, 2, 0, 0, "", "PATH|MIDI HOLD|MIDI PLAY" },

        { "glueThr",  "Glue Thr",    "Master", PType::Float, -40, 0, -12, 0, "dB", nullptr },
        { "ratio",    "Ratio",       "Master", PType::Float, 1, 10, 2, 3, ":1", nullptr },
        { "attack",   "Attack",      "Master", PType::Float, 0.1f, 100, 10, 10, "ms", nullptr },
        { "release",  "Release",     "Master", PType::Float, 10, 1000, 150, 150, "ms", nullptr },
        { "makeup",   "Makeup",      "Master", PType::Float, 0, 18, 2, 0, "dB", nullptr },
        { "tilt",     "Tilt",        "Master", PType::Float, -6, 6, 0, 0, "dB", nullptr },
        { "saturate", "Saturate",    "Master", PType::Float, 0, 1, 0.2f, 0, "", nullptr },
        { "width",    "Width",       "Master", PType::Float, 0, 2, 1, 0, "", nullptr },
        { "limit",    "Limit",       "Master", PType::Bool, 0, 1, 1, 0, "", nullptr },

        { "tapeOn",   "Tape",        "Tape", PType::Bool, 0, 1, 1, 0, "", nullptr },
        { "tapeDrive","Tape Drive",  "Tape", PType::Float, 0, 18, 6, 0, "dB", nullptr },
        { "speed",    "Speed",       "Tape", PType::Choice, 0, 2, 1, 0, "", "3.75 ips|7.5 ips|15 ips" },
        { "kickLean", "Kick Lean",   "Tape", PType::Float, 0, 1, 0.5f, 0, "", nullptr },
        { "tapeOut",  "Tape Out",    "Tape", PType::Float, -12, 6, 0, 0, "dB", nullptr },
        { "wow",      "Wow",         "Tape", PType::Float, 0, 1, 0.2f, 0, "", nullptr },
        { "flutter",  "Flutter",     "Tape", PType::Float, 0, 1, 0.15f, 0, "", nullptr },
        { "grain",    "Grain",       "Tape", PType::Float, 0, 1, 0.1f, 0, "", nullptr },
        { "stopTime", "Stop Time",   "Tape", PType::Choice, 0, 2, 1, 0, "", "1/4|1/2|1 bar" },

        { "rumbleOn", "Rumble",      "Rumble", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "rumbleAmt","Amount",      "Rumble", PType::Float, 0, 1, 0.4f, 0, "", nullptr },
        { "rumbleLen","Length",      "Rumble", PType::Float, 60, 900, 350, 300, "ms", nullptr },
        { "rumbleTone","Tone",       "Rumble", PType::Float, 40, 250, 90, 100, "Hz", nullptr },
        { "rumbleDuck","Rumble Duck","Rumble", PType::Float, 0, 1, 0.5f, 0, "", nullptr },

        { "lenKick",  "Kick LEN",    "Lanes", PType::Int, 1, 16, 16, 0, "", nullptr },
        { "lenSub",   "Sub LEN",     "Lanes", PType::Int, 1, 16, 16, 0, "", nullptr },
        { "lenChord", "Chord LEN",   "Lanes", PType::Int, 1, 16, 16, 0, "", nullptr },
        { "lenPitch", "Pitch LEN",   "Lanes", PType::Int, 1, 16, 16, 0, "", nullptr },
        { "lenOpen",  "Open LEN",    "Lanes", PType::Int, 1, 16, 16, 0, "", nullptr },
        { "lenClosed","Closed LEN",  "Lanes", PType::Int, 1, 16, 16, 0, "", nullptr },
        { "dirKick",  "Kick DIR",    "Lanes", PType::Choice, 0, 2, 0, 0, "", DIRS },
        { "dirSub",   "Sub DIR",     "Lanes", PType::Choice, 0, 2, 0, 0, "", DIRS },
        { "dirChord", "Chord DIR",   "Lanes", PType::Choice, 0, 2, 0, 0, "", DIRS },
        { "dirPitch", "Pitch DIR",   "Lanes", PType::Choice, 0, 2, 0, 0, "", DIRS },
        { "dirOpen",  "Open DIR",    "Lanes", PType::Choice, 0, 2, 0, 0, "", DIRS },
        { "dirClosed","Closed DIR",  "Lanes", PType::Choice, 0, 2, 0, 0, "", DIRS },
        { "pitchRate","Pitch Rate",  "Lanes", PType::Choice, 0, 1, 0, 0, "", "BAR|1/16" },

        { "muteKick", "Kick Mute",   "Mutes", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "muteSub",  "Sub Mute",    "Mutes", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "muteChord","Chord Mute",  "Mutes", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "mutePitch","Pitch Mute",  "Mutes", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "muteOpen", "Open Mute",   "Mutes", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "muteClosed","Closed Mute","Mutes", PType::Bool, 0, 1, 0, 0, "", nullptr },
        { "muteHiss", "Hiss Mute",   "Mutes", PType::Bool, 0, 1, 0, 0, "", nullptr },
    } };
    return defs;
}
#undef DIRS

inline std::array<float, kNumParams> defaultParams()
{
    std::array<float, kNumParams> p {};
    for (size_t i = 0; i < p.size(); ++i) p[i] = paramDefs()[i].def;
    return p;
}

} // namespace dp
