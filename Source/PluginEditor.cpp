#include "PluginEditor.h"
#include "Ui/WindowRecovery.h"

namespace {
constexpr int kEditorWidth = 1280;
constexpr int kEditorHeight = 820;
constexpr int kEditorMinWidth = 1100;
constexpr int kEditorMinHeight = 700;
constexpr int kEditorMaxWidth = 2200;
constexpr int kEditorMaxHeight = 1500;
// Title bar and borders outside the editor. The deferred check measures the
// real frame; this only keeps the first size from exceeding a small display.
constexpr int kEstimatedTitleChrome = 40;

juce::Font uiFont (float size, bool bold = false)
{
    auto options = juce::FontOptions (size);
    if (bold)
        options = options.withStyle ("Bold");
    return juce::Font (options);
}

juce::Colour partColour (chordsmith::Part part)
{
    switch (part)
    {
        case chordsmith::Part::Bass: return juce::Colour (0xff3dbea6);
        case chordsmith::Part::Melody: return juce::Colour (0xff8b7cf7);
        case chordsmith::Part::Drums: return juce::Colour (0xffb7c0ce);
        case chordsmith::Part::Chords:
        case chordsmith::Part::All: break;
    }
    return juce::Colour (0xffe2a35a);
}

void fillSoundBox (juce::ComboBox& box)
{
    box.clear();
    for (int i = 0; i < static_cast<int> (chordsmith::SoundId::Count); ++i)
        box.addItem (chordsmith::soundName (static_cast<chordsmith::SoundId> (i)), i + 1);
}

juce::String safeToken (juce::String text)
{
    return text.replaceCharacter ('#', 's').replaceCharacter ('/', '-').replaceCharacter (' ', '_');
}
} // namespace

struct ChordsmithEditor::Laf : juce::LookAndFeel_V4
{
    Laf()
    {
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff232833));
        setColour (juce::ComboBox::textColourId, juce::Colour (0xffe8eaef));
        setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff3c4556));
        setColour (juce::ComboBox::arrowColourId, juce::Colour (0xffe2a35a));
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff232833));
        setColour (juce::PopupMenu::textColourId, juce::Colour (0xffe8eaef));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3a4254));
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2c3342));
        setColour (juce::TextButton::textColourOffId, juce::Colour (0xffe8eaef));
        setColour (juce::Slider::thumbColourId, juce::Colour (0xffe2a35a));
        setColour (juce::Slider::trackColourId, juce::Colour (0xffe2a35a));
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff1a1e27));
        setColour (juce::Label::textColourId, juce::Colour (0xffc9d0da));
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff232833));
        setColour (juce::TextEditor::textColourId, juce::Colour (0xffe8eaef));
        setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff3c4556));
        setColour (juce::ToggleButton::textColourId, juce::Colour (0xffd5dbe4));
        setColour (juce::ToggleButton::tickColourId, juce::Colour (0xffe2a35a));
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff4c5668));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& background, bool highlighted, bool down) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        auto colour = background;
        if (down)
            colour = colour.brighter (0.18f);
        else if (highlighted)
            colour = colour.brighter (0.08f);
        g.setColour (colour);
        g.fillRoundedRectangle (bounds, 6.f);
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawRoundedRectangle (bounds, 6.f, 1.f);
    }
};

