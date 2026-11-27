#include "PluginEditor.h"

#include <cmath>

//==============================================================================
namespace
{
    constexpr float panelScale = 1.35f;
    constexpr int kX[] = {132, 272, 410}, kY[] = {40, 163, 284};

    constexpr int switchY[] = {113,244,92,169,245};

    void lamp (juce::Graphics& g, float x, float y, float power)
    {
        g.setColour (juce::Colour (0xff54545a));
        g.fillRoundedRectangle (x-5, y-9, 10, 18, 1.5f);
        g.setColour (juce::Colour (0xff343338));
        g.fillRect (x-4, y-6, 8.0f, 12.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::floralwhite.withAlpha (power * 0.85f),
            x,y, juce::Colours::transparentWhite, x+13,y,true));
        g.fillEllipse (x-13,y-13,26,26);
        g.setColour (juce::Colour (0xff69686a).interpolatedWith (juce::Colours::white, std::sqrt (power)));
        g.fillRoundedRectangle (x-3.6f,y-4,7.2f,8,1.8f);
    }

}

//==============================================================================
Chord15LookAndFeel::Chord15LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, c15c::bg);
    setColour (juce::Label::textColourId, c15c::bright);
    setColour (juce::Slider::textBoxTextColourId, c15c::bright);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ToggleButton::textColourId, c15c::bright);
    setColour (juce::ComboBox::backgroundColourId, c15c::panel);
}

juce::Font Chord15LookAndFeel::mono (float height, int style) const
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, style));
}

juce::Font Chord15LookAndFeel::getTextButtonFont (juce::TextButton&, int height)
{
    return mono (juce::jmin (12.0f, (float) height * 0.55f), juce::Font::bold);
}

void Chord15LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float rotaryStartAngle,
                                           float rotaryEndAngle, juce::Slider& slider)
{
    const auto c = juce::Rectangle<int> (x, y, width, height).toFloat().getCentre();
    const float side = juce::jmin ((float) width, (float) height) - 8.0f;
    const auto face = juce::Rectangle<float> (c.x - side / 2, c.y - side / 2, side, side);
    const auto blue = slider.isEnabled() ? juce::Colour (0xff07509b) : juce::Colour (0xff303945);
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillRoundedRectangle (face.translated (4.0f, 5.0f), 4.0f);
    g.setGradientFill (juce::ColourGradient (blue.brighter (0.22f), face.getTopLeft(),
                                           blue.darker (0.55f), face.getBottomRight(), false));
    g.fillRoundedRectangle (face, 3.0f);
    g.setColour (juce::Colour (0xff153c69));
    g.drawRoundedRectangle (face.reduced (1.5f), 3.0f, 2.0f);
    g.setColour (juce::Colour (0xff002d64).withAlpha (0.42f));
    g.fillEllipse (face.reduced (10.0f));
    g.setColour (juce::Colour (0xff3986c2).withAlpha (0.5f));
    g.drawEllipse (face.reduced (11.0f), 2.0f);

    // The raised arrow is the hardware's pointer; rotate it with the parameter.
    juce::Path arrow;
    arrow.startNewSubPath (0.0f, -36.0f);
    arrow.lineTo (-13.0f, -15.0f);
    arrow.lineTo (-5.0f, -15.0f);
    arrow.lineTo (-5.0f, 27.0f);
    arrow.lineTo (5.0f, 27.0f);
    arrow.lineTo (5.0f, -15.0f);
    arrow.lineTo (13.0f, -15.0f);
    arrow.closeSubPath();
    const float angle = (sliderPos - 0.5f) * (rotaryEndAngle - rotaryStartAngle) * 0.55f;
    arrow.applyTransform (juce::AffineTransform::scale (side / 102.0f).rotated (angle).translated (c.x, c.y));
    g.setColour (juce::Colour (0xff001b41).withAlpha (0.65f));
    g.fillPath (arrow, juce::AffineTransform::translation (2.0f, 3.0f));
    g.setColour (juce::Colour (0xff063b7d));
    g.fillPath (arrow);
}

void Chord15LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b,
                                               const juce::Colour&, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat();
    if (b.getComponentID() == "menu-button")
    {
        g.setColour (juce::Colour (down ? 0xff24262b : 0xff15171b));
        g.fillRoundedRectangle (r.reduced (0.5f), 3.0f);
        g.setColour (juce::Colour (highlighted || b.hasKeyboardFocus (false) ? 0xff73757b : 0xff37393f));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        return;
    }
    g.setColour (juce::Colour (highlighted ? 0xff86858a : 0xff626166));
    g.fillRoundedRectangle (r, 9 * panelScale);
    const auto well = r.reduced (4 * panelScale, 11 * panelScale);
    g.setColour (juce::Colour (0xff26272a));
    g.fillRoundedRectangle (well, 4 * panelScale);
    g.setColour (juce::Colour (down ? 0xff38373b : 0xff535257));
    g.fillRect (well.reduced (panelScale, 6 * panelScale).translated (0, down ? 2 * panelScale : 0));
}

