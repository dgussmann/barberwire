#include "Processor.h"
#include "Editor.h"

namespace bw
{
// ------------------------------------------------------------------ curves
float Curve::eval (float x) const
{
    for (size_t i = 0; i + 1 < pts.size(); ++i)
        if (x < pts[i + 1].x || i + 2 == pts.size())
        {
            const auto& a = pts[i]; const auto& b = pts[i + 1];
            const float w = b.x - a.x;
            if (w < 1.0e-5f) return b.y;
            const float t = juce::jlimit (0.0f, 1.0f, (x - a.x) / w);
            return a.y + (b.y - a.y) * std::pow (t, std::pow (2.0f, a.tension * 4.0f));
        }
    return pts.empty() ? 0.0f : pts.back().y;
}

juce::String Curve::toString() const
{
    juce::StringArray s;
    for (auto& p : pts) s.add (juce::String (p.x, 4) + "," + juce::String (p.y, 4) + "," + juce::String (p.tension, 3));
    return s.joinIntoString (";");
}

Curve Curve::fromString (const juce::String& s)
{
    Curve c; c.pts.clear();
    for (auto& t : juce::StringArray::fromTokens (s, ";", ""))
    {
        auto v = juce::StringArray::fromTokens (t, ",", "");
        if (v.size() == 3 && c.pts.size() < 64)
            c.pts.push_back ({ juce::jlimit (0.0f, 1.0f, v[0].getFloatValue()), juce::jlimit (0.0f, 1.0f, v[1].getFloatValue()), juce::jlimit (-1.0f, 1.0f, v[2].getFloatValue()) });
    }
    std::stable_sort (c.pts.begin(), c.pts.end(), [] (auto& a, auto& b) { return a.x < b.x; });
    if (c.pts.size() < 2) return {};
    c.pts.front().x = 0; c.pts.back().x = 1;
    return c;
}

Curve Curve::preset (int i)
{
    static const char* s[] = {
        "0,0,0;0.5,1,0;1,0,0",
        "0,0.5,-0.2;0.25,1,0.25;0.5,0.5,-0.2;0.75,0,0.25;1,0.5,0",
        "0,0,0;1,1,0", "0,1,0;1,0,0",
        "0,1,0;0.5,1,0;0.5,0,0;1,0,0",
        "0,0,-0.4;0.03,1,-0.45;1,0,0",
        "0,0,0.4;0.95,1,0;1,0,0",
        "0,0.2,0;0.25,0.2,0;0.25,0.8,0;0.5,0.8,0;0.5,0.45,0;0.75,0.45,0;0.75,1,0;1,1,0",
        "0,1,-0.4;0.35,0,0;0.38,0.8,-0.4;1,0,0" };
    return fromString (s[juce::jlimit (0, 8, i)]);
}

// ------------------------------------------------------------------ set-up
juce::AudioProcessorValueTreeState::ParameterLayout Processor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& d : defs())
    {
        const juce::ParameterID id (d.id, 1);
        if (d.kind == Kind::Float)
        {
            const Def* p = &d;
            l.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, rangeOf (d), d.def,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction ([p] (float v, int) { return formatValue (*p, v); })
                    .withValueFromStringFunction ([p] (const juce::String& t)
                    {
                        if (t.containsIgnoreCase ("freeze")) return 0.0f;
                        return t.getFloatValue() * (t.containsIgnoreCase ("k") ? 1000.0f : 1.0f);
                    })));
        }
        else if (d.kind == Kind::Choice)
            l.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, juce::StringArray::fromTokens (d.choices, "|", ""), (int) d.def));
        else
            l.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f));
    }
    return l;
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      apvts (*this, nullptr, "PARAMS", layout())
{
    for (size_t i = 0; i < kNumParams; ++i)
    {
        raw[i] = apvts.getRawParameterValue (defs()[i].id);
        ranges[i] = rangeOf (defs()[i]);
        live[i] = raw[i]->load();
        for (auto& m : mod) m[i] = 0.0f;
    }
    for (int i = 0; i < kNumLfos; ++i) setCurve (i, {});
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == l.getMainInputChannelSet() && (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono());
}

void Processor::prepareToPlay (double rate, int)
{
    sr = rate;
    for (auto& s : stage) s.prepare (sr);
    juce::dsp::ProcessSpec spec { sr, 512, 2 };
    bandLo.prepare (spec); bandHi.prepare (spec); bandAp.prepare (spec);
    bandAp.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    filt.prepare (sr); dist.prepare (sr); ott.prepare (sr); eq.prepare (sr);
    smoothC = 1.0f - std::exp (-(float) kChunk / (0.008f * (float) sr));
    reset();
}

void Processor::clearDsp()
{
    for (auto& s : stage) s.reset();
    dryAlign.reset(); sideAlign.reset();
    for (int c = 0; c < 2; ++c) { up[c].reset(); down[c].reset(); }
    bandLo.reset(); bandHi.reset(); bandAp.reset();
    filt.reset(); dist.reset(); ott.reset(); eq.reset();
}

void Processor::reset()
{
    clearDsp();
    primed = false; envFast = envSlow = 0; holdLeft = 0; rot = 0; stretchPhase = 0;
    for (auto& l : lfo) l = {};
}

void Processor::setMod (int l, int p, float a)
{
    if (! canModulate (p)) return;
    mod[(size_t) l][(size_t) p].store (std::abs (a) < 0.004f ? 0.0f : juce::jlimit (-1.0f, 1.0f, a), std::memory_order_relaxed);
}