class ChordsmithEditor::Roll : public juce::Component
{
public:
    void setData (const chordsmith::Phrase& next, double playheadBeatsIn)
    {
        phrase = next;
        playheadBeats = playheadBeatsIn;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds();
        g.setColour (juce::Colour (0xff12151c));
        g.fillRoundedRectangle (bounds.toFloat(), 8.f);

        const int gutter = 42;
        auto grid = bounds.reduced (8);
        auto keys = grid.removeFromLeft (gutter);
        const double beats = std::max (4.0, chordsmith::phraseLengthBeats (phrase.settings));

        int minP = 52;
        int maxP = 84;
        auto consider = [&] (const std::vector<chordsmith::NoteEvent>& notes) {
            for (const auto& n : notes)
            {
                minP = std::min (minP, n.pitch);
                maxP = std::max (maxP, n.pitch);
            }
        };
        consider (phrase.chordNotes);
        consider (phrase.bassNotes);
        consider (phrase.melodyNotes);
        minP = std::max (24, minP - 2);
        maxP = std::min (108, maxP + 2);
        if (maxP - minP < 16)
            maxP = minP + 16;

        auto yFor = [&] (int pitch) {
            const float t = (static_cast<float> (pitch - minP) + 0.5f) / static_cast<float> (maxP - minP + 1);
            return grid.getBottom() - static_cast<int> (t * static_cast<float> (grid.getHeight()));
        };
        auto xFor = [&] (double beat) {
            return grid.getX() + static_cast<int> ((beat / beats) * grid.getWidth());
        };
        const int rowH = std::max (3, grid.getHeight() / std::max (1, maxP - minP + 1));

        g.setFont (uiFont (11.f));
        for (int p = minP; p <= maxP; ++p)
        {
            const int y = yFor (p);
            if (p % 12 == 0)
            {
                g.setColour (juce::Colour (0xff1c2230));
                g.fillRect (grid.getX(), y - rowH / 2, grid.getWidth(), rowH);
                g.setColour (juce::Colour (0xff8b93a3));
                g.drawText ("C" + juce::String (p / 12 - 1), keys.getX(), y - 7, keys.getWidth() - 4, 14, juce::Justification::centredRight);
            }
        }

        for (int bar = 0; bar <= static_cast<int> (beats / 4.0); ++bar)
        {
            const int x = xFor (bar * 4.0);
            g.setColour (bar % 1 == 0 ? juce::Colour (0xff31384a) : juce::Colour (0xff31384a));
            g.drawVerticalLine (x, static_cast<float> (grid.getY()), static_cast<float> (grid.getBottom()));
            if (bar * 4.0 < beats)
            {
                g.setColour (juce::Colour (0xff6d7688));
                g.drawText (juce::String (bar + 1), x + 4, grid.getY() + 2, 24, 14, juce::Justification::left);
            }
        }
        for (double beat = 0; beat < beats; beat += 1.0)
        {
            g.setColour (juce::Colour (0xff242b38));
            g.drawVerticalLine (xFor (beat), static_cast<float> (grid.getY()), static_cast<float> (grid.getBottom()));
        }

        for (size_t i = 0; i < phrase.chords.size(); ++i)
        {
            const auto& chord = phrase.chords[i];
            const int x = xFor (chord.startBeat);
            const int w = std::max (1, xFor (chord.startBeat + chord.lengthBeats) - x);
            g.setColour (juce::Colour (i % 2 == 0 ? 0x10e2a35a : 0x083dbea6));
            g.fillRect (x, grid.getY(), w, grid.getHeight());
        }

        auto drawNotes = [&] (const std::vector<chordsmith::NoteEvent>& notes, juce::Colour colour) {
            for (const auto& n : notes)
            {
                const int x = xFor (n.startBeat);
                const int w = std::max (3, xFor (n.startBeat + n.durationBeats) - x);
                const int y = yFor (n.pitch);
                g.setColour (colour.withAlpha (0.35f + 0.65f * (n.velocity / 127.f)));
                g.fillRoundedRectangle (static_cast<float> (x), static_cast<float> (y - rowH / 2), static_cast<float> (w), static_cast<float> (std::max (3, rowH - 1)), 2.f);
            }
        };
        drawNotes (phrase.chordNotes, partColour (chordsmith::Part::Chords));
        drawNotes (phrase.bassNotes, partColour (chordsmith::Part::Bass));
        drawNotes (phrase.melodyNotes, partColour (chordsmith::Part::Melody));

        if (playheadBeats >= 0 && playheadBeats <= beats)
        {
            g.setColour (juce::Colour (0xffffe1a8));
            g.drawVerticalLine (xFor (playheadBeats), static_cast<float> (grid.getY()), static_cast<float> (grid.getBottom()));
        }
    }

private:
    chordsmith::Phrase phrase;
    double playheadBeats = 0;
};

class ChordsmithEditor::DragButton : public juce::TextButton
{
public:
    std::function<juce::File()> provider;
    void mouseDown (const juce::MouseEvent& e) override
    {
        armed = false;
        TextButton::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (armed || e.getDistanceFromDragStart() < 8.f || provider == nullptr)
            return;
        armed = true;
        const auto file = provider();
        if (file.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
    }

private:
    bool armed = false;
};

ChordsmithEditor::ChordsmithEditor (ChordsmithProcessor& p)
    : juce::AudioProcessorEditor (&p), processor (p), laf (new Laf)
{
    setLookAndFeel (laf);
    setWantsKeyboardFocus (true);
    buildControls();
    roll = std::make_unique<Roll>();
    addAndMakeVisible (*roll);
    dragChords = std::make_unique<DragButton>();
    dragBass = std::make_unique<DragButton>();
    dragMelody = std::make_unique<DragButton>();
    dragAll = std::make_unique<DragButton>();
    for (auto* drag : { dragChords.get(), dragBass.get(), dragMelody.get(), dragAll.get() })
        addAndMakeVisible (drag);

    dragChords->setButtonText ("Drag Chords");
    dragBass->setButtonText ("Drag Bass");
    dragMelody->setButtonText ("Drag Melody");
    dragAll->setButtonText ("Drag All");
    dragChords->setColour (juce::TextButton::buttonColourId, partColour (chordsmith::Part::Chords).darker (0.55f));
    dragBass->setColour (juce::TextButton::buttonColourId, partColour (chordsmith::Part::Bass).darker (0.55f));
    dragMelody->setColour (juce::TextButton::buttonColourId, partColour (chordsmith::Part::Melody).darker (0.55f));
    dragAll->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3328));
    dragChords->provider = [this] { return makeDragFile (chordsmith::Part::Chords); };
    dragBass->provider = [this] { return makeDragFile (chordsmith::Part::Bass); };
    dragMelody->provider = [this] { return makeDragFile (chordsmith::Part::Melody); };
    dragAll->provider = [this] { return makeDragFile (chordsmith::Part::All); };

    processor.addChangeListener (this);
    refresh();

    chordsmith::WorkArea workAreas[16];
    const int displayCount = chordsmith::collectDisplayWorkAreas (workAreas, 16);
    const auto fitted = chordsmith::fitContentToWorkAreas (kEditorWidth, kEditorHeight,
                                                          kEditorMinWidth, kEditorMinHeight,
                                                          kEditorMaxWidth, kEditorMaxHeight,
                                                          workAreas, displayCount,
                                                          0, kEstimatedTitleChrome);
    setSize (fitted.width, fitted.height);
    setResizable (true, true);
    setResizeLimits (fitted.minWidth, fitted.minHeight, kEditorMaxWidth, kEditorMaxHeight);
    startTimerHz (30);

    // The host may not have parented the editor yet. Check again on the next
    // turn, once a DAW has had a chance to attach its window.
    juce::Component::SafePointer<ChordsmithEditor> safe (this);
    if (auto* manager = juce::MessageManager::getInstanceWithoutCreating())
        if (manager->isThisTheMessageThread())
            juce::MessageManager::callAsync ([safe]
            {
                if (safe != nullptr)
                    safe->scheduleWindowRecovery();
            });
}

