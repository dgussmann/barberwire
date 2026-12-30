#include "Editor.h"
#include <complex>

namespace bw
{
#if JUCE_MAC
void returnKeyboardToHost();     // MacFocus.mm
#else
static void returnKeyboardToHost() {}
#endif
using juce::Graphics; using juce::Rectangle; using juce::MouseEvent; using juce::Justification;
static const Def& def (int p) { return defs()[(size_t) p]; }

// ------------------------------------------------------------------ look
Look::Look()
{
    setColour (juce::ComboBox::textColourId, col::ink); setColour (juce::ComboBox::backgroundColourId, col::card); setColour (juce::ComboBox::outlineColourId, col::line);
    setColour (juce::ComboBox::arrowColourId, col::faint); setColour (juce::ComboBox::focusedOutlineColourId, col::ink);
    setColour (juce::PopupMenu::backgroundColourId, col::card); setColour (juce::PopupMenu::textColourId, col::ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::ink); setColour (juce::PopupMenu::highlightedTextColourId, col::cream);
    setColour (juce::Label::textColourId, col::faint); setColour (juce::TextButton::buttonColourId, col::card); setColour (juce::TextButton::textColourOffId, col::ink);
    setColour (juce::TooltipWindow::backgroundColourId, col::ink); setColour (juce::TooltipWindow::textColourId, col::cream);
}
juce::Font Look::font (float size, bool bold) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }
void Look::drawButtonBackground (Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? col::line : (over ? c.darker (0.05f) : c)); g.fillRoundedRectangle (r, 4); g.setColour (col::line); g.drawRoundedRectangle (r, 4, 1);
}
void Look::drawButtonText (Graphics& g, juce::TextButton& b, bool, bool)
{ g.setFont (font (13, true)); g.setColour (b.findColour (juce::TextButton::textColourOffId)); g.drawText (b.getButtonText(), b.getLocalBounds(), Justification::centred); }
void Look::drawToggleButton (Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f); const bool on = b.getToggleState();
    if (b.getButtonText().isEmpty())
    {
        auto c = r.withSizeKeepingCentre (14, 14);
        g.setColour (on ? col::lfo[0] : col::card); g.fillEllipse (c); g.setColour (on ? col::lfo[0].darker (0.3f) : col::faint); g.drawEllipse (c, over ? 2.0f : 1.2f); return;
    }
    g.setColour (on ? col::ink : (over ? col::line.withAlpha (0.5f) : col::card)); g.fillRoundedRectangle (r, 4);
    g.setColour (on ? col::ink : col::line); g.drawRoundedRectangle (r, 4, 1);
    g.setColour (on ? col::cream : col::ink); g.setFont (font (12)); g.drawText (b.getButtonText(), r, Justification::centred);
}
void Look::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b)
{
    Rectangle<float> r (0.5f, 0.5f, (float) w - 1, (float) h - 1);
    g.setColour (col::card); g.fillRoundedRectangle (r, 4); g.setColour (b.isMouseOver (true) ? col::faint : col::line); g.drawRoundedRectangle (r, 4, 1);
    juce::Path p; const float x = (float) w - 11, y = (float) h / 2; p.addTriangle (x - 4, y - 2, x + 4, y - 2, x, y + 3); g.setColour (col::faint); g.fillPath (p);
}
void Look::positionComboBoxText (juce::ComboBox& b, juce::Label& l) { l.setBounds (4, 0, b.getWidth() - 20, b.getHeight()); l.setFont (font (12.5f)); }

