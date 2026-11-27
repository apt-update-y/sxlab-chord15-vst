#include "PluginEditor.h"
#include <BinaryData.h>

#include <cmath>

//==============================================================================
namespace
{
    constexpr float panelScale = 1.35f;
    // 3386P travel on the Chord hardware, confirmed by its author.
    constexpr float boardRotaryStart = juce::MathConstants<float>::pi * (7.0f / 6.0f);
    constexpr float boardRotaryEnd = juce::MathConstants<float>::pi * (17.0f / 6.0f);
    constexpr int kX[] = {133, 271, 408}, kY[] = {33, 154, 276};

    constexpr int switchY[] = {105, 234, 84, 161, 237};
    // Bounds of the dark inserts in the Cycles render, at half image resolution.
    const juce::Rectangle<float> switchFaces[] = {
        { 17.0f, 96.5f, 7.5f, 17.0f },
        { 17.0f, 225.5f, 7.5f, 17.0f },
        { 516.5f, 76.5f, 8.0f, 17.0f },
        { 516.5f, 153.0f, 8.0f, 17.0f },
        { 516.5f, 229.5f, 8.0f, 17.0f }
    };
    constexpr float boardWidth = 541.0f, boardHeight = 339.0f;
    constexpr float panelPadding = 12.0f;
    constexpr float footerY = 351.0f, footerHeight = 50.0f;
    constexpr double introHoldMs = 700.0;
    constexpr double introGlitchMs = 300.0;
    constexpr double introDurationMs = introHoldMs + introGlitchMs;

    juce::AffineTransform panelTransform()
    {
        return juce::AffineTransform::translation (panelPadding, panelPadding).scaled (panelScale);
    }

    const juce::Image& boardImage()
    {
        static const auto image = juce::ImageFileFormat::loadFrom (
            BinaryData::boardtop_png, BinaryData::boardtop_pngSize);
        return image;
    }

    constexpr juce::Point<int> ledPixels[] = {
        { 344, 66 }, { 738, 66 }, { 344, 309 }, { 738, 309 },
        { 344, 550 }, { 738, 550 }, { 84, 212 }, { 84, 470 },
        { 998, 172 }, { 998, 325 }, { 998, 478 }
    };
    constexpr int lightTile = 144;
    constexpr int lightColumns = 4;

    void light (juce::Graphics& g, int index, float level)
    {
        if (level <= 0.0f)
            return;

        static const auto atlas = juce::ImageFileFormat::loadFrom (
            BinaryData::boardlights_png, BinaryData::boardlights_pngSize);
        const auto c = ledPixels[index];
        juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (juce::AffineTransform::translation (
            c.x * 0.5f - lightTile * 0.25f, c.y * 0.5f - lightTile * 0.25f));
        g.setOpacity (level);
        g.drawImage (atlas, 0, 0, lightTile / 2, lightTile / 2,
                     index % lightColumns * lightTile, index / lightColumns * lightTile,
                     lightTile, lightTile);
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
    const bool isBoardKnob = slider.getComponentID() == "board-knob";
    const float angle = (sliderPos - 0.5f) * (rotaryEndAngle - rotaryStartAngle);

    const bool isGain = slider.getComponentID() == "gain-knob";
    if ((isBoardKnob || isGain) && boardImage().isValid())
    {
        const auto& image = boardImage();
        juce::Point<float> pivot;
        juce::AffineTransform transform;
        float radius;
        if (isGain)
        {
            const float scale = side / 122.0f;
            // Use the same part of the Cycles render as the UNISON knob.
            transform = juce::AffineTransform::scale (scale)
                .translated (face.getX() - 205.0f * scale, face.getY() - 4.0f * scale);
            pivot = juce::Point<float> (266.5f, 57.0f).transformedBy (transform);
            radius = 41.0f * scale;
            juce::Graphics::ScopedSaveState saved (g);
            juce::Path square;
            square.addRectangle (face);
            g.reduceClipRegion (square);
            g.setOpacity (1.0f);
            g.drawImageTransformed (image, transform);
        }
        else
        {
            // Rotate the inset cap from the same registered render as the background.
            const auto bounds = slider.getBounds();
            const int col = juce::roundToInt ((bounds.getCentreX() / panelScale - panelPadding - kX[0]) / 137.5f);
            const int row = juce::roundToInt ((bounds.getCentreY() / panelScale - panelPadding - kY[0]) / 121.25f);
            constexpr float capX[] = { 133.25f, 270.5f, 407.75f };
            constexpr float capY[] = { 28.5f, 149.75f, 271.0f };
            pivot = { (capX[juce::jlimit (0, 2, col)] + panelPadding) * panelScale - (float) bounds.getX(),
                      (capY[juce::jlimit (0, 2, row)] + panelPadding) * panelScale - (float) bounds.getY() };
            radius = 20.5f * panelScale;
            transform = juce::AffineTransform::scale (boardWidth * panelScale / (float) image.getWidth(),
                                                       boardHeight * panelScale / (float) image.getHeight())
                .translated (panelPadding * panelScale - (float) bounds.getX(),
                             panelPadding * panelScale - (float) bounds.getY());
        }

        juce::Path clip;
        clip.addEllipse (pivot.x - radius, pivot.y - radius, 2 * radius, 2 * radius);
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (clip);
        g.setOpacity (1.0f);
        g.drawImageTransformed (image, transform.rotated (angle, pivot.x, pivot.y));
        return;
    }
    const auto blue = slider.isEnabled() ? juce::Colour (0xff07509b) : juce::Colour (0xff303945);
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
    if (down || highlighted || b.hasKeyboardFocus (false))
    {
        const int index = static_cast<int> (b.getProperties().getWithDefault ("boardSwitch", -1));
        if (! juce::isPositiveAndBelow (index, (int) std::size (switchFaces)))
            return;

        const auto face = switchFaces[index].transformedBy (panelTransform())
            .translated (-(float) b.getX(), -(float) b.getY());
        g.setColour (down ? juce::Colours::black.withAlpha (0.25f)
                          : juce::Colours::white.withAlpha (0.12f));
        g.fillRoundedRectangle (face, 0.45f * panelScale);
    }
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
    setSize (juce::roundToInt ((boardWidth + 2 * panelPadding) * panelScale),
             juce::roundToInt ((footerY + footerHeight + 2 * panelPadding) * panelScale));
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
        s.setComponentID ("board-knob");
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (boardRotaryStart, boardRotaryEnd, true);
        s.onValueChange = [this] { repaint(); };
        addAndMakeVisible (s);
        *atts[i] = std::make_unique<SliderAtt> (apvts, mains[i].id, s);
    }

