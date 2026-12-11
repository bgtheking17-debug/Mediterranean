#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

namespace {
using APVTS = juce::AudioProcessorValueTreeState;
using med::NumKnobs;
using med::kNumSounds;
using med::kSounds;

struct Info { const char* id; const char* name; float lo, hi, def; };
const Info knobs[NumKnobs] = {   // same order as med::Knob
    {"low", "Low 8va", 0, 1, 0.7f}, {"mid", "Middle", 0, 1, 1}, {"high", "High 8va", 0, 1, 0.35f}, {"harm", "Harmonics", 0, 1, 0.68f},
    {"vibdepth", "Vibrato", 0, 80, 11}, {"vibrate", "Vib Speed", 3, 8, 5.4f}, {"glide", "Glide", 0, 400, 85}, {"attack", "Attack", 2, 600, 90},
    {"release", "Release", 20, 1500, 280}, {"bright", "Bright", 0, 1, 0.52f}, {"noise", "Breath / Bow", 0, 1, 0.08f}, {"spread", "Stereo", 0, 1, 0.6f},
    {"reverb", "Reverb", 0, 1, 0.34f}, {"delay", "Delay", 0, 1, 0.18f}, {"feedback", "Repeats", 0, 0.75f, 0.3f}, {"master", "Master", 0, 2, 1}};
// extra knobs: rhythm section and split bass
const Info extras[6] = {{"dvdarbuka", "Darbuka", 0, 1, 0.9f}, {"dvkick", "Kick", 0, 1, 1}, {"dvclap", "Clap", 0, 1, 0.7f},
                        {"dvperc", "Hat / Riq", 0, 1, 0.6f}, {"dswing", "Swing", 0, 1, 0}, {"basslevel", "Split Bass", 0, 1, 0.8f}};
const Info switches[7] = {{"legato", "LEGATO", 0, 1, 1}, {"terca", "TERCA", 0, 1, 0}, {"lock", "LOCK", 0, 1, 0},
                          {"silsul", "SILSUL", 0, 1, 0}, {"roll", "ROLL", 0, 1, 0}, {"split", "SPLIT", 0, 1, 0}, {"dplay", "PLAY", 0, 1, 0}};
const char* noteNames[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
const int fillBars[4] = {0, 2, 4, 8};

struct Maqam { const char* name; std::array<int, 2> half; };   // notes that drop a quarter tone, -1 = none
const Maqam maqams[8] = {{"Equal", {-1, -1}}, {"Rast C", {4, 11}}, {"Bayati D", {4, -1}}, {"Saba D", {4, -1}},
                         {"Sikah E", {4, 11}}, {"Bayati G", {9, -1}}, {"Rast G", {11, 6}}, {"Bayati A", {11, -1}}};

juce::StringArray soundList()  { juce::StringArray a; for (auto& s : kSounds) a.add(s.name); return a; }
juce::StringArray rhythmList() { juce::StringArray a; for (auto& r : sharq::kRhythms) a.add(r.name); return a; }
juce::StringArray keyList()    { juce::StringArray a; for (auto* n : noteNames) a.add(n); return a; }
const juce::StringArray scaleList { "Major", "Minor", "Hijaz" };
const juce::StringArray delayList { "1/8", "Dotted 1/8", "1/4" };
const juce::StringArray fillList  { "Fill: off", "Fill: 2 bars", "Fill: 4 bars", "Fill: 8 bars" };

APVTS::ParameterLayout layout() {
    APVTS::ParameterLayout l;
    auto number = [&l](const Info& i) {
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{i.id, 1}, i.name,
              juce::NormalisableRange<float>(i.lo, i.hi), i.def));
    };
    auto choice = [&l](const char* id, const char* name, const juce::StringArray& items, int def) {
        l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id, 1}, name, items, def));
    };
    auto toggle = [&l](const juce::String& id, const juce::String& name, bool def) {
        l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, name, def));
    };
    for (auto& i : knobs) number(i);
    for (auto& i : extras) number(i);
    for (auto& i : switches) toggle(i.id, i.name, i.def > 0.5f);
    for (int n = 0; n < 12; ++n) toggle("q" + juce::String(n), juce::String("Quarter ") + noteNames[n], false);
    choice("sound", "Sound", soundList(), 0);
    choice("delaytime", "Delay Time", delayList, 1);
    choice("rhythm", "Rhythm", rhythmList(), 0);
    choice("autofill", "Auto Fill", fillList, 2);
    choice("key", "Key", keyList(), 2);
    choice("scale", "Scale", scaleList, 2);
    return l;
}
}