void Processor::setCurve (int l, const Curve& c)
{
    curves[(size_t) l] = c;
    for (int i = 0; i <= kTable; ++i)
        lfoShared[(size_t) l].table[(size_t) i].store (c.eval ((float) i / kTable), std::memory_order_relaxed);
}

std::array<int, 4> Processor::getFxOrder() const { const int o = fxOrder.load(); return { o & 15, (o >> 4) & 15, (o >> 8) & 15, (o >> 12) & 15 }; }
void Processor::setFxOrder (const std::array<int, 4>& a)
{
    int seen = 0; for (int v : a) if (v >= 0 && v < 4) seen |= 1 << v;
    if (seen == 15) fxOrder = a[0] | (a[1] << 4) | (a[2] << 8) | (a[3] << 12);
}

// ------------------------------------------------------------------ audio
void Processor::updateValues()
{
    for (size_t i = 0; i < kNumParams; ++i)
    {
        const float r = raw[i]->load (std::memory_order_relaxed);
        if (defs()[i].kind != Kind::Float) { val[i] = r; continue; }
        const float target = ranges[i].convertTo0to1 (r);
        norm[i] = primed ? norm[i] + smoothC * (target - norm[i]) : target;
        if (std::abs (norm[i] - target) < 1.0e-5f) norm[i] = target;
        float n = norm[i]; bool moving = n != target;
        for (size_t l = 0; l < kNumLfos; ++l)
        {
            const float a = mod[l][i].load (std::memory_order_relaxed);
            if (a != 0) { n += a * lfo[l].smoothed; moving = true; }
        }
        val[i] = moving ? ranges[i].convertFrom0to1 (juce::jlimit (0.0f, 1.0f, n)) : r;
    }
}

