// POSHTEN — Physical Modeling Piano by fiftyONE3
// GenerateFactoryBanks.cpp : pravi fabričke banke (300 preseta po engine-u) po pravilima iz PresetRules.h.
//
// Svaki kandidat se postavlja kroz parametre pravog PoshtenProcessor-a i renderuje (akord mf, nota pp, nota ff, rep).
// Prihvata se samo ako prođe validaciju:
//   - nema NaN/Inf
//   - akord mf: RMS između −36 i −24 dBFS (ujednačena glasnoća preseta), limiter ne smanjuje više od 4 dB
//   - pp nota čujna (RMS > −62 dBFS); ff jača od pp za ≥ 3 dB (osim kategorija koje po prirodi ne reaguju na udar)
//   - glasovi se oslobode posle otpuštanja (u vremenu koje kategorija dozvoljava)
//   - različitost: parametri se razlikuju od svih prihvaćenih u engine-u, a zvučni otisak od prihvaćenih u kategoriji
// Upotreba: poshten_preset_gen <engine 0|1|2> <izlazni .inc> [banke drugih engine-a …]  (imena ostaju jedinstvena)
//           poshten_preset_gen <engine> - --random N                                (provjera globalnog RANDOM-a)
#include <juce_audio_formats/juce_audio_formats.h>
#include "../../Source/plugin/PluginProcessor.h"
#include "../../Source/presets/PresetRules.h"
#include "../../Source/presets/EnginePresets.h"
#include "../../Source/dsp/common/DspUtil.h"
#include <set>
#include <map>

using namespace poshten;
using namespace poshten::presets;

namespace
{
constexpr double kFs = 48000.0;
constexpr int kRenderBlock = 512;

struct Metrics
{
    bool finite = true;
    double chordDb = -200, ppDb = -200, ffDb = -200, limMinDb = 0, tail = 0;
    std::vector<double> print;          // zvučni otisak: oktavni opsezi (relativno), centroid, opadanje, širina
    std::string reason;
};

double db (double rms) { return 20.0 * std::log10 (std::max (1e-12, rms)); }

class Harness
{
public:
    explicit Harness (int engine) : e (engine)
    {
        proc.setPlayConfigDetails (0, 2, kFs, kRenderBlock);
        proc.prepareToPlay (kFs, kRenderBlock);
        const char* pre[3] { "phy", "spc", "vlt" };
        for (int k = 0; k < 3; ++k)
        {
            set (juce::String (pre[k]) + ".on", k == e ? 1.0f : 0.0f);
            set (juce::String (pre[k]) + ".arpOn", 0.0f);
            set (juce::String (pre[k]) + ".level", 0.8f);
        }
        set ("glb.master", 0.0f);
        set ("glb.modDepth", 0.0f);
    }

    void set (const juce::String& id, float plain)
    {
        auto* p = proc.apvts.getParameter (id);
        jassert (p != nullptr);
        if (p) p->setValueNotifyingHost (p->convertTo0to1 (plain));
    }
    float normalised (const juce::String& id, float plain)
    {
        auto* p = proc.apvts.getParameter (id);
        return p ? p->convertTo0to1 (plain) : 0.0f;
    }
    bool hasParam (const juce::String& id) { return proc.apvts.getParameter (id) != nullptr; }

    void apply (const std::vector<float>& v)
    {
        const auto& r = rules (e);
        for (size_t i = 0; i < r.params.size(); ++i) set (r.params[i], v[i]);
    }