// ------------------------------------------------------------------ knob
Knob::Knob (Editor& e, int p) : param (p), ed (e), att (e.proc.apvts, def (p).id, *this)
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    setTitle (def (p).name); setPopupDisplayEnabled (false, false, nullptr);
    if (p == pNotches) setTooltip ("All-pass sections in the wet path. More sections, more notches.");
    if (p == pStretch) setTooltip ("Shifts the sound up before the notches and back down after, so their spacing changes.");
    if (p == pStack) setTooltip ("Runs the notch stage up to four times in series.");
    if (p == pDelay) setTooltip ("Offset between the two paths. Negative delays the dry side, positive the wet side.");
    if (p == pRate) setTooltip ("How fast the notches travel. The centre position freezes them.");
}
void Knob::refresh()
{
    const float l = ed.value (param);
    bool any = false; for (int i = 0; i < kNumLfos; ++i) any |= ed.proc.getMod (i, param) != 0;
    if ((any || lastLive >= 0) && l != lastLive) { lastLive = any ? l : -1; repaint(); }
}
void Knob::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat(); const float labelH = 14, valueH = 13;
    auto label = b.removeFromTop (labelH), text = b.removeFromBottom (valueH);
    const float d = juce::jmin (b.getWidth(), b.getHeight()) - 4; auto r = b.withSizeKeepingCentre (d, d); const auto c = r.getCentre();
    const auto rp = getRotaryParameters(); const float span = rp.endAngleRadians - rp.startAngleRadians, R = d / 2;
    const float pos = (float) valueToProportionOfLength (getValue()), a = rp.startAngleRadians + pos * span;
    const bool target = ed.lfoDragging && canModulate (param), hovering = isMouseOverOrDragging();

    juce::Path track; track.addCentredArc (c.x, c.y, R - 1.5f, R - 1.5f, 0, rp.startAngleRadians, rp.endAngleRadians, true);
    g.setColour (col::line); g.strokePath (track, juce::PathStrokeType (3));
    const float zero = def (param).lo < 0 ? (float) valueToProportionOfLength (0.0) : 0.0f;
    juce::Path fill; fill.addCentredArc (c.x, c.y, R - 1.5f, R - 1.5f, 0, rp.startAngleRadians + juce::jmin (zero, pos) * span, rp.startAngleRadians + juce::jmax (zero, pos) * span, true);
    g.setColour (col::ink); g.strokePath (fill, juce::PathStrokeType (3));
    g.setColour (over ? col::lfoLight[ed.lfoSel] : col::card); g.fillEllipse (r.reduced (5)); g.setColour (target ? col::lfo[ed.lfoSel] : col::line); g.drawEllipse (r.reduced (5), target ? 2.0f : 1.0f);
    g.setColour (col::ink); g.drawLine ({ c.getPointOnCircumference (R * 0.25f, a), c.getPointOnCircumference (R - 7, a) }, 2.2f);

    bool any = false; float ring = R - 7.5f;
    for (int l = 0; l < kNumLfos; ++l)
        if (const float m = ed.proc.getMod (l, param); m != 0)
        {
            any = true; const float e = juce::jlimit (0.0f, 1.0f, pos + m);
            juce::Path p; p.addCentredArc (c.x, c.y, ring, ring, 0, rp.startAngleRadians + juce::jmin (pos, e) * span, rp.startAngleRadians + juce::jmax (pos, e) * span + 0.02f, true);
            g.setColour (col::lfo[l]); g.strokePath (p, juce::PathStrokeType (2.4f)); ring -= 3;
        }
    if (any)
    {
        const float lv = rp.startAngleRadians + span * juce::jlimit (0.0f, 1.0f, rangeOf (def (param)).convertTo0to1 (juce::jlimit (def (param).lo, def (param).hi, ed.value (param))));
        auto q = c.getPointOnCircumference (R - 1.5f, lv); g.setColour (col::lfo[0]); g.fillEllipse (q.x - 3, q.y - 3, 6, 6);
    }
    g.setFont (Look::font (12, false)); g.setColour (col::faint); g.drawText (def (param).label, label, Justification::centred, false);
    juce::String v = formatValue (def (param), (float) getValue());
    if (modDrag) { v = "LFO " + juce::String (juce::roundToInt (ed.proc.getMod (ed.lfoSel, param) * 100)) + "%"; g.setColour (col::lfo[ed.lfoSel]); }
    else g.setColour (hovering ? col::ink : col::faint);
    g.setFont (Look::font (11.5f, hovering)); g.drawFittedText (v, text.toNearestInt().expanded (6, 0), Justification::centred, 1, 0.8f);
}
bool Knob::isInterestedInDragSource (const SourceDetails& s) { return canModulate (param) && s.description.toString().startsWith ("lfo"); }
void Knob::itemDropped (const SourceDetails& s)
{
    over = false; const int l = juce::jlimit (0, 3, s.description.toString().getTrailingIntValue());
    const float pos = (float) valueToProportionOfLength (getValue());
    if (ed.proc.getMod (l, param) == 0) ed.proc.setMod (l, param, pos > 0.65f ? -0.3f : 0.3f);
    ed.setHint ("Connected. Hold Option (Alt) and drag the knob to set the amount; right-click to remove."); repaint();
}
void Knob::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        if (canModulate (param))
        {
            bool any = false;
            for (int l = 0; l < kNumLfos; ++l)
                if (const float a = ed.proc.getMod (l, param); a != 0)
                {
                    any = true; const juce::String n = "LFO " + juce::String (l + 1) + " (" + juce::String (juce::roundToInt (a * 100)) + "%)";
                    m.addItem ("Remove " + n, [this, l] { ed.proc.setMod (l, param, 0); repaint(); });
                    m.addItem ("Invert " + n, [this, l] { ed.proc.setMod (l, param, -ed.proc.getMod (l, param)); repaint(); });
                }
            if (any) m.addSeparator();
            for (int l = 0; l < kNumLfos; ++l)
                if (ed.proc.getMod (l, param) == 0) m.addItem ("Connect LFO " + juce::String (l + 1), [this, l] { ed.proc.setMod (l, param, 0.3f); ed.selectLfo (l); repaint(); });
            m.addSeparator();
        }
        m.addItem ("Reset to default", [this] { setValue (def (param).def, juce::sendNotificationSync); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)); return;
    }
    if (e.mods.isAltDown() && canModulate (param)) { modDrag = true; modStart = ed.proc.getMod (ed.lfoSel, param); repaint(); return; }
    juce::Slider::mouseDown (e);
}
void Knob::mouseDrag (const MouseEvent& e)
{
    if (modDrag) { ed.proc.setMod (ed.lfoSel, param, modStart + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 150.0f); repaint(); return; }
    if (! e.mods.isPopupMenu()) juce::Slider::mouseDrag (e);
}
void Knob::mouseUp (const MouseEvent& e) { if (modDrag) { modDrag = false; repaint(); return; } if (! e.mods.isPopupMenu()) juce::Slider::mouseUp (e); }

Choice::Choice (Editor& e, int p)
{
    addItemList (juce::StringArray::fromTokens (def (p).choices, "|", ""), 1); setTitle (def (p).name); setTooltip (def (p).name);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (e.proc.apvts, def (p).id, *this);
}
Toggle::Toggle (Editor& e, int p, const juce::String& t) : juce::ToggleButton (t), att (e.proc.apvts, def (p).id, *this) { setTitle (def (p).name); setTooltip (def (p).name); }

