// gate_plugin_test.cpp - Lime Out (the Gate unit) through the real JUCE wrapper, with its own art: host parameters, panel,
// state, and the key (sidechain) input as hosts hand it over. References: the unit on rack::UnitRunner with the key in separate
// memory (its sound: tests/gate_test.cpp).
#include "gate/GateModule.h"
#include "plugin_checks.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
using Set = juce::AudioChannelSet;

static void gateInWrapper (const rack::UnitArt& art)
{
    using M = gate::Module; using P = rack::UnitProcessor<M>; const juce::String who = "Lime Out: ";
    ownArt<M> (art, who, "#86f02c");
    P p (art); juce::StringArray ids, txt; juce::MidiBuffer midi;
    for (auto* q : p.getParameters()) { ids.add (dynamic_cast<juce::RangedAudioParameter*> (q)->getParameterID()); txt.add (q->getText (q->getValue(), 16)); }
    check (ids.joinIntoString (",") == "gate.threshold,gate.hold,gate.release,gate.range,gate.humcut,gate.bypass" && p.getName() == "JF Lime Out Gate", who + "host IDs", ids.joinIntoString (","));
    check (txt.joinIntoString (",") == "-65.0 dB,10 ms,50 ms,50 dB,100 Hz,Off", who + "host value texts at default", txt.joinIntoString (","));
    auto* thr = p.param (0); const auto typed = [&] (const char* s) { return rack::clampParam (M::param (0), thr->convertFrom0to1 (thr->getValueForText (s))); };
    check (typed ("off") == -80.f && typed ("Off") == -80.f && typed ("-45.5 dB") == -45.5f && typed ("-52,3") == -52.3f && typed ("-99") == -80.f && typed ("0") == -30.f && thr->getText (0.f, 16) == "Off" && thr->getText (1.f, 16) == "-30.0 dB",
           who + "threshold typed in the host: off, -45.5 dB, -52,3; text at the ends Off / -30.0 dB");
    everyValueShown (p, who); readoutOnPanel (p, who);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto& panel = dynamic_cast<rack::UnitEditor*> (ed.get())->getPanel(); auto& set = panel.getSettings();
        const juce::Point<float> c (180.f, 211.f), w (240.f, 211.f); const auto now = [&] { return rack::clampParam (M::param (0), p.getPlain (0)); };
        { HostLog h (*thr); panel.pointerDown (c, 0); panel.pointerMove (c.translated (0.f, -50.f), 50, false); panel.pointerUp (c.translated (0.f, -50.f), 60);
          check (now() == -55.f && h.begins == 1 && h.ends == 1, who + "drag up 50: -65 -> -55 dB, one host gesture", juce::String (now())); }
        panel.pointerDown (w, 0); panel.pointerMove (w.translated (0.f, 400.f), 50, false); panel.pointerUp (w.translated (0.f, 400.f), 60);
        check (now() == -80.f && thr->getText (thr->getValue(), 16) == "Off", who + "drag all the way down: Off", thr->getText (thr->getValue(), 16));
        panel.pointerDown (w, 0); panel.pointerMove (w.translated (0.f, -999.f), 50, false); panel.pointerUp (w.translated (0.f, -999.f), 60); const float top = now();
        panel.pointerDouble (w); check (top == -30.f && now() == -65.f, who + "all the way up: -30 dB; double-click: back to -65 dB");
        panel.showSettings (true); juce::StringArray got; for (int i = 0; i < 5; ++i) got.add (set.lcdLine (i));
        check (got == juce::StringArray { "HOLD           10 MS", "RELEASE        50 MS", "RANGE          50 DB", "HUM CUT       100 HZ", " HLD  REL  RNG  CUT " }, who + "SETTINGS LCD", got.joinIntoString ("|"));
        for (auto* k : { "HLD", "5", "ENT", "REL", "4", "0", "ENT", "RNG", "2", "0", "ENT", "CUT", "1", "5", "0", "ENT" }) set.press (k);
        check (p.getPlain (1) == 5.f && p.getPlain (2) == 40.f && p.getPlain (3) == 20.f && p.getPlain (4) == 150.f, who + "keypad sets Hold 5, Release 40, Range 20, Hum Cut 150"); panel.showSettings (false);
        // the halo: bright while open, dimmer while shut, dimmest while bypassed; the editor notices by itself (refresh)
        p.prepareToPlay (48000.0, 64); const auto play = [&] (float a) { for (int k = 0; k < 75; ++k) { juce::AudioBuffer<float> b (4, 64); b.clear(); for (int i = 0; i < 64; ++i) for (int q : { 0, 1 }) b.setSample (q, i, a * (float) std::sin (0.13 * (k * 64 + i))); p.processBlock (b, midi); } };
        const auto halo = [&] { panel.refresh(); const auto im = panel.createComponentSnapshot (panel.getLocalBounds(), true, 1.f); return im.getPixelAt (180 - 132, 211).getBrightness(); };
        const auto dimple = [&] { panel.refresh(); const auto im = panel.createComponentSnapshot (panel.getLocalBounds(), true, 1.f); juce::String s; const float t = juce::degreesToRadians (-135.f + 270.f * rack::toPosition (M::param (0), now())); for (int y = -20; y <= 20; y += 5) for (int x = -20; x <= 20; x += 5) s << im.getPixelAt (180 + (int) (78 * std::sin (t)) + x, 211 - (int) (78 * std::cos (t)) + y).toString(); return s; };
        play (0.f); const auto d0 = dimple(); play (0.2f); check (dimple() == d0, who + "the finger dimple looks the same while the gate is open and shut");
        play (0.f); const float shut = halo(); const bool s0 = p.signalOpen(); play (0.2f); const float open = halo(); const bool s1 = p.signalOpen(); p.setBypassed (true); const float byp = halo(); p.setBypassed (false); play (0.f); const float again = halo();
        check (! s0 && s1 && ! p.signalOpen() && open > shut + 0.2f && shut > byp + 0.1f && again == shut, who + "halo brightness: open > shut > bypassed", juce::String (open, 2) + " / " + juce::String (shut, 2) + " / " + juce::String (byp, 2));
    }
    for (float t : { -80.f, -47.3f })
    {
        p.setPlain (0, t); juce::MemoryBlock mb; p.getStateInformation (mb); P q (art); q.setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true; for (int i = 0; i < M::kNumParams; ++i) same = same && rack::clampParam (M::param (i), q.getPlain (i)) == rack::clampParam (M::param (i), p.getPlain (i));
        check (same && rack::clampParam (M::param (0), q.getPlain (0)) == t, who + "state round trip, threshold " + thr->getText (thr->getValue(), 16));
    }
    const auto in = signal (48000.0, 48000); juce::AudioBuffer<float> a (in);
    for (int s = 0; s < 48000; ++s) for (int c : { 0, 1 }) a.setSample (c, s, in.getSample (c, s) * (s % 24000 < 9000 ? 1.f : 0.004f)); juce::AudioBuffer<float> b (a), dry (a);
    auto run = std::make_unique<rack::UnitRunner<M>>(); float v[M::kNumParams]; for (int i = 0; i < M::kNumParams; ++i) v[i] = p.getPlain (i);
    p.prepareToPlay (48000.0, 128); run->prepare (48000.0, 128, v, false); bool sig = true;
    for (int s = 0; s < 48000; s += 128)
    {
        const bool byp = s >= 19200 && s < 28800; if (byp != p.isBypassed()) p.setBypassed (byp);
        const int m = juce::jmin (128, 48000 - s); juce::AudioBuffer<float> x (4, m); x.clear(); for (int c : { 0, 1 }) x.copyFrom (c, 0, a, c, s, m);   // channels 3/4 = the key bus, silent
        p.processBlock (x, midi); for (int c : { 0, 1 }) a.copyFrom (c, s, x, c, 0, m);
        juce::ScopedNoDenormals nd; run->process (b.getWritePointer (0, s), b.getWritePointer (1, s), 2, x.getNumSamples(), v, byp); sig = sig && p.signalOpen() == run->signalOpen();
    }
    bool eq = true; for (int c : { 0, 1 }) for (int i = 0; i < 48000; ++i) eq = eq && a.getSample (c, i) == b.getSample (c, i);
    check (eq && sig && a.getSample (0, 47000) != dry.getSample (0, 47000) && a.getSample (0, 5000) == dry.getSample (0, 5000), who + "plugin output = unit output, bit for bit, through a bypass on and off");
    check (p.getLatencySamples() == 0 && p.getTailLengthSeconds() == 0.0, who + "latency 0, tail 0");
    bool rates = true; for (double fs : { 44100.0, 96000.0, 192000.0 }) for (int block : { 1, 7, 64 }) { P r (art); r.prepareToPlay (fs, block); auto y = signal (fs, 8192); const auto y0 = y;
        for (int s = 0; s < 8192; s += block) { const int m = juce::jmin (block, 8192 - s); juce::AudioBuffer<float> x (4, m); x.clear(); for (int c : { 0, 1 }) x.copyFrom (c, 0, y, c, s, m); r.processBlock (x, midi); for (int c : { 0, 1 }) y.copyFrom (c, s, x, c, 0, m); } rates = rates && y.getSample (0, 8000) == y0.getSample (0, 8000); }
    check (rates, who + "44.1-192 kHz with blocks 1, 7, 64: a note passes the open gate unchanged");
}

