#include "PluginProcessor.h"
#include "UI/TestEditor.h"

using namespace dp;

static juce::String noteName (int midi)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (n[midi % 12]) + juce::String (midi / 12 - 2);   // Live's octave numbering (C3 = 60)
}

juce::AudioProcessorValueTreeState::ParameterLayout DubplayProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    std::unique_ptr<juce::AudioProcessorParameterGroup> group;
    juce::String groupName;

    auto flush = [&]
    {
        if (group != nullptr) layout.add (std::move (group));
    };

    for (int i = 0; i < kNumParams; ++i)
    {
        const auto& d = paramDefs()[(size_t) i];
        if (groupName != d.group)
        {
            flush();
            groupName = d.group;
            group = std::make_unique<juce::AudioProcessorParameterGroup> (groupName.removeCharacters (" /"), groupName, " | ");
        }
        const juce::ParameterID pid { d.id, 1 };
        std::unique_ptr<juce::RangedAudioParameter> p;
        switch (d.type)
        {
            case PType::Float:
            {
                juce::NormalisableRange<float> range (d.min, d.max);
                if (d.centre != 0.0f) range.setSkewForCentre (d.centre);
                const juce::String unit (d.unit);
                auto attrs = juce::AudioParameterFloatAttributes().withLabel (unit)
                    .withStringFromValueFunction ([unit] (float v, int)
                    {
                        if (unit == "Hz") return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + "k" : juce::String (v, v < 10 ? 2 : 0);
                        if (unit == "dB" || unit == "st" || unit == "ct") return juce::String (v, 1);
                        if (unit == "ms") return juce::String (v, 0);
                        if (unit == "s") return juce::String (v, 2);
                        if (unit == ":1") return juce::String (v, 1);
                        return juce::String (v, 2);
                    });
                p = std::make_unique<juce::AudioParameterFloat> (pid, d.name, range, d.def, attrs);
                break;
            }
            case PType::Int:
            {
                juce::AudioParameterIntAttributes attrs;
                if (juce::String (d.id) == "subNote")
                    attrs = attrs.withStringFromValueFunction ([] (int v, int) { return noteName (v); });
                p = std::make_unique<juce::AudioParameterInt> (pid, d.name, (int) d.min, (int) d.max, (int) d.def, attrs);
                break;
            }
            case PType::Bool:
                p = std::make_unique<juce::AudioParameterBool> (pid, d.name, d.def > 0.5f);
                break;
            case PType::Choice:
                p = std::make_unique<juce::AudioParameterChoice> (pid, d.name, juce::StringArray::fromTokens (d.choices, "|", ""), (int) d.def);
                break;
        }
        group->addChild (std::move (p));
    }
    flush();
    return layout;
}

DubplayProcessor::DubplayProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DUBPLAY", createLayout())
{
    for (int i = 0; i < kNumParams; ++i)
    {
        raw[(size_t) i] = apvts.getRawParameterValue (paramDefs()[(size_t) i].id);
        params[(size_t) i] = apvts.getParameter (paramDefs()[(size_t) i].id);
        jassert (raw[(size_t) i] != nullptr);
    }
    pattern.load (groove2().pattern);
    engine.pattern = &pattern;
}

bool DubplayProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void DubplayProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    scratch.setSize (2, samplesPerBlock);
}

void DubplayProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    int numMidi = 0;
    for (const auto meta : midi)
    {
        if (numMidi >= (int) midiEv.size()) break;
        const auto m = meta.getMessage();
        if (m.getRawDataSize() < 2 || n <= 0) continue;
        const auto* d = m.getRawData();
        midiEv[(size_t) numMidi++] = { juce::jlimit (0, n - 1, meta.samplePosition), d[0], d[1], m.getRawDataSize() > 2 ? d[2] : (uint8_t) 0 };
    }
    midi.clear();
    for (int i = 0; i < kNumParams; ++i) values[(size_t) i] = raw[(size_t) i]->load (std::memory_order_relaxed);

    TransportInfo tr;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            tr.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) tr.ppq = *ppq;
            if (auto bpm = pos->getBpm()) tr.bpm = *bpm;
            tr.looping = pos->getIsLooping();
            if (auto lp = pos->getLoopPoints()) { tr.loopStart = lp->ppqStart; tr.loopEnd = lp->ppqEnd; }
        }

    if (scratch.getNumSamples() < n) scratch.setSize (2, n, false, false, true);
    float* l = scratch.getWritePointer (0);
    float* r = scratch.getWritePointer (1);
    engine.process (values.data(), tr, l, r, n, midiEv.data(), numMidi);

    if (buffer.getNumChannels() >= 2) { buffer.copyFrom (0, 0, l, n); buffer.copyFrom (1, 0, r, n); }
    else if (buffer.getNumChannels() == 1) { buffer.copyFrom (0, 0, l, n); buffer.addFrom (0, 0, r, n); buffer.applyGain (0.5f); }
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
}