// ------------------------------------------------------------------ response display
void Display::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat(); g.setColour (col::screen); g.fillRoundedRectangle (r, 6);
    auto a = r.reduced (1).withTrimmedBottom (17); const float lo = 30, hi = 20000, top = 9, bottom = -42;
    auto fx = [&] (float f) { return a.getX() + a.getWidth() * std::log (f / lo) / std::log (hi / lo); };
    auto fy = [&] (float db) { return a.getY() + a.getHeight() * (top - juce::jlimit (bottom, top, db)) / (top - bottom); };
    g.setFont (Look::font (11));
    for (float f : { 100.0f, 1000.0f, 10000.0f })
    { g.setColour (col::grid); g.drawVerticalLine ((int) fx (f), a.getY(), a.getBottom()); g.setColour (juce::Colour (0xff95a1b2)); g.drawText (f >= 1000 ? juce::String ((int) f / 1000) + "k" : juce::String ((int) f), Rectangle<float> (fx (f) - 20, a.getBottom() + 1, 40, 14), Justification::centred); }
    g.setColour (col::grid); g.drawHorizontalLine ((int) fy (0), a.getX(), a.getRight());

    const double sr = ed.proc.getSampleRate() > 0 ? ed.proc.getSampleRate() : 48000.0;
    using C = std::complex<float>;
    const float G = std::tan (kPi * juce::jmin (0.47f, ed.value (pFreq) / (float) sr)), k = 1.0f / juce::jmax (0.1f, ed.value (pPinch)), notches = ed.value (pNotches), D = ed.value (pDelay) * 0.001f, fbD = ed.value (pFbDelay) * 0.001f;
    const float amt = ed.value (pFbAmount) * 0.0095f * (ed.value (pFbInvert) > 0.5f ? -1.0f : 1.0f), stack = ed.value (pStack), stretch = ed.value (pStretch), wet = dbToGain (ed.value (pWetGain));
    const float mix = ed.value (pMix) * 0.01f; const bool band = ed.value (pBandOn) > 0.5f; const float bl = ed.value (pBandLo), bh = ed.value (pBandHi);
    const float spread = ed.value (pSpread) * kPi / 180.0f, rot = ed.proc.liveRotation.load();
    auto mag = [&] (float f0, float phase)
    {
        const float f = f0 + stretch, tn = std::tan (kPi * juce::jmin (0.495f, f / (float) sr)) / G;
        const C s (0, tn), ap = (s * s - k * s + 1.0f) / (s * s + k * s + 1.0f);
        const float w = kTwoPi * f; C chain = std::polar (1.0f, std::arg (ap) * notches + phase - (D > 0 ? w * D : 0.0f));
        const C dry = std::polar (1.0f, D < 0 ? w * D : 0.0f), loop = 1.0f - amt * chain * std::polar (1.0f, -w * fbD);
        const float core = std::pow (std::abs (0.5f * (dry + chain) * (1.0f - 0.6f * std::abs (amt)) / loop), stack) * wet;
        float m = 1.0f + mix * (core - 1.0f);
        if (band) { const float in = 1.0f / ((1.0f + std::pow (bl / f0, 4.0f)) * (1.0f + std::pow (f0 / bh, 4.0f))); m = 1.0f + in * (m - 1.0f); }
        return 20.0f * std::log10 (m + 1.0e-5f);
    };
    auto trace = [&] (float phase)
    {
        juce::Path p; const int N = (int) a.getWidth() * 2;
        for (int i = 0; i <= N; ++i)
        { const float x = (float) i / (float) N, y = fy (mag (lo * std::pow (hi / lo, x), phase)); if (i == 0) p.startNewSubPath (a.getX(), y); else p.lineTo (a.getX() + x * a.getWidth(), y); }
        return p;
    };
    if (spread > 0.02f) { g.setColour (col::lfoLight[1].withAlpha (0.85f)); g.strokePath (trace (rot + spread), juce::PathStrokeType (1.4f)); }
    auto p = trace (rot); auto f = p; f.lineTo (a.getBottomRight()); f.lineTo (a.getBottomLeft()); f.closeSubPath();
    g.setColour (col::lfoLight[0].withAlpha (0.20f)); g.fillPath (f); g.setColour (spread > 0.02f ? col::lfoLight[0] : col::cream); g.strokePath (p, juce::PathStrokeType (1.8f));
    g.setFont (Look::font (12));
    if (spread > 0.02f)
    { g.setColour (col::lfoLight[0]); g.drawText ("Left", (int) a.getRight() - 78, 6, 30, 14, Justification::left); g.setColour (col::lfoLight[1]); g.drawText ("Right", (int) a.getRight() - 44, 6, 36, 14, Justification::left); }
}

// ------------------------------------------------------------------ feedback pad
XYPad::XYPad (Editor& e) : ed (e) { setMouseCursor (juce::MouseCursor::CrosshairCursor); setTitle ("Feedback pad"); setTooltip ("Left to right sets feedback time, bottom to top sets amount. Double-click for no feedback."); }
juce::Point<float> XYPad::pos (float amt, float d) const
{ auto a = getLocalBounds().toFloat().reduced (8); return { a.getX() + a.getWidth() * rangeOf (def (pFbDelay)).convertTo0to1 (juce::jlimit (def (pFbDelay).lo, def (pFbDelay).hi, d)), a.getBottom() - a.getHeight() * amt * 0.01f }; }
void XYPad::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat(); g.setColour (col::screen); g.fillRoundedRectangle (r, 6);
    g.setColour (col::grid); for (int i = 1; i < 4; ++i) { g.drawVerticalLine (getWidth() * i / 4, 4, r.getBottom() - 4); g.drawHorizontalLine (getHeight() * i / 4, 4, r.getRight() - 4); }
    const float a = *ed.proc.apvts.getRawParameterValue ("fbamount"), d = *ed.proc.apvts.getRawParameterValue ("fbdelay");
    auto q = pos (ed.value (pFbAmount), ed.value (pFbDelay)), p = pos (a, d);
    if (p.getDistanceFrom (q) > 1.5f) { g.setColour (col::lfoLight[0]); g.fillEllipse (q.x - 3, q.y - 3, 6, 6); }
    g.setColour (col::lfoLight[0].withAlpha (0.35f)); g.drawLine (p.x, p.y, p.x, r.getBottom() - 4, 1.2f); g.drawLine (4, p.y, p.x, p.y, 1.2f);
    g.setColour (col::cream); g.fillEllipse (p.x - 5, p.y - 5, 10, 10);
}
void XYPad::mouseDown (const MouseEvent& e) { for (auto* id : { "fbamount", "fbdelay" }) ed.proc.apvts.getParameter (id)->beginChangeGesture(); mouseDrag (e); }
void XYPad::mouseUp (const MouseEvent&) { for (auto* id : { "fbamount", "fbdelay" }) ed.proc.apvts.getParameter (id)->endChangeGesture(); }
void XYPad::mouseDrag (const MouseEvent& e)
{
    auto a = getLocalBounds().toFloat().reduced (8);
    ed.proc.apvts.getParameter ("fbdelay")->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (e.position.x - a.getX()) / a.getWidth()));
    ed.proc.apvts.getParameter ("fbamount")->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight()));
}
void XYPad::mouseDoubleClick (const MouseEvent&) { ed.proc.apvts.getParameter ("fbamount")->setValueNotifyingHost (0); }