    // render: akord (C3 E3 G3 C4, vel 80) 0–1.6 s, A4 pp (vel 25) 2.4–3.0 s, A4 ff (vel 120) 3.4–4.0 s, rep
    Metrics measure (float maxTail)
    {
        Metrics m;
        proc.prepareToPlay (kFs, kRenderBlock);      // čisto stanje za svaki kandidat
        juce::AudioBuffer<float> buf (2, kRenderBlock);
        const int total = (int) ((4.0 + maxTail + 0.3) * kFs);
        struct Ev { int t; juce::MidiMessage msg; };
        std::vector<Ev> ev;
        auto at = [] (double s) { return (int) (s * kFs); };
        for (int n : { 48, 52, 55, 60 }) { ev.push_back ({ at (0.0), juce::MidiMessage::noteOn (1, n, (juce::uint8) 80) }); ev.push_back ({ at (1.6), juce::MidiMessage::noteOff (1, n) }); }
        ev.push_back ({ at (2.4), juce::MidiMessage::noteOn (1, 69, (juce::uint8) 25) });  ev.push_back ({ at (3.0), juce::MidiMessage::noteOff (1, 69) });
        ev.push_back ({ at (3.4), juce::MidiMessage::noteOn (1, 69, (juce::uint8) 120) }); ev.push_back ({ at (4.0), juce::MidiMessage::noteOff (1, 69) });

        double sc = 0, sp = 0, sf = 0, sEarly = 0, sLate = 0, sMid = 0, sSide = 0; int nc = 0, np = 0, nf = 0, ne = 0, nl = 0;
        float limMin = 1.0f;
        Biquad bands[8]; double bandE[8] {};
        for (int b = 0; b < 8; ++b) bands[b].setBandpass (kFs, 62.5 * std::pow (2.0, b), 1.4);
        int freeAt = -1;
        for (int pos = 0; pos < total; pos += kRenderBlock)
        {
            juce::MidiBuffer midi;
            for (auto& x : ev) if (x.t >= pos && x.t < pos + kRenderBlock) midi.addEvent (x.msg, x.t - pos);
            buf.clear();
            proc.processBlock (buf, midi);
            limMin = std::min (limMin, proc.uiLimiter.load());
            const float* L = buf.getReadPointer (0); const float* R = buf.getReadPointer (1);
            for (int i = 0; i < kRenderBlock; ++i)
            {
                const double t = (pos + i) / kFs, l = L[i], r = R[i];
                if (! std::isfinite (l) || ! std::isfinite (r)) { m.finite = false; m.reason = "NaN"; return m; }
                const double e2 = 0.5 * (l * l + r * r);
                if (t >= 0.05 && t < 1.5)
                {
                    sc += e2; ++nc;
                    sMid += 0.25 * (l + r) * (l + r); sSide += 0.25 * (l - r) * (l - r);
                    const float mono = (float) (0.5 * (l + r));
                    for (int b = 0; b < 8; ++b) { const double y = bands[b].process (mono); bandE[b] += y * y; }
                    if (t < 0.5) { sEarly += e2; ++ne; } else if (t >= 1.0) { sLate += e2; ++nl; }
                }
                if (t >= 2.42 && t < 2.95) { sp += e2; ++np; }
                if (t >= 3.42 && t < 3.95) { sf += e2; ++nf; }
            }
            const double t = (pos + kRenderBlock) / kFs;
            if (t > 4.0 && freeAt < 0 && proc.uiVoices.load() == 0) freeAt = pos + kRenderBlock;
            if (freeAt >= 0) break;
        }
        m.chordDb = db (std::sqrt (sc / std::max (1, nc)));
        m.ppDb = db (std::sqrt (sp / std::max (1, np)));
        m.ffDb = db (std::sqrt (sf / std::max (1, nf)));
        m.limMinDb = db (limMin);
        m.tail = freeAt < 0 ? 1e9 : freeAt / kFs - 4.0;
        // otisak
        double bt = 0; for (double x : bandE) bt += x;
        double cent = 0;
        for (int b = 0; b < 8; ++b) { const double rel = bandE[b] / std::max (1e-20, bt); m.print.push_back (std::sqrt (rel)); cent += rel * b; }
        m.print.push_back (cent / 7.0);
        m.print.push_back (std::clamp ((db (std::sqrt (sLate / std::max (1, nl))) - db (std::sqrt (sEarly / std::max (1, ne)))) / 30.0, -1.0, 1.0));
        m.print.push_back (std::sqrt (sSide / std::max (1e-20, sMid + sSide)));
        return m;
    }