ChordsmithEditor::~ChordsmithEditor()
{
    setLookAndFeel (nullptr);
    processor.removeChangeListener (this);
    delete laf;
}

void ChordsmithEditor::buildControls()
{
    auto add = [this] (juce::Component& c) { addAndMakeVisible (c); };
    title.setText ("Chordsmith", juce::dontSendNotification);
    title.setFont (uiFont (24.f, true));
    title.setColour (juce::Label::textColourId, juce::Colour (0xfff2f4f8));
    add (title);
    add (bpmReadout);
    bpmReadout.setFont (uiFont (14.f, true));
    bpmReadout.setJustificationType (juce::Justification::centredLeft);

    for (int i = 0; i < static_cast<int> (chordsmith::Genre::Count); ++i)
        genreBox.addItem (chordsmith::genreName (static_cast<chordsmith::Genre> (i)), i + 1);
    const char* keys[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    for (int i = 0; i < 12; ++i)
        keyBox.addItem (keys[i], i + 1);
    for (int i = 0; i < static_cast<int> (chordsmith::ScaleType::Count); ++i)
        scaleBox.addItem (chordsmith::scaleName (static_cast<chordsmith::ScaleType> (i)), i + 1);
    cpbBox.addItem ("1 / bar", 1);
    cpbBox.addItem ("2 / bar", 2);
    cpbBox.addItem ("4 / bar", 4);
    for (int i = 0; i < static_cast<int> (chordsmith::ChordRhythm::Count); ++i)
        rhythmBox.addItem (chordsmith::rhythmName (static_cast<chordsmith::ChordRhythm> (i)), i + 1);
    for (int i = 0; i < static_cast<int> (chordsmith::BassStyle::Count); ++i)
        bassBox.addItem (chordsmith::bassStyleName (static_cast<chordsmith::BassStyle> (i)), i + 1);
    for (int i = 0; i < static_cast<int> (chordsmith::Contour::Count); ++i)
        contourBox.addItem (chordsmith::contourName (static_cast<chordsmith::Contour> (i)), i + 1);
    fillSoundBox (chordSound);
    fillSoundBox (bassSound);
    fillSoundBox (melodySound);

    auto linear = [] (juce::Slider& s, double a, double b, double step) {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 18);
        s.setRange (a, b, step);
    };
    linear (barsSlider, 1, 16, 1);
    linear (complexity, 0, 1, 0.01);
    linear (spread, 0, 1, 0.01);
    linear (density, 0, 1, 0.01);
    linear (swing, 0, 1, 0.01);
    linear (bpmSlider, 40, 220, 1);
    linear (chordVol, 0, 1, 0.01);
    linear (bassVol, 0, 1, 0.01);
    linear (melodyVol, 0, 1, 0.01);
    linear (drumVol, 0, 1, 0.01);
    barsSlider.setTextValueSuffix (" bars");
    complexity.setTextValueSuffix ("");
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 18);
    bpmSlider.setTextValueSuffix (" bpm");

    seedEditor.setJustification (juce::Justification::centred);
    seedEditor.setInputRestrictions (7, "0123456789");
    seedEditor.setFont (uiFont (15.f, true));

    for (auto* c : { &genreBox, &keyBox, &scaleBox, &cpbBox, &rhythmBox, &bassBox, &contourBox, &chordSound, &bassSound, &melodySound })
        add (*c);
    for (auto* s : { &barsSlider, &complexity, &spread, &density, &swing, &bpmSlider, &chordVol, &bassVol, &melodyVol, &drumVol })
        add (*s);
    for (auto* b : { &playButton, &stopButton, &regenButton, &melodyButton, &bassButton, &exportButton })
        add (*b);
    for (auto* t : { &loopButton, &melodyLock, &bassLock, &drumsButton, &chordMute, &bassMute, &melodyMute, &chordSolo, &bassSolo, &melodySolo, &drumSolo })
        add (*t);
    add (seedEditor);
    add (status);
    add (chordViewport);
    tensionLabel.setText ("Tension", juce::dontSendNotification);
    spreadLabel.setText ("Spread", juce::dontSendNotification);
    densityLabel.setText ("Density", juce::dontSendNotification);
    swingLabel.setText ("Swing", juce::dontSendNotification);
    for (auto* label : { &tensionLabel, &spreadLabel, &densityLabel, &swingLabel })
    {
        label->setFont (uiFont (12.f));
        label->setJustificationType (juce::Justification::centredRight);
        add (*label);
    }
    add (chordName);
    add (bassName);
    add (melodyName);
    add (drumName);
    chordViewport.setViewedComponent (&chordStrip, false);
    chordViewport.setScrollBarsShown (false, true);
    status.setFont (uiFont (12.5f));
    status.setColour (juce::Label::textColourId, juce::Colour (0xff9aa3b5));
    status.setText ("Drag a handle onto a Reason instrument lane. Export .mid if you would rather save the file.", juce::dontSendNotification);

    chordName.setText ("Chords", juce::dontSendNotification);
    bassName.setText ("Bass", juce::dontSendNotification);
    melodyName.setText ("Melody", juce::dontSendNotification);
    drumName.setText ("Drums", juce::dontSendNotification);
    for (auto* label : { &chordName, &bassName, &melodyName, &drumName })
    {
        label->setFont (uiFont (14.f, true));
        label->setJustificationType (juce::Justification::centredLeft);
    }
    chordName.setColour (juce::Label::textColourId, partColour (chordsmith::Part::Chords));
    bassName.setColour (juce::Label::textColourId, partColour (chordsmith::Part::Bass));
    melodyName.setColour (juce::Label::textColourId, partColour (chordsmith::Part::Melody));

    genreBox.onChange = [this] { if (! refreshing) commitSettings (true); };
    for (auto* box : { &keyBox, &scaleBox, &cpbBox, &rhythmBox, &bassBox, &contourBox })
        box->onChange = [this] { if (! refreshing) commitSettings (false); };
    seedEditor.onReturnKey = [this] { if (! refreshing) commitSettings (false); };
    seedEditor.onFocusLost = [this] { if (! refreshing) commitSettings (false); };

    auto hook = [this] (juce::Slider& slider) {
        slider.onDragEnd = [this] { if (! refreshing) commitSettings (false); };
        slider.onValueChange = [this, &slider] {
            if (! refreshing && ! slider.isMouseButtonDown())
                commitSettings (false);
        };
    };
    hook (barsSlider);
    hook (complexity);
    hook (spread);
    hook (density);
    hook (swing);

    bpmSlider.onValueChange = [this] {
        if (! refreshing)
            processor.setInternalBpm (static_cast<float> (bpmSlider.getValue()));
    };
    auto vol = [this] (juce::Slider& slider, chordsmith::Part part) {
        slider.onValueChange = [this, &slider, part] {
            if (! refreshing)
                processor.setPartGain (part, static_cast<float> (slider.getValue()));
        };
    };
    vol (chordVol, chordsmith::Part::Chords);
    vol (bassVol, chordsmith::Part::Bass);
    vol (melodyVol, chordsmith::Part::Melody);
    vol (drumVol, chordsmith::Part::Drums);

    auto soundHook = [this] (juce::ComboBox& box, chordsmith::Part part) {
        box.onChange = [this, &box, part] {
            if (refreshing || box.getSelectedId() <= 0)
                return;
            processor.setPartSound (part, static_cast<chordsmith::SoundId> (box.getSelectedId() - 1));
        };
    };
    soundHook (chordSound, chordsmith::Part::Chords);
    soundHook (bassSound, chordsmith::Part::Bass);
    soundHook (melodySound, chordsmith::Part::Melody);

    auto muteHook = [this] (juce::ToggleButton& button, chordsmith::Part part) {
        button.onClick = [this, &button, part] {
            if (! refreshing)
                processor.setPartAudible (part, ! button.getToggleState());
        };
    };
    muteHook (chordMute, chordsmith::Part::Chords);
    muteHook (bassMute, chordsmith::Part::Bass);
    muteHook (melodyMute, chordsmith::Part::Melody);
    auto soloHook = [this] (juce::ToggleButton& button, chordsmith::Part part) {
        button.onClick = [this, &button, part] {
            if (! refreshing)
                processor.setPartSolo (part, button.getToggleState());
        };
    };
    soloHook (chordSolo, chordsmith::Part::Chords);
    soloHook (bassSolo, chordsmith::Part::Bass);
    soloHook (melodySolo, chordsmith::Part::Melody);
    soloHook (drumSolo, chordsmith::Part::Drums);

    drumsButton.onClick = [this] {
        if (! refreshing)
            processor.setDrumsEnabled (drumsButton.getToggleState());
    };
    loopButton.onClick = [this] { processor.setLooping (loopButton.getToggleState()); };
    playButton.onClick = [this] {
        if (processor.getInternalPlaying())
            processor.pause();
        else
            processor.play();
    };
    stopButton.onClick = [this] { processor.stop(); };
    regenButton.onClick = [this] { processor.regenerateAll (true); };
    melodyButton.onClick = [this] { processor.regenerateMelody(); };
    bassButton.onClick = [this] { processor.regenerateBass(); };
    melodyLock.onClick = [this] { if (! refreshing) processor.setMelodyLocked (melodyLock.getToggleState()); };
    bassLock.onClick = [this] { if (! refreshing) processor.setBassLocked (bassLock.getToggleState()); };
    exportButton.onClick = [this] { exportMidi(); };
}