    // LFO editor: one rate knob and one shape knob, retargeted by the LFO TGT selector
    for (auto* s : { &knobLfoSpd, &knobLfoWf })
    {
        s->setComponentID ("board-knob");
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters (boardRotaryStart, boardRotaryEnd, true);
        s->onValueChange = [this] { repaint(); };
        addAndMakeVisible (*s);
    }

    knobLfoTgt.setComponentID ("board-knob");
    knobLfoTgt.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knobLfoTgt.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knobLfoTgt.setRotaryParameters (boardRotaryStart, boardRotaryEnd, true);
    knobLfoTgt.setRange (1.0, 6.0, 1.0);
    knobLfoTgt.setValue (selectedLfo + 1, juce::dontSendNotification);
    knobLfoTgt.onValueChange = [this]
    {
        setLfoTarget (juce::jlimit (0, 5, (int) std::lround (knobLfoTgt.getValue()) - 1));
    };
    addAndMakeVisible (knobLfoTgt);

    attachLfo (selectedLfo);

    knobGain.setComponentID ("gain-knob");
    knobGain.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knobGain.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knobGain.setRotaryParameters (boardRotaryStart, boardRotaryEnd, true);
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

    // exchange() returns the previous value: false means this is the first editor
    // for this instance, so the boot animation runs once and is skipped on reopen.
    introFinished = proc.introPlayed.exchange (true);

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
    if (! introFinished && introStartMs > 0.0
        && juce::Time::getMillisecondCounterHiRes() - introStartMs >= introDurationMs)
    {
        introFinished = true;
        startTimerHz (20);
    }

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
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff20262f), 0, 0,
                                             juce::Colour (0xff11151c), 0, (float) getHeight(), false));
    g.fillRect (getLocalBounds());
    g.addTransform (panelTransform());

    g.setColour (juce::Colours::black.withAlpha (0.38f));
    g.fillRoundedRectangle (-1, 2, boardWidth + 2, boardHeight + 3, 20);
    g.setOpacity (1.0f);
    {
        juce::Graphics::ScopedSaveState saved (g);
        // Skip the exposed hardware highlights in the first two render pixels.
        g.reduceClipRegion (0, 1, (int) boardWidth, (int) boardHeight - 1);
        g.drawImage (boardImage(), juce::Rectangle<float> (0, 0, boardWidth, boardHeight),
                     juce::RectanglePlacement::stretchToFit);
    }

    const juce::Rectangle<float> footer (0, footerY, boardWidth, footerHeight);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b222c), 0, footerY,
                                             juce::Colour (0xff151a22), 0, footer.getBottom(), false));
    g.fillRoundedRectangle (footer, 8.0f);
    g.setColour (juce::Colour (0xff303946));
    g.drawRoundedRectangle (footer.reduced (0.5f), 8.0f, 1.0f);
    for (const float x : { 182.0f, 420.0f })
        g.drawVerticalLine ((int) x, footerY + 9.0f, footer.getBottom() - 9.0f);

    auto readout = [&g, this] (const juce::String& title, const juce::String& value, int x, int width)
    {
        g.setColour (juce::Colour (0xff8ea0b4));
        g.setFont (lnf.mono (9.0f, juce::Font::bold));
        g.drawText (title, x, 360, width, 12, juce::Justification::centredLeft, false);
        g.setColour (juce::Colour (0xffdfe9f4));
        g.setFont (lnf.mono (13.0f, juce::Font::bold));
        g.drawText (value, x, 374, width, 16, juce::Justification::centredLeft, false);
    };
    readout ("LFO SPEED", rateText (knobLfoSpd.getValue()), 199, 101);
    readout ("LFO TARGET", valueText (knobLfoTgt), 305, 105);
    readout ("GAIN", valueText (knobGain), 475, 60);
}