// ------------------------------------------------------------------ LFO curve
int CurveEditor::pointAt (juce::Point<float> m) const
{
    auto& p = ed.proc.curves[(size_t) ed.lfoSel].pts; int best = -1; float bd = 11;
    for (size_t i = 0; i < p.size(); ++i) if (const float d = toScreen (p[i].x, p[i].y).getDistanceFrom (m); d < bd) { bd = d; best = (int) i; }
    return best;
}
int CurveEditor::segmentAt (juce::Point<float> m) const
{
    auto& c = ed.proc.curves[(size_t) ed.lfoSel]; auto a = area(); const float x = (m.x - a.getX()) / a.getWidth();
    for (size_t i = 0; i + 1 < c.pts.size(); ++i)
        if (x >= c.pts[i].x && x <= c.pts[i + 1].x) return std::abs (toScreen (x, c.eval (x)).y - m.y) < 14 ? (int) i : -1;
    return -1;
}
void CurveEditor::paint (Graphics& g)
{
    const int l = ed.lfoSel; auto& c = ed.proc.curves[(size_t) l]; auto a = area();
    g.setColour (col::screen); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
    g.setColour (col::grid); for (int i = 0; i <= 8; ++i) g.drawVerticalLine ((int) (a.getX() + a.getWidth() * (float) i / 8), a.getY(), a.getBottom());
    for (int i = 0; i <= 2; ++i) g.drawHorizontalLine ((int) (a.getY() + a.getHeight() * (float) i / 2), a.getX(), a.getRight());
    juce::Path p; p.startNewSubPath (toScreen (c.pts[0].x, c.pts[0].y));
    for (size_t i = 0; i + 1 < c.pts.size(); ++i)
    {
        const auto& s = c.pts[i]; const auto& e = c.pts[i + 1]; const float ex = std::pow (2.0f, s.tension * 4);
        for (int k = 1; k <= 32; ++k) { const float t = (float) k / 32; p.lineTo (toScreen (s.x + t * (e.x - s.x), s.y + (e.y - s.y) * std::pow (t, ex))); }
    }
    auto f = p; f.lineTo (a.getBottomRight()); f.lineTo (a.getBottomLeft()); f.closeSubPath();
    g.setColour (col::lfoLight[l].withAlpha (0.18f)); g.fillPath (f); g.setColour (col::lfoLight[l]); g.strokePath (p, juce::PathStrokeType (hotSeg >= 0 && hot < 0 ? 2.8f : 2.0f));
    for (size_t i = 0; i < c.pts.size(); ++i) { auto q = toScreen (c.pts[i].x, c.pts[i].y); const float s = (int) i == hot ? 6.0f : 4.0f; g.setColour (col::cream); g.fillEllipse (q.x - s, q.y - s, 2 * s, 2 * s); }
    const float ph = ed.proc.lfoShared[(size_t) l].phase.load(), v = ed.proc.lfoShared[(size_t) l].value.load(); auto q = toScreen (ph, v);
    g.setColour (col::cream.withAlpha (0.35f)); g.drawVerticalLine ((int) q.x, a.getY(), a.getBottom()); g.setColour (col::lfoLight[l]); g.fillEllipse (q.x - 4, q.y - 4, 8, 8);
}
void CurveEditor::mouseMove (const MouseEvent& e)
{
    hot = pointAt (e.position); hotSeg = hot < 0 ? segmentAt (e.position) : -1;
    setMouseCursor (hot >= 0 ? juce::MouseCursor::DraggingHandCursor : (hotSeg >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor)); repaint();
}
void CurveEditor::mouseDown (const MouseEvent& e) { dragPt = pointAt (e.position); dragSeg = dragPt < 0 ? segmentAt (e.position) : -1; if (dragSeg >= 0) startTension = ed.proc.curves[(size_t) ed.lfoSel].pts[(size_t) dragSeg].tension; }
void CurveEditor::mouseDrag (const MouseEvent& e)
{
    auto c = ed.proc.curves[(size_t) ed.lfoSel]; auto a = area();
    if (dragPt >= 0 && dragPt < (int) c.pts.size())
    {
        auto& p = c.pts[(size_t) dragPt]; p.y = juce::jlimit (0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight());
        if (dragPt > 0 && dragPt < (int) c.pts.size() - 1)
        {
            float x = (e.position.x - a.getX()) / a.getWidth(); if (! e.mods.isShiftDown()) { const float s = std::round (x * 16) / 16; if (std::abs (s - x) < 0.012f) x = s; }
            p.x = juce::jlimit (c.pts[(size_t) dragPt - 1].x, c.pts[(size_t) dragPt + 1].x, x);
        }
    }
    else if (dragSeg >= 0 && dragSeg + 1 < (int) c.pts.size())
    { const float dir = c.pts[(size_t) dragSeg + 1].y >= c.pts[(size_t) dragSeg].y ? 1.0f : -1.0f; c.pts[(size_t) dragSeg].tension = juce::jlimit (-1.0f, 1.0f, startTension + dir * (float) e.getDistanceFromDragStartY() / 90.0f); }
    else return;
    ed.proc.setCurve (ed.lfoSel, c); repaint();
}
void CurveEditor::mouseDoubleClick (const MouseEvent& e)
{
    auto c = ed.proc.curves[(size_t) ed.lfoSel]; const int i = pointAt (e.position); auto a = area();
    if (i > 0 && i < (int) c.pts.size() - 1) c.pts.erase (c.pts.begin() + i);
    else if (i < 0 && c.pts.size() < 64)
    {
        const float x = juce::jlimit (0.0f, 1.0f, (e.position.x - a.getX()) / a.getWidth()); size_t k = 1; while (k < c.pts.size() - 1 && c.pts[k].x < x) ++k;
        c.pts.insert (c.pts.begin() + (long) k, { x, juce::jlimit (0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight()), 0 });
    }
    dragPt = dragSeg = -1; ed.proc.setCurve (ed.lfoSel, c); repaint();
}

