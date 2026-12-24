#include "Harness.h"
#include "Loudness.h"
#include "Phrases.h"
#include <thread>

// How loud every factory preset plays: a rhythm part, open chords and a lead line at the level a guitar should come in with,
// through the whole plug-in, and what is left two seconds after the hand has stopped the last note (the pickup hums on). Then what is
// left between palm mutes, what a loud pickup leaves when nobody plays, and what the compressor's and the rack's switch do to the level.
//
//   StGuitarPluginTests --only "presets: how loud"              the table
//   STG_PRESET_TABLE=0 StGuitarPluginTests                      everything but the table (it takes some seconds)
//   STG_PRESET_TABLE=<folder> ...                               also writes what it played, to listen to
namespace
{
using test::check;
using Buf = juce::AudioBuffer<float>;

constexpr double fs = 48000.0;
constexpr double kInputPeakDb = -9.0, kHumDb = -74.0, kHissDb = -96.0;      // a humbucker played hard, in a room with a hum

// What the presets are levelled to. kHeldToIt = false only prints the table, while new ones are being made.
constexpr bool kHeldToIt = true;
constexpr float kRhythmLufs = -18.0f, kLeadLufs = -16.0f, kApartLu = 1.5f;  // a preset's own part: Lead the line, Clean and Ambient the chords
constexpr float kPeakDb = -1.0f;                                            // between the samples too
constexpr float kRestDb = -30.0f, kRingDb = -12.0f;                         // two seconds after the last note, against it; Ambient is meant to ring

juce::String column (double v, int places = 1) { return juce::String (v, places).paddedLeft (' ', 9); }

struct Part { double from, to; };
constexpr Part kRhythm { 0.0, 3.4 }, kChords { 3.4, 6.6 }, kLead { 6.6, 10.0 };
constexpr double kStop = 9.9, kSeconds = 12.5;

void load (StGuitarProcessor& p, int preset)
{
    p.presets.loadPreset (preset);
    p.applyPendingChanges();
    p.getEngine().cab.waitForDesigns (5000);
}

/** A guitar through the preset that has just been loaded. */
Buf heard (StGuitarProcessor& p, const std::vector<float>& in)
{
    Buf b (2, 512), out (2, (int) in.size());
    juce::MidiBuffer midi;
    for (int k = 0; k < 40; ++k) { b.clear(); p.processBlock (b, midi); }                             // glides and the cab settle
    for (int at = 0; at < (int) in.size(); at += 512)
    {
        const int n = juce::jmin (512, (int) in.size() - at);
        b.clear();
        b.copyFrom (0, 0, in.data() + at, n);
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, at, b, c, 0, n);
    }
    return out;
}

/** Palm mutes and power chords at 140 bpm; four open chords, strummed; a line of single notes whose last one is held. */
std::vector<float> played()
{
    test::Phrase g (fs, kSeconds);
    const double s = 60.0 / 140.0 / 4.0;
    for (int bar = 0; bar < 2; ++bar)
        for (int i = 0; i < 16; ++i)
        {
            const double at = 0.05 + (bar * 16 + i) * s;
            if (at > 3.2) break;
            if (i == 6 || i == 14) g.strum (at, i == 6 ? test::powerG : test::powerA, 1.8 * s);
            else if (i != 7 && i != 15) g.strum (at, { 40, 47 }, 0.92 * s, 0.9, false, true);
        }
    const std::vector<int>* chords[] { &test::openE, &test::openA, &test::openD, &test::openG };
    for (int i = 0; i < 8; ++i) g.strum (3.45 + i * 0.39, *chords[i / 2], 0.37, i % 2 == 0 ? 0.8 : 0.6, i % 2 == 1);
    const double line[][3] { { 64, 6.65, 0.2 }, { 67, 6.87, 0.2 }, { 69, 7.09, 0.42 }, { 72, 7.53, 0.2 }, { 74, 7.75, 0.2 }, { 76, 7.97, 0.42 }, { 72, 8.41, 0.2 }, { 69, 8.63, kStop - 8.63 } };
    for (auto& n : line) g.pluck (n[1], n[0], 0.95, n[2]);
    return g.played (kInputPeakDb, kHumDb, kHissDb);
}