chordsmith::Settings ChordsmithEditor::settingsFromUi() const
{
    auto settings = processor.getPhrase().settings;
    if (keyBox.getSelectedId() > 0)
        settings.keyRoot = keyBox.getSelectedId() - 1;
    if (scaleBox.getSelectedId() > 0)
        settings.scale = static_cast<chordsmith::ScaleType> (scaleBox.getSelectedId() - 1);
    settings.bars = static_cast<int> (barsSlider.getValue());
    if (cpbBox.getSelectedId() == 2 || cpbBox.getSelectedId() == 4)
        settings.chordsPerBar = cpbBox.getSelectedId();
    else
        settings.chordsPerBar = 1;
    settings.complexity = static_cast<float> (complexity.getValue());
    settings.spread = static_cast<float> (spread.getValue());
    settings.density = static_cast<float> (density.getValue());
    settings.swing = static_cast<float> (swing.getValue());
    if (rhythmBox.getSelectedId() > 0)
        settings.rhythm = static_cast<chordsmith::ChordRhythm> (rhythmBox.getSelectedId() - 1);
    if (bassBox.getSelectedId() > 0)
        settings.bass = static_cast<chordsmith::BassStyle> (bassBox.getSelectedId() - 1);
    if (contourBox.getSelectedId() > 0)
        settings.contour = static_cast<chordsmith::Contour> (contourBox.getSelectedId() - 1);
    settings.melodyLocked = melodyLock.getToggleState();
    settings.bassLocked = bassLock.getToggleState();
    settings.drums = drumsButton.getToggleState();
    settings.bpm = static_cast<float> (bpmSlider.getValue());
    settings.chordSound = processor.getPartSound (chordsmith::Part::Chords);
    settings.bassSound = processor.getPartSound (chordsmith::Part::Bass);
    settings.melodySound = processor.getPartSound (chordsmith::Part::Melody);
    const auto typed = seedEditor.getText().getIntValue();
    if (typed > 0)
        settings.seed = static_cast<uint32_t> (typed);
    return chordsmith::sanitize (settings);
}

