// Dubplay v0.1 test interface: transport bar, step grid, chord cells, dice, meters, and every parameter below
#pragma once
#include <JuceHeader.h>
#include "../PluginProcessor.h"

class StepGrid : public juce::Component
{
public:
    explicit StepGrid (DubplayProcessor& p) : proc (p) {}

    static constexpr int labelW = 70, rowH = 26;
    void paint (juce::Graphics& g) override
    {
        using namespace dp;
        static const char* names[kNumLanes] = { "KICK", "SUB", "CHORD", "PITCH", "OPEN HAT", "CLS HAT" };
        const float cw = cellW();
        g.fillAll (juce::Colour (0xff15171a));
        for (int lane = 0; lane < kNumLanes; ++lane)
        {
            const int y = lane * rowH;
            g.setColour (juce::Colours::lightgrey); g.setFont (12.0f);
            g.drawText (names[lane], 4, y, labelW - 8, rowH, juce::Justification::centredLeft);
            const int len = (int) proc.apvts.getRawParameterValue (paramDefs()[(size_t) (kLenKick + lane)].id)->load();
            const int pos = proc.engine.meters.lanePos[(size_t) lane].load();
            for (int i = 0; i < 16; ++i)
            {
                auto r = juce::Rectangle<float> (labelW + i * cw + 1, (float) y + 2, cw - 2, (float) rowH - 4);
                const bool inLen = i < len;
                juce::Colour base = (i % 4 == 0) ? juce::Colour (0xff2b2f36) : juce::Colour (0xff22252b);
                if (! inLen) base = base.darker (0.6f);
                if (lane == LPitch)
                {
                    const int v = proc.pattern.pitch[(size_t) i].load();
                    g.setColour (v == 0 ? base : (v > 0 ? juce::Colour (0xff2f6f8f) : juce::Colour (0xff8f5a2f)));
                    g.fillRoundedRectangle (r, 3);
                    g.setColour (juce::Colours::white);
                    g.drawText (v == 0 ? "0" : (v > 0 ? "+" + juce::String (v) : juce::String (v)), r, juce::Justification::centred);
                }
                else
                {
                    const bool on = proc.pattern.step (lane, i);
                    g.setColour (on ? juce::Colour (0xffd9a441) : base);
                    g.fillRoundedRectangle (r, 3);
                }
                if (i == pos && proc.engine.meters.step.load() >= 0)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.8f));
                    g.drawRoundedRectangle (r, 3, 1.5f);
                }
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        using namespace dp;
        const int lane = e.y / rowH, i = (int) ((e.x - labelW) / cellW());
        if (lane < 0 || lane >= kNumLanes || i < 0 || i >= 16 || e.x < labelW) return;
        proc.pushHistory();
        if (lane == LPitch)
        {
            int v = proc.pattern.pitch[(size_t) i].load();
            if (e.mods.isShiftDown()) v = 0;
            else v += (e.mods.isRightButtonDown() || e.mods.isAltDown()) ? -1 : 1;
            proc.pattern.pitch[(size_t) i].store ((int8_t) juce::jlimit (-7, 7, v));
        }
        else proc.pattern.setStep (lane, i, ! proc.pattern.step (lane, i));
        repaint();
    }

private:
    DubplayProcessor& proc;
    float cellW() const { return (getWidth() - labelW) / 16.0f; }
};