void LfoTab::paint (Graphics& g)
{
    const bool sel = ed.lfoSel == index; auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (sel ? col::lfo[index] : col::card); g.fillRoundedRectangle (r, 4); g.setColour (col::lfo[index]); g.drawRoundedRectangle (r, 4, 1.2f);
    g.setColour (sel ? juce::Colours::white : col::lfo[index]); g.setFont (Look::font (13, true)); g.drawText ("LFO " + juce::String (index + 1), r.withTrimmedLeft (18), Justification::centred);
    for (int y = 0; y < 3; ++y) for (int x = 0; x < 2; ++x) g.fillEllipse (8.0f + (float) x * 5, r.getCentreY() - 6.5f + (float) y * 5, 2.6f, 2.6f);
}
void LfoTab::mouseDown (const MouseEvent&) { ed.selectLfo (index); ed.setHint ("Drag this LFO onto any knob to connect it."); }
void LfoTab::mouseDrag (const MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 5 || ed.isDragAndDropActive()) return;
    juce::Image im (juce::Image::ARGB, 60, 24, true); { Graphics g (im); g.setColour (col::lfo[index]); g.fillRoundedRectangle (0, 0, 60, 24, 12); g.setColour (juce::Colours::white); g.setFont (Look::font (13, true)); g.drawText ("LFO " + juce::String (index + 1), 0, 0, 60, 24, Justification::centred); }
    ed.startDragging ("lfo" + juce::String (index), this, juce::ScaledImage (im));
}

// ------------------------------------------------------------------ rack
static const char* fxNames[] = { "Filter", "Distort", "Multiband", "EQ" };
FxCard::FxCard (Editor& e, int i) : id (i), ed (e)
{
    auto K = [&] (std::initializer_list<int> l) { for (int p : l) { knobs.push_back (std::make_unique<Knob> (ed, p)); addAndMakeVisible (*knobs.back()); } };
    auto Ch = [&] (int p) { choices.push_back (std::make_unique<Choice> (ed, p)); addAndMakeVisible (*choices.back()); };
    on = std::make_unique<Toggle> (ed, i == fxFilter ? pFiltOn : i == fxDistort ? pDistOn : i == fxOtt ? pOttOn : pEqOn); addAndMakeVisible (*on);
    switch (i)
    {
        case fxFilter:  Ch (pFiltType); K ({ pFiltCut, pFiltRes, pFiltVar, pFiltMix }); break;
        case fxDistort: Ch (pDistType); K ({ pDistDrive, pDistOut, pDistMix }); break;
        case fxOtt:     Ch (pOttStack); K ({ pOttDrive, pOttUp, pOttDown, pOttTime, pOttMix, pOttLow, pOttMid, pOttHigh }); break;
        default:        Ch (pEq1Type); Ch (pEq2Type); K ({ pEq1Freq, pEq1Gain, pEq1Q, pEq2Freq, pEq2Gain, pEq2Q });
    }
    setTitle (fxNames[i]); setMouseCursor (juce::MouseCursor::NormalCursor);
}
void FxCard::resized()
{
    auto r = getLocalBounds().reduced (8, 5); auto top = r.removeFromTop (22); on->setBounds (top.removeFromLeft (20)); top.removeFromLeft (76); top.removeFromRight (22);
    if (choices.size() == 2) { choices[0]->setBounds (top.removeFromLeft (top.getWidth() / 2 - 2)); top.removeFromLeft (4); choices[1]->setBounds (top); }
    else choices[0]->setBounds (top.removeFromRight (id == fxOtt ? 56 : 96));
    auto row = [&] (size_t a, size_t n, Rectangle<int> b, int cols) { const int w = b.getWidth() / cols; for (size_t i = 0; i < n; ++i) knobs[a + i]->setBounds (b.removeFromLeft (w).reduced (1, 0)); };
    if (id == fxOtt) { row (0, 5, r.removeFromTop (66), 5); r.removeFromTop (2); row (5, 3, r.removeFromTop (66).withTrimmedLeft (r.getWidth() / 5), 4); }
    else row (0, knobs.size(), r, juce::jmax (4, (int) knobs.size()));
}
void FxCard::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f); g.setColour (col::card); g.fillRoundedRectangle (r, 6); g.setColour (lifted ? col::ink : col::line); g.drawRoundedRectangle (r, 6, lifted ? 1.6f : 1.0f);
    g.setColour (on->getToggleState() ? col::ink : col::faint); g.setFont (Look::font (14, true)); g.drawText (fxNames[id], 32, 5, 74, 22, Justification::centredLeft);
    g.setColour (col::faint); for (int y = 0; y < 3; ++y) for (int x = 0; x < 2; ++x) g.fillEllipse ((float) getWidth() - 20 + (float) x * 5, 9.5f + (float) y * 5, 2.6f, 2.6f);
    if (id == fxOtt) { g.setFont (Look::font (12)); g.drawText ("Threshold", 8, 118, 62, 16, Justification::centredLeft); }
}
void FxCard::mouseDown (const MouseEvent& e) { grabY = e.y; lifted = e.y < 28; if (lifted) { toFront (false); repaint(); } }
void FxCard::mouseDrag (const MouseEvent& e) { if (lifted) ed.rackDrag (*this, e.getEventRelativeTo (getParentComponent()).y - grabY); }
void FxCard::mouseUp (const MouseEvent&) { if (lifted) { lifted = false; ed.rackDrop(); repaint(); } }