void ChordsmithEditor::commitSettings (bool fromGenre)
{
    if (fromGenre && genreBox.getSelectedId() > 0)
    {
        auto settings = chordsmith::presetSettings (static_cast<chordsmith::Genre> (genreBox.getSelectedId() - 1));
        const auto typed = seedEditor.getText().getIntValue();
        if (typed > 0)
            settings.seed = static_cast<uint32_t> (typed);
        processor.replaceSettings (settings, false);
        return;
    }
    processor.replaceSettings (settingsFromUi(), false);
}

void ChordsmithEditor::refresh()
{
    refreshing = true;
    const auto phrase = processor.getPhrase();
    const auto& s = phrase.settings;
    genreBox.setSelectedId (static_cast<int> (s.genre) + 1, juce::dontSendNotification);
    keyBox.setSelectedId (s.keyRoot + 1, juce::dontSendNotification);
    scaleBox.setSelectedId (static_cast<int> (s.scale) + 1, juce::dontSendNotification);
    barsSlider.setValue (s.bars, juce::dontSendNotification);
    cpbBox.setSelectedId (s.chordsPerBar == 2 || s.chordsPerBar == 4 ? s.chordsPerBar : 1, juce::dontSendNotification);
    complexity.setValue (s.complexity, juce::dontSendNotification);
    spread.setValue (s.spread, juce::dontSendNotification);
    density.setValue (s.density, juce::dontSendNotification);
    swing.setValue (s.swing, juce::dontSendNotification);
    rhythmBox.setSelectedId (static_cast<int> (s.rhythm) + 1, juce::dontSendNotification);
    bassBox.setSelectedId (static_cast<int> (s.bass) + 1, juce::dontSendNotification);
    contourBox.setSelectedId (static_cast<int> (s.contour) + 1, juce::dontSendNotification);
    melodyLock.setToggleState (s.melodyLocked, juce::dontSendNotification);
    bassLock.setToggleState (s.bassLocked, juce::dontSendNotification);
    drumsButton.setToggleState (processor.getDrumsEnabled(), juce::dontSendNotification);
    loopButton.setToggleState (processor.getLooping(), juce::dontSendNotification);
    bpmSlider.setValue (processor.getInternalBpm(), juce::dontSendNotification);
    seedEditor.setText (juce::String (static_cast<int> (s.seed)), juce::dontSendNotification);
    chordSound.setSelectedId (static_cast<int> (processor.getPartSound (chordsmith::Part::Chords)) + 1, juce::dontSendNotification);
    bassSound.setSelectedId (static_cast<int> (processor.getPartSound (chordsmith::Part::Bass)) + 1, juce::dontSendNotification);
    melodySound.setSelectedId (static_cast<int> (processor.getPartSound (chordsmith::Part::Melody)) + 1, juce::dontSendNotification);
    chordVol.setValue (processor.getPartGain (chordsmith::Part::Chords), juce::dontSendNotification);
    bassVol.setValue (processor.getPartGain (chordsmith::Part::Bass), juce::dontSendNotification);
    melodyVol.setValue (processor.getPartGain (chordsmith::Part::Melody), juce::dontSendNotification);
    drumVol.setValue (processor.getPartGain (chordsmith::Part::Drums), juce::dontSendNotification);
    chordMute.setToggleState (! processor.getPartAudible (chordsmith::Part::Chords), juce::dontSendNotification);
    bassMute.setToggleState (! processor.getPartAudible (chordsmith::Part::Bass), juce::dontSendNotification);
    melodyMute.setToggleState (! processor.getPartAudible (chordsmith::Part::Melody), juce::dontSendNotification);
    chordSolo.setToggleState (processor.getPartSolo (chordsmith::Part::Chords), juce::dontSendNotification);
    bassSolo.setToggleState (processor.getPartSolo (chordsmith::Part::Bass), juce::dontSendNotification);
    melodySolo.setToggleState (processor.getPartSolo (chordsmith::Part::Melody), juce::dontSendNotification);
    drumSolo.setToggleState (processor.getPartSolo (chordsmith::Part::Drums), juce::dontSendNotification);
    layoutChordCards();
    seenGeneration = processor.getGeneration();
    if (roll != nullptr)
        roll->setData (phrase, processor.getPlayheadBeats());
    bpmReadout.setText (processor.getHostPlaying() ? "Host" : "Internal", juce::dontSendNotification);
    refreshing = false;
}

