#include "SlimedEditor.h"

SlimedEditor::SlimedEditor(SlimedProcessor& p) : AudioProcessorEditor(p), proc(p) {
    setLookAndFeel(&laf);
    setSize(920, 660);
    addAndMakeVisible(mascot);

    const char* names[7] = { "PITCH", "VOL", "PAN", "LOW", "HIGH", "TAPE", "BPM" };
    const char* keys[7] = { "pitch", "vol", "pan", "low", "high", "tape", "bpm" };
    for (int s = 0; s < 2; ++s) {
        const juce::String pre = s == 0 ? "A" : "B";
        waves[(size_t) s] = std::make_unique<WavePanel>(p, s);
        addAndMakeVisible(*waves[(size_t) s]);

        loadBtn[(size_t) s].setButtonText("Cargar " + pre);
        chopBtn[(size_t) s].setButtonText("Auto chop");
        equalBtn[(size_t) s].setButtonText("Iguales");
        loadBtn[(size_t) s].onClick = [this, s] {
            chooser = std::make_unique<juce::FileChooser>("Elige un sample", juce::File(), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this, s](const juce::FileChooser& fc) {
                    const auto f = fc.getResult();
                    if (f.existsAsFile()) proc.load(s, f);
                    repaint();
                });
        };
        chopBtn[(size_t) s].onClick = [this, s] { proc.chopAuto(s); repaint(); };
        equalBtn[(size_t) s].onClick = [this, s] { proc.chopEqual(s); repaint(); };
        addAndMakeVisible(loadBtn[(size_t) s]);
        addAndMakeVisible(chopBtn[(size_t) s]);
        addAndMakeVisible(equalBtn[(size_t) s]);

        auto& sy = syncBtn[(size_t) s];
        auto& ky = keyBtn[(size_t) s];
        sy.setButtonText("SYNC");
        ky.setButtonText("KEYLOCK");
        for (auto* b : { &sy, &ky }) {
            b->setClickingTogglesState(true);
            b->setColour(juce::TextButton::buttonOnColourId, slimeGreen);
            b->setColour(juce::TextButton::textColourOnId, slimeInk);
            addAndMakeVisible(*b);
        }
        toggleAtt.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, pre + "sync", sy));
        toggleAtt.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, pre + "key", ky));

        for (int k = 0; k < 7; ++k) {
            knobs.push_back(std::make_unique<Knob>(proc.apvts, pre + keys[k], names[k]));
            addAndMakeVisible(*knobs.back());
        }
    }

    attackK = std::make_unique<Knob>(proc.apvts, "attack", "ATTACK");
    releaseK = std::make_unique<Knob>(proc.apvts, "release", "RELEASE");
    outK = std::make_unique<Knob>(proc.apvts, "out", "OUTPUT");
    addAndMakeVisible(*attackK);
    addAndMakeVisible(*releaseK);
    addAndMakeVisible(*outK);

    gate.setButtonText("GATE");
    addAndMakeVisible(gate);
    layer.addItem("A", 1);
    layer.addItem("B", 2);
    layer.addItem("A+B", 3);
    addAndMakeVisible(layer);
    gateAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, "gate", gate);
    layerAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc.apvts, "layer", layer);

    for (int i = 0; i < 16; ++i) {
        auto& b = padBtns[(size_t) i];
        b.setButtonText(juce::String(i + 1));
        b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff17301b));
        b.setColour(juce::TextButton::buttonOnColourId, slimeGreen);
        b.setColour(juce::TextButton::textColourOffId, slimeGreen);
        b.setColour(juce::TextButton::textColourOnId, slimeInk);
        b.onPress = [this, i](bool down) { proc.selectedPad = i; proc.trigger(i, down); };
        addAndMakeVisible(b);
    }
    startTimerHz(30);
}

void SlimedEditor::paint(juce::Graphics& g) {
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1b2b14), 0.0f, 0.0f,
                                           juce::Colour(0xff060d07), 0.0f, (float) getHeight(), false));
    g.fillAll();
    g.setColour(slimeGreen);
    g.setFont(juce::Font(34.0f, juce::Font::bold));
    g.drawText("SLIMED", 24, 16, 300, 44, juce::Justification::left);
    g.setColour(slimeGreen.withAlpha(0.6f));
    g.setFont(juce::Font(13.0f));
    g.drawText("Gloop te ayuda a trocear", 26, 56, 300, 18, juce::Justification::left);
}

void SlimedEditor::resized() {
    auto r = getLocalBounds().reduced(12);

    auto top = r.removeFromTop(64);
    mascot.setBounds(top.removeFromRight(96));
    layer.setBounds(top.removeFromRight(110).reduced(0, 18));

    auto bottom = r.removeFromBottom(250);
    auto padArea = bottom.removeFromLeft(bottom.getWidth() * 3 / 5).reduced(0, 6);
    const int cw = padArea.getWidth() / 4, ch = padArea.getHeight() / 4;
    for (int i = 0; i < 16; ++i) {  // pad 1 abajo a la izquierda, como una MPC
        const juce::Rectangle<int> cell(padArea.getX() + (i % 4) * cw, padArea.getY() + (3 - i / 4) * ch, cw, ch);
        padBtns[(size_t) i].setBounds(cell.reduced(4));
    }

    auto master = bottom.reduced(12, 6);
    gate.setBounds(master.removeFromTop(28).removeFromLeft(110));
    const int kw = master.getWidth() / 3;
    attackK->setBounds(master.removeFromLeft(kw));
    releaseK->setBounds(master.removeFromLeft(kw));
    outK->setBounds(master);

    for (int s = 0; s < 2; ++s) {
        auto row = r.removeFromTop(r.getHeight() / (2 - s)).reduced(0, 6);
        auto header = row.removeFromTop(28);
        loadBtn[(size_t) s].setBounds(header.removeFromLeft(110).reduced(2));
        chopBtn[(size_t) s].setBounds(header.removeFromLeft(100).reduced(2));
        equalBtn[(size_t) s].setBounds(header.removeFromLeft(100).reduced(2));
        syncBtn[(size_t) s].setBounds(header.removeFromLeft(70).reduced(2));
        keyBtn[(size_t) s].setBounds(header.removeFromLeft(90).reduced(2));
        auto knobRow = row.removeFromBottom(96);
        for (int k = 0; k < 7; ++k)
            knobs[(size_t) (s * 7 + k)]->setBounds(knobRow.removeFromLeft(knobRow.getWidth() / (7 - k)));
        waves[(size_t) s]->setBounds(row.reduced(0, 4));
    }
}

void SlimedEditor::timerCallback() {
    const int h = proc.hits.load();
    if (h != seenHits) { seenHits = h; mascot.squash = 1.0f; }
    mascot.squash *= 0.85f;
    if (mascot.squash < 0.01f) mascot.squash = 0.0f;
    mascot.repaint();
    for (auto& w : waves) w->repaint();
}