// ------------------------------------------------------------------ editor
static const int looseKnobs[] = { pRate, pPhase, pDelay, pFreq, pPinch, pNotches, pSpread, pFbAmount, pFbDelay, pStretch, pStack, pBandLo, pBandHi, pWetGain, pMix, pOutput, pTrigThresh, pTrigHold };
Knob& Editor::knob (int p) { for (auto& k : knobs) if (k->param == p) return *k; jassertfalse; return *knobs[0]; }

Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look); addAndMakeVisible (content);
    auto add = [this] (juce::Component& c) { content.addAndMakeVisible (c); };
    for (int k : looseKnobs) { knobs.push_back (std::make_unique<Knob> (*this, k)); add (*knobs.back()); }
    for (int c : { (int) pRateMode, (int) pRateTrig, (int) pTrigSource }) { choices.push_back (std::make_unique<Choice> (*this, c)); add (*choices.back()); }
    toggles.push_back (std::make_unique<Toggle> (*this, pFbInvert, "Invert")); toggles.push_back (std::make_unique<Toggle> (*this, pFbClip, "Clip"));
    toggles.push_back (std::make_unique<Toggle> (*this, pFbDC, "DC cut")); toggles.push_back (std::make_unique<Toggle> (*this, pBandOn, "Band limit"));
    toggles[1]->setTooltip ("Keeps feedback under control. Turning it off can get loud."); toggles[3]->setTooltip ("Only process between Low and High. The rest passes through untouched.");
    for (auto& t : toggles) add (*t);
    add (display); add (pad); add (curve);
    for (int i = 0; i < kNumLfos; ++i)
    {
        tabs.push_back (std::make_unique<LfoTab> (*this, i)); add (*tabs.back()); const int b = pLfo1Rate + kLfoStride * i; auto& c = lfoCtl[i];
        c.rate = std::make_unique<Knob> (*this, b); c.mode = std::make_unique<Choice> (*this, b + 1); c.trig = std::make_unique<Choice> (*this, b + 2); c.offset = std::make_unique<Knob> (*this, b + 3); c.smooth = std::make_unique<Knob> (*this, b + 4);
        for (juce::Component* k : { (juce::Component*) c.rate.get(), (juce::Component*) c.mode.get(), (juce::Component*) c.trig.get(), (juce::Component*) c.offset.get(), (juce::Component*) c.smooth.get() }) content.addChildComponent (k);
        cards.push_back (std::make_unique<FxCard> (*this, i)); add (*cards.back());
    }
    refreshPresets();
    presets.setTitle ("Preset"); presets.onChange = [this] { pickPreset (presets.getSelectedId()); };
    auto step = [this] (int d) { const int n = presets.getNumItems(), at = presets.getSelectedItemIndex(); presets.setSelectedItemIndex (at < 0 ? 0 : (at + d + n) % n); };
    prev.onClick = [step] { step (-1); }; next.onClick = [step] { step (1); };
    random.onClick = [this] { proc.randomise(); setHint ("New settings and LFO connections. Trigger settings stay as they were."); };
    save.onClick = [this] { savePreset(); }; load.onClick = [this] { loadPreset(); };
    random.setColour (juce::TextButton::buttonColourId, col::lfo[0]); random.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    shapes.addItemList (juce::StringArray::fromTokens (shapeNames, "|", ""), 1); shapes.setTextWhenNothingSelected ("Shape..."); shapes.setTitle ("LFO shape");
    shapes.onChange = [this] { if (const int i = shapes.getSelectedId(); i > 0) { proc.setCurve (lfoSel, Curve::preset (i - 1)); shapes.setSelectedId (0, juce::dontSendNotification); } };
    hint.setFont (Look::font (13)); hint.setMinimumHorizontalScale (0.8f);
    for (juce::Component* c : { (juce::Component*) &presets, (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &random, (juce::Component*) &save, (juce::Component*) &load, (juce::Component*) &shapes, (juce::Component*) &hint }) add (*c);
    setHint ("Drag an LFO onto any knob to connect it. Option-drag (Alt) a knob to set how much.");
    layoutContent(); selectLfo (0);
    // leave the keyboard to the host, so playing notes from the computer keyboard keeps working
    std::function<void (juce::Component&)> noFocus = [&] (juce::Component& c) { c.setWantsKeyboardFocus (false); c.setMouseClickGrabsKeyboardFocus (false); for (auto* k : c.getChildren()) noFocus (*k); };
    noFocus (*this);
    setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) kW / kH); setResizeLimits (kW * 7 / 10, kH * 7 / 10, kW * 2, kH * 2);
    setSize (kW, kH); startTimerHz (30);
}
Editor::~Editor() { setLookAndFeel (nullptr); }
void Editor::paint (Graphics& g) { g.fillAll (col::paper); }
void Editor::resized() { content.setTransform (juce::AffineTransform::scale ((float) getWidth() / kW)); content.setBounds (0, 0, kW, kH); }
void Editor::setHint (const juce::String& s) { hint.setText (s, juce::dontSendNotification); }