static juce::AudioProcessor::BusesLayout layout (const Set& in, const Set& key, const Set& out)
{
    juce::AudioProcessor::BusesLayout l; l.inputBuses.add (in); l.inputBuses.add (key); l.outputBuses.add (out); return l;
}

// The key input: which layouts the host may choose, and the channels ending up in the right place in each of them.
static void keyInput (const rack::UnitArt& art)
{
    using M = gate::Module; using P = rack::UnitProcessor<M>; const juce::String who = "key input: ";
    const auto mono = Set::mono(), stereo = Set::stereo(), off = Set::disabled(), quad = Set::quadraphonic();
    {
        P p (art); const auto* key = p.getBus (true, 1);
        check (p.getBusCount (true) == 2 && p.getBusCount (false) == 1 && key != nullptr && key->getName() == "Key" && key->isEnabledByDefault() && key->getDefaultLayout() == stereo && ! key->isMain(),
               who + "second input bus \"Key\", stereo, not the main input");
        int yes = 0; juce::String bad;
        for (auto& io : { std::pair<Set, Set> { mono, mono }, std::pair<Set, Set> { mono, stereo }, std::pair<Set, Set> { stereo, stereo } }) for (auto& k : { off, mono, stereo })
        { const auto l = layout (io.first, k, io.second); P q (art); if (p.checkBusesLayoutSupported (l) && q.setBusesLayout (l)) ++yes; else bad << io.first.getDescription() << "/" << k.getDescription() << " "; }
        check (yes == 9, who + "main mono, mono to stereo or stereo, each with the key off, mono or stereo: 9 layouts accepted", bad);
        const juce::AudioProcessor::BusesLayout no[] = { layout (quad, stereo, quad), layout (quad, off, quad), layout (quad, off, stereo), layout (Set::discreteChannels (4), off, Set::discreteChannels (4)), layout (Set::createLCR(), stereo, stereo),
            layout (stereo, stereo, mono), layout (stereo, quad, stereo), layout (stereo, Set::create5point1(), stereo), layout (off, stereo, stereo), layout (stereo, stereo, quad), layout (off, off, off) };
        int refused = 0; for (auto& l : no) refused += ! p.checkBusesLayoutSupported (l); check (refused == (int) std::size (no), who + "four-channel main sound (Reaper, channels 1-4), wider keys, stereo to mono: refused", juce::String (refused) + " of " + juce::String ((int) std::size (no)));
        check (p.getMainBusNumInputChannels() == 2 && p.getTotalNumInputChannels() == 4, who + "default: 2 main + 2 key channels");
    }
    // main: note, then noise; key: another rhythm, so that main and key can never be mixed up; left and right differ
    const int N = 48000; juce::AudioBuffer<float> main (signal (48000.0, N)), key (2, N); juce::Random rnd (9);
    for (int i = 0; i < N; ++i) { for (int c : { 0, 1 }) main.setSample (c, i, main.getSample (c, i) * (i % 24000 < 9000 ? 1.f : 0.01f));
        const float s = 0.2f * (float) std::sin (0.031 * i) + 1e-4f * rnd.nextFloat(); key.setSample (0, i, (i % 17000 > 6000 ? 1.f : 1e-3f) * s); key.setSample (1, i, (i % 11000 > 9500 ? .7f : 1e-3f) * s); }
    float v[M::kNumParams]; for (int i = 0; i < M::kNumParams; ++i) v[i] = M::param (i).def;
    int n = 0; juce::String bad; bool dry = true, zeros = true;
    for (int in : { 1, 2 }) for (int out : { 1, 2 }) for (int nk : { 0, 1, 2 }) for (int block : { 1, 7, 64, 333, 4096 })
    {
        if (in == 2 && out == 1) continue;
        const auto play = [&] (bool silentKey, bool keyBus)
        {
            P p (art); const bool ok = p.setBusesLayout (layout (in == 1 ? mono : stereo, ! keyBus || nk == 0 ? off : nk == 1 ? mono : stereo, out == 1 ? mono : stereo)); if (! ok) bad << "layout ";
            const int k = keyBus ? nk : 0, chans = juce::jmax (in + k, out); juce::AudioBuffer<float> res (out, N); juce::MidiBuffer midi; p.prepareToPlay (48000.0, block);
            for (int s = 0; s < N; s += block)
            {
                const int m = juce::jmin (block, N - s); juce::AudioBuffer<float> b (chans, m); b.clear();
                for (int c = 0; c < in; ++c) b.copyFrom (c, 0, main, c, s, m);
                if (! silentKey) for (int c = 0; c < k; ++c) b.copyFrom (in + c, 0, key, c, s, m);
                const bool byp = s >= 20000 && s < 30000; if (byp != p.isBypassed()) p.setBypassed (byp);
                p.processBlock (b, midi); for (int c = 0; c < out; ++c) res.copyFrom (c, s, b, c, 0, m);
            }
            if (p.getLatencySamples() != 0) bad << "latency ";
            return res;
        };
        const auto got = play (false, true);
        juce::AudioBuffer<float> want (2, N); for (int c : { 0, 1 }) want.copyFrom (c, 0, main, in == 2 ? c : 0, 0, N);
        auto run = std::make_unique<rack::UnitRunner<M>>(); run->prepare (48000.0, block, v, false);
        for (int s = 0; s < N; s += block) { juce::ScopedNoDenormals nd; run->process (want.getWritePointer (0, s), out == 2 ? want.getWritePointer (1, s) : nullptr, in, juce::jmin (block, N - s), v, s >= 20000 && s < 30000, nk > 0 ? key.getReadPointer (0, s) : nullptr, nk > 1 ? key.getReadPointer (1, s) : nullptr); }
        bool eq = true; for (int c = 0; c < out; ++c) for (int i = 0; i < N; ++i) eq = eq && got.getSample (c, i) == want.getSample (c, i);
        for (int c = 0; c < out; ++c) for (int i = 20000 + 4096 + 480; i < 30000; ++i) dry = dry && got.getSample (c, i) == main.getSample (in == 2 ? c : 0, i);
        if (! eq) bad << in << ">" << out << "+" << nk << "/" << block << " "; ++n;
        if (nk > 0 && block == 64) { const auto a = play (true, true), b = play (true, false); for (int c = 0; c < out; ++c) for (int i = 0; i < N; ++i) zeros = zeros && a.getSample (c, i) == b.getSample (c, i); }
    }
    check (bad.isEmpty(), who + "plugin = unit with the key in separate memory, bit for bit, latency 0 (" + juce::String (n) + " cases: all 9 layouts, blocks 1 to 4096)", bad);
    check (dry, who + "bypassed: the main sound bit for bit, whatever the key does");
    check (zeros, who + "key bus on but silent = key bus off, bit for bit");
    {   // the ring follows the key
        P p (art); p.prepareToPlay (48000.0, 64); juce::MidiBuffer midi; const auto feed = [&] (float a, float k) { for (int j = 0; j < 75; ++j) { juce::AudioBuffer<float> b (4, 64); for (int i = 0; i < 64; ++i) for (int c = 0; c < 4; ++c) b.setSample (c, i, (c < 2 ? a : k) * (float) std::sin (0.13 * (j * 64 + i) + 0.1)); p.processBlock (b, midi); } return p.signalOpen(); };
        const bool a = feed (0.f, 0.2f), b = feed (0.2f, 1e-5f), c = feed (0.f, 0.2f); check (a && ! b && c, who + "the ring follows the key, not the main sound");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> plugin (createPluginFilter());
    const auto& art = dynamic_cast<rack::UnitHost&> (*plugin).art();
    gateInWrapper (art);
    keyInput (art);
    freshPlugin<gate::Module>();
    return summary();
}
