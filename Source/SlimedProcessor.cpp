#include "SlimedEditor.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
constexpr const char* keys[7] = { "pitch", "vol", "pan", "low", "high", "tape", "bpm" };

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout() {
    using P = juce::AudioParameterFloat;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> v;
    auto add = [&](const juce::String& id, const juce::String& name, float lo, float hi, float def, float skew = 1.0f) {
        v.push_back(std::make_unique<P>(juce::ParameterID { id, 1 }, name,
                                        juce::NormalisableRange<float>(lo, hi, 0.001f, skew), def));
    };
    for (int s = 0; s < 2; ++s) {
        const juce::String pre = s == 0 ? "A" : "B";
        add(pre + "pitch", pre + " Pitch", -12.0f, 12.0f, 0.0f);
        add(pre + "vol", pre + " Vol", 0.0f, 1.5f, 0.8f);
        add(pre + "pan", pre + " Pan", -1.0f, 1.0f, 0.0f);
        add(pre + "low", pre + " Low Cut", 20.0f, 2000.0f, 20.0f, 0.3f);
        add(pre + "high", pre + " High Cut", 500.0f, 20000.0f, 20000.0f, 0.3f);
        add(pre + "tape", pre + " Tape", 0.0f, 1.0f, 0.0f);
        add(pre + "bpm", pre + " BPM", 40.0f, 240.0f, 120.0f);
        v.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { pre + "sync", 1 }, pre + " Sync", false));
        v.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { pre + "key", 1 }, pre + " Keylock", true));
    }
    add("attack", "Attack", 0.001f, 0.5f, 0.002f, 0.3f);
    add("release", "Release", 0.005f, 2.0f, 0.05f, 0.3f);
    add("out", "Output", 0.0f, 2.0f, 1.0f);
    v.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "gate", 1 }, "Gate", true));
    v.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "layer", 1 }, "Layer",
                                                             juce::StringArray { "A", "B", "A+B" }, 2));
    return { v.begin(), v.end() };
}

// Estima el BPM con autocorrelación del flujo de energía (primeros 20 s, pasos de 0.5 BPM).
double detectBpm(const Slot& sl) {
    const int hop = 512;
    const int n = juce::jmin(sl.audio.getNumSamples() / hop, (int) (20.0 * sl.rate / hop));
    if (n < 64) return 120.0;
    std::vector<float> flux((size_t) n);
    float prev = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float e = sl.audio.getRMSLevel(0, i * hop, hop) + sl.audio.getRMSLevel(1, i * hop, hop);
        flux[(size_t) i] = juce::jmax(0.0f, e - prev);
        prev = e;
    }
    const double frameRate = sl.rate / hop;
    double bestBpm = 120.0, bestScore = -1.0;
    for (double bpm = 70.0; bpm <= 180.0; bpm += 0.5) {
        const int lag = juce::roundToInt(60.0 * frameRate / bpm);
        if (lag <= 0 || lag >= n) continue;
        double score = 0.0;
        for (int i = 0; i + lag < n; ++i) score += flux[(size_t) i] * flux[(size_t) (i + lag)];
        score /= (n - lag);
        if (score > bestScore) { bestScore = score; bestBpm = bpm; }
    }
    return bestBpm;
}
}

SlimedProcessor::SlimedProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "SLIMED", makeLayout()) {
    formats.registerBasicFormats();
    for (int s = 0; s < slots; ++s) {
        const juce::String pre = s == 0 ? "A" : "B";
        for (int k = 0; k < 7; ++k) par[s][k] = apvts.getRawParameterValue(pre + keys[k]);
        syncP[s] = apvts.getRawParameterValue(pre + "sync");
        keyP[s] = apvts.getRawParameterValue(pre + "key");
        for (int p = 0; p < pads; ++p) starts[(size_t) s][(size_t) p] = p / (float) pads;
    }
    attackP = apvts.getRawParameterValue("attack");
    releaseP = apvts.getRawParameterValue("release");
    gateP = apvts.getRawParameterValue("gate");
    layerP = apvts.getRawParameterValue("layer");
    outP = apvts.getRawParameterValue("out");
}