// ---------------------------------------------------------------- snapshots / dice / BACK

Snapshot DubplayProcessor::snapshot() const
{
    Snapshot s;
    for (int i = 0; i < kNumParams; ++i) s.params[(size_t) i] = raw[(size_t) i]->load();
    s.pattern = pattern.save();
    return s;
}

void DubplayProcessor::applySnapshot (const Snapshot& s)
{
    pattern.load (s.pattern);
    for (int i = 0; i < kNumParams; ++i)
    {
        if (i == kHome || i == kTapeStop) continue;   // momentary buttons
        auto* p = params[(size_t) i];
        const float now = raw[(size_t) i]->load();
        if (std::abs (now - s.params[(size_t) i]) < 1.0e-6f) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (s.params[(size_t) i]));
        p->endChangeGesture();
    }
}

void DubplayProcessor::rollAll()        { pushHistory(); auto s = snapshot(); Dice ((uint32_t) random.nextInt()).rollAll (s); applySnapshot (s); }
void DubplayProcessor::rollLane (int l) { pushHistory(); auto s = snapshot(); Dice ((uint32_t) random.nextInt()).rollLane (s, l); applySnapshot (s); }
void DubplayProcessor::rollSection (int sec)
{
    pushHistory(); auto s = snapshot();
    Dice ((uint32_t) random.nextInt()).rollSection (s, (Dice::Section) sec);
    applySnapshot (s);
}
void DubplayProcessor::loadGroove (int which) { pushHistory(); applySnapshot (which == 1 ? groove1() : groove2()); }
void DubplayProcessor::back() { if (history.canPop()) applySnapshot (history.pop()); }

// ---------------------------------------------------------------- state

void DubplayProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    auto pat = state.getOrCreateChildWithName ("PATTERN", nullptr);
    const auto d = pattern.save();
    juce::String steps, pitch, cells;
    for (int l = 0; l < kNumLanes; ++l) steps << (int) d.steps[(size_t) l] << " ";
    for (int i = 0; i < 16; ++i) pitch << (int) d.pitch[(size_t) i] << " ";
    for (int i = 0; i < 8; ++i) cells << juce::String::toHexString ((juce::int64) d.cells[(size_t) i].pack()) << " ";
    pat.setProperty ("steps", steps.trim(), nullptr);
    pat.setProperty ("pitch", pitch.trim(), nullptr);
    pat.setProperty ("cells", cells.trim(), nullptr);
    pat.setProperty ("version", 2, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void DubplayProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml (*xml);
    auto pat = state.getChildWithName ("PATTERN");
    if (pat.isValid())
    {
        PatternData d;
        auto steps = juce::StringArray::fromTokens (pat["steps"].toString(), " ", "");
        auto pitch = juce::StringArray::fromTokens (pat["pitch"].toString(), " ", "");
        auto cells = juce::StringArray::fromTokens (pat["cells"].toString(), " ", "");
        for (int l = 0; l < kNumLanes && l < steps.size(); ++l) d.steps[(size_t) l] = (uint16_t) steps[l].getIntValue();
        for (int i = 0; i < 16 && i < pitch.size(); ++i) d.pitch[(size_t) i] = (int8_t) juce::jlimit (-7, 7, pitch[i].getIntValue());
        const int version = (int) pat.getProperty ("version", 1);
        for (int i = 0; i < 8 && i < cells.size(); ++i)
            d.cells[(size_t) i] = version >= 2 ? CellSpec::unpack ((uint64_t) cells[i].getHexValue64())
                                               : cellDeg (juce::jlimit (0, 6, cells[i].getIntValue()));
        pattern.load (d);
        state.removeChild (pat, nullptr);
    }
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* DubplayProcessor::createEditor() { return new TestEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DubplayProcessor(); }