void Processor::process (float* const* x, int n, bool trig)
{
    const double beats = n * bpm / (60.0 * sr);

    // --- LFOs
    for (size_t l = 0; l < kNumLfos; ++l)
    {
        auto& s = lfo[l]; const size_t base = (size_t) (pLfo1Rate + kLfoStride * (int) l);
        const int mode = (int) raw[base + 1]->load(), trigMode = (int) raw[base + 2]->load();
        if (trig && trigMode > 0) { s.phase = 0; s.trigPpq = ppq; s.done = false; }
        const bool oneShot = trigMode == 2;
        if (mode > 0 && playing && trigMode == 0) { const double t = ppq / rateBeats[mode]; s.phase = t - std::floor (t); }   // locked to the timeline
        float p = (float) s.phase + (oneShot ? 0.0f : raw[base + 3]->load() * 0.01f);
        if (oneShot && s.done) p = 1.0f; else p -= std::floor (p);
        const float ti = p * kTable; const int i0 = juce::jmin (kTable - 1, (int) ti);
        const auto& tab = lfoShared[l].table;
        const float a = tab[(size_t) i0].load (std::memory_order_relaxed), b = tab[(size_t) i0 + 1].load (std::memory_order_relaxed);
        const float v = a + (b - a) * (ti - (float) i0);
        const float sm = raw[base + 4]->load() * 0.01f;                       // 0 = follow exactly, 100% = about 250 ms
        const float c = sm <= 0 ? 1.0f : 1.0f - std::exp (-(float) n / (0.25f * sm * sm * (float) sr + 1.0f));
        s.smoothed = primed ? s.smoothed + c * (v - s.smoothed) : v;
        lfoShared[l].phase.store (p, std::memory_order_relaxed); lfoShared[l].value.store (s.smoothed, std::memory_order_relaxed);
        s.phase += mode > 0 ? beats / rateBeats[mode] : (double) raw[base]->load() * n / sr;
        if (s.phase >= 1.0) { if (oneShot) { s.done = true; s.phase = 1.0; } else s.phase -= std::floor (s.phase); }
    }
    updateValues();

    // Never let a broken or absurdly hot input into the filters: they would take seconds to settle afterwards.
    float inPk = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            float& v = x[c][i]; if (! std::isfinite (v)) v = 0; v = juce::jlimit (-32.0f, 32.0f, v);
            inPk = juce::jmax (inPk, std::abs (v));
        }
    inPeak.store (juce::jmax (inPk, inPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);

    // --- notch rotation (this is the barberpole: one turn moves every notch along by one)
    const int rm = (int) val[pRateMode];
    if (trig && val[pRateTrig] > 0.5f) { rot = 0; rotTrigPpq = ppq; }
    double rotStep;
    if (rm > 0)
    {
        const double dir = val[pRate] < -0.005f ? -1.0 : (val[pRate] > 0.005f ? 1.0 : 0.0);
        rotStep = dir * beats / rateBeats[rm];
        if (playing && val[pRateTrig] < 0.5f && dir != 0)
        {
            // steer onto the timeline without jumping by more than the nearest way round
            const double want = dir * (ppq + beats) / rateBeats[rm]; double diff = want - (rot + rotStep); diff -= std::round (diff);
            rotStep += primed ? diff * 0.05 : diff;
        }
    }
    else rotStep = std::abs (val[pRate]) < 0.005f ? 0.0 : (double) val[pRate] * n / sr;
    rot += rotStep;

    const float msToSamp = (float) (sr * 0.001);
    CoreTargets t;
    t.delay = val[pDelay] * msToSamp; t.freq = val[pFreq]; t.pinch = val[pPinch]; t.notches = val[pNotches];
    t.invert = val[pFbInvert] > 0.5f; t.clip = val[pFbClip] > 0.5f; t.dc = val[pFbDC] > 0.5f;
    t.fbAmt = val[pFbAmount] * (t.clip ? 0.0099f : 0.0095f); t.fbDelay = val[pFbDelay] * msToSamp;
    const float base = (float) (rot - std::floor (rot)) * kTwoPi + val[pPhase] * kPi / 180.0f, sp = val[pSpread] * kPi / 360.0f;
    t.phase[0] = base - sp; t.phase[1] = base + sp;

    const float stackT = val[pStack], wetT = dbToGain (val[pWetGain]), mixT = val[pMix] * 0.01f, outT = dbToGain (val[pOutput]), strT = val[pStretch];
    if (! primed)
    {
        for (int c = 0; c < 2; ++c) rPhase[c].v = t.phase[c];
        rDelay.v = t.delay; rFbDelay.v = t.fbDelay; rFbAmt.v = t.fbAmt; rNotch.v = t.notches;
        rStack.v = stackT; rWet.v = wetT; rMix.v = mixT; rOut.v = outT; rStretch.v = strT;
        bandBlend = val[pBandOn];
    }

    // --- per-sample control arrays
    float cs[2][kChunk], sn[2][kChunk], dly[kChunk], fbd[kChunk], fba[kChunk], nt[kChunk], stk[kChunk], uc[kChunk], us[kChunk];
    for (int c = 0; c < 2; ++c)
    {
        float d = t.phase[c] - rPhase[c].v; d -= kTwoPi * std::round (d / kTwoPi);      // shortest way round
        rPhase[c].inc = d / (float) n;
        for (int i = 0; i < n; ++i) { const float p = rPhase[c].next(); cs[c][i] = std::cos (p); sn[c][i] = std::sin (p); }
    }
    rDelay.to (t.delay, n); rFbDelay.to (t.fbDelay, n); rFbAmt.to (t.fbAmt, n); rNotch.to (t.notches, n); rStack.to (stackT, n); rStretch.to (strT, n);
    for (int i = 0; i < n; ++i)
    {
        dly[i] = rDelay.next(); fbd[i] = rFbDelay.next(); fba[i] = rFbAmt.next();
        nt[i] = juce::jlimit (0.0f, (float) kMaxNotches, rNotch.next()); stk[i] = juce::jlimit (1.0f, (float) kMaxStack, rStack.next());
        stretchPhase += rStretch.next() / sr; stretchPhase -= std::floor (stretchPhase);
        const float p = (float) stretchPhase * kTwoPi; uc[i] = std::cos (p); us[i] = std::sin (p);
    }

    // --- optional band limiting; everything outside passes round the effect
    float mid[2][kChunk], side[2][kChunk], midDry[2][kChunk];
    const float bandT = val[pBandOn];
    if (bandT > 0 || bandBlend > 0)
    {
        bandLo.setCutoffFrequency (val[pBandLo]);
        const float hiF = juce::jmin ((float) sr * 0.45f, juce::jmax (val[pBandHi], val[pBandLo] * 1.2f));
        bandHi.setCutoffFrequency (hiF); bandAp.setCutoffFrequency (hiF);
        const float inc = (bandT - bandBlend) / (float) n;
        for (int c = 0; c < 2; ++c)
        {
            float bl = bandBlend;
            for (int i = 0; i < n; ++i)
            {
                float lo, rest, m, h; bandLo.processSample (c, x[c][i], lo, rest); bandHi.processSample (c, rest, m, h);
                lo = bandAp.processSample (c, lo); bl += inc;
                mid[c][i] = x[c][i] + bl * (m - x[c][i]); side[c][i] = bl * (lo + h);
            }
        }
        bandBlend = bandT;
    }
    else for (int c = 0; c < 2; ++c) { std::copy (x[c], x[c] + n, mid[c]); std::fill (side[c], side[c] + n, 0.0f); }

    // --- core
    const float maxStack = juce::jmax (stk[0], stk[n - 1]);
    const int need = juce::jlimit (1, kMaxStack, (int) std::ceil (maxStack - 1.0e-4f));
    for (int s = activeStages; s < need; ++s) stage[s].reset();
    activeStages = need;

    for (int c = 0; c < 2; ++c)
    {
        for (int i = 0; i < n; ++i)
        {
            midDry[c][i] = dryAlign.run (c, mid[c][i], stk[i]); side[c][i] = sideAlign.run (c, side[c][i], stk[i]);
            float I, Q; up[c].run (mid[c][i], I, Q); mid[c][i] = I * uc[i] - Q * us[i];
        }
        for (int s = 0; s < need; ++s)
        {
            float before[kChunk]; std::copy (mid[c], mid[c] + n, before);
            stage[s].process (c, mid[c], n, t, cs[c], sn[c], dly, fbd, fba, nt);
            if (s > 0) for (int i = 0; i < n; ++i) mid[c][i] = before[i] + juce::jlimit (0.0f, 1.0f, stk[i] - (float) s) * (mid[c][i] - before[i]);
        }
        for (int i = 0; i < n; ++i) { float I, Q; down[c].run (mid[c][i], I, Q); mid[c][i] = I * uc[i] + Q * us[i]; }
    }
    rWet.to (wetT, n); rMix.to (mixT, n); rOut.to (outT, n);
    for (int i = 0; i < n; ++i)
    {
        const float w = rWet.next(), m = rMix.next();
        for (int c = 0; c < 2; ++c) x[c][i] = side[c][i] + midDry[c][i] + m * (w * mid[c][i] - midDry[c][i]);
    }

    // the rack can mask trouble (a clipper turns "huge" into "loud but finite"), so check the core here
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (x[c][i]) || std::abs (x[c][i]) > 1000.0f) { clearDsp(); for (int k = 0; k < 2; ++k) std::fill (x[k], x[k] + n, 0.0f); c = 2; break; }

    // --- rack
    const int onIds[4] = { pFiltOn, pDistOn, pOttOn, pEqOn };
    for (int id : getFxOrder())
    {
        const float onT = val[(size_t) onIds[id]]; float& bl = fxBlend[id];
        if (! primed) bl = onT;
        if (onT <= 0 && bl <= 0) continue;
        float dry[2][kChunk]; const bool fading = bl != onT;
        if (fading) for (int c = 0; c < 2; ++c) std::copy (x[c], x[c] + n, dry[c]);
        switch (id)
        {
            case fxFilter:  filt.process (x, n, (int) val[pFiltType], val[pFiltCut], val[pFiltRes] * 0.01f, val[pFiltVar] * 0.01f, val[pFiltMix] * 0.01f); break;
            case fxDistort: dist.process (x, n, (int) val[pDistType], val[pDistDrive], val[pDistOut], val[pDistMix] * 0.01f); break;
            case fxOtt:     { const float thr[3] = { val[pOttLow], val[pOttMid], val[pOttHigh] };
                              ott.process (x, n, 1 + (int) val[pOttStack], val[pOttDrive], val[pOttUp] * 0.01f, val[pOttDown] * 0.01f, val[pOttTime] * 0.01f, val[pOttMix] * 0.01f, thr); break; }
            default:        eq.process (x, n, 0, (int) val[pEq1Type], val[pEq1Freq], val[pEq1Gain], val[pEq1Q]);
                            eq.process (x, n, 1, (int) val[pEq2Type], val[pEq2Freq], val[pEq2Gain], val[pEq2Q]);
        }
        if (fading)
        {
            const float step = (float) n / (0.01f * (float) sr), nextBl = onT > bl ? juce::jmin (1.0f, bl + step) : juce::jmax (0.0f, bl - step);
            const float inc = (nextBl - bl) / (float) n;
            for (int c = 0; c < 2; ++c) { float b = bl; for (int i = 0; i < n; ++i) { b += inc; x[c][i] = dry[c][i] + b * (x[c][i] - dry[c][i]); } }
            bl = nextBl;
            if (bl <= 0) { if (id == fxFilter) filt.reset(); else if (id == fxDistort) dist.reset(); else if (id == fxOtt) ott.reset(); else eq.reset(); }
        }
    }

    float peak = 0; bool bad = false;
    for (int i = 0; i < n; ++i)
    {
        const float o = rOut.next();
        for (int c = 0; c < 2; ++c) { float& y = x[c][i]; y *= o; if (! std::isfinite (y) || std::abs (y) > 1000.0f) { bad = true; y = 0; } peak = juce::jmax (peak, std::abs (y)); }
    }
    if (bad) clearDsp();
    outPeak.store (juce::jmax (peak, outPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);
    ppq += beats; primed = true;
}

