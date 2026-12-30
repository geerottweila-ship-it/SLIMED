#pragma once
#include "SlimedProcessor.h"
#include <cmath>

inline const juce::Colour slimeGreen(0xff7cff3a), slimeInk(0xff0a2a0a), slimeDark(0xff0c1a0e), slimePanel(0xff1d3a22);

// Knobs estilo panel de hardware, en verde slime
struct SlimeLAF : juce::LookAndFeel_V4 {
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override {
        auto b = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(4.0f);
        const auto c = b.getCentre();
        const float r = juce::jmin(b.getWidth(), b.getHeight()) * 0.5f - 4.0f;
        const float ang = start + pos * (end - start);
        g.setColour(juce::Colour(0xff050d06));
        g.fillEllipse(b);
        juce::Path track;
        track.addCentredArc(c.x, c.y, r, r, 0.0f, start, end, true);
        g.setColour(slimeInk.brighter(0.25f));
        g.strokePath(track, juce::PathStrokeType(3.0f));
        juce::Path value;
        value.addCentredArc(c.x, c.y, r, r, 0.0f, start, ang, true);
        g.setColour(slimeGreen);
        g.strokePath(value, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse(c.x + std::sin(ang) * r - 3.0f, c.y - std::cos(ang) * r - 3.0f, 6.0f, 6.0f);
        g.setColour(juce::Colours::white.withAlpha(0.15f));
        g.fillEllipse(c.x - r * 0.5f, c.y - r * 0.6f, r * 0.6f, r * 0.3f);
    }
};

// Gloop, la mascota: un bicho slime que da botes al tocar un pad
struct Mascot : juce::Component {
    float squash = 0.0f;
    void paint(juce::Graphics& g) override {
        const auto b = getLocalBounds().toFloat().reduced(4.0f);
        const float w = juce::jmin(b.getWidth() * 0.42f, b.getHeight() * 0.42f) * (1.0f + squash * 0.12f);
        const float cx = b.getCentreX(), top = b.getY() + b.getHeight() * 0.18f * (1.0f - squash * 0.3f), bot = b.getBottom() - 4.0f;
        g.setColour(slimeGreen);
        g.fillEllipse(cx - w, top, 2.0f * w, 2.0f * w);
        g.fillRect(juce::Rectangle<float>(cx - w, top + w, 2.0f * w, bot - top - w));
        for (int i = 0; i < 4; ++i) {
            const float x = cx - w * 0.75f + (float) i * w * 0.5f, len = 4.0f + (float) ((i * 7) % 5) * 2.0f;
            g.fillRoundedRectangle(x, bot - 6.0f, w * 0.24f, len + 6.0f, w * 0.12f);
        }
        const float ey = top + w * 0.8f;
        g.setColour(juce::Colours::white);
        g.fillEllipse(cx - w * 0.72f, ey - w * 0.22f, w * 0.44f, w * 0.44f);
        g.fillEllipse(cx + w * 0.28f, ey - w * 0.22f, w * 0.44f, w * 0.44f);
        g.setColour(slimeInk);
        g.fillEllipse(cx - w * 0.57f, ey - w * 0.07f, w * 0.14f, w * 0.14f);
        g.fillEllipse(cx + w * 0.43f, ey - w * 0.07f, w * 0.14f, w * 0.14f);
        g.fillEllipse(cx - w * 0.28f, top + w * 1.25f, w * 0.56f, w * 0.32f * (1.0f + squash));
        g.setColour(juce::Colours::white.withAlpha(0.35f));
        g.fillEllipse(cx - w * 0.7f, top + w * 0.25f, w * 0.35f, w * 0.2f);
    }
};

struct Knob : juce::Component {
    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    Knob(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& name) {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        label.setText(name, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, slimeGreen);
        addAndMakeVisible(slider);
        addAndMakeVisible(label);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, id, slider);
    }
    void resized() override {
        auto b = getLocalBounds();
        label.setBounds(b.removeFromTop(14));
        slider.setBounds(b.reduced(2));
    }
};

