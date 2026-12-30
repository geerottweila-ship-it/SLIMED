#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>

struct Slot : juce::ReferenceCountedObject {
    using Ptr = juce::ReferenceCountedObjectPtr<Slot>;
    juce::AudioBuffer<float> audio;  // siempre estéreo
    double rate = 44100.0;
    juce::String path;
};

class SlimedProcessor : public juce::AudioProcessor {
public:
    static constexpr int pads = 16, slots = 2, baseNote = 36;
    SlimedProcessor();

    bool load(int slot, const juce::File& file, bool detectBpm = true);
    void chopAuto(int slot);
    void chopEqual(int slot);
    Slot::Ptr get(int slot) const;
    float sliceEnd(int slot, int pad) const;
    void trigger(int pad, bool down) { (down ? uiOn : uiOff).fetch_or(1u << pad); }

    std::array<std::array<std::atomic<float>, pads>, slots> starts;
    juce::AudioProcessorValueTreeState apvts;
    int selectedPad = 0;          // lo usa solo la interfaz
    std::atomic<int> hits { 0 };  // para que Gloop reaccione

    void prepareToPlay(double sr, int block) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SLIMED"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

private:
    struct Voice {
        bool active = false, held = false;
        double pos = 0;               // posición de lectura (modo varispeed) o de siguiente grano
        float env = 0;
        double gSrc[2] {};            // keylock: dos granos solapados
        int gAge[2] { -1, -1 };
        int nextG = 0, sinceHop = 0;
    };
    void startPad(int pad);
    void releasePad(int pad);
    void renderSegment(int from, int to);
    void finishSlot(int slot, juce::AudioBuffer<float>& out, int n);
    void setParam(int slot, const juce::String& key, float value);

    std::array<std::array<Voice, pads>, slots> voices;
    std::array<Slot::Ptr, slots> sample, cur;
    std::array<juce::AudioBuffer<float>, slots> slotBuf;
    std::array<std::array<juce::IIRFilter, 2>, slots> loCut, hiCut;
    std::atomic<float>* par[slots][7] {};  // pitch, vol, pan, low, high, tape, bpm
    std::atomic<float>* syncP[slots] {};
    std::atomic<float>* keyP[slots] {};
    std::array<double, slots> speedNow { 1.0, 1.0 };
    std::array<bool, slots> keyNow { true, true };
    double hostBpm = 120.0;
    std::atomic<float>* attackP = nullptr;
    std::atomic<float>* releaseP = nullptr;
    std::atomic<float>* gateP = nullptr;
    std::atomic<float>* layerP = nullptr;
    std::atomic<float>* outP = nullptr;
    mutable juce::SpinLock lock;
    juce::AudioFormatManager formats;
    std::atomic<unsigned> uiOn { 0 }, uiOff { 0 };
    double hostRate = 44100.0;
};