void Chord15LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool highlighted, bool)
{
    if (button.getComponentID() == "menu-button")
    {
        g.setColour (highlighted ? c15c::bright : juce::Colour (0xffb9b8b9));
        g.setFont (mono (11.0f, juce::Font::bold));
        g.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred);
    }
}

//==============================================================================
Chord15Editor::Chord15Editor (Chord15Processor& p)
    : AudioProcessorEditor (&p), proc (p), apvts (p.apvts)
{
    setLookAndFeel (&lnf);
    setSize (730, 529);
    setResizable (false, false);

    struct Main { juce::Slider* s; const char* id; };
    const Main mains[6] = { { &knobFine,   "fine"   },
                            { &knobCoarse, "coarse" },
                            { &knobUnison, "unison" },
                            { &knobShape,  "shape"  },
                            { &knobChord,  "chord"  },
                            { &knobSpread, "spread" } };

    std::unique_ptr<SliderAtt>* atts[6] = { &fineAtt, &coarseAtt, &unisonAtt,
                                            &shapeAtt, &chordAtt, &spreadAtt };

    for (int i = 0; i < 6; ++i)
    {
        auto& s = *mains[i].s;
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                               juce::MathConstants<float>::pi * 2.75f, true);
        s.onValueChange = [this] { repaint(); };
        addAndMakeVisible (s);
        *atts[i] = std::make_unique<SliderAtt> (apvts, mains[i].id, s);
    }

    // LFO editor: one rate knob and one shape knob, retargeted by the LFO TGT selector
    for (auto* s : { &knobLfoSpd, &knobLfoWf })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
        s->onValueChange = [this] { repaint(); };
        addAndMakeVisible (*s);
    }

    knobLfoTgt.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knobLfoTgt.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knobLfoTgt.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                    juce::MathConstants<float>::pi * 2.75f, true);
    knobLfoTgt.setRange (1.0, 6.0, 1.0);
    knobLfoTgt.setValue (selectedLfo + 1, juce::dontSendNotification);
    knobLfoTgt.onValueChange = [this]
    {
        setLfoTarget (juce::jlimit (0, 5, (int) std::lround (knobLfoTgt.getValue()) - 1));
    };
    addAndMakeVisible (knobLfoTgt);

    attachLfo (selectedLfo);

    knobGain.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knobGain.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knobGain.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                  juce::MathConstants<float>::pi * 2.75f, true);
    knobGain.onValueChange = [this] { repaint(); };
    addAndMakeVisible (knobGain);
    gainAtt = std::make_unique<SliderAtt> (apvts, "gain", knobGain);

    for (int i = 0; i < 3; ++i)
    {
        engineBtn[i].setClickingTogglesState (false);
        engineBtn[i].onClick = [this, i]
        {
            if (auto* param = apvts.getParameter ("engine"))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 ((float) i));
                param->endChangeGesture();
            }
        };
        addAndMakeVisible (engineBtn[i]);
    }

    droneBtn.setClickingTogglesState (true);
    addAndMakeVisible (droneBtn);
    droneAtt = std::make_unique<BtnAtt> (apvts, "drone", droneBtn);

    syncBtn.setClickingTogglesState (true);
    addAndMakeVisible (syncBtn);
    syncAtt = std::make_unique<BtnAtt> (apvts, "sync", syncBtn);

    presetsBtn.setComponentID ("menu-button");
    presetsBtn.onClick = [this, editor = juce::Component::SafePointer<Chord15Editor> (this)]
    {
        juce::PopupMenu menu;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
            menu.addItem (i + 1, proc.getProgramName (i), true, i == proc.getCurrentProgram());

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetsBtn),
            [editor] (int item)
            {
                if (editor != nullptr && item > 0)
                    editor->proc.setCurrentProgram (item - 1);
            });
    };
    addAndMakeVisible (presetsBtn);
    hardwareBtn.setComponentID ("menu-button");
    hardwareBtn.onClick = [this, editor = juce::Component::SafePointer<Chord15Editor> (this)]
    {
        static const char* ids[] = { "square_shape", "alternate_tuning", "fine_lfo_hp" };
        static const char* labels[] = { "M1: Square / PWM shape",
                                        "M2: Alternate Scale Arp tuning", "Drone: Fine LFO high-pass" };
        juce::PopupMenu menu;
        menu.addSectionHeader ("Hardware startup modes");
        for (int i = 0; i < 3; ++i)
            menu.addItem (i + 1, labels[i], true, apvts.getRawParameterValue (ids[i])->load() > 0.5f);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&hardwareBtn),
            [editor] (int item)
            {
                if (editor == nullptr || item < 1 || item > 3)
                    return;

                auto* parameter = editor->apvts.getParameter (ids[item - 1]);
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (parameter->getValue() > 0.5f ? 0.0f : 1.0f);
                parameter->endChangeGesture();
            });
    };
    addAndMakeVisible (hardwareBtn);
    resized();

    startTimerHz (20);
    timerCallback();
}