    PoshtenProcessor proc;
    int e;
};

bool validate (const Metrics& m, const Category& c, std::string& why)
{
    if (! m.finite) { why = "NaN"; return false; }
    if (m.chordDb < -36.0) { why = "pretih"; return false; }
    if (m.chordDb > -24.0) { why = "preglasan"; return false; }
    if (m.limMinDb < -4.0) { why = "limiter"; return false; }
    if (m.ppDb < -62.0) { why = "pp nečujan"; return false; }
    if (c.velocitySensitive && m.ffDb - m.ppDb < 3.0) { why = "dinamika"; return false; }
    if (m.tail > c.maxTailSeconds) { why = "rep"; return false; }
    return true;
}

double dist (const std::vector<double>& a, const std::vector<double>& b)
{
    double s = 0; for (size_t i = 0; i < a.size(); ++i) s += (a[i] - b[i]) * (a[i] - b[i]);
    return std::sqrt (s / (double) a.size());
}

juce::String cFloat (float v)
{
    juce::String s (v, 5);
    if (! s.containsAnyOf (".e")) s << ".0";
    return s + "f";
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::printf ("upotreba: poshten_preset_gen <engine 0|1|2> <out.inc> [--random N]\n"); return 2; }
    const int e = juce::String (argv[1]).getIntValue();
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
    const auto& r = rules (e);
    Harness h (e);

    for (auto& id : r.params) if (! h.hasParam (id)) { std::printf ("GREŠKA: parametar %s ne postoji\n", id.c_str()); return 1; }