void SlimedProcessor::prepareToPlay(double sr, int block) {
    hostRate = sr;
    for (int s = 0; s < slots; ++s) {
        slotBuf[(size_t) s].setSize(2, juce::jmax(block, 1));
        for (int c = 0; c < 2; ++c) { loCut[(size_t) s][(size_t) c].reset(); hiCut[(size_t) s][(size_t) c].reset(); }
        for (auto& v : voices[(size_t) s]) v = {};
    }
}

Slot::Ptr SlimedProcessor::get(int s) const {
    const juce::SpinLock::ScopedLockType lk(lock);
    return sample[(size_t) s];
}

void SlimedProcessor::setParam(int s, const juce::String& key, float value) {
    if (auto* p = apvts.getParameter(juce::String(s == 0 ? "A" : "B") + key))
        p->setValueNotifyingHost(p->convertTo0to1(value));
}

bool SlimedProcessor::load(int s, const juce::File& file, bool detect) {
    std::unique_ptr<juce::AudioFormatReader> r(formats.createReaderFor(file));
    if (r == nullptr || r->lengthInSamples < 64 || r->lengthInSamples > (juce::int64) r->sampleRate * 600) return false;
    Slot::Ptr sl = new Slot();
    sl->rate = r->sampleRate;
    sl->path = file.getFullPathName();
    sl->audio.setSize(2, (int) r->lengthInSamples);
    r->read(&sl->audio, 0, (int) r->lengthInSamples, 0, true, true);
    {
        const juce::SpinLock::ScopedLockType lk(lock);
        sample[(size_t) s] = sl;
    }
    for (auto& v : voices[(size_t) s]) v.active = false;
    if (detect) setParam(s, "bpm", (float) detectBpm(*sl));
    return true;
}

void SlimedProcessor::chopEqual(int s) {
    for (int p = 0; p < pads; ++p) starts[(size_t) s][(size_t) p] = p / (float) pads;
}