Chord15Editor::~Chord15Editor()
{
    setLookAndFeel (nullptr);
}

void Chord15Editor::attachLfo (int index)
{
    lfoSpdAtt.reset();
    lfoWfAtt.reset();

    const auto n = juce::String (index + 1);
    lfoSpdAtt = std::make_unique<SliderAtt> (apvts, "lfo" + n + "_rate", knobLfoSpd);
    lfoWfAtt  = std::make_unique<SliderAtt> (apvts, "lfo" + n + "_wf",   knobLfoWf);
}

void Chord15Editor::setLfoTarget (int index)
{
    if (index == selectedLfo)
        return;

    selectedLfo = index;
    attachLfo (selectedLfo);
    repaint();
}

juce::String Chord15Editor::rateText (double value) const
{
    if (! syncOn)
        return juce::String (juce::roundToInt (value * 100.0)) + "%";

    // the same eight steps the firmware gets from (rate >> 9)
    static const char* divisions[8] = { "4 BARS", "2 BARS", "1 BAR", "1/2",
                                        "1/4", "1/8", "1/16", "1/32" };
    int idx = (int) ((value * 4095.0) / 512.0);
    idx = juce::jlimit (0, 7, idx);
    return divisions[idx];
}

juce::String Chord15Editor::valueText (const juce::Slider& s) const
{
    const auto v = s.getValue();

    if (&s == &knobLfoSpd) return rateText (v);
    if (&s == &knobLfoTgt)
    {
        static const char* targets[6] = { "COARSE", "FINE", "UNISON",
                                           "SHAPE", "CHORD", "SPREAD" };
        return targets[juce::jlimit (0, 5, (int) std::lround (v) - 1)];
    }
    if (&s == &knobGain)   return juce::String (v, 1) + " dB";

    return juce::String (juce::roundToInt (v * 100.0));
}

void Chord15Editor::timerCallback()
{
    const int engine = (int) std::lround (apvts.getRawParameterValue ("engine")->load());

    if (engine != lastEngine)
    {
        lastEngine = engine;
        for (int i = 0; i < 3; ++i)
            engineBtn[i].setToggleState (i == engine, juce::dontSendNotification);
    }

    const bool syncNow = apvts.getRawParameterValue ("sync")->load() > 0.5f;
    if (syncNow != syncOn)
    {
        syncOn = syncNow;
        repaint();
    }

    // the captions are painted by the editor, so follow automated knob moves too
    const juce::Slider* all[10] = { &knobUnison, &knobFine, &knobCoarse, &knobShape,
                                    &knobChord, &knobSpread, &knobLfoSpd, &knobLfoTgt,
                                    &knobLfoWf, &knobGain };

    for (size_t i = 0; i < 10; ++i)
    {
        const auto v = all[i]->getValue();
        if (v != lastVals[i])
        {
            lastVals[i] = v;
            repaint();
        }
    }

    repaint(); // LFO LEDs follow the audio engine even when parameters are stationary.
}

