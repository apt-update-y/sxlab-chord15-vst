#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <array>

#include "PluginProcessor.h"

// Panel colours: black face, white silkscreen, one blue accent on pointers and
// LEDs, the way the SxLab Chord enclosure is printed.
namespace c15c
{
    const juce::Colour bg     { 0xff1a1d21 };
    const juce::Colour panel  { 0xff111417 };
    const juce::Colour rim    { 0xff3a3f47 };
    const juce::Colour silk   { 0xff3a3f47 };
    const juce::Colour bright { 0xffe8e8e8 };
    const juce::Colour dim    { 0xff6f7680 };
    const juce::Colour faint  { 0xff555b64 };
    const juce::Colour blue   { 0xff4b8fd1 };
}

class Chord15LookAndFeel : public juce::LookAndFeel_V4
{
public:
    Chord15LookAndFeel();

    juce::Font mono (float height, int style = juce::Font::plain) const;

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;

    juce::Font getTextButtonFont (juce::TextButton&, int height) override;
};

class Chord15Editor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit Chord15Editor (Chord15Processor&);
    ~Chord15Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;

private:
    void timerCallback() override;
    void paintIntro (juce::Graphics&);
    double introStartMs = 0.0;
    bool introFinished = false;

    void attachLfo (int index);
    void setLfoTarget (int index);

    juce::String valueText (const juce::Slider&) const;
    juce::String rateText (double value) const;

    Chord15Processor& proc;
    juce::AudioProcessorValueTreeState& apvts;
    Chord15LookAndFeel lnf;

    juce::Slider knobUnison, knobFine, knobCoarse, knobShape, knobChord, knobSpread;
    juce::Slider knobLfoSpd, knobLfoTgt, knobLfoWf, knobGain;

    juce::TextButton engineBtn[3] { juce::TextButton ("CHORD"),
                                    juce::TextButton ("CHORD ARP"),
                                    juce::TextButton ("SCALE ARP") };
    juce::TextButton droneBtn { "DRONE" }, syncBtn { "SYNC" };

    juce::TextButton presetsBtn { "PRESETS" }, hardwareBtn { "HARDWARE" };

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BtnAtt    = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAtt> unisonAtt, fineAtt, coarseAtt, shapeAtt, chordAtt, spreadAtt, gainAtt;
    std::unique_ptr<SliderAtt> lfoSpdAtt, lfoWfAtt;
    std::unique_ptr<BtnAtt> droneAtt, syncAtt;

    std::array<double, 10> lastVals {};
    int  selectedLfo = 3;       // 0-based; the hardware boots on LFO 4
    bool syncOn      = false;
    int  lastEngine  = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Chord15Editor)
};