void Processor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int total = buf.getNumSamples(); const bool mono = buf.getNumChannels() < 2;
    if (total == 0 || buf.getNumChannels() == 0) return;

    playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (10.0, 999.0, *b);
            playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition(); q && playing) ppq = *q;
        }

    const bool useMidi = raw[pTrigSource]->load() > 0.5f;
    const float thr = dbToGain (raw[pTrigThresh]->load());
    const int hold = (int) (raw[pTrigHold]->load() * 0.001 * sr);
    const float cf = 1.0f - std::exp (-1.0f / (0.0008f * (float) sr)), cs = 1.0f - std::exp (-1.0f / (0.025f * (float) sr));
    const float cr = 1.0f - std::exp (-1.0f / (0.012f * (float) sr));

    auto it = midi.cbegin(); float* L = buf.getWritePointer (0); float* R = mono ? nullptr : buf.getWritePointer (1);
    float spare[kChunk];
    for (int pos = 0; pos < total;)
    {
        int n = juce::jmin (kChunk, total - pos); bool trig = false;
        if (useMidi)
        {
            // split so that a note lands exactly on a control block boundary
            for (; it != midi.cend() && (*it).samplePosition <= pos; ++it) trig |= (*it).getMessage().isNoteOn();
            if (it != midi.cend()) n = juce::jmin (n, juce::jmax (1, (*it).samplePosition - pos));
        }
        else
            for (int i = pos; i < pos + n; ++i)
            {
                const float a = juce::jmax (std::abs (L[i]), R ? std::abs (R[i]) : 0.0f);
                envFast += (a > envFast ? cf : cr) * (a - envFast); envSlow += cs * (envFast - envSlow);
                if (holdLeft > 0) --holdLeft;
                else if (envFast > thr && envFast > 1.8f * envSlow) { trig = true; holdLeft = hold; }
            }
        if (trig) trigCount.fetch_add (1);
        if (mono) std::copy (L + pos, L + pos + n, spare);
        float* ch[2] = { L + pos, mono ? spare : R + pos };
        process (ch, n, trig);
        pos += n;
    }
    for (size_t i = 0; i < kNumParams; ++i) live[i].store (val[i], std::memory_order_relaxed);
    liveRotation.store (rPhase[0].v, std::memory_order_relaxed);
    midi.clear();
}