test::Suite sLoud ("presets: how loud each one plays, and how quiet it is after the last note", []
{
    const auto wanted = juce::SystemStats::getEnvironmentVariable ("STG_PRESET_TABLE", "1");
    if (wanted == "0") { std::cout << "  left out (STG_PRESET_TABLE=0)" << std::endl; return; }
    const auto in = played();
    auto names = test::prepared (fs, 512, 1);
    const auto& all = names->presets.getPresets();
    std::cout << "  LUFS, the input at " << kInputPeakDb << " dBFS peak             rhythm   chords     line     peak  2 s later" << std::endl;

    // the presets don't know of each other: a few play at once, each on its own instance and thread. Only the gate goes on
    // learning in a session: the first one plays alone, and the others' gates know the noise it has heard
    struct Playing
    {
        int index = 0;
        std::unique_ptr<StGuitarProcessor> p;
        Buf out;
        std::thread thread;
    };
    std::vector<int> wantedOnes;
    for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].isFactory) wantedOnes.push_back (i);
    std::vector<Playing> done (wantedOnes.size());
    const size_t together = (size_t) juce::jlimit (1, 4, juce::SystemStats::getNumPhysicalCpus());
    juce::String noise;
    for (size_t from = 0, to = 0; from < done.size(); from = to)
    {
        to = from == 0 ? 1 : juce::jmin (done.size(), from + together);
        for (size_t k = from; k < to; ++k)
        {
            auto& one = done[k];
            one.index = wantedOnes[k];
            one.p = test::prepared (fs, 512, 1);
            load (*one.p, one.index);
            one.p->getEngine().gate.setProfile (noise);
        }
        for (size_t k = from; k < to; ++k) done[k].thread = std::thread ([&in, &one = done[k]] { const juce::ScopedNoDenormals quick; one.out = heard (*one.p, in); });
        for (size_t k = from; k < to; ++k) done[k].thread.join();
        if (from == 0) noise = done[0].p->getEngine().gate.getProfile();
        for (size_t k = from; k < to; ++k) done[k].p = nullptr;
    }

    for (const auto& one : done)
    {
        const int i = one.index;
        const auto& preset = all[(size_t) i];
        const auto& out = one.out;
        const test::Loudness l (out, fs);
        const float rhythm = l.integrated (kRhythm.from, kRhythm.to), chords = l.integrated (kChords.from, kChords.to), line = l.integrated (kLead.from, kLead.to);
        const float peak = test::Loudness::truePeakDb (out), rest = l.between (kStop + 2.0, kStop + 2.4) - l.between (kStop - 0.5, kStop);
        std::cout << "  " << (preset.name + " (" + preset.category + ")").paddedRight (' ', 42) << column (rhythm) << column (chords) << column (line) << column (peak) << column (rest)
                  << (preset.category == "Ambient" ? "  rings on" : "") << std::endl;
        check (std::isfinite (rhythm + chords + line + peak) && juce::jmin (rhythm, chords, line) > -50.0f, preset.name + " plays");
        if (wanted != "1")
        {
            const juce::File folder (wanted);
            folder.createDirectory();
            const auto f = folder.getChildFile (juce::String (i).paddedLeft ('0', 2) + " " + preset.name + ".wav");
            f.deleteFile();
            juce::WavAudioFormat format;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (f);
            if (auto w = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24)))
                w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        }
        if (! kHeldToIt) continue;
        if (preset.name == "Init") continue;
        const bool isLead = preset.category == "Lead", rings = preset.category == "Ambient";
        const float own = isLead ? line : preset.category == "Rhythm" ? rhythm : chords, target = isLead ? kLeadLufs : kRhythmLufs;
        check (std::abs (own - target) <= kApartLu, preset.name + " plays its part at " + juce::String (own, 1) + " LUFS, not " + juce::String (target, 1));
        check (peak <= kPeakDb, preset.name + " peaks at " + juce::String (peak, 1) + " dBFS");
        check (rest <= (rings ? kRingDb : kRestDb), preset.name + " is only " + juce::String (-rest, 1) + " dB down two seconds after the last note");
    }
});

test::Suite sSwitches ("presets: the compressor or the rack switched off changes the feel, not the level", []
{
    const auto in = played();
    auto p = test::prepared (fs, 512, 1);
    const auto& all = p->presets.getPresets();
    juce::ScopedNoDenormals quick;
    std::cout << "    LU, without the compressor / the rack:";
    for (int i = 1; i < (int) all.size(); ++i)                             // (Init has the parameters' own defaults)
    {
        const auto& preset = all[(size_t) i];
        if (! preset.isFactory) continue;
        load (*p, i);
        if (test::get (*p, stg::ids::compOn) < 0.5f) continue;
        const auto part = preset.category == "Rhythm" ? kRhythm : preset.category == "Lead" ? kLead : kChords;
        const std::vector<float> own (in.begin() + (long) (part.from * fs), in.begin() + (long) (part.to * fs));
        const auto loud = [&] { return test::Loudness (heard (*p, own), fs).integrated(); };
        const float as = loud();
        test::set (*p, stg::ids::compOn, 0.0f);
        const float loose = loud() - as;
        test::set (*p, stg::ids::compOn, 1.0f);
        test::set (*p, stg::ids::rackOn, 0.0f);
        const float bare = loud() - as;
        test::set (*p, stg::ids::rackOn, 1.0f);
        std::cout << "  " << preset.name << " " << juce::String (loose, 1) << " / " << juce::String (bare, 1);
        check (std::abs (loose) <= 2.0f, preset.name + ": without its compressor it is " + juce::String (loose, 1) + " LU louder");
        check (std::abs (bare) <= 2.0f, preset.name + ": without its rack it is " + juce::String (bare, 1) + " LU louder");
    }
    std::cout << std::endl;
});

