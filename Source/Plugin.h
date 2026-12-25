#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "KeyDetector.h"

// Lee y analiza un archivo arrastrado, sin bloquear la interfaz.
class FileAnalyser : public juce::Thread {
public:
    FileAnalyser() : juce::Thread("Alpha Key file") {}
    ~FileAnalyser() override { stopThread(-1); }
    void start(const juce::File& f) { stopThread(-1); file = f; ready = false; startThread(); }
    void cancel() { stopThread(-1); ready = false; }
    void run() override;
    std::atomic<bool> ready { false };
    KeyDetector::FileResult result;
private:
    juce::File file;
};

class Processor : public juce::AudioProcessor, private juce::Timer {
public:
    Processor();
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Alpha Key"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    void poll();                 // hilo de interfaz: analiza lo que llego
    void reset();
    void analyseFile(const juce::File&);
    bool analysing = false, doubtful = false, failed = false;
    KeyDetector detector;

private:
    void timerCallback() override { poll(); }
    juce::AbstractFifo fifo { 1 << 17 };
    std::vector<float> ring = std::vector<float>(1 << 17);
    std::atomic<bool> listening { true };
    std::atomic<double> rate { 44100 };
    double prepared = 0;
    int idle = 0;
    FileAnalyser analyser;
};