void SlimedProcessor::chopAuto(int s) {
    auto sl = get(s);
    if (sl == nullptr) return;
    const int len = sl->audio.getNumSamples(), hop = 256;
    if (len < hop * 4) { chopEqual(s); return; }
    std::vector<std::pair<float, int>> onsets;
    float prev = 0.0f;
    for (int i = 0; i + hop <= len; i += hop) {
        const float e = sl->audio.getRMSLevel(0, i, hop) + sl->audio.getRMSLevel(1, i, hop);
        onsets.push_back({ juce::jmax(0.0f, e - prev), i });
        prev = e;
    }
    std::sort(onsets.begin(), onsets.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    const int gap = juce::jmax(hop * 8, len / 64);
    std::vector<int> picked { 0 };
    for (const auto& o : onsets) {
        if ((int) picked.size() >= pads) break;
        const bool farEnough = std::all_of(picked.begin(), picked.end(),
                                           [&](int x) { return std::abs(x - o.second) >= gap; });
        if (farEnough) picked.push_back(o.second);
    }
    for (int k = 1; (int) picked.size() < pads; ++k) picked.push_back(k * len / pads);
    std::sort(picked.begin(), picked.end());
    for (int p = 0; p < pads; ++p) starts[(size_t) s][(size_t) p] = picked[(size_t) p] / (float) len;
}

float SlimedProcessor::sliceEnd(int s, int p) const {
    const float a = starts[(size_t) s][(size_t) p].load();
    float e = 1.0f;
    for (const auto& x : starts[(size_t) s]) {
        const float v = x.load();
        if (v > a && v < e) e = v;
    }
    return e;
}

void SlimedProcessor::startPad(int pad) {
    hits.fetch_add(1);
    const int layer = (int) layerP->load();
    for (int s = 0; s < slots; ++s) {
        if (cur[(size_t) s] == nullptr || (layer != 2 && layer != s)) continue;
        Voice v;
        v.active = true;
        v.held = true;
        v.pos = starts[(size_t) s][(size_t) pad].load() * cur[(size_t) s]->audio.getNumSamples();
        voices[(size_t) s][(size_t) pad] = v;
    }
}

void SlimedProcessor::releasePad(int pad) {
    for (int s = 0; s < slots; ++s) voices[(size_t) s][(size_t) pad].held = false;
}

void SlimedProcessor::renderSegment(int from, int to) {
    if (to <= from) return;
    const bool gate = gateP->load() > 0.5f;
    const float up = 1.0f / (attackP->load() * (float) hostRate);
    const float down = 1.0f / (releaseP->load() * (float) hostRate);
    const int grain = juce::jmax(64, (int) (hostRate * 0.05)), hop = grain / 2;

    for (int s = 0; s < slots; ++s) {
        auto& sl = cur[(size_t) s];
        if (sl == nullptr) continue;
        auto& buf = slotBuf[(size_t) s];
        const int len = sl->audio.getNumSamples();
        const double ratio = sl->rate / hostRate;
        const double pitch = std::pow(2.0, par[s][0]->load() / 12.0);
        const double speed = speedNow[(size_t) s];
        const bool keylock = keyNow[(size_t) s];
        const double varispeedInc = ratio * speed * pitch;  // tono y velocidad unidos, como un vinilo
        const double grainInc = ratio * pitch;              // keylock: tono sin cambiar la duración
        const double hopAdvance = hop * ratio * speed;      // avance de lectura entre granos

        for (int p = 0; p < pads; ++p) {
            auto& v = voices[(size_t) s][(size_t) p];
            if (! v.active) continue;
            const double end = juce::jmin((double) sliceEnd(s, p) * len, len - 2.0);
            for (int i = from; i < to; ++i) {
                if (gate && ! v.held) v.env -= down; else v.env += up;
                v.env = juce::jlimit(0.0f, 1.0f, v.env);
                if (gate && ! v.held && v.env <= 0.0f) { v.active = false; break; }

                if (keylock) {
                    if (v.sinceHop <= 0 && v.pos < end) {
                        v.gSrc[v.nextG] = v.pos;
                        v.gAge[v.nextG] = 0;
                        v.nextG ^= 1;
                        v.sinceHop = hop;
                        v.pos += hopAdvance;
                    }
                    --v.sinceHop;

                    float acc[2] { 0.0f, 0.0f };
                    bool any = false;
                    for (int g = 0; g < 2; ++g) {
                        if (v.gAge[g] < 0) continue;
                        const int idx = (int) v.gSrc[g];
                        if (idx + 1 >= len) { v.gAge[g] = -1; continue; }
                        any = true;
                        const float w = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * (float) v.gAge[g] / (float) grain);
                        const float fr = (float) (v.gSrc[g] - idx);
                        for (int ch = 0; ch < 2; ++ch) {
                            const float* d = sl->audio.getReadPointer(ch);
                            acc[ch] += w * (d[idx] + fr * (d[idx + 1] - d[idx]));
                        }
                        v.gSrc[g] += grainInc;
                        if (++v.gAge[g] >= grain) v.gAge[g] = -1;
                    }
                    if (! any && v.pos >= end) { v.active = false; break; }
                    for (int ch = 0; ch < 2; ++ch) buf.addSample(ch, i, v.env * acc[ch]);
                } else {
                    if (v.pos >= end) { v.active = false; break; }
                    const int idx = (int) v.pos;
                    const float fr = (float) (v.pos - idx);
                    for (int ch = 0; ch < 2; ++ch) {
                        const float* d = sl->audio.getReadPointer(ch);
                        buf.addSample(ch, i, v.env * (d[idx] + fr * (d[idx + 1] - d[idx])));
                    }
                    v.pos += varispeedInc;
                }
            }
        }
    }
}

void SlimedProcessor::finishSlot(int s, juce::AudioBuffer<float>& out, int n) {
    if (cur[(size_t) s] == nullptr) return;
    auto& b = slotBuf[(size_t) s];
    const float vol = par[s][1]->load(), pan = par[s][2]->load();
    const float low = par[s][3]->load(), high = par[s][4]->load(), tape = par[s][5]->load();
    if (tape > 0.001f) {  // saturación tipo cinta
        const float d = 1.0f + tape * 4.0f, norm = std::tanh(d);
        for (int c = 0; c < 2; ++c) {
            float* x = b.getWritePointer(c);
            for (int i = 0; i < n; ++i) x[i] = x[i] * (1.0f - tape) + tape * std::tanh(x[i] * d) / norm;
        }
    }
    const double nyq = hostRate * 0.45;
    for (int c = 0; c < 2; ++c) {
        loCut[(size_t) s][(size_t) c].setCoefficients(juce::IIRCoefficients::makeHighPass(hostRate, juce::jmin((double) low, nyq)));
        hiCut[(size_t) s][(size_t) c].setCoefficients(juce::IIRCoefficients::makeLowPass(hostRate, juce::jmin((double) high, nyq)));
        loCut[(size_t) s][(size_t) c].processSamples(b.getWritePointer(c), n);
        hiCut[(size_t) s][(size_t) c].processSamples(b.getWritePointer(c), n);
    }
    out.addFrom(0, 0, b, 0, 0, n, vol * juce::jmin(1.0f, 1.0f - pan));
    out.addFrom(1, 0, b, 1, 0, n, vol * juce::jmin(1.0f, 1.0f + pan));
}

