#pragma once
#include "Params.h"
#include "DSP.h"
#include <atomic>

namespace bw
{
struct CurvePoint { float x, y, tension; };          // tension shapes the segment that starts here, -1..1

struct Curve
{
    std::vector<CurvePoint> pts { { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } };
    float eval (float x) const;
    juce::String toString() const;
    static Curve fromString (const juce::String&);
    static Curve preset (int);                       // see shapeNames
};
inline const char* shapeNames = "Triangle|Sine|Ramp up|Ramp down|Square|Pluck|Swell|Steps|Double hit";

constexpr int kTable = 512;
struct LfoShared { std::array<std::atomic<float>, kTable + 1> table; std::atomic<float> phase { 0 }, value { 0 }; };

enum FxId { fxFilter, fxDistort, fxOtt, fxEq };

class Processor : public juce::AudioProcessor
{
public:
    Processor();
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Barberwire"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::ValueTree saveState();
    void loadState (const juce::ValueTree&);
    void initialise();
    void randomise();

    // modulation matrix: amount is a fraction of the target's full travel, -1..1 (0 = not connected)
    float getMod (int lfo, int param) const { return mod[(size_t) lfo][(size_t) param].load (std::memory_order_relaxed); }
    void setMod (int lfo, int param, float amount);
    void setCurve (int lfo, const Curve&);
    std::array<int, 4> getFxOrder() const;
    void setFxOrder (const std::array<int, 4>&);

    juce::AudioProcessorValueTreeState apvts;
    std::array<Curve, kNumLfos> curves;              // message thread only
    std::array<LfoShared, kNumLfos> lfoShared;
    std::array<std::atomic<float>, kNumParams> live; // modulated values, for the display
    std::atomic<float> liveRotation { 0 }, outPeak { 0 }, inPeak { 0 };
    std::atomic<int> trigCount { 0 }, version { 0 }; // version bumps when non-parameter state changes
    int currentPreset = 0;
    juce::String presetName { "Init" };              // message thread only; what the preset menu shows
    static juce::File presetFolder();
    bool loadPresetFile (const juce::File&);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void updateValues();
    void setParam (int p, float plainValue);
    void process (float* const*, int n, bool trig);
    void clearDsp();

    std::array<std::atomic<float>*, kNumParams> raw {};
    std::array<juce::NormalisableRange<float>, kNumParams> ranges;
    std::array<std::array<std::atomic<float>, kNumParams>, kNumLfos> mod;
    std::array<float, kNumParams> norm {}, val {};
    std::atomic<int> fxOrder { 0x3210 };
    bool primed = false;

    // audio-thread state
    double sr = 44100, ppq = 0, bpm = 120; bool playing = false;
    float smoothC = 0.1f;
    double rot = 0; double rotTrigPpq = 0;
    struct Lfo { double phase = 0, trigPpq = 0; float smoothed = 0; bool done = false; };
    std::array<Lfo, kNumLfos> lfo;
    float envFast = 0, envSlow = 0; int holdLeft = 0;

    NotchStage stage[kMaxStack]; int activeStages = 1;
    Aligner dryAlign, sideAlign;
    Hilbert up[2], down[2]; double stretchPhase = 0;
    Ramp rPhase[2], rDelay, rFbDelay, rFbAmt, rNotch, rStack, rWet, rMix, rOut, rStretch;
    juce::dsp::LinkwitzRileyFilter<float> bandLo, bandHi, bandAp; float bandBlend = 0;
    FilterFx filt; DistortFx dist; MultibandFx ott; EqFx eq;
    float fxBlend[4] {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

struct PresetInfo { const char* name; const char* spec; };
const std::vector<PresetInfo>& factoryPresets();
constexpr int kFirstDubstep = 14;
}
