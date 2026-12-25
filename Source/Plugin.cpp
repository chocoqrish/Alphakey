#include "Plugin.h"
#include "WindowsAudio.h"

static const juce::Colour lavender(0xffc4525a), grey(0xffa1a1a6);   // acento rojo

static juce::Font makeFont(float size, int style = juce::Font::plain) {
   #if JUCE_MAJOR_VERSION >= 8
    return juce::Font(juce::FontOptions(size, style));
   #else
    return juce::Font(size, style);
   #endif
}

void FileAnalyser::run() {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    KeyDetector::FileResult r;
   #if JUCE_WINDOWS
    if (file.hasFileExtension("m4a")) {
        std::vector<float> mono;
        double sr = 0;
        const auto stop = [this] { return threadShouldExit(); };
        if (readWithWindows(file.getFullPathName().toWideCharPointer(), mono, sr, stop))
            r = KeyDetector::analyseFile(mono, sr, stop);
    } else
   #endif
    if (reader != nullptr && reader->sampleRate > 0 && reader->numChannels > 0) {
        const int total = (int) juce::jmin(reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600));
        std::vector<float> mono;
        mono.reserve((size_t) total);
        juce::AudioBuffer<float> b((int) juce::jmin(2u, reader->numChannels), 32768);
        for (int pos = 0; pos < total && !threadShouldExit(); pos += b.getNumSamples()) {
            const int n = juce::jmin(b.getNumSamples(), total - pos);
            if (!reader->read(&b, 0, n, pos, true, true)) break;
            for (int i = 0; i < n; ++i) {
                float s = 0;
                for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample(c, i);
                mono.push_back(s / (float) b.getNumChannels());
            }
        }
        if (!mono.empty()) r = KeyDetector::analyseFile(mono, reader->sampleRate, [this] { return threadShouldExit(); });
    }
    if (!threadShouldExit()) { result = r; ready = true; }
}

class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit Editor(Processor& pr) : AudioProcessorEditor(pr), p(pr) {
        resetButton.setBounds(66, 212, 148, 52);
        resetButton.onClick = [this] { p.reset(); repaint(); };
        addAndMakeVisible(resetButton);
        resetButton.setButtonText("Reset");
        setSize(280, 280);
        startTimerHz(60);
    }
    static bool isAudio(const juce::String& path) {
        return juce::File(path).hasFileExtension("wav;aif;aiff;mp3;flac;ogg;m4a");
    }
    bool isInterestedInFileDrag(const juce::StringArray& f) override { return f.size() > 0 && isAudio(f[0]); }
    void fileDragEnter(const juce::StringArray&, int, int) override { over = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { over = false; repaint(); }
    void filesDropped(const juce::StringArray& f, int, int) override {
        over = false;
        if (isInterestedInFileDrag(f)) p.analyseFile(juce::File(f[0]));
        repaint();
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff050506));
        const juce::Rectangle<float> c(50, 20, 180, 180);
        for (int i = 5; i > 0; --i) {                              // brillo rojo suave
            g.setColour(juce::Colour(0xffff2030).withAlpha(0.05f));
            g.drawEllipse(c, 2.0f + (float) i * 2.4f);
        }
        g.setColour(juce::Colour(0xff0b0b0e)); g.fillEllipse(c);
        g.setColour(juce::Colour(0xffb3232f)); g.drawEllipse(c.reduced(1), 2.5f);
        auto text = [&](const juce::String& s, float size, bool bold, juce::Colour col, int y, int h) {
            g.setColour(col);
            g.setFont(makeFont(size, bold ? juce::Font::bold : juce::Font::plain));
            g.drawText(s, 50, y, 180, h, juce::Justification::centred);
        };
        const auto k = p.detector.key();
        g.setColour(juce::Colour(over ? 0xffc4525a : 0xff6a6a72));
        g.setFont(makeFont(13));
        g.drawText(over ? "Drop it" : "or drop a sample", 0, 263, 280, 16, juce::Justification::centred);
        if (p.failed) {
            text("No key found", 20, true, juce::Colour(0xffb8b8c0), 95, 30);
        } else if (p.analysing || k.pc < 0) {
            text(p.analysing ? "Analyzing" : "Listening", 23, true, juce::Colour(0xffb8b8c0), 80, 30);
            const double t = juce::Time::getMillisecondCounterHiRes() / 1000.0;
            for (int i = 0; i < 3; ++i) {
                const float up = (float) juce::jmax(0.0, std::sin((t - i * 0.2) * 5.2));
                g.setColour(lavender.withAlpha(0.4f + 0.6f * up));
                g.fillEllipse(115.0f + (float) i * 20, 130 - 8 * up, 10, 10);
            }
        } else {
            text(KeyDetector::name(k), 62, true, juce::Colour(0xffb8b8c0), 67, 62);
            text("Relative: " + juce::String(KeyDetector::name(KeyDetector::relative(k))), 16, false, lavender, 133, 20);
            if (p.doubtful) text("Check by ear", 12, false, grey, 158, 16);
        }
    }
