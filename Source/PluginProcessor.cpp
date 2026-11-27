#include "PluginProcessor.h"
#include "PluginEditor.h"

// Defaults are the hardware's factory preset M1 (FW-Main/Src/main.c, eeprom_defaults),
// so the plugin sounds like the box out of the box.
static const float kDefaultFine   = 2197.0f / 4095.0f;
static const float kDefaultCoarse = 2120.0f / 4095.0f;
static const float kDefaultUnison = 2453.0f / 4095.0f;
static const float kDefaultShape  = 1912.0f / 4095.0f;
static const float kDefaultChord  = 3601.0f / 4095.0f;
static const float kDefaultSpread = 2662.0f / 4095.0f;

static juce::String lfoId (int i, const char* what)
{
    return "lfo" + juce::String (i + 1) + "_" + what;
}

namespace
{
    struct Preset
    {
        const char* name;
        std::initializer_list<std::pair<const char*, float>> settings;
    };

    const Preset presets[] = {
        { "Hardware M1", {{ "drone", 1 }} },
        { "Velvet Ninth", {{ "fine", .50f }, { "unison", .555f }, { "shape", .24f },
                           { "chord", .94f }, { "spread", .75f }, { "lfo4_rate", .18f },
                           { "lfo4_wf", .39f }, { "lfo5_wf", .50f }, { "lfo6_wf", .50f },
                           { "gain", -3 }} },
        { "Pocket Sub", {{ "fine", .50f }, { "unison", .51f }, { "shape", .14f },
                         { "chord", .06f }, { "spread", .25f }, { "lfo4_wf", .50f },
                         { "lfo5_wf", .50f }, { "lfo6_wf", .50f }, { "gain", -4 }} },
        { "Midnight Stab", {{ "fine", .50f }, { "unison", .515f }, { "shape", .70f },
                                { "chord", .81f }, { "spread", .58f }, { "lfo4_wf", .50f },
                                { "lfo5_wf", .50f }, { "lfo6_wf", .50f }, { "gain", -3 }} },
        { "Neon Fifths", {{ "engine", 1 }, { "sync", 1 }, { "fine", .50f }, { "unison", .52f },
                          { "shape", .63f }, { "chord", .19f }, { "spread", .25f },
                          { "lfo4_rate", .31f }, { "lfo4_wf", .41f }, { "lfo5_wf", .50f },
                          { "lfo6_rate", .56f }, { "lfo6_wf", .70f }, { "gain", 0 }} },
        { "Amber Steps", {{ "engine", 2 }, { "sync", 1 }, { "fine", .50f }, { "unison", .62f },
                          { "shape", .35f }, { "chord", .83f }, { "spread", .48f },
                          { "lfo4_rate", .18f }, { "lfo4_wf", .32f }, { "lfo5_wf", .50f },
                          { "lfo6_rate", .31f }, { "lfo6_wf", .24f }, { "gain", 1 }} },
        { "Slow Horizon", {{ "drone", 1 }, { "fine", .50f }, { "coarse", .02f },
                           { "unison", .61f }, { "shape", .42f }, { "chord", .19f },
                           { "spread", .58f }, { "lfo4_rate", .15f }, { "lfo4_wf", .20f },
                           { "lfo5_wf", .50f }, { "lfo6_rate", .12f }, { "lfo6_wf", .35f },
                           { "gain", -4 }} },
    };
}

int Chord15Processor::getNumPrograms()
{
    return static_cast<int> (std::size (presets));
}

const juce::String Chord15Processor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? presets[index].name : "";
}

void Chord15Processor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;

    for (auto* parameter : getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);
        if (ranged == nullptr)
            continue;

        const auto& id = ranged->getParameterID();
        if (id == "square_shape" || id == "alternate_tuning" || id == "fine_lfo_hp")
            continue;

        float value = ranged->getDefaultValue();
        for (const auto& setting : presets[index].settings)
            if (id == setting.first)
            {
                value = ranged->convertTo0to1 (setting.second);
                break;
            }

        if (value != ranged->getValue())
            ranged->setValueNotifyingHost (value);
    }
    currentProgram.store (index);
}

juce::AudioProcessorValueTreeState::ParameterLayout Chord15Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto addUnit = [&] (const juce::String& id, const juce::String& name, float def)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f), def));
    };

    addUnit ("fine",   "FINE",   kDefaultFine);
    addUnit ("coarse", "COARSE", kDefaultCoarse);
    addUnit ("unison", "UNISON", kDefaultUnison);
    addUnit ("shape",  "SHAPE",  kDefaultShape);
    addUnit ("chord",  "CHORD",  kDefaultChord);
    addUnit ("spread", "SPREAD", kDefaultSpread);

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "engine", 1 }, "ENGINE",
        juce::StringArray { "CHORD", "CHORD ARP", "SCALE ARP" }, 0));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "drone", 1 }, "DRONE", false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "sync", 1 }, "SYNC", false));

    // LFO 0..2 idle in the factory preset; 3 = shape, 4 = chord, 5 = spread
    const float rateDef[6] = { 2047.0f / 4095.0f, 2047.0f / 4095.0f, 2047.0f / 4095.0f,
                               1804.0f / 4095.0f, 1103.0f / 4095.0f, 1640.0f / 4095.0f };
    const float wfDef[6]   = { 2047.0f / 4095.0f, 2047.0f / 4095.0f, 2047.0f / 4095.0f,
                               1190.0f / 4095.0f, 2322.0f / 4095.0f, 1188.0f / 4095.0f };

    for (int i = 0; i < 6; ++i)
    {
        addUnit (lfoId (i, "rate"), "LFO" + juce::String (i + 1) + " RATE", rateDef[i]);
        addUnit (lfoId (i, "wf"),   "LFO" + juce::String (i + 1) + " SHAPE", wfDef[i]);
    }

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "gain", 1 }, "GAIN",
        juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), 0.0f));

    for (const auto& option : { std::pair { "square_shape", "Square / PWM Shape" },
                                std::pair { "alternate_tuning", "Alternate Scale Arp Tuning" },
                                std::pair { "fine_lfo_hp", "Fine LFO High Pass" } })
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { option.first, 1 }, option.second, false));

    return layout;
}