struct ChordCard : juce::Component
{
    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff262c39));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.f), 7.f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.f), 7.f, 1.f);
    }
};

void ChordsmithEditor::layoutChordCards()
{
    chordStrip.removeAllChildren();
    const auto phrase = processor.getPhrase();
    const int cardW = 108;
    const int cardH = 86;
    for (int i = 0; i < static_cast<int> (phrase.chords.size()); ++i)
    {
        auto* card = new ChordCard();
        card->setBounds (8 + i * (cardW + 8), 4, cardW, cardH);
        const auto& chord = phrase.chords[static_cast<size_t> (i)];

        auto* roman = new juce::Label();
        roman->setText (chord.roman, juce::dontSendNotification);
        roman->setFont (uiFont (12.f));
        roman->setColour (juce::Label::textColourId, juce::Colour (0xff9aa3b5));
        roman->setBounds (6, 2, cardW - 12, 16);
        roman->setInterceptsMouseClicks (false, false);

        auto* symbol = new juce::Label();
        symbol->setText (chord.symbol, juce::dontSendNotification);
        symbol->setFont (uiFont (18.f, true));
        symbol->setColour (juce::Label::textColourId, juce::Colour (0xfff4f6fa));
        symbol->setBounds (6, 18, cardW - 12, 24);
        symbol->setInterceptsMouseClicks (false, false);

        auto* lock = new juce::TextButton (chord.locked ? "Locked" : "Lock");
        lock->setBounds (6, 50, 52, 26);
        lock->setColour (juce::TextButton::buttonColourId, chord.locked ? juce::Colour (0xffe2a35a) : juce::Colour (0xff2a3140));
        lock->setColour (juce::TextButton::textColourOffId, chord.locked ? juce::Colour (0xff1a140c) : juce::Colour (0xffe8eaef));
        lock->onClick = [this, i] {
            const auto current = processor.getPhrase();
            const bool locked = i < static_cast<int> (current.chords.size()) && current.chords[static_cast<size_t> (i)].locked;
            processor.setChordLocked (i, ! locked);
        };

        auto* again = new juce::TextButton ("New");
        again->setBounds (62, 50, 40, 26);
        again->onClick = [this, i] { processor.regenerateChord (i); };

        card->addAndMakeVisible (roman);
        card->addAndMakeVisible (symbol);
        card->addAndMakeVisible (lock);
        card->addAndMakeVisible (again);
        chordStrip.addAndMakeVisible (card);
    }
    const int width = std::max (chordViewport.getWidth(), 16 + static_cast<int> (phrase.chords.size()) * (cardW + 8));
    chordStrip.setSize (width, cardH + 12);
}

void ChordsmithEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff14171e));
    g.setColour (juce::Colour (0xff1c212b));
    if (chordViewport.getHeight() > 0)
        g.fillRoundedRectangle (chordViewport.getBounds().toFloat().expanded (0.f, 0.f), 8.f);

    auto paintCard = [&] (juce::Component& anchor) {
        if (anchor.getWidth() <= 0)
            return;
        g.setColour (juce::Colour (0xff222733));
        g.fillRoundedRectangle (anchor.getBounds().toFloat().expanded (4.f, 2.f), 6.f);
    };
    for (int i = 0; i < chordStrip.getNumChildComponents(); ++i)
        if (auto* card = chordStrip.getChildComponent (i))
        {
            auto b = chordViewport.getLocalArea (&chordStrip, card->getBounds());
            b = b.translated (chordViewport.getX(), chordViewport.getY());
            if (b.getRight() > chordViewport.getX() && b.getX() < chordViewport.getRight())
            {
                g.setColour (juce::Colour (0xff262c39));
                g.fillRoundedRectangle (b.toFloat(), 7.f);
            }
        }
    juce::ignoreUnused (paintCard);
}