private:
    struct Pill : juce::Button {
        Pill() : juce::Button({}) {}
        void paintButton(juce::Graphics& g, bool over, bool down) override {
            auto r = getLocalBounds().toFloat().reduced(4);
            for (int i = 3; i > 0; --i) {
                g.setColour(juce::Colour(0xffff2030).withAlpha(0.06f));
                g.drawRoundedRectangle(r, r.getHeight() / 2, (float) i * 2.4f);
            }
            g.setColour(juce::Colour(down ? 0xff1a1a20 : over ? 0xff141419 : 0xff0e0e12)); g.fillRoundedRectangle(r, r.getHeight() / 2);
            g.setColour(juce::Colour(0xff8c1f29)); g.drawRoundedRectangle(r, r.getHeight() / 2, 1.5f);
            g.setColour(juce::Colour(0xffb8b8c0)); g.setFont(makeFont(16));
            g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred);
        }
    };
    void timerCallback() override {
        const auto k = p.detector.key();
        const int status = (p.analysing ? 1 : 0) + (p.doubtful ? 2 : 0) + (p.failed ? 4 : 0);
        if (k.pc != shown.pc || k.minor != shown.minor || status != shownStatus) { shown = k; shownStatus = status; repaint(); }
        else if (p.analysing || (k.pc < 0 && !p.failed)) repaint(110, 116, 70, 32);   // solo los puntitos
    }
    KeyDetector::Key shown;
    int shownStatus = 0;
    bool over = false;
    Processor& p;
    Pill resetButton;
};

Processor::Processor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    detector.prepare(44100); prepared = 44100;
    startTimerHz(20);
}
void Processor::prepareToPlay(double sr, int) { rate = sr; }
bool Processor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet() && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}
void Processor::processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = b.getNumSamples(), ch = juce::jmin(2, getTotalNumInputChannels());
    if (listening.load() && ch > 0) {            // en pausa no se hace nada
        const auto scope = fifo.write(juce::jmin(n, fifo.getFreeSpace()));
        int i = 0;
        scope.forEach([&](int idx) {
            float s = 0;
            for (int c = 0; c < ch; ++c) s += b.getSample(c, i);
            ring[(size_t) idx] = s / (float) ch; ++i;
        });
    }
}
void Processor::poll() {
    if (analysing && analyser.ready) {
        analyser.ready = false; analysing = false;
        const auto r = analyser.result;
        if (r.key.pc >= 0) { detector.setManual(r.key.pc, r.key.minor); doubtful = r.doubtful; }
        else failed = true;
    }
    if (rate.load() != prepared) {
        prepared = rate.load();
        const auto k = detector.key();
        const bool wasDone = detector.locked();
        detector.prepare(prepared);
        if (wasDone && k.pc >= 0) detector.setManual(k.pc, k.minor);
    }
    const auto scope = fifo.read(fifo.getNumReady());
    if (analysing || failed) return;
    if (scope.blockSize1 > 0) { detector.push(ring.data() + scope.startIndex1, scope.blockSize1); }
    if (scope.blockSize2 > 0) { detector.push(ring.data() + scope.startIndex2, scope.blockSize2); }
    // algunos programas dejan de mandar audio al pausar: tambien cuenta como silencio
    idle = scope.blockSize1 > 0 ? 0 : idle + 1;
    if (idle > 1) detector.silence(0.05);
    listening = !detector.locked() && !analysing && !failed;
}
void Processor::analyseFile(const juce::File& f) {
    reset();
    analysing = true; listening = false;
    analyser.start(f);
}
void Processor::reset() {
    analyser.cancel();
    analysing = doubtful = failed = false;
    fifo.read(fifo.getNumReady());               // descarta audio viejo
    detector.reset();
    listening = true;
}
void Processor::getStateInformation(juce::MemoryBlock& d) {
    const auto k = detector.key();
    juce::MemoryOutputStream s(d, false);
    s.writeInt(k.pc); s.writeBool(k.minor);
}
void Processor::setStateInformation(const void* data, int size) {
    juce::MemoryInputStream s(data, (size_t) size, false);
    if (size < 5) return;
    const int pc = s.readInt(); const bool minor = s.readBool();
    if (pc >= 0 && pc < 12) {
        detector.setManual(pc, minor);
        listening = false;
    }
}
juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