//==============================================================================
void Chord15Editor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff121419));
    g.addTransform (juce::AffineTransform::scale (panelScale));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1c1d22),0,0,
                                             juce::Colour (0xff090a0d),530,348,false));
    g.fillRoundedRectangle (0,1,541,346,19);
    for (int y : {34,320})
        for (int x : {26,514})
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff98989b),(float)x-15,(float)y-20,
                juce::Colour (0xff47474b),(float)x+18,(float)y+18,false));
            g.fillEllipse ((float)x-24,(float)y-24,48,48);
            g.setColour (juce::Colour (0xff08090a));
            g.fillEllipse ((float)x-17,(float)y-17,34,34);
        }

    juce::Path routes;
    routes.startNewSubPath (172,40); routes.cubicTo (193,40,202,48,202,72);
    routes.lineTo (202,98); routes.quadraticTo (202,131,236,133);
    routes.startNewSubPath (172,163); routes.lineTo (236,163);
    routes.startNewSubPath (172,284); routes.cubicTo (195,284,202,273,202,250);
    routes.lineTo (202,224); routes.quadraticTo (202,190,236,190);
    g.setColour (juce::Colour (0xffb1afb0));
    g.strokePath (routes, juce::PathStrokeType (1.8f));
    g.strokePath (routes, juce::PathStrokeType (1.8f),
                  juce::AffineTransform::scale (-1,1).translated (542,0));

    auto label = [&g] (const juce::String& t, float x, float y, float h, float rotation = 0.0f)
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (rotation).translated (x,y));
        juce::Font f (juce::FontOptions (h,juce::Font::bold));
        f.setHorizontalScale (0.70f);
        g.setFont (f);
        g.setColour (juce::Colour (0xffb9b8b9));
        g.drawText (t,-39,-11,78,22,juce::Justification::centred,false);
    };
    const char* names[] = {"UNISON","LFO SPD","SHAPE","FINE","LFO TGT","CHORD","COARSE","LFO WF","SPREAD"};
    for (int row=0; row<3; ++row)
    {
        for (int col=0; col<3; ++col)
            label (row == 0 && col == 1 ? "SPD " + rateText (knobLfoSpd.getValue())
                                         : juce::String (names[row*3+col]), (float)kX[col], (float)kY[row]+43, 18);
        for (int side=0; side<2; ++side)
        {
            int target = side==0 ? 2-row : 3+row;
            float level = (2048.0f + (float)proc.lfoLedLevels[(size_t)target].load()) / 4096.0f;
            lamp (g,side==0 ? 172.0f : 370.0f,(float)kY[row],juce::jlimit (0.0f,1.0f,level));
        }
    }
    g.setColour (juce::Colour (0xffa3a3a5));
    g.drawRect (250,95,42,34,1); g.drawLine (250,120,292,120);
    label ("SX",271,108,24); label ("L A B",271,125,9);
    juce::Path marks;
    marks.startNewSubPath (230,314); marks.lineTo (230,254); marks.quadraticTo (230,242,244,242); marks.lineTo (268,242);
    marks.startNewSubPath (274,242); marks.lineTo (300,242); marks.quadraticTo (312,242,312,254); marks.lineTo (312,278);
    marks.startNewSubPath (318,295); marks.lineTo (318,286); marks.lineTo (326,286); marks.lineTo (326,295); marks.lineTo (336,295);
    marks.startNewSubPath (356,80); marks.lineTo (361,85); marks.lineTo (369,76); marks.lineTo (373,79);
    marks.startNewSubPath (449,84); marks.lineTo (456,76); marks.lineTo (456,84); marks.lineTo (466,75); marks.lineTo (466,84);
    marks.startNewSubPath (205,319); marks.lineTo (210,324); marks.lineTo (217,316); marks.lineTo (222,320);
    g.strokePath (marks,juce::PathStrokeType (1.5f)); label ("SH",327,318,13);

    const char* legends[] = {"SYNC","DRONE","M1","M2","M3"};
    for (int i=0; i<5; ++i)
    {
        bool left = i<2;
        const float y = (float)switchY[i];
        const bool lit = left ? (i == 0 ? syncBtn : droneBtn).getToggleState()
                              : engineBtn[i - 2].getToggleState();
        lamp (g,left ? 40.0f : 501.0f,y,lit ? 1.0f : 0.0f);
        label (legends[i],left ? 56.0f : 486.0f,y,13,-juce::MathConstants<float>::halfPi);
    }
    label ("SETTINGS",19,177,12,-juce::MathConstants<float>::halfPi);
    label ("CHORD",477,92,10,-juce::MathConstants<float>::halfPi);
    label ("CHORD ARP",477,169,10,-juce::MathConstants<float>::halfPi);
    label ("SCALE ARP",477,245,10,-juce::MathConstants<float>::halfPi);
    label ("LFO: " + valueText (knobLfoTgt),386,371,15);
    label (valueText (knobGain),507,371,14);
}

void Chord15Editor::resized()
{
    auto place = [] (juce::Component& c,int x,int y,int w,int h)
    {
        c.setBounds (juce::Rectangle<float> ((float)x,(float)y,(float)w,(float)h)
                     .transformedBy (juce::AffineTransform::scale (panelScale)).toNearestInt());
    };
    juce::Slider* knobs[] = {&knobUnison,&knobLfoSpd,&knobShape,&knobFine,&knobLfoTgt,&knobChord,
                             &knobCoarse,&knobLfoWf,&knobSpread};
    for (int i=0; i<9; ++i)
        place (*knobs[i],kX[i%3]-34,kY[i/3]-34,68,68);
    for (int i=0; i<3; ++i)
        place (engineBtn[i],514,switchY[i+2]-28,20,56);
    place (droneBtn,9,switchY[1]-28,20,56);
    place (syncBtn,9,switchY[0]-28,20,56);
    place (presetsBtn, 9, 359, 74, 24);
    place (hardwareBtn, 90, 359, 76, 24);
    place (knobGain,440,353,36,36);
}