void SlimedProcessor::processBlock(juce::AudioBuffer<float>& out, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int n = out.getNumSamples();
    out.clear();
    {
        const juce::SpinLock::ScopedTryLockType lk(lock);
        if (! lk.isLocked()) return;
        cur = sample;
    }
    if (n <= 0) return;

    // BPM del host (FL Studio y Ableton lo envían en el playhead)
    double hb = 120.0;
    if (auto* ph = getPlayHead()) {
        if (auto info = ph->getPosition()) {
            if (auto bpm = info->getBpm()) hb = *bpm;
        }
    }
    hostBpm = hb;
    for (int s = 0; s < slots; ++s) {
        const bool sync = syncP[s]->load() > 0.5f;
        speedNow[(size_t) s] = sync ? juce::jlimit(0.25, 4.0, hostBpm / juce::jmax(1.0, (double) par[s][6]->load())) : 1.0;
        keyNow[(size_t) s] = keyP[s]->load() > 0.5f;
    }

    for (auto& b : slotBuf) {
        if (b.getNumSamples() < n) b.setSize(2, n);
        b.clear();
    }

    const unsigned on = uiOn.exchange(0), off = uiOff.exchange(0);
    for (int p = 0; p < pads; ++p) {
        if (on & (1u << p)) startPad(p);
        if (off & (1u << p)) releasePad(p);
    }

    int pos = 0;
    for (const auto meta : midi) {
        const int at = juce::jlimit(pos, n, meta.samplePosition);
        renderSegment(pos, at);
        pos = at;
        const auto msg = meta.getMessage();
        const int pad = msg.getNoteNumber() - baseNote;
        const bool inRange = pad >= 0 && pad < pads;
        if (inRange && msg.isNoteOn()) startPad(pad);
        else if (inRange && msg.isNoteOff()) releasePad(pad);
    }
    renderSegment(pos, n);
    for (int s = 0; s < slots; ++s) finishSlot(s, out, n);
    out.applyGain(outP->load());
    for (auto& c : cur) c = nullptr;
}

void SlimedProcessor::getStateInformation(juce::MemoryBlock& data) {
    auto st = apvts.copyState();
    for (int s = 0; s < slots; ++s) {
        auto sl = get(s);
        st.setProperty("path" + juce::String(s), sl ? sl->path : juce::String(), nullptr);
        for (int p = 0; p < pads; ++p)
            st.setProperty("s" + juce::String(s) + "_" + juce::String(p), starts[(size_t) s][(size_t) p].load(), nullptr);
    }
    if (auto xml = st.createXml()) copyXmlToBinary(*xml, data);
}

void SlimedProcessor::setStateInformation(const void* data, int size) {
    auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr) return;
    auto st = juce::ValueTree::fromXml(*xml);
    if (! st.isValid()) return;
    apvts.replaceState(st);
    for (int s = 0; s < slots; ++s) {
        const auto path = st.getProperty("path" + juce::String(s)).toString();
        if (path.isNotEmpty()) load(s, juce::File(path), false);  // no re-detectar: se conserva el BPM guardado
        for (int p = 0; p < pads; ++p) {
            const auto id = "s" + juce::String(s) + "_" + juce::String(p);
            starts[(size_t) s][(size_t) p] = (float) (double) st.getProperty(id, double(p) / pads);
        }
    }
}

juce::AudioProcessorEditor* SlimedProcessor::createEditor() { return new SlimedEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SlimedProcessor(); }