class MedProcessor : public juce::AudioProcessor {
public:
    MedProcessor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
                     state(*this, nullptr, "Mediterranean", layout()) {
        for (int i = 0; i < NumKnobs; ++i) knobValue[(size_t) i] = raw(knobs[i].id);
        for (int i = 0; i < 6; ++i) extraValue[(size_t) i] = raw(extras[i].id);
        for (int i = 0; i < 7; ++i) switchValue[(size_t) i] = raw(switches[i].id);
        for (int i = 0; i < 12; ++i) quarterValue[(size_t) i] = raw("q" + juce::String(i));
        const char* ids[6] = {"sound", "delaytime", "rhythm", "autofill", "key", "scale"};
        for (int i = 0; i < 6; ++i) choiceValue[(size_t) i] = raw(ids[i]);
    }

    APVTS state;
    juce::MidiKeyboardState keyboard;
    std::atomic<bool> fillRequest { false };

    void prepareToPlay(double sr, int) override { engine.prepare(sr); }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        update();
        const int n = buffer.getNumSamples();
        keyboard.processNextMidiBuffer(midi, 0, n, true);
        auto* L = buffer.getWritePointer(0);
        auto* R = buffer.getWritePointer(1);
        int pos = 0;
        for (const auto meta : midi) {
            const int at = juce::jlimit(pos, n, meta.samplePosition);
            if (at > pos) engine.render(L + pos, R + pos, at - pos);
            pos = at;
            handle(meta.getMessage());
        }
        if (pos < n) engine.render(L + pos, R + pos, n - pos);
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Mediterranean"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& d) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, d);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size))
            if (xml->hasTagName(state.state.getType())) state.replaceState(juce::ValueTree::fromXml(*xml));
    }

private:
    med::Engine engine;
    std::array<std::atomic<float>*, NumKnobs> knobValue {};
    std::array<std::atomic<float>*, 6> extraValue {}, choiceValue {};
    std::array<std::atomic<float>*, 7> switchValue {};
    std::array<std::atomic<float>*, 12> quarterValue {};

    std::atomic<float>* raw(const juce::String& id) { return state.getRawParameterValue(id); }

    void update() {
        auto choice = [this](int i) { return (int) choiceValue[(size_t) i]->load(); };
        auto on = [this](int i) { return switchValue[(size_t) i]->load() > 0.5f; };
        auto extra = [this](int i) { return extraValue[(size_t) i]->load(); };

        engine.setSound(choice(0));
        for (int i = 0; i < NumKnobs; ++i) engine.lead.k[(size_t) i] = knobValue[(size_t) i]->load();
        engine.delayDiv = choice(1);
        engine.ctx.key = choice(4);
        engine.ctx.scale = choice(5);
        for (int i = 0; i < 12; ++i) engine.ctx.quarter[(size_t) i] = quarterValue[(size_t) i]->load() > 0.5f;

        engine.lead.legato = on(0);
        engine.ctx.terca = on(1);
        engine.lock = on(2);
        engine.ctx.silsul = on(3);
        engine.ctx.roll = on(4);
        engine.split = on(5);
        engine.bassLevel = extra(5);

        auto& d = engine.drums;
        d.play = on(6);
        d.rhythm = choice(2);
        d.autoFill = fillBars[choice(3)];
        for (int i = 0; i < 4; ++i) d.level[(size_t) i] = extra(i);
        d.swing = extra(4);
        if (fillRequest.exchange(false)) d.requestFill();

        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition()) {
                if (auto bpm = pos->getBpm()) engine.ctx.bpm = (float) *bpm;
                // lock the rhythm to the DAW while it plays; free-run when it is stopped
                if (pos->getIsPlaying())
                    if (auto ppq = pos->getPpqPosition()) d.sync(*ppq);
            }
    }

    void handle(const juce::MidiMessage& m) {
        if (m.isNoteOn()) engine.noteOn(m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) engine.noteOff(m.getNoteNumber());
        else if (m.isPitchWheel()) engine.ctx.bend = 2.0f * (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        else if (m.isController()) {
            const int cc = m.getControllerNumber();
            const float v = (float) m.getControllerValue() / 127.0f;
            if (cc == 1) engine.ctx.modWheel = v;
            if (cc == 11) engine.setExpression(v);
            if (cc == 64) engine.setPedal(v >= 0.5f);
            if (cc == 120 || cc == 123) engine.allOff();
        }
    }
};