Chord15Processor::Chord15Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pEngine = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("engine"));
}

//====================================================================== audio
void Chord15Processor::prepareToPlay (double sampleRate, int)
{
    core.prepare (sampleRate);
    core.reset();
}

bool Chord15Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void Chord15Processor::handleMidi (const juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();

        if (m.isNoteOn())            core.noteOn (m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff())      core.noteOff (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) core.allNotesOff();
        else if (m.isPitchWheel())   core.setPitchBend ((m.getPitchWheelValue() - 8192) / 8192.0f);
        else if (m.isController() && m.getControllerNumber() == 1)
            core.setModWheel (m.getControllerValue() / 127.0f);
    }
}

void Chord15Processor::readParams (chord15::Params& p)
{
    p.fine   = apvts.getRawParameterValue ("fine")->load();
    p.coarse = apvts.getRawParameterValue ("coarse")->load();
    p.unison = apvts.getRawParameterValue ("unison")->load();
    p.shape  = apvts.getRawParameterValue ("shape")->load();
    p.chord  = apvts.getRawParameterValue ("chord")->load();
    p.spread = apvts.getRawParameterValue ("spread")->load();

    for (int i = 0; i < 6; ++i)
    {
        p.lfoRate[i] = apvts.getRawParameterValue (lfoId (i, "rate"))->load();
        p.lfoWf[i]   = apvts.getRawParameterValue (lfoId (i, "wf"))->load();
    }

    p.engine = pEngine != nullptr ? pEngine->getIndex() : 0;
    p.drone  = apvts.getRawParameterValue ("drone")->load() > 0.5f;
    p.lfoSync = apvts.getRawParameterValue ("sync")->load() > 0.5f;
    p.squareShape = apvts.getRawParameterValue ("square_shape")->load() > 0.5f;
    p.alternateTuning = apvts.getRawParameterValue ("alternate_tuning")->load() > 0.5f;
    p.fineLfoHighPass = apvts.getRawParameterValue ("fine_lfo_hp")->load() > 0.5f;
    p.gainDb = apvts.getRawParameterValue ("gain")->load();
}

void Chord15Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    handleMidi (midi);

    const int n = buffer.getNumSamples();
    const int channels = buffer.getNumChannels();
    if (n <= 0 || channels <= 0)
        return;

    chord15::Params p;
    readParams (p);

    // host transport: in SYNC mode the LFO phase is taken from the musical position
    double ppq = 0.0, bpm = 120.0;
    bool playing = false, hasPpq = false;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto pv = pos->getPpqPosition()) { ppq = *pv; hasPpq = true; }
            if (auto bv = pos->getBpm())           bpm = *bv;
            playing = pos->getIsPlaying();
        }
    }

    core.setTransport (ppq, bpm, playing, hasPpq);

    auto* out = buffer.getWritePointer (0);

    for (int i = 0; i < n; ++i)
        out[i] = core.process (p);

    for (int i = 0; i < 6; ++i)
        lfoLedLevels[(size_t) i].store (core.lfoValueAt (i), std::memory_order_relaxed);
    gateMeter.store (core.gateLevel(), std::memory_order_relaxed);

    for (int ch = 1; ch < channels; ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, n);
}

//======================================================================== state
void Chord15Processor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram.load(), nullptr);
    const auto xml = state.createXml();
    copyXmlToBinary (*xml, destData);
}

void Chord15Processor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        currentProgram.store (juce::jlimit (0, getNumPrograms() - 1,
                                           static_cast<int> (state.getProperty ("program", 0))));
        for (auto id : { "square_shape", "alternate_tuning", "fine_lfo_hp" })
        {
            if (! state.getChildWithProperty ("id", id).isValid())
            {
                juce::ValueTree option ("PARAM");
                option.setProperty ("id", id, nullptr);
                option.setProperty ("value", 0.0, nullptr);
                state.appendChild (option, nullptr);
            }
        }
        state.removeChild (state.getChildWithProperty ("id", "hardware_output"), nullptr);
        apvts.replaceState (state);
    }
}

juce::AudioProcessorEditor* Chord15Processor::createEditor()
{
    return new Chord15Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Chord15Processor();
}