void Editor::layoutContent()
{
    content.setSize (kW, kH);
    // header
    prev.setBounds (282, 12, 26, 28); presets.setBounds (312, 12, 190, 28); next.setBounds (506, 12, 26, 28); random.setBounds (544, 12, 104, 28); save.setBounds (656, 12, 56, 28); load.setBounds (716, 12, 56, 28);
    display.setBounds (14, 54, 706, 158);
    auto row = [this] (std::initializer_list<int> ps, int x, int y, int w, int h) { for (int p : ps) { knob (p).setBounds (x, y, w, h); x += w; } };
    // notches card: 14,222 .. 366 x 176
    row ({ pRate, pPhase, pDelay, pSpread }, 118, 226, 62, 80); choices[0]->setBounds (26, 254, 84, 22); choices[1]->setBounds (26, 280, 84, 22);
    row ({ pFreq, pPinch, pNotches, pStretch, pStack }, 26, 312, 68, 80);
    // feedback card: 390,222 .. 330 x 176
    pad.setBounds (402, 250, 150, 136); row ({ pFbAmount, pFbDelay }, 562, 228, 72, 80);
    toggles[0]->setBounds (562, 326, 70, 24); toggles[1]->setBounds (638, 326, 70, 24); toggles[2]->setBounds (562, 356, 146, 24);
    // output card
    toggles[3]->setBounds (26, 434, 84, 24); row ({ pBandLo, pBandHi }, 116, 410, 60, 76); row ({ pWetGain, pMix, pOutput }, 250, 410, 62, 76);
    choices[2]->setBounds (502, 434, 78, 24); row ({ pTrigThresh, pTrigHold }, 588, 410, 62, 76);
    // LFOs
    for (int i = 0; i < 4; ++i) tabs[(size_t) i]->setBounds (26 + i * 86, 504, 80, 24);
    shapes.setBounds (376, 504, 88, 24); curve.setBounds (26, 534, 438, 122);
    for (auto& c : lfoCtl) { c.mode->setBounds (480, 504, 110, 24); c.trig->setBounds (598, 504, 110, 24); c.rate->setBounds (478, 544, 76, 92); c.offset->setBounds (556, 544, 76, 92); c.smooth->setBounds (634, 544, 76, 92); }
    hint.setBounds (14, 670, 706, 22);
    layoutRack (false);
}
void Editor::layoutRack (bool anim)
{
    auto order = proc.getFxOrder(); int y = 90;
    for (int id : order) { auto& c = *cards[(size_t) id]; Rectangle<int> b (744, y, 310, c.idealHeight()); if (! c.lifted) { if (anim) juce::Desktop::getInstance().getAnimator().animateComponent (&c, b, 1, 140, false, 1, 0); else c.setBounds (b); } y += b.getHeight() + 8; }
}
void Editor::rackDrag (FxCard& card, int y)
{
    card.setTopLeftPosition (card.getX(), juce::jlimit (80, kH - card.getHeight(), y));
    auto o = proc.getFxOrder(); std::vector<int> rest; for (int id : o) if (id != card.id) rest.push_back (id);
    // slot = how many of the other cards' midpoints sit above this card's midpoint
    int yy = 90; size_t slot = 0; const int mid = card.getBounds().getCentreY();
    for (int id : rest) { const int h = cards[(size_t) id]->idealHeight(); if (mid > yy + h / 2 + (slot == 0 ? 0 : 0)) ++slot; yy += h + 8; }
    rest.insert (rest.begin() + (long) juce::jmin (slot, rest.size()), card.id); std::array<int, 4> n { rest[0], rest[1], rest[2], rest[3] };
    if (n != o) { proc.setFxOrder (n); layoutRack (true); }
}
void Editor::rackDrop() { layoutRack (true); setHint ("The rack runs from top to bottom."); }
void Editor::selectLfo (int i)
{
    lfoSel = i;
    for (int l = 0; l < kNumLfos; ++l) { auto& c = lfoCtl[l]; const bool v = l == i; c.rate->setVisible (v); c.mode->setVisible (v); c.trig->setVisible (v); c.offset->setVisible (v); c.smooth->setVisible (v); tabs[(size_t) l]->repaint(); }
    curve.repaint();
}
void Editor::timerCallback()
{
    const int v = proc.version.load();
    if (v != seenVersion) { seenVersion = v; layoutRack (true); refreshPresets(); content.repaint(); }
    const bool d = isDragAndDropActive(); if (d != lfoDragging) { lfoDragging = d; content.repaint(); }
    if (const int t = proc.trigCount.load(); t != seenTrig) { seenTrig = t; trigFlash = 5; }
    if (trigFlash > 0) { --trigFlash; content.repaint (470, 412, 30, 24); }
    display.repaint(); pad.repaint(); curve.repaint(); content.repaint (800, 10, 260, 36);
    // cards repaint their knobs through refresh()
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* n = dynamic_cast<Knob*> (k)) n->refresh(); else walk (*k); } };
    walk (content);
}
void Editor::paintContent (Graphics& g)
{
    // pole mark and name
    { juce::Graphics::ScopedSaveState s (g); juce::Path clip; clip.addRoundedRectangle (16, 11, 14, 30, 6); g.reduceClipRegion (clip); g.fillAll (col::cream);
      for (int i = -2; i < 6; ++i) { const float y = (float) i * 9; juce::Path p; p.addQuadrilateral (14, y + 12, 32, y + 2, 32, y + 7, 14, y + 17); g.setColour (i % 2 ? col::lfo[1] : col::lfo[0]); g.fillPath (p); } }
    g.setColour (col::ink); g.drawRoundedRectangle (16, 11, 14, 30, 6, 1.4f); g.setFont (Look::font (25, true)); g.drawText ("Barberwire", 40, 10, 200, 32, Justification::centredLeft);
    auto meter = [&] (std::atomic<float>& src, float x, const char* name)
    {
        const float db = 20 * std::log10 (src.exchange (0.0f) + 1.0e-6f); Rectangle<float> m (x + 28, 23, 80, 7);
        g.setColour (col::line); g.fillRoundedRectangle (m, 3); g.setColour (db > 0 ? col::lfo[0] : col::lfo[3]); g.fillRoundedRectangle (m.withWidth (m.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 48) / 48)), 3);
        g.setColour (col::faint); g.setFont (Look::font (12)); g.drawText (name, (int) x, 18, 26, 16, Justification::centredLeft);
    };
    meter (proc.inPeak, 812, "In"); meter (proc.outPeak, 940, "Out");
    auto card = [&] (int x, int y, int w, int h, const char* t)
    {
        Rectangle<float> r ((float) x + 0.5f, (float) y + 0.5f, (float) w - 1, (float) h - 1); g.setColour (col::card); g.fillRoundedRectangle (r, 6); g.setColour (col::line); g.drawRoundedRectangle (r, 6, 1);
        if (*t) { g.setColour (col::ink); g.setFont (Look::font (14, true)); g.drawText (t, x + 12, y + 5, 90, 20, Justification::centredLeft); }
    };
    card (14, 222, 366, 176, "Notches"); card (390, 222, 330, 176, "Feedback"); card (14, 406, 426, 84, "Output"); card (450, 406, 270, 84, ""); card (14, 496, 706, 168, "");
    g.setColour (col::ink); g.setFont (Look::font (14, true)); g.drawText ("Trigger", 500, 411, 80, 20, Justification::centredLeft); g.drawText ("Rack", 744, 60, 80, 22, Justification::centredLeft);
    g.setColour (trigFlash > 0 ? col::lfo[0] : col::line); g.fillEllipse (478, 416, 11, 11);
}

