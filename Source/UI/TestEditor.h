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

// the 8 chord cells: click = select + audition. Shows each cell's chord name (and its bars in PROG).
class ChordCells : public juce::Component
{
public:
    std::function<void()> onSelect;
    explicit ChordCells (DubplayProcessor& p) : proc (p) {}
    void paint (juce::Graphics& g) override
    {
        using namespace dp;
        g.fillAll (juce::Colour (0xff15171a));
        const float w = (getWidth() - 70) / 8.0f;
        g.setColour (juce::Colours::lightgrey); g.setFont (12.0f);
        g.drawText ("CHORDS", 4, 0, 62, getHeight(), juce::Justification::centredLeft);
        const int cur = proc.engine.meters.cell.load();
        const bool prog = (int) proc.param (kEvolve) == 7;
        const int progLen = (int) proc.param (kProgLen);
        const int root = (int) proc.param (kRoot), mode = (int) proc.param (kChordMode);
        for (int i = 0; i < 8; ++i)
        {
            auto r = juce::Rectangle<float> (70 + i * w + 1, 2, w - 2, (float) getHeight() - 4);
            const bool inProg = ! prog || i < progLen;
            juce::Colour c = i == cur ? juce::Colour (0xff3f7f5f) : juce::Colour (0xff2b2f36);
            if (! inProg) c = c.darker (0.6f);
            g.setColour (c); g.fillRoundedRectangle (r, 3);
            if (i == proc.selectedCell) { g.setColour (juce::Colour (0xffd9a441)); g.drawRoundedRectangle (r.reduced (1), 3, 2.0f); }
            const auto spec = proc.pattern.cell (i);
            static const char* roman[7] = { "i", "ii", "III", "iv", "v", "VI", "VII" };
            juce::String top = juce::String (chordName (chordFromSpec (root, spec, mode, 0)));
            juce::String bottom = spec.type == CCustom ? juce::String ("played") : juce::String (roman[spec.degree]) + " " + chordTypeLabel (spec.type);
            if (prog) bottom << "  " << spec.bars() << (spec.bars() == 1 ? " bar" : " bars");
            g.setColour (inProg ? juce::Colours::white : juce::Colours::grey); g.setFont (13.0f);
            g.drawText (top, r.withTrimmedBottom (r.getHeight() * 0.45f), juce::Justification::centred);
            g.setColour (juce::Colours::grey); g.setFont (10.5f);
            g.drawText (bottom, r.withTrimmedTop (r.getHeight() * 0.5f), juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const float w = (getWidth() - 70) / 8.0f;
        const int i = (int) ((e.x - 70) / w);
        if (e.x < 70 || i < 0 || i > 7) return;
        proc.selectedCell = i;
        proc.engine.audition = i;
        if (onSelect) onSelect();
        repaint();
    }
private:
    DubplayProcessor& proc;
};

// editor for the selected cell + chord input, progression and step-record controls
class ChordEditor : public juce::Component
{
public:
    std::function<void()> onChange;
    explicit ChordEditor (DubplayProcessor& p) : proc (p)
    {
        using namespace dp;
        addAndMakeVisible (title);
        title.setColour (juce::Label::textColourId, juce::Colour (0xffd9a441));
        auto setup = [this] (juce::ComboBox& b, juce::StringArray items)
        {
            b.addItemList (items, 1); addAndMakeVisible (b);
            b.onChange = [this] { if (! updating) write(); };
        };
        setup (degree, { "i", "ii", "III", "iv", "v", "VI", "VII" });
        juce::StringArray types; for (int t = 0; t < kNumChordTypes; ++t) types.add (chordTypeLabel (t));
        setup (type, types);
        setup (inversion, { "Root pos.", "1st inv.", "2nd inv.", "3rd inv." });
        setup (octave, { "Oct -1", "Oct 0", "Oct +1" });
        setup (bars, { "1 bar", "2 bars", "4 bars", "8 bars" });
        audition.setButtonText ("PLAY CELL"); addAndMakeVisible (audition);
        audition.onClick = [this] { proc.engine.audition = proc.selectedCell; };
        rec.setButtonText ("REC"); rec.setClickingTogglesState (true); addAndMakeVisible (rec);
        rec.setColour (juce::TextButton::buttonOnColourId, juce::Colours::red.darker (0.2f));
        rec.onClick = [this] { proc.stepRecord = rec.getToggleState(); };
        rec.setTooltip ("Step record: play a chord on your MIDI keyboard and release it - it goes into the selected cell, then the next cell is selected");
        for (auto* l : { &inLabel, &evLabel, &lenLabel }) { l->setColour (juce::Label::textColourId, juce::Colours::lightgrey); addAndMakeVisible (*l); }
        inLabel.setText ("Input", juce::dontSendNotification);
        evLabel.setText ("Bars/chord", juce::dontSendNotification);
        lenLabel.setText ("Prog len", juce::dontSendNotification);
        input.addItemList ({ "PATH", "MIDI HOLD", "MIDI PLAY" }, 1); addAndMakeVisible (input);
        evolve.addItemList ({ "Hold", "1", "2", "4", "8", "16", "32", "PROG" }, 1); addAndMakeVisible (evolve);
        inputAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "chordInput", input);
        evolveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "evolve", evolve);
        progLen.setSliderStyle (juce::Slider::IncDecButtons); progLen.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 30, 22);
        addAndMakeVisible (progLen);
        lenAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "progLen", progLen);
        held.setColour (juce::Label::textColourId, juce::Colours::lightgreen); addAndMakeVisible (held);
        refresh();
    }

    void refresh()
    {
        const auto c = proc.pattern.cell (proc.selectedCell);
        updating = true;
        title.setText ("Cell " + juce::String (proc.selectedCell + 1), juce::dontSendNotification);
        degree.setSelectedItemIndex (c.degree, juce::dontSendNotification);
        type.setSelectedItemIndex (c.type, juce::dontSendNotification);
        inversion.setSelectedItemIndex (c.inversion, juce::dontSendNotification);
        octave.setSelectedItemIndex (c.octave + 1, juce::dontSendNotification);
        bars.setSelectedItemIndex (c.barsCode, juce::dontSendNotification);
        updating = false;
        rec.setToggleState (proc.stepRecord, juce::dontSendNotification);
    }

    // poll from the editor's timer: show held notes, take recorded chords
    void tick()
    {
        using namespace dp;
        auto& m = proc.engine.meters;
        const uint64_t lo = m.heldLo.load(), hi = m.heldHi.load();
        ChordNotes h;
        for (int k = 0; k < 128 && h.count < 6; ++k) if (k < 64 ? ((lo >> k) & 1) : ((hi >> (k - 64)) & 1)) h.n[(size_t) h.count++] = k;
        juce::String txt = h.count ? "MIDI: " + juce::String (chordName (h)) : juce::String ("MIDI: -");
        if (m.soundingCount.load() > 0)
        {
            ChordNotes s; s.count = m.soundingCount.load();
            for (int i = 0; i < s.count && i < 6; ++i) s.n[(size_t) i] = m.sounding[i].load();
            txt << "    playing: " << chordName (s);
        }
        if (proc.stepRecord) txt << "    REC -> cell " << (proc.selectedCell + 1);
        held.setText (txt, juce::dontSendNotification);

        const int cap = m.capCount.load();
        if (cap != lastCap)
        {
            lastCap = cap;
            if (proc.stepRecord) recordChord (m.capLo.load(), m.capHi.load());
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto row1 = r.removeFromTop (26);
        title.setBounds (row1.removeFromLeft (64));
        for (auto* c : std::initializer_list<juce::Component*> { &degree, &type, &inversion, &octave, &bars })
        { c->setBounds (row1.removeFromLeft (96)); row1.removeFromLeft (4); }
        audition.setBounds (row1.removeFromLeft (84)); row1.removeFromLeft (4);
        rec.setBounds (row1.removeFromLeft (54));
        r.removeFromTop (4);
        auto row2 = r.removeFromTop (26);
        inLabel.setBounds (row2.removeFromLeft (40)); input.setBounds (row2.removeFromLeft (110)); row2.removeFromLeft (10);
        evLabel.setBounds (row2.removeFromLeft (70)); evolve.setBounds (row2.removeFromLeft (80)); row2.removeFromLeft (10);
        lenLabel.setBounds (row2.removeFromLeft (60)); progLen.setBounds (row2.removeFromLeft (90)); row2.removeFromLeft (10);
        held.setBounds (row2);
    }

private:
    DubplayProcessor& proc;
    juce::Label title, inLabel, evLabel, lenLabel, held;
    juce::ComboBox degree, type, inversion, octave, bars, input, evolve;
    juce::Slider progLen;
    juce::TextButton audition, rec;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inputAtt, evolveAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lenAtt;
    bool updating = false;
    int lastCap = 0;

    void write()
    {
        using namespace dp;
        proc.pushHistory();
        auto c = proc.pattern.cell (proc.selectedCell);
        c.degree = juce::jmax (0, degree.getSelectedItemIndex());
        c.type = juce::jmax (0, type.getSelectedItemIndex());
        if (c.type == CCustom && c.customMask == 0) c.type = CAuto;   // nothing recorded yet
        c.inversion = juce::jmax (0, inversion.getSelectedItemIndex());
        c.octave = juce::jmax (0, octave.getSelectedItemIndex()) - 1;
        c.barsCode = juce::jmax (0, bars.getSelectedItemIndex());
        proc.pattern.setCell (proc.selectedCell, c);
        proc.engine.audition = proc.selectedCell;
        refresh();
        if (onChange) onChange();
    }

    void recordChord (uint64_t lo, uint64_t hi)
    {
        using namespace dp;
        int notes[128]; int n = 0;
        for (int k = 0; k < 128; ++k) if (k < 64 ? ((lo >> k) & 1) : ((hi >> (k - 64)) & 1)) notes[n++] = k;
        if (n == 0) return;
        proc.pushHistory();
        auto c = proc.pattern.cell (proc.selectedCell);
        const int keyBase = 48 + (int) proc.param (kRoot);
        int lowest = notes[0];
        while (lowest - keyBase > 24) lowest -= 12;
        while (lowest - keyBase < -24) lowest += 12;
        const int shift = lowest - notes[0];
        uint32_t mask = 0;
        for (int i = 0; i < n; ++i) { const int iv = notes[i] + shift - lowest; if (iv >= 0 && iv < 32) mask |= 1u << iv; }
        c.type = CCustom; c.customOffset = lowest - keyBase; c.customMask = mask; c.inversion = 0; c.octave = 0;
        // the nearest scale degree to the chord's lowest note, so the PITCH lane moves it sensibly
        int best = 0, bestD = 99;
        for (int d = 0; d < 7; ++d) { const int dd = std::abs (((c.customOffset - scaleSemis (d)) % 12 + 12) % 12); const int m = std::min (dd, 12 - dd); if (m < bestD) { bestD = m; best = d; } }
        c.degree = best;
        proc.pattern.setCell (proc.selectedCell, c);
        const bool prog = (int) proc.param (kEvolve) == 7;
        const int count = prog ? (int) proc.param (kProgLen) : 8;
        proc.selectedCell = (proc.selectedCell + 1) % juce::jmax (1, count);
        refresh();
        if (onChange) onChange();
    }
};

class TestEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TestEditor (DubplayProcessor& p)
        : AudioProcessorEditor (p), proc (p), grid (p), cells (p), chordEd (p), generic (p)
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
        addAndMakeVisible (grid); addAndMakeVisible (cells); addAndMakeVisible (chordEd);
        cells.onSelect = [this] { chordEd.refresh(); };
        chordEd.onChange = [this] { cells.repaint(); };
        addAndMakeVisible (readout);
        readout.setFont (juce::FontOptions (12.5f));
        readout.setJustificationType (juce::Justification::centredLeft);
        readout.setColour (juce::Label::textColourId, juce::Colours::lightgreen);
        generic.setSize (980, generic.getHeight());
        view.setViewedComponent (&generic, false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits (900, 600, 2400, 1800);
        setSize (1180, 900);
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
        auto top = r.removeFromTop (34);
        top.removeFromLeft (220);
        for (auto* b : { &roll, &backBtn, &init1, &init2, &home, &stop }) { b->setBounds (top.removeFromLeft (62)); top.removeFromLeft (4); }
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
        cells.setBounds (r.removeFromTop (40).withTrimmedRight (90));
        r.removeFromTop (6);
        chordEd.setBounds (r.removeFromTop (56));
        r.removeFromTop (8);
        view.setBounds (r);
        generic.setSize (r.getWidth() - view.getScrollBarThickness(), generic.getHeight());
    }

private:
    DubplayProcessor& proc;
    StepGrid grid; ChordCells cells; ChordEditor chordEd;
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

    void refresh() { grid.repaint(); cells.repaint(); chordEd.refresh(); }

    void timerCallback() override
    {
        auto& m = proc.engine.meters;
        auto db = [] (float v) { return v <= -100.0f ? juce::String ("-inf") : juce::String (v, 0); };
        juce::String s;
        s << "step " << (m.step.load() < 0 ? juce::String ("-") : juce::String (m.step.load() + 1))
          << "   LUFS-S " << juce::String (m.lufsS.load(), 1)
          << "   peak " << juce::String (juce::jmax (m.peakL.load(), m.peakR.load()), 1)
          << "   glue GR " << juce::String (m.glueGr.load(), 1)
          << "   limit GR " << juce::String (m.limGr.load(), 1) << "\n"
          << "SUB " << db (m.bands[0].load()) << "  LOW " << db (m.bands[1].load())
          << "  MID " << db (m.bands[2].load()) << "  HIGH " << db (m.bands[3].load())
          << "   back " << (int) proc.historySize();
        readout.setText (s, juce::dontSendNotification);
        grid.repaint(); cells.repaint(); chordEd.tick();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TestEditor)
};