void Chord15Editor::paintOverChildren (juce::Graphics& g)
{
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (panelTransform());
        g.reduceClipRegion (0, 0, (int) boardWidth, (int) boardHeight);
        for (int row = 0; row < 3; ++row)
            for (int side = 0; side < 2; ++side)
            {
                const int target = side == 0 ? 2 - row : 3 + row;
                const float level = (2048.0f + (float) proc.lfoLedLevels[(size_t) target].load()) / 4096.0f;
                light (g, row * 2 + side, juce::jlimit (0.0f, 1.0f, level));
            }

        light (g, 6, syncBtn.getToggleState() ? 1.0f : 0.0f);
        light (g, 7, droneBtn.getToggleState() ? 1.0f : 0.0f);
        for (int i = 0; i < 3; ++i)
            light (g, 8 + i, engineBtn[i].getToggleState() ? 1.0f : 0.0f);
    }

    if (! introFinished)
        paintIntro (g);
}

void Chord15Editor::paintIntro (juce::Graphics& g)
{
    static const auto logo = []
    {
        const auto image = juce::ImageFileFormat::loadFrom (
            BinaryData::sxlabwhitepd_png, BinaryData::sxlabwhitepd_pngSize);
        return image.isValid() ? image.getClippedImage ({ 234, 29, 1220, 898 }) : juce::Image {};
    }();
    if (! logo.isValid())
    {
        introFinished = true;
        return;
    }

    const double now = juce::Time::getMillisecondCounterHiRes();
    if (introStartMs == 0.0)
    {
        introStartMs = now;
        startTimerHz (60);
    }

    const float elapsed = static_cast<float> (now - introStartMs);
    const float glitch = juce::jlimit (0.0f, 1.0f,
        (elapsed - static_cast<float> (introHoldMs)) / static_cast<float> (introGlitchMs));
    const float opacity = 1.0f - glitch;
    const auto bounds = getLocalBounds().toFloat();
    const auto centre = bounds.getCentre();

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff253245).withAlpha (opacity), centre,
        juce::Colour (0xff10151e).withAlpha (opacity), bounds.getBottomRight(), true));
    g.fillRect (bounds);

    const float width = bounds.getWidth() * 0.30f;
    const float height = width * (float) logo.getHeight() / (float) logo.getWidth();
    const juce::Rectangle<float> logoBounds (centre.x - width / 2, centre.y - height / 2, width, height);
    if (glitch <= 0.0f)
    {
        g.setOpacity (1.0f);
        g.drawImage (logo, logoBounds);
        return;
    }

    // Keep the image at its original scale. Each band shifts and drops out on its own frame.
    const int frame = static_cast<int> (glitch * 10.0f);
    constexpr int bandCount = 13;
    const float bandHeight = height / bandCount;
    for (int band = 0; band < bandCount; ++band)
    {
        const int order = (band * 7) % bandCount;
        const float cutoff = 0.20f + 0.80f * (float) order / (bandCount - 1);
        if (glitch >= cutoff)
            continue;

        const int step = ((band * 11 + frame * 13) % 17) - 8;
        const float shift = (float) step * (1.5f + 3.0f * glitch);
        const float y = logoBounds.getY() + (float) band * bandHeight;
        const int top = juce::roundToInt (y);
        const int bottom = juce::roundToInt (y + bandHeight);
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (0, top, getWidth(), bottom - top);
        g.setOpacity (0.16f * opacity);
        g.drawImage (logo, logoBounds.translated (shift - 5.0f, 0));
        g.setOpacity (opacity);
        g.drawImage (logo, logoBounds.translated (shift, 0));
    }
}

void Chord15Editor::resized()
{
    auto place = [] (juce::Component& c,int x,int y,int w,int h)
    {
        c.setBounds (juce::Rectangle<float> ((float)x,(float)y,(float)w,(float)h)
                     .transformedBy (panelTransform()).toNearestInt());
    };
    juce::Slider* knobs[] = {&knobUnison,&knobLfoSpd,&knobShape,&knobFine,&knobLfoTgt,&knobChord,
                             &knobCoarse,&knobLfoWf,&knobSpread};
    for (int i=0; i<9; ++i)
        place (*knobs[i],kX[i%3]-34,kY[i/3]-34,68,68);
    juce::Button* switches[] = { &syncBtn, &droneBtn, &engineBtn[0], &engineBtn[1], &engineBtn[2] };
    for (int i = 0; i < 5; ++i)
    {
        switches[i]->getProperties().set ("boardSwitch", i);
        place (*switches[i], i < 2 ? 9 : 509, switchY[i] - 28, 24, 56);
    }
    place (presetsBtn, 12, 364, 74, 24);
    place (hardwareBtn, 93, 364, 76, 24);
    place (knobGain, 432, 358, 36, 36);
}