test::Suite sGaps ("presets: what is left between palm mutes, and of a loud pickup's hum", []
{
    constexpr double every = 0.5, length = 0.1;
    test::Phrase chugs (fs, 0.2 + 4 * every), riff (fs, 3.4);
    for (int i = 0; i < 4; ++i) chugs.strum (0.2 + i * every, test::powerE, length);
    for (int i = 0; i < 6; ++i) riff.strum (0.05 + i * 0.15, test::powerE, 0.13, 0.9, false, true);
    const auto tight = chugs.played (-12.0), loud = riff.played (-12.0, -68.0, -96.0);                // a loud single coil: -68 dBFS RMS
    auto p = test::prepared (fs, 512, 1);
    const auto& all = p->presets.getPresets();
    juce::ScopedNoDenormals quick;
    float most = -200.0f, worst = -200.0f;
    for (int i = 1; i < (int) all.size(); ++i)
    {
        const auto& preset = all[(size_t) i];
        if (! preset.isFactory) continue;
        if (preset.category == "Rhythm")
        {
            load (*p, i);
            const auto out = heard (*p, tight);
            const test::Loudness l (out, fs);
            const float gap = l.between (0.2 + 3 * every - 0.25, 0.2 + 3 * every - 0.05) - l.between (0.2 + 2 * every + 0.02, 0.2 + 2 * every + length);
            most = juce::jmax (most, gap);
            check (gap < -24.0f, preset.name + ": the gaps between the chugs are only " + juce::String (-gap, 1) + " dB down");
        }
        else if (preset.category == "Lead")
        {
            load (*p, i);
            const float rest = test::Loudness (heard (*p, loud), fs).between (3.0, 3.4);
            worst = juce::jmax (worst, rest);
            check (rest < -50.0f, preset.name + " hums at " + juce::String (rest, 1) + " LUFS when nobody plays");
        }
    }
    std::cout << "    rhythm: the gaps at least " << juce::String (-most, 1) << " dB down; lead: at rest at most " << juce::String (worst, 1) << " LUFS" << std::endl;
});

test::Suite sMeter ("presets: the loudness meter reads what the standard says", []
{
    const auto sine = [] (double rate, double hz, double seconds, float peakDb, double phase = 0.0)
    {
        Buf b (2, (int) (rate * seconds));
        for (int i = 0; i < b.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) b.setSample (c, i, juce::Decibels::decibelsToGain (peakDb, -200.0f) * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate + phase));
        return b;
    };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto b = sine (rate, 1000.0, 4.0, -23.0f);
        const float read = test::Loudness (b, rate).integrated();
        check (std::abs (read + 23.0f) < 0.1f, "1 kHz at -23 dBFS on both sides reads " + juce::String (read, 2) + " LUFS at " + juce::String (rate));
    }
    // quiet, loud, quiet: only the loud part counts (0.2 dB less for the blocks half in it)
    auto b = sine (fs, 1000.0, 12.0, -23.0f);
    b.applyGain (0, (int) (3.0 * fs), juce::Decibels::decibelsToGain (-13.0f));
    b.applyGain ((int) (9.0 * fs), (int) (3.0 * fs), juce::Decibels::decibelsToGain (-13.0f));
    const float gated = test::Loudness (b, fs).integrated();
    check (std::abs (gated + 23.2f) < 0.1f, "the gate: " + juce::String (gated, 2) + " LUFS");
    // a tone whose samples never meet its tops
    const float top = test::Loudness::truePeakDb (sine (fs, fs / 4.0, 0.2, -6.0f, juce::MathConstants<double>::pi / 4.0));
    check (std::abs (top + 6.0f) < 0.4f, "the peak between the samples: " + juce::String (top, 2) + " dBFS");
});
}