namespace {
const juce::Colour deepSea  { 0xff0b1f2a }, panel { 0xff12303d }, sand { 0xfff1e6cf },
                   turquoise { 0xff2fb9b3 }, coral { 0xffef7d5b };
}

class MedLook : public juce::LookAndFeel_V4 {
public:
    MedLook() {
        setColour(juce::Slider::textBoxTextColourId, sand.withAlpha(0.7f));
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Label::textColourId, sand);
        setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1a4152));
        setColour(juce::TextButton::buttonOnColourId, turquoise);
        setColour(juce::TextButton::textColourOffId, sand);
        setColour(juce::TextButton::textColourOnId, deepSea);
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1a4152));
        setColour(juce::ComboBox::textColourId, sand);
        setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override {
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(4);
        const float r = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f, angle = a0 + pos * (a1 - a0);
        const auto c = area.getCentre();
        juce::Path back, value;
        back.addCentredArc(c.x, c.y, r, r, 0, a0, a1, true);
        value.addCentredArc(c.x, c.y, r, r, 0, a0, angle, true);
        g.setColour(juce::Colour(0xff2a5566)); g.strokePath(back, juce::PathStrokeType(3.5f));
        g.setColour(coral); g.strokePath(value, juce::PathStrokeType(3.5f));
        g.setColour(sand);
        g.drawLine(juce::Line<float>(c, c.getPointOnCircumference(r - 6, angle)), 2.5f);
    }
};

class MedEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit MedEditor(MedProcessor& p)
        : AudioProcessorEditor(p), proc(p), keys(p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard) {
        setLookAndFeel(&look);
        for (int i = 0; i < NumKnobs; ++i) addKnob(i, knobs[i]);
        for (int i = 0; i < 6; ++i) addKnob(NumKnobs + i, extras[i]);
        for (int i = 0; i < kNumSounds; ++i) {
            auto& b = soundButtons[(size_t) i];
            b.setButtonText(kSounds[i].name);
            b.onClick = [this, i] { loadSound(i); };
            addAndMakeVisible(b);
        }
        for (int i = 0; i < 7; ++i) addToggle(toggles[(size_t) i], toggleLinks[(size_t) i], switches[i].id, switches[i].name);
        for (int i = 0; i < 12; ++i) addToggle(notes[(size_t) i], noteLinks[(size_t) i], "q" + juce::String(i), noteNames[i]);
        addCombo(0, "delaytime", delayList);
        addCombo(1, "rhythm", rhythmList());
        addCombo(2, "autofill", fillList);
        addCombo(3, "key", keyList());
        addCombo(4, "scale", scaleList);
        for (int i = 0; i < 8; ++i) maqam.addItem(maqams[i].name, i + 1);
        maqam.setTextWhenNothingSelected("Maqam...");
        maqam.onChange = [this] {
            const int sel = maqam.getSelectedId() - 1;
            if (sel < 0) return;
            for (int i = 0; i < 12; ++i)
                notes[(size_t) i].setToggleState(i == maqams[sel].half[0] || i == maqams[sel].half[1], juce::sendNotificationSync);
        };
        addAndMakeVisible(maqam);
        fill.onClick = [this] { proc.fillRequest = true; };
        addAndMakeVisible(fill);
        keys.setOctaveForMiddleC(5);   // same note names as FL Studio
        keys.setLowestVisibleKey(36);
        addAndMakeVisible(keys);
        setSize(1040, 680);
        timerCallback();
        startTimerHz(10);
    }
    ~MedEditor() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override {
        g.fillAll(deepSea);
        g.setColour(turquoise);
        g.setFont(juce::Font(juce::FontOptions(30.0f, juce::Font::bold)));
        g.drawText("MEDITERRANEAN", 200, 10, 360, 40, juce::Justification::centredLeft);
        g.setColour(panel);
        g.fillRoundedRectangle(8, 8, 180, 564, 10);
        const juce::Rectangle<int> boxes[6] = {{196, 58, 416, 122}, {620, 58, 412, 122}, {196, 188, 416, 122},
                                               {620, 188, 412, 122}, {196, 318, 836, 140}, {196, 466, 836, 106}};
        const char* titles[6] = {"SOUND", "PLAY", "SPACE", "TOOLS", "RHYTHM", "QUARTER TONES"};
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        for (int i = 0; i < 6; ++i) {
            g.setColour(panel);
            g.fillRoundedRectangle(boxes[i].toFloat(), 10);
            g.setColour(coral);
            g.drawText(titles[i], boxes[i].getX() + 12, boxes[i].getY() + 5, 200, 16, juce::Justification::centredLeft);
        }
        g.setColour(coral);
        const char* last = "";
        int y = 14;
        for (auto& s : kSounds) {
            if (juce::String(last) != s.category) { g.drawText(s.category, 18, y, 160, 18, juce::Justification::centredLeft); y += 20; last = s.category; }
            y += 33;
        }
    }

    void resized() override {
        const char* last = "";
        int y = 14;
        for (int i = 0; i < kNumSounds; ++i) {
            if (juce::String(last) != kSounds[i].category) { y += 20; last = kSounds[i].category; }
            soundButtons[(size_t) i].setBounds(16, y, 164, 29);
            y += 33;
        }
        // knobs
        const int sound[6] = {med::Low, med::Mid, med::High, med::Harmonics, med::Bright, med::Noise};
        const int play[5] = {med::VibDepth, med::VibRate, med::Glide, med::Attack, med::Release};
        const int space[5] = {med::ReverbMix, med::DelayMix, med::Feedback, med::Spread, med::Master};
        for (int i = 0; i < 6; ++i) placeKnob(sound[i], 200 + i * 68, 80, 68);
        for (int i = 0; i < 5; ++i) placeKnob(play[i], 626 + i * 80, 80, 80);
        for (int i = 0; i < 5; ++i) placeKnob(space[i], 200 + i * 68, 210, 68);
        combos[0].setBounds(500, 192, 104, 20);
        // tools
        for (int i = 0; i < 6; ++i) toggles[(size_t) i].setBounds(632 + (i % 3) * 92, 212 + (i / 3) * 36, 86, 30);
        combos[3].setBounds(632, 284, 86, 22);
        combos[4].setBounds(724, 284, 86, 22);
        placeKnob(NumKnobs + 5, 936, 206, 88);
        // rhythm
        combos[1].setBounds(208, 346, 170, 30);
        combos[2].setBounds(208, 384, 170, 30);
        toggles[6].setBounds(390, 346, 80, 68);
        fill.setBounds(478, 346, 80, 68);
        for (int i = 0; i < 5; ++i) placeKnob(NumKnobs + i, 580 + i * 88, 340, 88);
        // quarter tones
        for (int i = 0; i < 12; ++i) notes[(size_t) i].setBounds(208 + i * 56, 496, 52, 58);
        maqam.setBounds(892, 508, 128, 32);
        keys.setBounds(8, 580, 1024, 92);
        keys.setKeyWidth(1024.0f / 42.0f);
    }

