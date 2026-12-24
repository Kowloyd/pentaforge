#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace penta
{
namespace colours
{
const juce::Colour background { 0xff131517 }, panel { 0xff1e2124 }, panelEdge { 0xff33383d },
                   well { 0xff0b0d0e }, track { 0xff3a4046 }, text { 0xffeef1f3 }, dim { 0xffa3adb5 },
                   petrol { 0xff1296a8 }, petrolBright { 0xff3fd0e0 }, petrolDark { 0xff0d4a55 },
                   amber { 0xffc98a1e }, amberBright { 0xffffc14d }, amberDark { 0xff5a3d0c }, warn { 0xffff5a45 };
}

/** Accent colours are inherited, so a whole page takes on its layer's colour. */
enum AccentIds { accentId = 0x70e0001, accentBrightId, accentDarkId };
void setLayerAccent (juce::Component&, int layer);

juce::Font font (float height, bool bold = false);

class PentaLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PentaLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (17.0f); }
    juce::Font getPopupMenuFont() override                { return font (17.0f); }
    juce::Font getLabelFont (juce::Label& l) override     { return l.getFont(); }
    juce::Label* createSliderTextBox (juce::Slider&) override;
};
}
