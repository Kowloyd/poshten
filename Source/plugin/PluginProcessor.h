// POSHTEN — Physical Modeling Piano by fiftyONE3
// PluginProcessor.h
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../dsp/PoshtenSynth.h"
#include "Parameters.h"
#include "MidiLearn.h"
#include "UserPresets.h"
#include "Presets.h"
#include "OscPresets.h"

namespace poshten
{
// Lock-free red MIDI poruka iz GUI-ja (točkovi, pedale) ka audio niti
class GuiMidiFifo
{
public:
    void push (const juce::MidiMessage& m)
    {
        if (m.getRawDataSize() > 3) return;
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 == 0) return;
        auto& e = buf[(size_t) s1];
        e.size = m.getRawDataSize();
        std::memcpy (e.data, m.getRawData(), (size_t) e.size);
        fifo.finishedWrite (1);
    }
    void popInto (juce::MidiBuffer& out)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        for (int i = s1; i < s1 + n1; ++i) out.addEvent (buf[(size_t) i].data, buf[(size_t) i].size, 0);
        for (int i = s2; i < s2 + n2; ++i) out.addEvent (buf[(size_t) i].data, buf[(size_t) i].size, 0);
        fifo.finishedRead (n1 + n2);
    }
private:
    struct Msg { juce::uint8 data[3] {}; int size = 0; };
    std::array<Msg, 256> buf {};
    juce::AbstractFifo fifo { 256 };
};
} // namespace poshten

class PoshtenProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    PoshtenProcessor();
    ~PoshtenProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "POSHTEN"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return poshten::kNumFactoryPresets; }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- za editor (message thread) ---
    void applyPresetValues (const poshten::FactoryPreset& p);
    void applyCharacter (int c) { applyPresetValues (poshten::characterPreset (c)); }
    void applyOscPreset (int osc, int index);

    // --- preseti engine-a (fabričke banke 3 × 300) i globalni inteligentni RANDOM
    void loadEnginePreset (int engine, int index);
    void stepEnginePreset (int engine, int delta);
    void applyEngineValues (int engine, const std::vector<float>& values);
    void randomizeEngine (int engine, juce::uint64 seed);
    void randomizeGlobal();
    juce::String getEnginePresetName (int engine) const;
    int getEnginePresetIndex (int engine) const { return enginePresetIndex[juce::jlimit (0, 2, engine)].load(); }
    void setEnginePresetName (int engine, const juce::String& name, int factoryIndex);
    void applyFullState (juce::ValueTree t, const juce::String& name);     // FULL preset (korisnički)
    poshten::UserPresetManager userPresets { *this };
    juce::String getPresetName() const { const juce::SpinLock::ScopedLockType l (nameLock); return currentPresetName; }
    void setPresetName (const juce::String& n) { const juce::SpinLock::ScopedLockType l (nameLock); currentPresetName = n; }
    std::atomic<int> oscPresetIndex[2] { 62, 1 };

    juce::AudioProcessorValueTreeState apvts;
    poshten::MidiLearn midiLearn { apvts };
    poshten::GuiMidiFifo guiMidi;               // točkovi i pedale iz GUI-ja (lock-free)

    // stanje izvođenja za prikaz
    std::atomic<float> uiBend { 0 }, uiMod { 0 }, uiSustain { 0 }, uiSoft { 0 }, uiLevel { 0 };
    std::atomic<bool>  uiSostenuto { false };
    std::atomic<float> uiLimiter { 1.0f };      // pojačanje limitera na kraju bloka (1 = bez rada)
    std::atomic<int>   uiSafetyResets { 0 };    // koliko puta je zaštita od NaN morala da reaguje (treba da ostane 0)
    std::atomic<int>   uiVoices { 0 }, uiVoicesPhy { 0 }, uiVoicesVlt { 0 }, uiVoicesSpc { 0 };
    std::atomic<float> editorScale { 0.0f };   // 0 = još nije otvaran (editor bira veličinu po ekranu)

    poshten::PoshtenSynth& getSynth() { return synth; }   // samo za testove

private:
    poshten::PoshtenSynth synth;
    int currentProgram = 0;
    double lastSampleRate = 0;
    bool sostenutoDown = false;
    std::vector<float> scratch;
    juce::MidiBuffer midiOutBuf;
    juce::SpinLock nameLock;
    juce::String currentPresetName { "Concert Upright" };
    juce::String enginePresetName[3] { "Concert Upright", "Init", "String Machine + Warm Saw" };
    std::atomic<int> enginePresetIndex[3] { -1, -1, -1 };
    juce::Random presetRandom;

    // keširani pokazivači na vrijednosti parametara (bez traženja po imenu u audio niti)
    enum { kOn, kLevel, kCh, kKeyLo, kKeyHi, kTrans, kVoices, kA, kD, kS, kR, kNumCommon };
    static constexpr int kNumGlobal = 12, kNumPhy = 20, kNumOsc = 17;
    std::atomic<float>* rGlb[kNumGlobal] {};
    std::atomic<float>* rPhyC[kNumCommon] {};
    std::atomic<float>* rVltC[kNumCommon] {};
    std::atomic<float>* rPhy[kNumPhy] {};
    std::atomic<float>* rOsc[2][kNumOsc] {};
    std::atomic<float>* rSpcC[kNumCommon] {};
    enum { aOn, aMode, aRange, aDiv, aSync, aHz, aGate, aHold, kNumArp };
    std::atomic<float>* rArp[3][kNumArp] {};               // [PHYSICAL, SPECTRAL, VOLTAGE]
    std::vector<std::atomic<float>*> rSpc;                 // redom kao spectralParamTable()
    static constexpr int kNumVx = 16;                      // sync, fm, ring + 13 SHIMMER
    std::atomic<float>* rVx[kNumVx] {};
    void cacheParameterPointers();

    void timerCallback() override { midiLearn.applyPending(); }
    void updateEngineParams();
    void handleMidi (const juce::MidiMessage& m, juce::MidiBuffer& out, int samplePos);
    static void migrateLegacyState (juce::ValueTree& t);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PoshtenProcessor)
};