    // ---------------- audio tura: prvi preset svake kategorije na istoj frazi (C – Am – F – G)
    if (argc >= 4 && juce::String (argv[3]) == "--tour")
    {
        const int nCat = (int) r.categories.size();
        const double seg = 6.5;
        juce::AudioBuffer<float> outBuf (2, (int) (seg * nCat * kFs));
        outBuf.clear();
        const int chords[4][4] { { 48, 60, 64, 67 }, { 45, 57, 60, 64 }, { 41, 57, 60, 65 }, { 43, 55, 59, 62 } };
        const int melody[8] { 72, 71, 72, 76, 74, 72, 71, 74 };
        for (int c = 0; c < nCat; ++c)
        {
            int idx = -1;
            for (int i = 0; i < numPresets (e); ++i) if (categoryIndex (e, preset (e, i)->category) == c) { idx = i; break; }
            if (idx < 0) continue;
            h.apply (presetValues (e, idx));
            h.proc.prepareToPlay (kFs, kRenderBlock);
            const bool bass = r.categories[(size_t) c].name == "Bass";
            struct Ev { int t; juce::MidiMessage m; };
            std::vector<Ev> ev;
            for (int k = 0; k < 4; ++k)
            {
                const double t0 = k * 1.25;
                if (bass)
                {
                    const int root = chords[k][0] - 12;
                    for (int q = 0; q < 4; ++q)
                    {
                        const int n = root + (q == 2 ? 12 : (q == 3 ? 7 : 0));
                        ev.push_back ({ (int) ((t0 + q * 0.3125) * kFs), juce::MidiMessage::noteOn (1, n, (juce::uint8) (q == 0 ? 110 : 85)) });
                        ev.push_back ({ (int) ((t0 + q * 0.3125 + 0.25) * kFs), juce::MidiMessage::noteOff (1, n) });
                    }
                    continue;
                }
                for (int j = 0; j < 4; ++j)
                {
                    ev.push_back ({ (int) ((t0 + j * 0.012) * kFs), juce::MidiMessage::noteOn (1, chords[k][j], (juce::uint8) (62 + j * 4)) });
                    ev.push_back ({ (int) ((t0 + 1.2) * kFs), juce::MidiMessage::noteOff (1, chords[k][j]) });
                }
                for (int j = 0; j < 2; ++j)
                {
                    const int n = melody[k * 2 + j];
                    ev.push_back ({ (int) ((t0 + j * 0.62 + 0.02) * kFs), juce::MidiMessage::noteOn (1, n, (juce::uint8) (92 - j * 14)) });
                    ev.push_back ({ (int) ((t0 + j * 0.62 + 0.58) * kFs), juce::MidiMessage::noteOff (1, n) });
                }
            }
            juce::AudioBuffer<float> b (2, kRenderBlock);
            const int segN = (int) (seg * kFs), off = (int) (c * seg * kFs);
            for (int pos = 0; pos < segN; pos += kRenderBlock)
            {
                juce::MidiBuffer midi;
                for (auto& x : ev) if (x.t >= pos && x.t < pos + kRenderBlock) midi.addEvent (x.m, x.t - pos);
                b.clear();
                h.proc.processBlock (b, midi);
                const int n = std::min (kRenderBlock, segN - pos);
                // kratko utišavanje na kraju segmenta (bez klika između preseta)
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i)
                    {
                        const double tt = (pos + i) / kFs, fade = tt > seg - 0.35 ? std::max (0.0, (seg - tt) / 0.35) : 1.0;
                        outBuf.setSample (ch, off + pos + i, b.getSample (ch, i) * (float) fade);
                    }
            }
            std::printf ("%2d  %-22s  %s\n", c + 1, r.categories[(size_t) c].name.c_str(), preset (e, idx)->name);
        }
        juce::WavAudioFormat wav;
        out.deleteFile();
        std::unique_ptr<juce::OutputStream> os (out.createOutputStream().release());
        if (auto* w = wav.createWriterFor (os.get(), kFs, 2, 24, {}, 0)) { os.release(); std::unique_ptr<juce::AudioFormatWriter> wr (w); wr->writeFromAudioSampleBuffer (outBuf, 0, outBuf.getNumSamples()); }
        std::printf ("napisano: %s (%.0f s, peak %.3f)\n", out.getFullPathName().toRawUTF8(), seg * nCat, outBuf.getMagnitude (0, outBuf.getNumSamples()));
        return 0;
    }

    // ---------------- provjera globalnog RANDOM-a (koristi gotovu banku iz FactoryBanks.h)
    if (argc >= 5 && juce::String (argv[3]) == "--random")
    {
        const int n = juce::String (argv[4]).getIntValue();
        int ok = 0; std::map<std::string, int> fails;
        for (int i = 0; i < n; ++i)
        {
            int cat = 0;
            auto v = intelligentRandom (e, 1000u + (uint64_t) i, &cat);
            if (v.empty()) { std::printf ("banka je prazna\n"); return 1; }
            h.apply (v);
            auto m = h.measure (r.categories[(size_t) cat].maxTailSeconds);
            std::string why;
            if (validate (m, r.categories[(size_t) cat], why)) ++ok; else fails[why]++;
        }
        std::printf ("%s RANDOM: %d / %d prošlo validaciju", r.title.c_str(), ok, n);
        for (auto& f : fails) std::printf ("  [%s: %d]", f.first.c_str(), f.second);
        std::printf ("\n");
        return 0;
    }

    // ---------------- generisanje
    constexpr int kPerCat = 30, kMaxAttempts = 600;
    struct Accepted { std::vector<float> v; std::vector<double> norm; std::vector<double> print; std::string name; int cat; Metrics m; };
    std::vector<Accepted> acc;
    std::set<std::string> names;
    // imena iz banaka drugih engine-a (argumenti posle izlaznog fajla): imena su jedinstvena u cijelom instrumentu
    for (int a = 3; a < argc; ++a)
    {
        const auto txt = juce::File::getCurrentWorkingDirectory().getChildFile (argv[a]).loadFileAsString();
        for (auto line : juce::StringArray::fromLines (txt))
            if (line.trimStart().startsWith ("{ \""))
                names.insert (line.fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false).toStdString());
    }
    int totalRejected = 0;
    std::map<std::string, int> rejectWhy;
    juce::String report;

    for (int c = 0; c < (int) r.categories.size(); ++c)
    {
        const auto& cat = r.categories[(size_t) c];
        int got = 0, attempts = 0, nameIdx = 0;
        std::map<std::string, int> catWhy;
        for (uint64_t seed = 1; got < kPerCat && attempts < kMaxAttempts; ++seed, ++attempts)
        {
            auto v = samplePreset (e, c, seed);
            std::vector<double> norm;
            for (size_t i = 0; i < v.size(); ++i) norm.push_back (h.normalised (r.params[i], v[i]));
            // različitost parametara u cijelom engine-u (prije skupog renderovanja)
            bool similar = false;
            for (auto& a : acc) if (dist (a.norm, norm) < 0.045) { similar = true; break; }
            if (similar) { ++totalRejected; rejectWhy["sličan (parametri)"]++; continue; }
            h.apply (v);
            auto m = h.measure (cat.maxTailSeconds);
            std::string why;
            if (! validate (m, cat, why)) { ++totalRejected; rejectWhy[why]++; catWhy[why]++; continue; }
            for (auto& a : acc) if (a.cat == c && dist (a.print, m.print) < 0.012) { similar = true; break; }
            if (similar) { ++totalRejected; rejectWhy["sličan (zvuk)"]++; catWhy["sličan (zvuk)"]++; continue; }
            std::string name;
            do { name = presetName (e, c, nameIdx++); } while ((names.count (name) || redundantName (name)) && nameIdx < 400);
            if (names.count (name)) name += " " + std::to_string (got + 1);
            names.insert (name);
            acc.push_back ({ v, norm, m.print, name, c, m });
            ++got;
        }
        std::printf ("%-10s %-22s %2d / %d  (pokušaja %d)", r.title.c_str(), cat.name.c_str(), got, kPerCat, attempts);
        for (auto& w : catWhy) std::printf ("  %s=%d", w.first.c_str(), w.second);
        std::printf ("\n");
        std::fflush (stdout);
        if (got < kPerCat) { std::printf ("GREŠKA: kategorija nije popunjena\n"); return 1; }
    }

    // ---------------- izlaz (.inc fragment koji tools/presets/merge_banks.py spaja u FactoryBanks.h)
    const juce::String P (r.prefix);
    juce::String s;
    s << "// generisano: " << r.title << ", " << (int) acc.size() << " preseta, odbačeno kandidata: " << totalRejected << "\n// razlozi odbacivanja:";
    for (auto& w : rejectWhy) s << " " << juce::String::fromUTF8 (w.first.c_str()) << "=" << w.second << ";";
    s << "\n";
    s << "static const char* const " << P << "Ids[] {";
    for (size_t i = 0; i < r.params.size(); ++i) s << (i % 6 == 0 ? "\n    " : " ") << "\"" << r.params[i] << "\",";
    s << "\n};\n";
    s << "static const char* const " << P << "Cats[] {";
    for (auto& c : r.categories) s << " \"" << juce::String::fromUTF8 (c.name.c_str()) << "\",";
    s << " };\n";
    s << "static const float " << P << "Values[" << (int) acc.size() << "][" << (int) r.params.size() << "] {\n";
    for (auto& a : acc)
    {
        s << "    {";
        for (size_t i = 0; i < a.v.size(); ++i) s << (i ? "," : "") << cFloat (a.v[i]);
        s << "},\n";
    }
    s << "};\n";
    s << "static const BankPreset " << P << "Presets[" << (int) acc.size() << "] {\n";
    for (size_t k = 0; k < acc.size(); ++k)
    {
        auto& a = acc[k];
        s << "    { \"" << juce::String::fromUTF8 (a.name.c_str()) << "\", \"" << juce::String::fromUTF8 (r.categories[(size_t) a.cat].name.c_str()) << "\", "
          << P << "Values[" << (int) k << "] },   // mf " << juce::String (a.m.chordDb, 1) << " dB, pp→ff +" << juce::String (a.m.ffDb - a.m.ppDb, 1)
          << " dB, rep " << juce::String (a.m.tail, 1) << " s\n";
    }
    s << "};\n";
    out.replaceWithText (s);

    // sažetak
    double lo = 0, hi = -200, sum = 0;
    lo = 0; for (auto& a : acc) { lo = std::min (lo, a.m.chordDb); hi = std::max (hi, a.m.chordDb); sum += a.m.chordDb; }
    std::printf ("%s: %d preseta, odbačeno %d kandidata, mf akord %.1f … %.1f dB (prosjek %.1f)\n", r.title.c_str(), (int) acc.size(), totalRejected, lo, hi, sum / (double) acc.size());
    for (auto& w : rejectWhy) std::printf ("   odbačeno [%s]: %d\n", w.first.c_str(), w.second);
    return 0;
}