class ChordCells : public juce::Component
{
public:
    explicit ChordCells (DubplayProcessor& p) : proc (p) {}
    void paint (juce::Graphics& g) override
    {
        static const char* roman[7] = { "i", "ii", "III", "iv", "v", "VI", "VII" };
        g.fillAll (juce::Colour (0xff15171a));
        const float w = (getWidth() - 70) / 8.0f;
        g.setColour (juce::Colours::lightgrey); g.setFont (12.0f);
        g.drawText ("CHORDS", 4, 0, 62, getHeight(), juce::Justification::centredLeft);
        const int cur = proc.engine.meters.cell.load();
        for (int i = 0; i < 8; ++i)
        {
            auto r = juce::Rectangle<float> (70 + i * w + 1, 2, w - 2, (float) getHeight() - 4);
            g.setColour (i == cur ? juce::Colour (0xff3f7f5f) : juce::Colour (0xff2b2f36));
            g.fillRoundedRectangle (r, 3);
            g.setColour (juce::Colours::white);
            g.drawText (roman[juce::jlimit (0, 6, (int) proc.pattern.cells[(size_t) i].load())], r, juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const float w = (getWidth() - 70) / 8.0f;
        const int i = (int) ((e.x - 70) / w);
        if (e.x < 70 || i < 0 || i > 7) return;
        proc.pushHistory();
        int v = proc.pattern.cells[(size_t) i].load();
        v = (v + ((e.mods.isRightButtonDown() || e.mods.isAltDown()) ? 6 : 1)) % 7;
        proc.pattern.cells[(size_t) i].store ((int8_t) v);
        repaint();
    }
private:
    DubplayProcessor& proc;
};

class TestEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TestEditor (DubplayProcessor& p)
        : AudioProcessorEditor (p), proc (p), grid (p), cells (p), generic (p)
    {
        auto addBtn = [this] (juce::TextButton& b, const juce::String& text, std::function<void()> fn)
        {
            b.setButtonText (text); b.onClick = std::move (fn); addAndMakeVisible (b);
        };
        addBtn (roll, "ROLL", [this] { proc.rollAll(); refresh(); });
        addBtn (backBtn, "BACK", [this] { proc.back(); refresh(); });
        addBtn (init1, "INIT", [this] { proc.loadGroove (1); refresh(); });
        addBtn (init2, "INIT 2", [this] { proc.loadGroove (2); refresh(); });
        static const char* secNames[6] = { "Dice Kick/Sub", "Dice Chord", "Dice Echo/Room", "Dice Hats", "Dice Hiss", "Dice Chords" };
        for (int i = 0; i < 6; ++i) addBtn (secDice[(size_t) i], secNames[i], [this, i] { proc.rollSection (i); refresh(); });
        for (int l = 0; l < dp::kNumLanes; ++l)
        {
            addBtn (laneDice[(size_t) l], "Die", [this, l] { proc.rollLane (l); refresh(); });
            muteBtn[(size_t) l].setButtonText ("M"); muteBtn[(size_t) l].setClickingTogglesState (true);
            muteBtn[(size_t) l].setColour (juce::TextButton::buttonOnColourId, juce::Colours::darkorange);
            addAndMakeVisible (muteBtn[(size_t) l]);
            muteAtt[(size_t) l] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                proc.apvts, dp::paramDefs()[(size_t) (dp::kMuteKick + l)].id, muteBtn[(size_t) l]);
        }
        momentary (home, "HOME", "home");
        momentary (stop, "STOP", "tapeStop");
        addAndMakeVisible (grid); addAndMakeVisible (cells);
        addAndMakeVisible (readout);
        readout.setFont (juce::FontOptions (13.0f));
        readout.setColour (juce::Label::textColourId, juce::Colours::lightgreen);
        generic.setSize (980, generic.getHeight());
        view.setViewedComponent (&generic, false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits (900, 600, 2400, 1800);
        setSize (1100, 860);
        startTimerHz (30);
    }
    ~TestEditor() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101214));
        g.setColour (juce::Colour (0xffd9a441)); g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("DUBPLAY  v" JucePlugin_VersionString, 10, 6, 220, 28, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (32);
        top.removeFromLeft (220);
        for (auto* b : { &roll, &backBtn, &init1, &init2, &home, &stop }) { b->setBounds (top.removeFromLeft (70)); top.removeFromLeft (4); }
        readout.setBounds (top);
        r.removeFromTop (6);
        auto dice = r.removeFromTop (26);
        for (auto& b : secDice) { b.setBounds (dice.removeFromLeft (120)); dice.removeFromLeft (4); }
        r.removeFromTop (6);
        auto gridArea = r.removeFromTop (StepGrid::rowH * dp::kNumLanes);
        auto side = gridArea.removeFromRight (90);
        grid.setBounds (gridArea);
        for (int l = 0; l < dp::kNumLanes; ++l)
        {
            auto row = side.removeFromTop (StepGrid::rowH).reduced (2);
            muteBtn[(size_t) l].setBounds (row.removeFromLeft (30)); row.removeFromLeft (4);
            laneDice[(size_t) l].setBounds (row);
        }
        r.removeFromTop (4);
        cells.setBounds (r.removeFromTop (28).withTrimmedRight (90));
        r.removeFromTop (8);
        view.setBounds (r);
        generic.setSize (r.getWidth() - view.getScrollBarThickness(), generic.getHeight());
    }

private:
    DubplayProcessor& proc;
    StepGrid grid; ChordCells cells;
    juce::TextButton roll, backBtn, init1, init2, home, stop;
    std::array<juce::TextButton, 6> secDice;
    std::array<juce::TextButton, dp::kNumLanes> laneDice, muteBtn;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, dp::kNumLanes> muteAtt;
    juce::Label readout;
    juce::GenericAudioProcessorEditor generic;
    juce::Viewport view;

    void momentary (juce::TextButton& b, const juce::String& text, const char* paramId)
    {
        b.setButtonText (text); addAndMakeVisible (b);
        auto* param = proc.apvts.getParameter (paramId);
        b.onStateChange = [&b, param]
        {
            const bool down = b.isDown();
            if (down != (param->getValue() > 0.5f))
            {
                param->beginChangeGesture(); param->setValueNotifyingHost (down ? 1.0f : 0.0f); param->endChangeGesture();
            }
        };
    }

    void refresh() { grid.repaint(); cells.repaint(); }

    void timerCallback() override
    {
        auto& m = proc.engine.meters;
        juce::String s;
        s << "step " << (m.step.load() < 0 ? juce::String ("-") : juce::String (m.step.load() + 1))
          << "   LUFS-S " << juce::String (m.lufsS.load(), 1)
          << "   peak " << juce::String (juce::jmax (m.peakL.load(), m.peakR.load()), 1)
          << "   glue GR " << juce::String (m.glueGr.load(), 1)
          << "   limit GR " << juce::String (m.limGr.load(), 1)
          << "   SUB/LOW/MID/HIGH " << juce::String (m.bands[0].load(), 0) << " " << juce::String (m.bands[1].load(), 0)
          << " " << juce::String (m.bands[2].load(), 0) << " " << juce::String (m.bands[3].load(), 0)
          << "   back " << (int) proc.historySize();
        readout.setText (s, juce::dontSendNotification);
        grid.repaint(); cells.repaint();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TestEditor)
};