void ChordsmithEditor::resized()
{
    auto area = getLocalBounds().reduced (14);
    auto header = area.removeFromTop (42);
    title.setBounds (header.removeFromLeft (170));
    genreBox.setBounds (header.removeFromLeft (148).reduced (3, 6));
    bpmSlider.setBounds (header.removeFromLeft (168).reduced (3, 8));
    bpmReadout.setBounds (header.removeFromLeft (110).reduced (0, 8));
    playButton.setBounds (header.removeFromLeft (68).reduced (3, 6));
    stopButton.setBounds (header.removeFromLeft (68).reduced (3, 6));
    loopButton.setBounds (header.removeFromLeft (74).reduced (2, 8));
    regenButton.setBounds (header.removeFromRight (124).reduced (3, 6));
    seedEditor.setBounds (header.removeFromRight (78).reduced (3, 7));

    auto row = area.removeFromTop (36);
    keyBox.setBounds (row.removeFromLeft (78).reduced (3, 4));
    scaleBox.setBounds (row.removeFromLeft (168).reduced (3, 4));
    barsSlider.setBounds (row.removeFromLeft (140).reduced (3, 4));
    cpbBox.setBounds (row.removeFromLeft (96).reduced (3, 4));
    tensionLabel.setBounds (row.removeFromLeft (64).reduced (2, 8));
    complexity.setBounds (row.removeFromLeft (168).reduced (3, 4));
    spreadLabel.setBounds (row.removeFromLeft (58).reduced (2, 8));
    spread.setBounds (row.removeFromLeft (156).reduced (3, 4));

    row = area.removeFromTop (36);
    rhythmBox.setBounds (row.removeFromLeft (140).reduced (3, 4));
    bassBox.setBounds (row.removeFromLeft (140).reduced (3, 4));
    densityLabel.setBounds (row.removeFromLeft (62).reduced (2, 8));
    density.setBounds (row.removeFromLeft (128).reduced (3, 4));
    swingLabel.setBounds (row.removeFromLeft (52).reduced (2, 8));
    swing.setBounds (row.removeFromLeft (118).reduced (3, 4));
    contourBox.setBounds (row.removeFromLeft (120).reduced (3, 4));
    melodyLock.setBounds (row.removeFromLeft (118).reduced (2, 6));
    bassLock.setBounds (row.removeFromLeft (104).reduced (2, 6));
    melodyButton.setBounds (row.removeFromLeft (108).reduced (3, 5));
    bassButton.setBounds (row.removeFromLeft (96).reduced (3, 5));

    auto strip = area.removeFromTop (104);
    chordViewport.setBounds (strip.reduced (0, 4));
    layoutChordCards();

    auto bottom = area.removeFromBottom (176);
    status.setBounds (bottom.removeFromBottom (22));
    auto dragCol = bottom.removeFromRight (196);
    if (dragChords)
        dragChords->setBounds (dragCol.removeFromTop (34).reduced (4, 2));
    if (dragBass)
        dragBass->setBounds (dragCol.removeFromTop (34).reduced (4, 2));
    if (dragMelody)
        dragMelody->setBounds (dragCol.removeFromTop (34).reduced (4, 2));
    if (dragAll)
        dragAll->setBounds (dragCol.removeFromTop (34).reduced (4, 2));
    exportButton.setBounds (dragCol.removeFromTop (34).reduced (4, 2));

    auto placeRow = [&] (juce::Label& name, juce::ComboBox& sound, juce::Slider& vol, juce::ToggleButton& mute, juce::ToggleButton* solo) {
        auto line = bottom.removeFromTop (36);
        name.setBounds (line.removeFromLeft (72).reduced (4, 6));
        sound.setBounds (line.removeFromLeft (180).reduced (3, 4));
        vol.setBounds (line.removeFromLeft (180).reduced (3, 6));
        mute.setBounds (line.removeFromLeft (42).reduced (2, 6));
        if (solo != nullptr)
            solo->setBounds (line.removeFromLeft (42).reduced (2, 6));
    };
    placeRow (chordName, chordSound, chordVol, chordMute, &chordSolo);
    placeRow (bassName, bassSound, bassVol, bassMute, &bassSolo);
    placeRow (melodyName, melodySound, melodyVol, melodyMute, &melodySolo);
    {
        auto line = bottom.removeFromTop (36);
        drumName.setBounds (line.removeFromLeft (72).reduced (4, 6));
        drumsButton.setBounds (line.removeFromLeft (90).reduced (3, 6));
        drumVol.setBounds (line.removeFromLeft (180).reduced (3, 6));
        drumSolo.setBounds (line.removeFromLeft (42).reduced (2, 6));
    }

    if (roll != nullptr)
        roll->setBounds (area.reduced (0, 6));
}

