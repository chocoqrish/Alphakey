#include "Plugin.h"
#include <cstdio>

// Toca la progresion I-IV-V-I (con armonicos) en una tonalidad y la pasa por el plugin.
static std::string run(Processor& p, int tonic, bool minor, double sr) {
    p.prepareToPlay(sr, 512); p.reset(); p.poll();
    juce::AudioBuffer<float> b(2, 512); juce::MidiBuffer m;
    const int roots[] = { 0, 5, 7, 0 };
    long t = 0;
    while (t < (long) (30 * sr) && !p.detector.locked()) {
        const int chord = (int) (t / (long) sr) % 4;
        const int root = roots[chord];
        const bool minorChord = minor && chord != 2;
        const int notes[] = { root, root + (minorChord ? 3 : 4), root + 7 };
        for (int i = 0; i < 512; ++i, ++t) {
            float s = 0;
            for (int n : notes) {
                const double f = 261.63 * std::pow(2.0, (tonic + n) / 12.0);
                for (int h = 1; h <= 3; ++h) s += (float) (0.1 / h * std::sin(2 * M_PI * f * h * (double) t / sr));
            }
            b.setSample(0, i, s); b.setSample(1, i, s);
        }
        p.processBlock(b, m); p.poll();
    }
    return KeyDetector::name(p.detector.key());
}
static void shot(juce::AudioProcessorEditor& e, const char* path) {
    juce::File f(path); f.deleteFile();
    juce::FileOutputStream o(f);
    juce::PNGImageFormat().writeImageToStream(e.createComponentSnapshot(e.getLocalBounds()), o);
}
int main() {
    juce::ScopedJuceInitialiser_GUI gui;
    Processor p;
    int ok = 0, total = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int minor = 0; minor < 2; ++minor)
            for (int pc = 0; pc < 12; ++pc) {
                const auto got = run(p, pc, minor, sr), want = KeyDetector::name({ pc, minor == 1 });
                ++total;
                if (got == want) ++ok; else printf("FALLO %s -> %s (%.0f Hz)\n", want.c_str(), got.c_str(), sr);
            }
    printf("Detector: %d/%d\n", ok, total);
    int bad = 0;
    for (double len : { 3.0, 5.0, 8.0, 12.0 })
        for (bool hostStops : { false, true }) {
            Processor s; s.prepareToPlay(44100, 512); s.poll();
            juce::AudioBuffer<float> b(2, 512); juce::MidiBuffer m;
            long t = 0;
            while (t < (long) (len * 44100)) {
                for (int i = 0; i < 512; ++i, ++t) {
                    float v = 0;
                    for (int n : { 0, 4, 7 }) v += (float) (0.1 * std::sin(2 * M_PI * 261.63 * std::pow(2.0, n / 12.0) * (double) t / 44100));
                    b.setSample(0, i, v); b.setSample(1, i, v);
                }
                s.processBlock(b, m); s.poll();
            }
            const bool early = s.detector.locked();
            for (int i = 0; i < 200; ++i) { if (!hostStops) { b.clear(); s.processBlock(b, m); } s.poll(); }
            const bool fine = !early && KeyDetector::name(s.detector.key()) == "C";
            printf("Sample de %.0f s (%s): %s\n", len, hostStops ? "programa en pausa" : "silencio", fine ? "OK" : "FALLO");
            bad += !fine;
        }
    auto check = [&](bool c, const char* what) { printf("%s: %s\n", what, c ? "OK" : "FALLO"); bad += !c; };
    std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());
    for (double sr : { 44100.0, 48000.0 })
        for (double cents : { 0.0, 35.0 })
            for (int pc = 0; pc < 12; ++pc) {
                juce::File f = juce::File::createTempFile(".wav");
                {
                    juce::AudioBuffer<float> w(1, (int) (8 * sr));
                    const int roots[] = { 0, 5, 7, 0 };
                    for (int i = 0; i < w.getNumSamples(); ++i) {
                        const int root = roots[(i / (int) (2 * sr)) % 4];
                        float v = 0;
                        for (int n : { 0, 4, 7 })
                            v += (float) (0.15 * std::sin(2 * M_PI * 261.63 * std::pow(2.0, (pc + root + n + cents / 100) / 12.0) * i / sr));
                        w.setSample(0, i, v);
                    }
                    juce::WavAudioFormat wav;
                    std::unique_ptr<juce::AudioFormatWriter> out(wav.createWriterFor(f.createOutputStream().release(), sr, 1, 16, {}, 0));
                    out->writeFromAudioSampleBuffer(w, 0, w.getNumSamples());
                }
                p.analyseFile(f);
                for (int i = 0; i < 1000 && p.analysing; ++i) { juce::Thread::sleep(10); p.poll(); }
                const auto got = KeyDetector::name(p.detector.key()), want = KeyDetector::name({ pc, false });
                if (got != want) { printf("FALLO archivo %s -> %s (%.0f cents)\n", want.c_str(), got.c_str(), cents); ++bad; }
                f.deleteFile();
            }
    printf("Archivos probados\n");
    {
        p.prepareToPlay(44100, 512); p.reset(); p.poll();
        juce::AudioBuffer<float> b(2, 512); juce::MidiBuffer mm;
        long t = 0;
        while (t < 30 * 44100 && p.detector.key().pc < 0) {
            for (int i = 0; i < 512; ++i, ++t) {
                float v = 0;
                for (int n : { 0, 4, 7 }) v += (float) (0.1 * std::sin(2 * M_PI * 261.63 * std::pow(2.0, n / 12.0) * t / 44100.0));
                b.setSample(0, i, v); b.setSample(1, i, v);
            }
            p.processBlock(b, mm); p.poll();
        }
        printf("Primera tonalidad a los %.1f s\n", t / 44100.0);
        check(t < 5 * 44100 && !p.detector.locked(), "Muestra rapido y sigue escuchando");
    }
    p.reset();
    juce::AudioBuffer<float> silence(2, 512); juce::MidiBuffer m; silence.clear();
    for (int i = 0; i < 1500; ++i) { p.processBlock(silence, m); p.poll(); }
    check(!p.detector.locked(), "Silencio sigue en Listening");
    shot(*e, "/home/claude/listening.png");
    for (int i = 0; i < 15; ++i) { shot(*e, ("/tmp/f" + juce::String(i + 10) + ".png").toRawUTF8()); juce::Thread::sleep(80); }
    p.detector.setManual(9, true);
    check(KeyDetector::name(KeyDetector::relative(p.detector.key())) == "C", "Relativa");
    shot(*e, "/home/claude/result.png");
    juce::MemoryBlock state; p.getStateInformation(state);
    Processor q; q.setStateInformation(state.getData(), (int) state.getSize());
    check(KeyDetector::name(q.detector.key()) == "Am", "Guarda la tonalidad en el proyecto");
    p.reset(); check(!p.detector.locked(), "Reset");
    return bad > 0 || ok != total;
}
