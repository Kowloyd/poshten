// POSHTEN — Physical Modeling Piano by fiftyONE3
// MidiLearn.h : MIDI Learn — svaka kontrola može da se veže za bilo koji MIDI CC (0–127).
// Desni klik na kontrolu → "MIDI Learn" → pomjerite kontroler. Mapiranja se čuvaju sa projektom.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

namespace poshten
{
class MidiLearn
{
public:
    explicit MidiLearn (juce::AudioProcessorValueTreeState& s) : state (s)
    {
        for (auto& m : map) m.store (nullptr);
        lastIn.fill (-1); lastSent.fill (-1);
    }

    // --- message thread ---
    void startLearning (const juce::String& paramID) { learning.store (state.getParameter (paramID)); }
    void cancelLearning()                            { learning.store (nullptr); }
    bool isLearning (const juce::String& paramID) const
    {
        auto* p = learning.load();
        return p != nullptr && p == state.getParameter (paramID);
    }
    bool anyLearning() const { return learning.load() != nullptr; }

    void clear (const juce::String& paramID)
    {
        auto* p = state.getParameter (paramID);
        for (auto& m : map) if (m.load() == p) m.store (nullptr);
        changed.store (true);
    }
    void clearAll() { for (auto& m : map) m.store (nullptr); changed.store (true); }

    int ccFor (const juce::String& paramID) const
    {
        auto* p = state.getParameter (paramID);
        for (int i = 0; i < 128; ++i) if (map[(size_t) i].load() == p && p != nullptr) return i;
        return -1;
    }

    // --- audio thread ---
    // vraća true ako je CC potrošen (naučen ili mapiran)
    bool handleController (int cc, int value)
    {
        if (cc < 0 || cc > 127) return false;
        if (auto* p = learning.exchange (nullptr))
        {
            for (auto& m : map) if (m.load() == p) m.store (nullptr);
            map[(size_t) cc].store (p);
            changed.store (true);
        }
        if (auto* p = map[(size_t) cc].load())
        {
            lastIn[(size_t) cc] = value;
            lastSent[(size_t) cc] = value;
            // audio nit ne javlja hostu direktno: zahtjev ide u lock-free red, primjenjuje ga message nit
            int s1, n1, s2, n2;
            fifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 > 0) { pending[(size_t) s1] = { p, (float) value / 127.0f }; fifo.finishedWrite (1); }
            return true;
        }
        return false;
    }

    // --- message thread (timer): primjena naučenih CC promjena na parametre
    void applyPending()
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        auto apply = [this] (int start, int num)
        {
            for (int i = start; i < start + num; ++i)
            {
                auto& e = pending[(size_t) i];
                e.param->beginChangeGesture(); e.param->setValueNotifyingHost (e.value); e.param->endChangeGesture();
            }
        };
        apply (s1, n1); apply (s2, n2);
        fifo.finishedRead (n1 + n2);
    }

    // MIDI out povratna informacija za motorizovane/LED kontrolere
    void appendFeedback (juce::MidiBuffer& out, int channel = 1)
    {
        for (int cc = 0; cc < 128; ++cc)
            if (auto* p = map[(size_t) cc].load())
            {
                const int v = juce::jlimit (0, 127, juce::roundToInt (p->getValue() * 127.0f));
                if (v != lastSent[(size_t) cc])
                {
                    lastSent[(size_t) cc] = v;
                    if (v != lastIn[(size_t) cc]) out.addEvent (juce::MidiMessage::controllerEvent (channel, cc, v), 0);
                }
            }
    }

    bool consumeChanged() { return changed.exchange (false); }

    // --- stanje ---
    juce::ValueTree toValueTree() const
    {
        juce::ValueTree t ("MIDILEARN");
        for (int cc = 0; cc < 128; ++cc)
            if (auto* p = map[(size_t) cc].load())
            {
                juce::ValueTree m ("MAP");
                m.setProperty ("cc", cc, nullptr);
                m.setProperty ("param", p->getParameterID(), nullptr);
                t.addChild (m, -1, nullptr);
            }
        return t;
    }
    void fromValueTree (const juce::ValueTree& t)
    {
        clearAll();
        for (auto m : t)
        {
            const int cc = m.getProperty ("cc", -1);
            if (cc >= 0 && cc < 128)
                if (auto* p = state.getParameter (m.getProperty ("param").toString())) map[(size_t) cc].store (p);
        }
    }

private:
    juce::AudioProcessorValueTreeState& state;
    std::array<std::atomic<juce::RangedAudioParameter*>, 128> map;
    std::atomic<juce::RangedAudioParameter*> learning { nullptr };
    std::array<int, 128> lastIn {}, lastSent {};
    std::atomic<bool> changed { false };
    struct Pending { juce::RangedAudioParameter* param = nullptr; float value = 0; };
    std::array<Pending, 512> pending {};
    juce::AbstractFifo fifo { 512 };
};

} // namespace poshten
