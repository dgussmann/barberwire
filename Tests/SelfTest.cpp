// Offline checks: no audio device or host needed. Usage: BarberwireTests [folder for interface snapshots]
#include "../Source/Processor.h"
#include "../Source/Editor.h"
#include <iostream>
using namespace bw;
static int failures = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n"; if (! ok) ++failures; }

struct Head : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120; bool on = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setIsPlaying (on); p.setPpqPosition (ppq); return p; }
};
struct Result { float peak = 0, rms = 0; bool finite = true; std::vector<float> left; };

static Result render (Processor& p, double seconds, bool noteEveryHalf = false, bool saw = true)
{
    constexpr double sr = 48000; constexpr int bs = 480; p.setPlayConfigDetails (2, 2, sr, bs); p.prepareToPlay (sr, bs);
    Head h; p.setPlayHead (&h); juce::AudioBuffer<float> b (2, bs); Result r; double e = 0; juce::int64 t = 0; juce::Random rnd (7);
    for (int k = 0; k < (int) (seconds * sr / bs); ++k)
    {
        juce::MidiBuffer m; if (noteEveryHalf && t % 24000 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 100);
        for (int i = 0; i < bs; ++i, ++t)
        {
            const float env = std::exp (-(float) (t % 24000) / 5000.0f), s = saw ? 2.0f * (float) std::fmod (55.0 * (double) t / sr, 1.0) - 1.0f : 0.0f;
            for (int c = 0; c < 2; ++c) b.setSample (c, i, saw ? 0.4f * env * s + 0.02f * (rnd.nextFloat() - 0.5f) * env : 0.0f);
        }
        h.ppq = (double) (t - bs) / sr * 2.0; p.processBlock (b, m);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) { const float v = b.getSample (c, i); r.finite &= std::isfinite (v); r.peak = std::max (r.peak, std::abs (v)); e += v * v; if (c == 0) r.left.push_back (v); }
    }
    r.rms = (float) std::sqrt (e / (double) (2 * t)); p.setPlayHead (nullptr); return r;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; Processor p;
    p.setCurrentProgram (0); p.apvts.getParameter ("mix")->setValueNotifyingHost (0); const float dry = render (p, 2).rms;
    for (int i = 0; i < p.getNumPrograms(); ++i)
    {
        p.setCurrentProgram (i); auto r = render (p, 4); const float db = 20 * std::log10 (r.rms / dry);
        check (r.finite && r.peak < 2.5f && db > (i >= kFirstDubstep ? -20 : -14) && db < 9, "preset " + p.getProgramName (i) + ": level " + juce::String (db, 1) + " dB vs dry, peak " + juce::String (r.peak, 2));
    }
    // state survives a save and reload, bit for bit
    p.setCurrentProgram (7); p.setFxOrder ({ 2, 0, 3, 1 }); juce::MemoryBlock mb; p.getStateInformation (mb); Processor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
    auto a = render (p, 1), b = render (q, 1); check (a.left == b.left && q.getFxOrder() == p.getFxOrder(), "saved state reloads to identical audio");
    // loading a preset file mid-playback, and recovery from a broken input
    { auto f = juce::File::createTempFile (".barberwire"); p.setCurrentProgram (7); p.saveState().createXml()->writeTo (f); Processor z; z.setCurrentProgram (0); render (z, 0.5);
      const bool okLoad = z.loadPresetFile (f); juce::AudioBuffer<float> hot (2, 480); juce::MidiBuffer m; double e = 0; double ph = 0;
      for (int k = 0; k < 60; ++k) { for (int i = 0; i < 480; ++i) { ph = std::fmod (ph + 55.0 / 48000, 1.0); float v = (float) (0.4 * ph - 0.2); if (k < 10) v = i % 5 ? v * 1.0e30f : std::nanf (""); hot.setSample (0, i, v); hot.setSample (1, i, v); } z.processBlock (hot, m); if (k >= 20) for (int i = 0; i < 480; ++i) e += hot.getSample (0, i) * hot.getSample (0, i); }
      e = 10 * std::log10 (e / 19200 + 1e-12); check (okLoad && z.presetName == f.getFileNameWithoutExtension() && std::isfinite (e) && e > -30, "preset file loads while running and recovers from a broken input (" + juce::String (e, 1) + " dB)"); f.deleteFile(); }
    // every built-in preset is offered in the menu
    { std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); juce::ComboBox* menu = nullptr; std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* b = dynamic_cast<juce::ComboBox*> (k); b != nullptr && b->getTitle() == "Preset") menu = b; find (*k); } }; find (*e);
      bool all = menu != nullptr; for (int i = 0; all && i < p.getNumPrograms(); ++i) all = menu->indexOfItemId (i + 1) >= 0;
      if (all) { menu->setSelectedId (kFirstDubstep + 1, juce::sendNotificationSync); all = p.presetName == "Quarter Wobble" && p.getMod (0, pFiltCut) > 0.4f; }
      check (all, "menu lists all " + juce::String (p.getNumPrograms()) + " built-in presets and loads them"); }
    // triggers
    p.setCurrentProgram (9); p.trigCount = 0; render (p, 4); check (p.trigCount == 8, "audio trigger fires once per hit (" + juce::String (p.trigCount.load()) + " of 8)");
    p.apvts.getParameter ("trigsrc")->setValueNotifyingHost (1); p.trigCount = 0; render (p, 4, true, false); check (p.trigCount == 8, "MIDI trigger fires once per note (" + juce::String (p.trigCount.load()) + " of 8)");
    // LFO follows the timeline: 1 bar rate, stop three quarters of the way through a bar
    p.setCurrentProgram (0); render (p, 1.5); check (std::abs (p.lfoShared[0].phase.load() - 0.75f) < 0.01f, "synced LFO follows the host timeline");
    // each modulatable knob responds to an LFO
    { int dead = 0; for (int k = 0; k < kNumParams; ++k) if (canModulate (k)) { p.setCurrentProgram (0); p.setMod (0, k, defs()[(size_t) k].def > 0.6f * defs()[(size_t) k].hi ? -0.5f : 0.5f); render (p, 0.5); if (std::abs (p.live[(size_t) k] - *p.apvts.getRawParameterValue (defs()[(size_t) k].id)) < 1.0e-4f) { ++dead; std::cout << "  no movement: " << defs()[(size_t) k].id << "\n"; } } check (dead == 0, "every modulation target moves"); }
    // randomiser
    { float worst = 0, quiet = 1e9f; bool fin = true; int hot = 0, silent = 0; for (int i = 0; i < 300; ++i) { p.randomise(); auto r = render (p, 1); fin &= r.finite; worst = std::max (worst, r.peak); quiet = std::min (quiet, r.rms); hot += r.peak > 2.0f; silent += r.rms < dry * 0.05f; }
      check (fin && worst < 4 && hot < 6 && silent < 6, "300 random patches: loudest peak " + juce::String (worst, 2) + ", over 2.0: " + juce::String (hot) + ", near silent: " + juce::String (silent)); }

    if (argc > 1)
        for (int i : { 3, 7, 14 })
        {
            p.setCurrentProgram (i); std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); render (p, 1.1); juce::MessageManager::getInstance()->runDispatchLoopUntil (700);
            auto im = e->createComponentSnapshot (e->getLocalBounds()); juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])).getChildFile ("ui" + juce::String (i) + ".png")); f.deleteFile();
            juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (im, o);
        }
    std::cout << (failures ? "FAILED\n" : "All checks passed\n"); return failures ? 1 : 0;
}
