#pragma once
#include "Processor.h"

namespace bw
{
namespace col
{
const juce::Colour paper { 0xffece6d8 }, card { 0xfff7f3e9 }, line { 0xffcfc6b2 }, ink { 0xff1c2430 }, faint { 0xff6d6a60 }, screen { 0xff18202b }, grid { 0xff2f3a49 }, cream { 0xfff3ecdc };
const juce::Colour lfo[4] { juce::Colour (0xffc93a31), juce::Colour (0xff2b62b5), juce::Colour (0xffb97a08), juce::Colour (0xff23795a) };
const juce::Colour lfoLight[4] { juce::Colour (0xffff7a6e), juce::Colour (0xff7fb0ff), juce::Colour (0xfff2b84a), juce::Colour (0xff62cfa3) };
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    static juce::Font font (float size, bool bold = false);
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (12.5f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
};

class Editor;

/** Rotary control that doubles as a drop target for LFO connections. */
class Knob : public juce::Slider, public juce::DragAndDropTarget
{
public:
    Knob (Editor&, int param);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override { juce::Slider::mouseExit (e); repaint(); }
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { over = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { over = false; repaint(); }
    void itemDropped (const SourceDetails&) override;
    void refresh();
    const int param;
private:
    Editor& ed; juce::AudioProcessorValueTreeState::SliderAttachment att;
    bool over = false, modDrag = false; float modStart = 0, lastLive = -1;
};

class Choice : public juce::ComboBox
{
public:
    Choice (Editor&, int param);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

class Toggle : public juce::ToggleButton
{
public:
    Toggle (Editor&, int param, const juce::String& text = {});
private:
    juce::AudioProcessorValueTreeState::ButtonAttachment att;
};

class Display : public juce::Component
{
public:
    explicit Display (Editor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
private:
    Editor& ed;
};

class XYPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit XYPad (Editor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    juce::Point<float> pos (float a, float d) const;
    Editor& ed;
};

class CurveEditor : public juce::Component
{
public:
    explicit CurveEditor (Editor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hot = hotSeg = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (9); }
    juce::Point<float> toScreen (float x, float y) const { auto a = area(); return { a.getX() + x * a.getWidth(), a.getBottom() - y * a.getHeight() }; }
    int pointAt (juce::Point<float>) const;
    int segmentAt (juce::Point<float>) const;
    Editor& ed; int hot = -1, hotSeg = -1, dragPt = -1, dragSeg = -1; float startTension = 0;
};

/** LFO selector tab; drag it onto any knob to connect it. */
class LfoTab : public juce::Component
{
public:
    LfoTab (Editor& e, int i) : ed (e), index (i) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); setTitle ("LFO " + juce::String (i + 1)); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    Editor& ed; int index;
};

class FxCard : public juce::Component
{
public:
    FxCard (Editor&, int id);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int idealHeight() const { return id == fxOtt ? 164 : 96; }
    const int id; bool lifted = false;
private:
    Editor& ed; std::unique_ptr<Toggle> on; std::vector<std::unique_ptr<Choice>> choices; std::vector<std::unique_ptr<Knob>> knobs;
    int grabY = 0;
};

class Editor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    void selectLfo (int);
    void rackDrag (FxCard&, int y);
    void rackDrop();
    void setHint (const juce::String&);
    float value (int p) const { return proc.live[(size_t) p].load (std::memory_order_relaxed); }

    Processor& proc; int lfoSel = 0; bool lfoDragging = false;
private:
    void timerCallback() override;
    void layoutRack (bool animate);
    void layoutContent();
    void refreshPresets();
    void pickPreset (int id);
    juce::Array<juce::File> userPresets;
    void savePreset(); void loadPreset();
    Knob& knob (int p);

    Look look;
    struct Content : juce::Component { Editor& e; explicit Content (Editor& x) : e (x) {} void paint (juce::Graphics& g) override { e.paintContent (g); } } content { *this };
    void paintContent (juce::Graphics&);
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<std::unique_ptr<Choice>> choices;
    std::vector<std::unique_ptr<FxCard>> cards;
    std::vector<std::unique_ptr<LfoTab>> tabs;
    struct LfoControls { std::unique_ptr<Knob> rate, offset, smooth; std::unique_ptr<Choice> mode, trig; };
    LfoControls lfoCtl[kNumLfos];
    Display display { *this }; XYPad pad { *this }; CurveEditor curve { *this };
    juce::ComboBox presets, shapes; juce::TextButton prev { "<" }, next { ">" }, random { "Randomize" }, save { "Save" }, load { "Load" };
    juce::Label hint; juce::TooltipWindow tips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    int seenVersion = -1, seenTrig = 0, trigFlash = 0; std::array<int, 4> dragOrder {};
    friend struct Content;
};
constexpr int kW = 1080, kH = 700;
}