// ------------------------------------------------------------------ preset files
void Editor::refreshPresets()
{
    userPresets.clear(); Processor::presetFolder().findChildFiles (userPresets, juce::File::findFiles, false, "*.barberwire"); userPresets.sort();
    presets.clear (juce::dontSendNotification);
    if (! userPresets.isEmpty()) presets.addSectionHeading ("My presets");
    for (int i = 0; i < userPresets.size(); ++i) presets.addItem (userPresets[i].getFileNameWithoutExtension(), 1000 + i);
    presets.addSectionHeading ("Dubstep");
    for (int i = kFirstDubstep; i < proc.getNumPrograms(); ++i) presets.addItem (proc.getProgramName (i), i + 1);
    presets.addSectionHeading ("General");
    for (int i = 0; i < kFirstDubstep; ++i) presets.addItem (proc.getProgramName (i), i + 1);
    int id = 0;
    for (int i = 0; i < userPresets.size(); ++i) if (userPresets[i].getFileNameWithoutExtension() == proc.presetName) id = 1000 + i;
    if (id == 0 && proc.presetName == proc.getProgramName (proc.currentPreset)) id = proc.currentPreset + 1;
    presets.setTextWhenNothingSelected (proc.presetName); presets.setSelectedId (id, juce::dontSendNotification);
}
void Editor::pickPreset (int id)
{
    if (id >= 1000 && id - 1000 < userPresets.size())
    {
        const auto f = userPresets[id - 1000];
        setHint (proc.loadPresetFile (f) ? "Loaded " + f.getFileNameWithoutExtension() + "." : "Couldn't read that preset file.");
    }
    else if (id > 0) proc.setCurrentProgram (id - 1);
    else return;
    proc.updateHostDisplay();
}
void Editor::savePreset()
{
    Processor::presetFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save preset", Processor::presetFolder().getChildFile ("My preset.barberwire"), "*.barberwire");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [safe = juce::Component::SafePointer<Editor> (this)] (const juce::FileChooser& c)
    {
        returnKeyboardToHost();
        if (safe == nullptr || c.getResult() == juce::File()) return; auto f = c.getResult().withFileExtension ("barberwire"); safe->proc.presetName = f.getFileNameWithoutExtension(); ++safe->proc.version; auto x = safe->proc.saveState().createXml();
        safe->setHint (x != nullptr && x->writeTo (f) ? "Saved " + f.getFileNameWithoutExtension() + "." : "Couldn't save the preset there. Try another folder.");
    });
}
void Editor::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Load preset", Processor::presetFolder(), "*.barberwire");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<Editor> (this)] (const juce::FileChooser& c)
    {
        returnKeyboardToHost();
        if (safe == nullptr || c.getResult() == juce::File()) return; 
        if (! safe->proc.loadPresetFile (c.getResult())) { safe->setHint ("That file isn't a Barberwire preset."); return; }
        safe->setHint ("Loaded " + c.getResult().getFileNameWithoutExtension() + ".");
    });
}
}
