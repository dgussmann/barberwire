#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace bw
{
constexpr int kNumLfos = 4;

// Order must match the table below.
enum P
{
    // core
    pRate, pRateMode, pRateTrig, pPhase, pDelay, pFreq, pPinch, pNotches, pSpread,
    pFbAmount, pFbDelay, pFbInvert, pFbClip, pFbDC,
    pStretch, pStack, pWetGain, pMix, pBandOn, pBandLo, pBandHi, pOutput,
    // triggering
    pTrigSource, pTrigThresh, pTrigHold,
    // rack: filter
    pFiltOn, pFiltType, pFiltCut, pFiltRes, pFiltVar, pFiltMix,
    // rack: distort
    pDistOn, pDistType, pDistDrive, pDistOut, pDistMix,
    // rack: OTT-style multiband compressor
    pOttOn, pOttDrive, pOttUp, pOttDown, pOttTime, pOttMix, pOttLow, pOttMid, pOttHigh, pOttStack,
    // rack: EQ
    pEqOn, pEq1Type, pEq1Freq, pEq1Gain, pEq1Q, pEq2Type, pEq2Freq, pEq2Gain, pEq2Q,
    // LFOs (4 params each)
    pLfo1Rate, pLfo1Mode, pLfo1Trig, pLfo1Offset, pLfo1Smooth,
    pLfo2Rate, pLfo2Mode, pLfo2Trig, pLfo2Offset, pLfo2Smooth,
    pLfo3Rate, pLfo3Mode, pLfo3Trig, pLfo3Offset, pLfo3Smooth,
    pLfo4Rate, pLfo4Mode, pLfo4Trig, pLfo4Offset, pLfo4Smooth,
    kNumParams
};
constexpr int kLfoStride = 5;

enum class Kind { Float, Choice, Bool };

struct Def
{
    const char* id; const char* name; const char* label;   // label = short UI text
    Kind kind; float lo, hi, def, centre;                  // centre: value at mid-travel (0 = linear)
    const char* unit; const char* choices;                 // choices separated by |
};

inline const char* rateModes = "Hz|8 bar|4 bar|2 bar|1 bar|1/2|1/2 T|1/4|1/4 T|1/8|1/8 T|1/16|1/16 T|1/32";
inline const double rateBeats[] = { 0, 32, 16, 8, 4, 2, 4.0/3, 1, 2.0/3, 0.5, 1.0/3, 0.25, 1.0/6, 0.125 };
inline const char* filterTypes = "Low 12|Low 24|Band|High 12|High 24|Notch|Morph|Comb";
inline const char* distTypes = "Soft|Hard|Tube|Sine fold|Rectify|Crush";
inline const char* eqTypes = "Bell|Low shelf|High shelf|Low cut|High cut";

#define BW_LFO(n) \
    { "lfo" #n "rate",   "LFO " #n " Rate",   "Rate",   Kind::Float,  0.01f, 30.f, 1.f, 1.5f, "Hz", "" }, \
    { "lfo" #n "mode",   "LFO " #n " Sync",   "Sync",   Kind::Choice, 0, 0, 4, 0, "", rateModes }, \
    { "lfo" #n "trig",   "LFO " #n " Trigger","Trigger",Kind::Choice, 0, 0, 0, 0, "", "Free|Retrigger|One shot" }, \
    { "lfo" #n "offset", "LFO " #n " Offset", "Offset", Kind::Float,  0, 100, 0, 0, "%", "" }, \
    { "lfo" #n "smooth", "LFO " #n " Smooth", "Smooth", Kind::Float,  0, 100, 4, 20, "%", "" }

inline const std::array<Def, kNumParams>& defs()
{
    static const std::array<Def, kNumParams> d { {
        { "rate",     "Rate",            "Rate",    Kind::Float, -10, 10, 0.2f, 0, "Hz", "" },
        { "ratemode", "Rate Sync",       "Sync",    Kind::Choice, 0, 0, 0, 0, "", rateModes },
        { "ratetrig", "Rate Trigger",    "Trigger", Kind::Choice, 0, 0, 0, 0, "", "Free|Retrigger" },
        { "phase",    "Phase",           "Phase",   Kind::Float, 0, 360, 0, 0, "deg", "" },
        { "delay",    "Delay",           "Delay",   Kind::Float, -10, 10, 0.6f, 0, "ms", "" },
        { "freq",     "Notch Frequency", "Freq",    Kind::Float, 40, 16000, 700, 800, "Hz", "" },
        { "pinch",    "Pinch",           "Pinch",   Kind::Float, 0.2f, 8, 0.7f, 1.2f, "", "" },
        { "notches",  "Notches",         "Notches", Kind::Float, 0, 16, 6, 0, "", "" },
        { "spread",   "Stereo Spread",   "Spread",  Kind::Float, 0, 180, 0, 0, "deg", "" },
        { "fbamount", "Feedback",        "Amount",  Kind::Float, 0, 100, 0, 0, "%", "" },
        { "fbdelay",  "Feedback Delay",  "Time",    Kind::Float, 0.05f, 40, 2, 4, "ms", "" },
        { "fbinvert", "Feedback Invert", "Invert",  Kind::Bool, 0, 1, 0, 0, "", "" },
        { "fbclip",   "Feedback Clip",   "Clip",    Kind::Bool, 0, 1, 1, 0, "", "" },
        { "fbdc",     "Feedback DC Filter","DC cut",Kind::Bool, 0, 1, 1, 0, "", "" },
        { "stretch",  "Stretch",         "Stretch", Kind::Float, 0, 4000, 0, 600, "Hz", "" },
        { "stack",    "Stack",           "Stack",   Kind::Float, 1, 4, 1, 0, "x", "" },
        { "wetgain",  "Wet Gain",        "Wet",     Kind::Float, -24, 12, 0, 0, "dB", "" },
        { "mix",      "Mix",             "Mix",     Kind::Float, 0, 100, 100, 0, "%", "" },
        { "bandon",   "Band Limit",      "Band",    Kind::Bool, 0, 1, 0, 0, "", "" },
        { "bandlo",   "Band Low",        "Low",     Kind::Float, 30, 5000, 120, 400, "Hz", "" },
        { "bandhi",   "Band High",       "High",    Kind::Float, 500, 18000, 12000, 5000, "Hz", "" },
        { "output",   "Output",          "Output",  Kind::Float, -24, 12, 0, 0, "dB", "" },
        { "trigsrc",  "Trigger Source",  "Source",  Kind::Choice, 0, 0, 0, 0, "", "Audio|MIDI" },
        { "trigthr",  "Trigger Threshold","Thresh", Kind::Float, -60, 0, -30, 0, "dB", "" },
        { "trighold", "Trigger Hold",    "Hold",    Kind::Float, 10, 1000, 80, 150, "ms", "" },

        { "filton",   "Filter On",       "On",      Kind::Bool, 0, 1, 0, 0, "", "" },
        { "filttype", "Filter Type",     "Type",    Kind::Choice, 0, 0, 1, 0, "", filterTypes },
        { "filtcut",  "Filter Cutoff",   "Cutoff",  Kind::Float, 20, 20000, 8000, 800, "Hz", "" },
        { "filtres",  "Filter Resonance","Reso",    Kind::Float, 0, 100, 15, 0, "%", "" },
        { "filtvar",  "Filter Var",      "Var",     Kind::Float, 0, 100, 0, 0, "%", "" },
        { "filtmix",  "Filter Mix",      "Mix",     Kind::Float, 0, 100, 100, 0, "%", "" },

        { "diston",   "Distort On",      "On",      Kind::Bool, 0, 1, 0, 0, "", "" },
        { "disttype", "Distort Type",    "Type",    Kind::Choice, 0, 0, 0, 0, "", distTypes },
        { "distdrive","Distort Drive",   "Drive",   Kind::Float, 0, 48, 12, 0, "dB", "" },
        { "distout",  "Distort Output",  "Output",  Kind::Float, -36, 12, -6, 0, "dB", "" },
        { "distmix",  "Distort Mix",     "Mix",     Kind::Float, 0, 100, 100, 0, "%", "" },

        { "otton",    "Multiband On",    "On",      Kind::Bool, 0, 1, 0, 0, "", "" },
        { "ottdrive", "Multiband Drive", "Drive",   Kind::Float, -12, 24, 0, 0, "dB", "" },
        { "ottup",    "Multiband Up",    "Up",      Kind::Float, 0, 100, 60, 0, "%", "" },
        { "ottdown",  "Multiband Down",  "Down",    Kind::Float, 0, 100, 80, 0, "%", "" },
        { "otttime",  "Multiband Time",  "Time",    Kind::Float, 10, 400, 100, 100, "%", "" },
        { "ottmix",   "Multiband Mix",   "Mix",     Kind::Float, 0, 100, 40, 0, "%", "" },
        { "ottlow",   "Multiband Low Threshold", "Low",  Kind::Float, -24, 24, 0, 0, "dB", "" },
        { "ottmid",   "Multiband Mid Threshold", "Mid",  Kind::Float, -24, 24, 0, 0, "dB", "" },
        { "otthigh",  "Multiband High Threshold","High", Kind::Float, -24, 24, 0, 0, "dB", "" },
        { "ottstack", "Multiband Stack", "Stack",   Kind::Choice, 0, 0, 0, 0, "", "x1|x2|x3" },

        { "eqon",     "EQ On",           "On",      Kind::Bool, 0, 1, 0, 0, "", "" },
        { "eq1type",  "EQ 1 Type",       "1",       Kind::Choice, 0, 0, 1, 0, "", eqTypes },
        { "eq1freq",  "EQ 1 Frequency",  "Freq 1",  Kind::Float, 20, 20000, 120, 800, "Hz", "" },
        { "eq1gain",  "EQ 1 Gain",       "Gain 1",  Kind::Float, -18, 18, 0, 0, "dB", "" },
        { "eq1q",     "EQ 1 Q",          "Q 1",     Kind::Float, 0.2f, 10, 0.7f, 1.2f, "", "" },
        { "eq2type",  "EQ 2 Type",       "2",       Kind::Choice, 0, 0, 2, 0, "", eqTypes },
        { "eq2freq",  "EQ 2 Frequency",  "Freq 2",  Kind::Float, 20, 20000, 6000, 800, "Hz", "" },
        { "eq2gain",  "EQ 2 Gain",       "Gain 2",  Kind::Float, -18, 18, 0, 0, "dB", "" },
        { "eq2q",     "EQ 2 Q",          "Q 2",     Kind::Float, 0.2f, 10, 0.7f, 1.2f, "", "" },

        BW_LFO(1), BW_LFO(2), BW_LFO(3), BW_LFO(4)
    } };
    return d;
}
#undef BW_LFO

inline bool canModulate (int p) { return defs()[(size_t) p].kind == Kind::Float && p < pLfo1Rate && p != pTrigThresh && p != pTrigHold; }

inline int indexOf (const juce::String& id)
{
    for (int i = 0; i < kNumParams; ++i) if (id == defs()[(size_t) i].id) return i;
    return -1;
}

inline juce::NormalisableRange<float> rangeOf (const Def& d)
{
    juce::NormalisableRange<float> r (d.lo, d.hi);
    if (d.centre != 0) r.setSkewForCentre (d.centre);
    return r;
}

inline juce::String formatValue (const Def& d, float v)
{
    const juce::String u (d.unit);
    if (juce::String (d.id) == "rate" && std::abs (v) < 0.005f) return "Freeze";
    if (u == "Hz" && d.hi > 100) return v >= 1000 ? juce::String (v / 1000, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (u == "deg") return juce::String (juce::roundToInt (v)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"));
    if (u == "%") return juce::String (juce::roundToInt (v)) + "%";
    if (u == "dB") return juce::String (v, 1) + " dB";
    return juce::String (v, 2) + (u.isEmpty() ? "" : " " + u);
}
}