private:
    static constexpr int totalKnobs = NumKnobs + 6;
    MedProcessor& proc;
    MedLook look;
    std::array<juce::Slider, totalKnobs> sliders;
    std::array<juce::Label, totalKnobs> labels;
    std::array<std::unique_ptr<APVTS::SliderAttachment>, totalKnobs> sliderLinks;
    std::array<juce::TextButton, kNumSounds> soundButtons;
    std::array<juce::TextButton, 7> toggles;
    std::array<std::unique_ptr<APVTS::ButtonAttachment>, 7> toggleLinks;
    std::array<juce::TextButton, 12> notes;
    std::array<std::unique_ptr<APVTS::ButtonAttachment>, 12> noteLinks;
    std::array<juce::ComboBox, 5> combos;
    std::array<std::unique_ptr<APVTS::ComboBoxAttachment>, 5> comboLinks;
    juce::ComboBox maqam;
    juce::TextButton fill { "FILL" };
    juce::MidiKeyboardComponent keys;

    void addKnob(int i, const Info& info) {
        auto& s = sliders[(size_t) i];
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 14);
        addAndMakeVisible(s);
        sliderLinks[(size_t) i] = std::make_unique<APVTS::SliderAttachment>(proc.state, info.id, s);
        const int places = info.hi > 10 ? 0 : 2;
        s.textFromValueFunction = [places](double v) { return juce::String(v, places); };
        s.updateText();
        auto& l = labels[(size_t) i];
        l.setText(info.name, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setFont(juce::Font(juce::FontOptions(12.0f)));
        addAndMakeVisible(l);
    }
    void placeKnob(int i, int x, int y, int w) {
        labels[(size_t) i].setBounds(x, y, w, 18);
        sliders[(size_t) i].setBounds(x, y + 18, w, 76);
    }
    void addToggle(juce::TextButton& b, std::unique_ptr<APVTS::ButtonAttachment>& link, const juce::String& id, const char* text) {
        b.setButtonText(text);
        b.setClickingTogglesState(true);
        addAndMakeVisible(b);
        link = std::make_unique<APVTS::ButtonAttachment>(proc.state, id, b);
    }
    void addCombo(int i, const char* id, const juce::StringArray& items) {
        combos[(size_t) i].addItemList(items, 1);
        addAndMakeVisible(combos[(size_t) i]);
        comboLinks[(size_t) i] = std::make_unique<APVTS::ComboBoxAttachment>(proc.state, id, combos[(size_t) i]);
    }
    void setParam(const char* id, float value) {
        auto* p = proc.state.getParameter(id);
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(value));
        p->endChangeGesture();
    }
    // Clicking a sound loads its factory settings; reopening a project keeps your own
    void loadSound(int s) {
        setParam("sound", (float) s);
        for (int i = 0; i < NumKnobs; ++i) setParam(knobs[i].id, kSounds[s].k[i]);
        setParam("legato", kSounds[s].legato ? 1.0f : 0.0f);
        timerCallback();
    }
    void timerCallback() override {
        const int current = (int) proc.state.getRawParameterValue("sound")->load();
        for (int i = 0; i < kNumSounds; ++i) soundButtons[(size_t) i].setToggleState(i == current, juce::dontSendNotification);
    }
};

juce::AudioProcessorEditor* MedProcessor::createEditor() { return new MedEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MedProcessor(); }