void ChordsmithEditor::parentHierarchyChanged()
{
    juce::AudioProcessorEditor::parentHierarchyChanged();
    scheduleWindowRecovery();
}

void ChordsmithEditor::visibilityChanged()
{
    juce::AudioProcessorEditor::visibilityChanged();
    if (isShowing())
        scheduleWindowRecovery();
}

void ChordsmithEditor::scheduleWindowRecovery()
{
    // One burst per show. Hosts apply the saved screen position just after the
    // editor is attached, so a synchronous correction is overwritten. Later
    // passes only move a window that is still unreachable or too large for the
    // display it landed on, and then this stops. Drags and resizes after that
    // are left alone.
    if (recoveringWindow || recoveryScheduled || ! isShowing() || getPeer() == nullptr)
        return;

    recoveryScheduled = true;
    juce::Component::SafePointer<ChordsmithEditor> safe (this);

    juce::MessageManager::callAsync ([safe]
    {
        if (safe != nullptr)
            safe->recoverWindowIfNeeded();
    });

    juce::Timer::callAfterDelay (250, [safe]
    {
        if (safe != nullptr)
            safe->recoverWindowIfNeeded();
    });

    juce::Timer::callAfterDelay (700, [safe]
    {
        if (safe == nullptr)
            return;
        safe->recoverWindowIfNeeded();
        safe->recoveryScheduled = false;
    });
}

void ChordsmithEditor::recoverWindowIfNeeded()
{
    if (recoveringWindow || ! isShowing() || getPeer() == nullptr)
        return;

    const juce::ScopedValueSetter<bool> guard (recoveringWindow, true);

    float aspect = 0.f;
    if (auto* constrainer = getConstrainer())
    {
        const auto fixed = constrainer->getFixedAspectRatio();
        if (fixed > 0.0)
            aspect = static_cast<float> (fixed);
    }

    chordsmith::recoverTopLevelWindow (*this,
                                      { kEditorMinWidth, kEditorMinHeight },
                                      aspect,
                                      [this] (int width, int height, int minWidth, int minHeight)
                                      {
                                          setResizeLimits (minWidth, minHeight, kEditorMaxWidth, kEditorMaxHeight);
                                          setSize (width, height);
                                      });
}

void ChordsmithEditor::timerCallback()
{
    const bool playing = processor.getInternalPlaying() || processor.getHostPlaying();
    playButton.setButtonText (playing && processor.getInternalPlaying() ? "Pause" : "Play");
    bpmReadout.setText (processor.getHostPlaying() ? "Host" : "Internal", juce::dontSendNotification);
    if (processor.getGeneration() != seenGeneration)
        refresh();
    else if (roll != nullptr)
        roll->setData (processor.getPhrase(), processor.getPlayheadBeats());
}

void ChordsmithEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refresh();
}

bool ChordsmithEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        if (processor.getInternalPlaying())
            processor.pause();
        else
            processor.play();
        return true;
    }
    return false;
}

juce::File ChordsmithEditor::makeDragFile (chordsmith::Part part)
{
    const auto phrase = processor.getPhrase();
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Chordsmith");
    dir.createDirectory();
    const auto cutoff = juce::Time::getCurrentTime() - juce::RelativeTime::hours (2);
    for (const auto& old : dir.findChildFiles (juce::File::findFiles, false, "*.mid"))
        if (old.getLastModificationTime() < cutoff)
            old.deleteFile();
    juce::String symbol = phrase.chords.empty() ? "part" : juce::String (phrase.chords.front().symbol);
    auto file = dir.getChildFile ("Chordsmith_" + juce::String (chordsmith::partName (part)) + "_" + safeToken (symbol) + "_"
                                   + juce::String (static_cast<int> (phrase.settings.seed)) + "_"
                                   + juce::Uuid().toString().substring (0, 8) + ".mid");
    processor.writeMidiFile (part, file);
    status.setText ("Dragging " + file.getFileName() + "  —  drop it on a Reason instrument lane.", juce::dontSendNotification);
    return file;
}

juce::AudioProcessorEditor* ChordsmithProcessor::createEditor()
{
    return new ChordsmithEditor (*this);
}

void ChordsmithEditor::exportMidi()
{
    const auto phrase = processor.getPhrase();
    auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Chordsmith");
    start.createDirectory();
    juce::String symbol = phrase.chords.empty() ? "part" : safeToken (phrase.chords.front().symbol);
    auto suggested = start.getChildFile ("Chordsmith_" + symbol + "_" + juce::String (static_cast<int> (phrase.settings.seed)) + ".mid");
    chooser = std::make_unique<juce::FileChooser> ("Export Chordsmith MIDI", suggested, "*.mid");
    const auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting | juce::FileBrowserComponent::canSelectFiles;
    chooser->launchAsync (flags, [this] (const juce::FileChooser& dialog) {
        auto dest = dialog.getResult();
        if (dest == juce::File())
            return;
        if (! dest.hasFileExtension ("mid"))
            dest = dest.withFileExtension ("mid");
        processor.writeMidiFile (chordsmith::Part::All, dest);
        status.setText ("Exported " + dest.getFullPathName(), juce::dontSendNotification);
    });
}