struct PadButton : juce::TextButton {
    std::function<void(bool)> onPress;
    void mouseDown(const juce::MouseEvent& e) override { TextButton::mouseDown(e); if (onPress) onPress(true); }
    void mouseUp(const juce::MouseEvent& e) override { TextButton::mouseUp(e); if (onPress) onPress(false); }
};

// Forma de onda con marcadores de corte; arrastra para mover el corte del pad seleccionado
struct WavePanel : juce::Component, juce::FileDragAndDropTarget {
    WavePanel(SlimedProcessor& p, int s) : proc(p), slot(s) {}

    void paint(juce::Graphics& g) override {
        g.fillAll(slimeDark);
        g.setColour(slimePanel);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.0f), 8.0f, 1.0f);
        auto sl = proc.get(slot);
        if (sl == nullptr || sl->audio.getNumSamples() == 0) {
            g.setColour(juce::Colours::grey);
            g.drawText("Arrastra un audio aqui", getLocalBounds(), juce::Justification::centred);
            return;
        }
        const int n = sl->audio.getNumSamples(), w = juce::jmax(1, getWidth()), h = getHeight();
        g.setColour(slimeGreen.withAlpha(0.8f));
        for (int x = 0; x < w; ++x) {
            const int a = (int) ((juce::int64) x * n / w);
            const int len = juce::jmax(1, juce::jmin(n - a, n / w));
            const float pk = juce::jmin(1.0f, sl->audio.getMagnitude(0, a, len));
            g.drawVerticalLine(x, h * 0.5f - pk * h * 0.45f, h * 0.5f + pk * h * 0.45f);
        }
        for (int p = 0; p < SlimedProcessor::pads; ++p) {
            const int x = (int) (proc.starts[(size_t) slot][(size_t) p].load() * w);
            const bool sel = p == proc.selectedPad;
            g.setColour(sel ? juce::Colours::white : slimeGreen.withAlpha(0.45f));
            g.drawVerticalLine(x, 0.0f, (float) h);
            g.setColour(sel ? juce::Colours::white : slimeGreen);
            g.drawText(juce::String(p + 1), x + 3, 2, 22, 14, juce::Justification::left);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (proc.get(slot) == nullptr) return;
        const float t = (float) e.x / (float) juce::jmax(1, getWidth());
        int best = 0;
        float bd = 1.0e9f;
        for (int p = 0; p < SlimedProcessor::pads; ++p) {
            const float d = std::abs(proc.starts[(size_t) slot][(size_t) p].load() - t);
            if (d < bd) { bd = d; best = p; }
        }
        proc.selectedPad = best;
        dragging = true;
        moveCut(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (dragging) moveCut(e); }
    void mouseUp(const juce::MouseEvent&) override { dragging = false; }

    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void filesDropped(const juce::StringArray& files, int, int) override {
        if (proc.load(slot, juce::File(files[0]))) repaint();
    }

private:
    void moveCut(const juce::MouseEvent& e) {
        proc.starts[(size_t) slot][(size_t) proc.selectedPad] = juce::jlimit(0.0f, 0.999f, (float) e.x / (float) juce::jmax(1, getWidth()));
        repaint();
    }
    SlimedProcessor& proc;
    int slot;
    bool dragging = false;
};

class SlimedEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit SlimedEditor(SlimedProcessor&);
    ~SlimedEditor() override { setLookAndFeel(nullptr); }
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    SlimedProcessor& proc;
    SlimeLAF laf;
    Mascot mascot;
    std::array<std::unique_ptr<WavePanel>, 2> waves;
    std::array<juce::TextButton, 2> loadBtn, chopBtn, equalBtn;
    std::vector<std::unique_ptr<Knob>> knobs;  // 7 por slot: A y luego B
    std::unique_ptr<Knob> attackK, releaseK, outK;
    juce::ToggleButton gate;
    juce::ComboBox layer;
    std::array<juce::TextButton, 2> syncBtn, keyBtn;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> toggleAtt;
    std::array<PadButton, 16> padBtns;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> gateAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> layerAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    int seenHits = 0;
};