// ------------------------------------------------------------------ state
void Processor::setParam (int p, float v)
{
    if (auto* q = apvts.getParameter (defs()[(size_t) p].id)) q->setValueNotifyingHost (q->convertTo0to1 (v));
}

juce::ValueTree Processor::saveState()
{
    juce::ValueTree root ("BARBERWIRE");
    root.setProperty ("version", 1, nullptr); root.setProperty ("preset", currentPreset, nullptr); root.setProperty ("name", presetName, nullptr); root.setProperty ("fxorder", fxOrder.load(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    for (int l = 0; l < kNumLfos; ++l)
    {
        juce::ValueTree t ("LFO"); t.setProperty ("curve", curves[(size_t) l].toString(), nullptr);
        for (int p = 0; p < kNumParams; ++p)
            if (const float a = getMod (l, p); a != 0) { juce::ValueTree m ("MOD"); m.setProperty ("to", defs()[(size_t) p].id, nullptr); m.setProperty ("amount", a, nullptr); t.appendChild (m, nullptr); }
        root.appendChild (t, nullptr);
    }
    return root;
}

void Processor::loadState (const juce::ValueTree& root)
{
    if (! root.hasType ("BARBERWIRE")) return;
    if (auto p = root.getChildWithName ("PARAMS"); p.isValid()) apvts.replaceState (p.createCopy());
    const int o = root.getProperty ("fxorder", 0x3210); setFxOrder ({ o & 15, (o >> 4) & 15, (o >> 8) & 15, (o >> 12) & 15 });
    currentPreset = juce::jlimit (0, getNumPrograms() - 1, (int) root.getProperty ("preset", 0));
    presetName = root.getProperty ("name", getProgramName (currentPreset)).toString();
    int l = 0;
    for (auto t : root)
        if (t.hasType ("LFO") && l < kNumLfos)
        {
            for (int p = 0; p < kNumParams; ++p) mod[(size_t) l][(size_t) p] = 0.0f;
            setCurve (l, Curve::fromString (t["curve"].toString()));
            for (auto m : t) if (const int p = indexOf (m["to"].toString()); p >= 0) setMod (l, p, (float) m["amount"]);
            ++l;
        }
    ++version;
}

void Processor::getStateInformation (juce::MemoryBlock& mb) { if (auto x = saveState().createXml()) copyXmlToBinary (*x, mb); }
void Processor::setStateInformation (const void* d, int n) { if (auto x = getXmlFromBinary (d, n)) loadState (juce::ValueTree::fromXml (*x)); }

void Processor::initialise()
{
    for (int p = 0; p < kNumParams; ++p)
    {
        if (p == pTrigSource || p == pTrigThresh || p == pTrigHold) continue;     // these belong to the session, not the sound
        setParam (p, defs()[(size_t) p].def);
        for (int l = 0; l < kNumLfos; ++l) mod[(size_t) l][(size_t) p] = 0.0f;
    }
    for (int l = 0; l < kNumLfos; ++l) setCurve (l, {});
    setFxOrder ({ 0, 1, 2, 3 }); ++version;
}

// "curveN=x,y,tension;..." draws a curve, "id=value" sets a parameter, "id~N:amount" routes LFO N, "shapeN=index" picks a curve, "order=0123" orders the rack
const std::vector<PresetInfo>& factoryPresets()
{
    static const std::vector<PresetInfo> p {
        { "Init", "" },
        { "Slow Barber", "rate=0.15 notches=8 freq=900 pinch=0.6 delay=0.4 spread=60" },
        { "Falling Glass", "wetgain=3 rate=-0.5 notches=12 freq=1800 pinch=1.4 delay=1.2 fbamount=45 fbdelay=1.1 spread=90 stack=2" },
        { "Growl Mouth", "wetgain=4 output=6 rate=0 notches=6 freq=420 pinch=1.8 delay=0.5 stack=2 freq~1:0.35 phase~1:0.6 lfo1mode=7 lfo1trig=1 shape1=1 filton=1 filttype=6 filtcut=900 filtvar=30 filtvar~1:0.4 filtmix=60 otton=1 ottmix=35" },
        { "Laser Comb", "rate=0 delay=3 notches=2 freq=3000 fbamount=70 fbdelay=0.6 fbdelay~1:0.5 lfo1mode=9 lfo1trig=2 shape1=5 stack=1.5" },
        { "Stretched Metal", "rate=0.3 stretch=1400 stack=3 notches=4 freq=1500 delay=1.6 pinch=0.8 wetgain=4 spread=40" },
        { "Vocal Tin", "wetgain=4 rate=0.08 notches=5 freq=1100 pinch=3.5 fbamount=60 fbdelay=0.35 fbinvert=1 freq~1:0.25 lfo1mode=4 shape1=0 eqon=1 eq2gain=3" },
        { "Bass Tearer", "bandon=1 bandlo=140 bandhi=14000 rate=1.5 notches=10 freq=700 pinch=1.1 delay=0.9 stack=3 wetgain=5 diston=1 disttype=0 distdrive=14 distout=-9 otton=1 ottmix=45 freq~1:0.3 lfo1mode=5 lfo1trig=1 shape1=6" },
        { "Tempo Spiral", "ratemode=4 rate=1 notches=9 freq=800 delay=0.8 fbamount=55 fbdelay=4 spread=120 stack=2 wetgain=2" },
        { "Transient Zap", "rate=0 notches=16 freq=300 pinch=1.2 delay=0 freq~1:0.6 lfo1mode=0 lfo1rate=4 lfo1trig=2 shape1=5 lfo1smooth=0" },
        { "Resonant Drone", "output=3 rate=0.05 fbamount=92 fbdelay=9.1 notches=3 freq=500 delay=0 spread=30 fbdelay~2:0.02 lfo2mode=2 mix=70 filton=1 filttype=0 filtcut=6000" },
        { "Digital Rain", "rate=0 phase~1:1 lfo1mode=11 shape1=7 lfo1smooth=0 delay=2.4 notches=7 freq=2400 stack=2 diston=1 disttype=5 distdrive=10 distout=0 distmix=30 spread=90 wetgain=2" },
        { "Wide Shimmer", "rate=0.4 spread=180 notches=4 freq=5000 pinch=0.5 delay=0.25 mix=60 bandon=1 bandlo=400 bandhi=18000" },
        { "Folded Siren", "output=3 rate=2.5 stretch=300 notches=8 freq=600 fbamount=65 fbdelay=2.7 diston=1 disttype=3 distdrive=12 distout=-8 order=1023 filton=1 filttype=1 filtcut=5000 filtcut~1:-0.35 lfo1mode=5 stack=2" },
        // dubstep set, from kFirstDubstep on
        { "Quarter Wobble", "rate=0.1 notches=3 freq=900 delay=0.3 mix=45 filton=1 filttype=1 filtcut=120 filtres=38 filtvar=20 filtcut~1:0.52 lfo1mode=7 diston=1 disttype=0 distdrive=10 distout=-6 distmix=70 order=1023 lfo1smooth=5 output=-2.63 curve1=0,0,0.4;0.45,1,-0.35;1,0,0" },
        { "Triplet Wub", "rate=0 notches=4 freq=500 pinch=1 delay=0.4 mix=60 freq~1:0.25 filton=1 filttype=1 filtcut=120 filtres=45 filtvar=30 filtcut~1:0.5 lfo1mode=8 lfo1smooth=5 diston=1 disttype=2 distdrive=12 distout=-7 distmix=60 order=1023 output=-3.29 curve1=0,0,0.4;0.45,1,-0.35;1,0,0" },
        { "Half-Time Lurch", "rate=0.08 notches=5 freq=600 pinch=0.9 delay=0.7 stack=1.5 mix=70 filton=1 filttype=1 filtcut=130 filtres=30 filtvar=35 filtcut~1:0.66 lfo1mode=5 lfo1smooth=6 otton=1 ottmix=30 output=3.41 curve1=0,0,0.45;0.55,1,0;0.72,0.35,0;0.85,0.7,0;1,0,0" },
        { "Growl Talker", "rate=0 notches=6 freq=350 pinch=2.2 delay=0.35 stack=2 wetgain=3 freq~1:0.42 phase~1:0.35 pinch~2:0.2 lfo1mode=7 lfo2mode=4 bandon=1 bandlo=110 bandhi=14000 filton=1 filttype=1 filtcut=230 filtres=35 filtvar=20 filtcut~1:0.45 diston=1 disttype=2 distdrive=16 distout=-8 otton=1 ottmix=45 output=-2.57 curve1=0,0,0.2;0.3,1,0;0.5,0.35,0;0.68,0.8,-0.2;1,0,0 curve2=0,0,-0.2;0.25,0.5,0.2;0.5,1,-0.2;0.75,0.5,0.2;1,0,0" },
        { "Yoi Yoi", "rate=0 notches=8 freq=260 pinch=1.7 delay=0.2 stack=2 wetgain=3 fbamount=42 fbdelay=0.9 freq~1:0.5 lfo1mode=9 lfo1smooth=5 bandon=1 bandlo=100 bandhi=16000 filton=1 filttype=1 filtcut=250 filtres=25 filtcut~1:0.5 diston=1 disttype=0 distdrive=14 distout=-7 otton=1 ottmix=40 output=-2.27 curve1=0,0,0.35;0.5,1,0;0.65,0.85,-0.2;1,0,0" },
        { "Accelerator", "rate=0 notches=4 freq=450 delay=0.4 mix=55 freq~1:0.3 filton=1 filttype=1 filtcut=120 filtres=40 filtvar=25 filtcut~1:0.52 lfo1mode=4 lfo1smooth=4 diston=1 disttype=0 distdrive=12 distout=-6 order=1023 output=-5.34 curve1=0,0,0.35;0.125,1,-0.35;0.25,0,0.35;0.375,1,-0.35;0.5,0,0.35;0.5625,1,-0.35;0.625,0,0.35;0.6875,1,-0.35;0.75,0,0.35;0.78125,1,-0.35;0.8125,0,0.35;0.84375,1,-0.35;0.875,0,0.35;0.90625,1,-0.35;0.9375,0,0.35;0.96875,1,-0.35;1,0,0.35" },
        { "Riddim Swamp", "rate=0 notches=10 freq=420 pinch=1.3 delay=0.8 stack=2 wetgain=3 fbamount=35 fbdelay=2.4 fbinvert=1 phase~1:0.5 freq~1:0.22 lfo1mode=8 lfo1smooth=7 bandon=1 bandlo=120 bandhi=12000 filton=1 filttype=1 filtcut=260 filtres=20 filtcut~1:0.5 diston=1 disttype=1 distdrive=12 distout=-9 distmix=70 otton=1 ottmix=50 output=0.73 curve1=0,1,0;0.42,1,0;0.5,0.1,0;0.9,0.1,0;1,1,0" },
        { "Metal Screech", "rate=0.6 stretch=900 stack=3 notches=7 freq=1400 pinch=1.5 delay=1.1 fbamount=50 fbdelay=0.7 wetgain=5 bandon=1 bandlo=140 bandhi=16000 stretch~1:0.3 freq~1:0.3 fbdelay~2:0.18 lfo1mode=7 lfo2mode=3 diston=1 disttype=1 distdrive=14 distout=-9 otton=1 ottmix=50 ottstack=1 filton=1 filttype=1 filtcut=600 filtres=30 filtcut~1:0.45 order=1023 eqon=1 eq2type=4 eq2freq=11000 output=-0.67 curve1=0,0.2,0;0.12,1,-0.3;0.5,0.3,0;0.62,0.8,-0.2;1,0.2,0 curve2=0,0,-0.2;0.25,0.5,0.2;0.5,1,-0.2;0.75,0.5,0.2;1,0,0" },
        { "Dungeon 140", "rate=0.05 notches=4 freq=380 pinch=0.7 delay=1.5 spread=35 mix=50 bandon=1 bandlo=120 bandhi=18000 filton=1 filttype=1 filtcut=120 filtres=18 filtvar=15 filtcut~1:0.42 lfo1mode=6 lfo1smooth=9 diston=1 disttype=2 distdrive=8 distout=-4 distmix=45 order=1023 output=-1.90 curve1=0,0,-0.2;0.25,0.5,0.2;0.5,1,-0.2;0.75,0.5,0.2;1,0,0" },
        { "Robot Chatter", "rate=0 notches=9 freq=700 pinch=2.4 delay=1.8 stack=2 wetgain=3 phase~1:0.9 freq~2:0.3 lfo1mode=5 lfo2mode=7 lfo1smooth=3 bandon=1 bandlo=110 bandhi=15000 filton=1 filttype=1 filtcut=300 filtres=45 filtvar=15 filtcut~1:0.5 diston=1 disttype=5 distdrive=12 distout=0 distmix=35 otton=1 ottmix=40 output=0.06 curve1=0,0.1,0;0.125,0.1,0;0.125,0.8,0;0.25,0.8,0;0.25,0.35,0;0.375,0.35,0;0.375,1,0;0.5,1,0;0.5,0,0;0.625,0,0;0.625,0.6,0;0.75,0.6,0;0.75,0.25,0;0.875,0.25,0;0.875,0.9,0;1,0.9,0 curve2=0,1,-0.3;1,0,0" },
        { "Laser Drop", "rate=0 notches=14 freq=250 pinch=1.1 delay=0.15 stack=2 wetgain=2 fbamount=48 fbdelay=0.5 freq~1:0.62 fbdelay~1:0.25 lfo1mode=5 lfo1trig=2 lfo1smooth=2 bandon=1 bandlo=90 bandhi=18000 filton=1 filttype=1 filtcut=200 filtres=30 filtcut~1:0.62 diston=1 disttype=0 distdrive=8 distout=-6 output=0.50 curve1=0,1,-0.35;1,0,0" },
        { "Reese Grinder", "rate=0.35 notches=8 freq=650 pinch=0.8 delay=1.1 spread=100 stack=2 wetgain=3 fbamount=25 fbdelay=3.1 bandon=1 bandlo=130 bandhi=14000 freq~1:0.2 lfo1mode=3 filton=1 filttype=1 filtcut=700 filtres=12 filtcut~2:0.4 lfo2mode=4 diston=1 disttype=2 distdrive=16 distout=-8 distmix=80 otton=1 ottmix=45 order=1203 output=-0.73 curve1=0,0,-0.2;0.25,0.5,0.2;0.5,1,-0.2;0.75,0.5,0.2;1,0,0 curve2=0,0,-0.2;0.25,0.5,0.2;0.5,1,-0.2;0.75,0.5,0.2;1,0,0" } };
    return p;
}

int Processor::getNumPrograms() { return (int) factoryPresets().size(); }
const juce::String Processor::getProgramName (int i) { return factoryPresets()[(size_t) juce::jlimit (0, getNumPrograms() - 1, i)].name; }

void Processor::setCurrentProgram (int i)
{
    if (i < 0 || i >= getNumPrograms()) return;
    initialise(); currentPreset = i; presetName = factoryPresets()[(size_t) i].name;
    for (auto& tok : juce::StringArray::fromTokens (factoryPresets()[(size_t) i].spec, " ", ""))
    {
        if (tok.contains ("~"))
        {
            const auto id = tok.upToFirstOccurrenceOf ("~", false, false), rest = tok.fromFirstOccurrenceOf ("~", false, false);
            jassert (indexOf (id) >= 0);
            if (const int p = indexOf (id); p >= 0) setMod (juce::jlimit (1, 4, rest.getIntValue()) - 1, p, rest.fromFirstOccurrenceOf (":", false, false).getFloatValue());
            continue;
        }
        const auto k = tok.upToFirstOccurrenceOf ("=", false, false), v = tok.fromFirstOccurrenceOf ("=", false, false);
        if (k.startsWith ("curve")) setCurve (juce::jlimit (1, 4, k.getTrailingIntValue()) - 1, Curve::fromString (v));
        else if (k.startsWith ("shape")) setCurve (juce::jlimit (1, 4, k.getTrailingIntValue()) - 1, Curve::preset (v.getIntValue()));
        else if (k == "order") setFxOrder ({ v[0] - '0', v[1] - '0', v[2] - '0', v[3] - '0' });
        else if (const int p = indexOf (k); p >= 0) setParam (p, v.getFloatValue());
        else jassertfalse;
    }
    ++version;
}

/** Musical randomiser: wide on character, careful with level, and always hands out some LFO movement. */
void Processor::randomise()
{
    auto& r = juce::Random::getSystemRandom();
    auto u = [&] (float a, float b) { return a + (b - a) * r.nextFloat(); };
    auto expo = [&] (float a, float b) { return a * std::pow (b / a, r.nextFloat()); };
    auto chance = [&] (float p) { return r.nextFloat() < p; };
    const int keep = currentPreset; initialise(); currentPreset = keep; presetName = "Random";

    setParam (pRate, chance (0.3f) ? 0.0f : (chance (0.5f) ? -1.0f : 1.0f) * expo (0.05f, 4.0f));
    if (chance (0.35f)) setParam (pRateMode, (float) (2 + r.nextInt (8)));
    setParam (pPhase, u (0, 360)); setParam (pDelay, (chance (0.25f) ? -1.0f : 1.0f) * expo (0.05f, 6.0f));
    setParam (pFreq, expo (150, 6000)); setParam (pPinch, expo (0.4f, 5)); setParam (pNotches, (float) (1 + r.nextInt (16)));
    setParam (pSpread, chance (0.6f) ? u (10, 180) : 0.0f);
    if (chance (0.55f)) { setParam (pFbAmount, u (15, 85)); setParam (pFbDelay, expo (0.1f, 20)); setParam (pFbInvert, chance (0.4f) ? 1.0f : 0.0f); }
    if (chance (0.3f)) setParam (pStretch, expo (60, 2500));
    const float stack = chance (0.5f) ? (float) (2 + r.nextInt (3)) : 1.0f;
    setParam (pStack, stack); setParam (pWetGain, (stack - 1) * 1.5f); setParam (pMix, chance (0.25f) ? u (50, 100) : 100.0f);
    if (chance (0.3f)) { setParam (pBandOn, 1); setParam (pBandLo, expo (80, 400)); setParam (pBandHi, expo (6000, 18000)); }

    if (chance (0.45f)) { setParam (pFiltOn, 1); setParam (pFiltType, (float) r.nextInt (8)); setParam (pFiltCut, expo (400, 9000)); setParam (pFiltRes, u (0, 60)); setParam (pFiltVar, u (0, 70)); setParam (pFiltMix, u (40, 100)); }
    if (chance (0.35f)) { const float d = u (4, 22); setParam (pDistOn, 1); setParam (pDistType, (float) r.nextInt (6)); setParam (pDistDrive, d); setParam (pDistOut, -3 - d * 0.35f); setParam (pDistMix, u (25, 100)); }
    if (chance (0.35f)) { setParam (pOttOn, 1); setParam (pOttMix, u (15, 55)); setParam (pOttTime, expo (40, 250)); }
    if (chance (0.3f)) { setParam (pEqOn, 1); setParam (pEq1Gain, u (-6, 4)); setParam (pEq2Gain, u (-5, 5)); setParam (pEq2Freq, expo (2000, 10000)); }
    std::array<int, 4> order { 0, 1, 2, 3 };
    for (int i = 3; i > 0; --i) std::swap (order[(size_t) i], order[(size_t) r.nextInt (i + 1)]);
    setFxOrder (order);

    static const int common[] = { pPhase, pFreq, pDelay, pPinch, pNotches, pFbAmount, pFbDelay, pStretch, pSpread, pStack };
    const int used = 1 + r.nextInt (3);
    for (int l = 0; l < used; ++l)
    {
        const int b = pLfo1Rate + kLfoStride * l;
        setCurve (l, Curve::preset (r.nextInt (9)));
        setParam (b + 1, chance (0.75f) ? (float) (3 + r.nextInt (9)) : 0.0f); setParam (b, expo (0.1f, 10));
        setParam (b + 2, chance (0.5f) ? 0.0f : (float) (1 + r.nextInt (2))); setParam (b + 3, chance (0.3f) ? u (0, 100) : 0.0f); setParam (b + 4, u (2, 25));
        for (int k = 1 + r.nextInt (3); --k >= 0;) setMod (l, common[r.nextInt (10)], (chance (0.5f) ? 1.0f : -1.0f) * u (0.1f, 0.6f));
        if (*raw[pFiltOn] > 0.5f && chance (0.5f)) setMod (l, chance (0.6f) ? pFiltCut : pFiltVar, u (-0.4f, 0.4f));
    }
    ++version;
}

juce::File Processor::presetFolder()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/dgussmann/Barberwire");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("dgussmann/Barberwire");
   #endif
}

bool Processor::loadPresetFile (const juce::File& f)
{
    auto x = juce::parseXML (f);
    if (x == nullptr || ! x->hasTagName ("BARBERWIRE")) return false;
    loadState (juce::ValueTree::fromXml (*x));
    presetName = f.getFileNameWithoutExtension(); ++version;
    return true;
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new bw::Processor(); }
