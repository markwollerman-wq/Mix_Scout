#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Common/WollerLink.h"
#include "../Common/WollerRoles.h"
#include "../Common/WollerAnalyzer.h"

class MixScoutProcessor : public juce::AudioProcessor,
                          private juce::Thread,
                          private juce::Timer
{
public:
    static constexpr uint32_t kBuild = 100;   // 1.0.0

    MixScoutProcessor();
    ~MixScoutProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MIX Scout"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    void updateTrackProperties (const TrackProperties&) override;

    // ---- for the editor / tests ----
    juce::AudioProcessorValueTreeState apvts;

    woller::AnalysisSnapshot getSnapshot() const;
    void setUserName (const juce::String&);
    juce::String getUserName() const;
    juce::String getDisplayName() const;
    void setRole (int roleId);
    int  getRole() const { return roleId.load(); }
    juce::Colour getTrackColour() const;

    enum class LinkState { NoLink, Waiting, Linked };
    LinkState getLinkState() const;
    juce::String getFixOrigin() const;
    uint32_t getFixNumberApplied() const { return fixApplied.load(); }

    woller::FixData currentFixFromParams() const;
    void applyFix (const woller::FixData&, const juce::String& origin);   // message thread
    void resetFix();
    void pollFixMailbox();          // called by timer; public for tests

    static juce::String describeFix (const woller::FixData&);

private:
    // threads
    void run() override;            // analysis + publish
    void timerCallback() override { pollFixMailbox(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void claim();
    void publish();

    woller::Link link;
    std::atomic<int> slotIndex { -1 };
    std::atomic<uint64_t> scoutId { 0 };
    std::atomic<bool> needReclaim { false };
    bool idRegistered = false;
    std::mutex claimMutex;

    woller::BusAnalyzer analyzer { true };
    woller::AnalysisSnapshot latest;
    mutable juce::SpinLock snapLock;

    // identity
    mutable juce::SpinLock idLock;
    juce::String userName, trackName;
    juce::Colour trackColour { 0 };
    std::atomic<int> roleId { woller::RoleCustom };

    // fix bookkeeping
    std::atomic<uint32_t> lastSeenFix { 0 }, fixApplied { 0 }, fixRejected { 0 };
    juce::String fixOrigin;
    mutable juce::SpinLock originLock;

    // transport / heartbeat
    std::atomic<uint64_t> audioCounter { 0 };
    std::atomic<double> samplePos { 0 }, sampleRateNow { 0 };
    std::atomic<float> bpm { 0 };

    // ---- DSP ----
    struct BandState
    {
        woller::Biquad s1[2], s2[2];
        int type = woller::EqOff;
        float freq = 1000, gain = 0, q = 0.707f;     // smoothed current
        bool active = false;
    };
    BandState bands[woller::kMaxEqBands];
    woller::Biquad monoHp[2];
    float monoFreqCur = 0;
    juce::SmoothedValue<float> trimGain, wetMix;
    double fs = 48000.0;
    juce::AudioBuffer<float> preBuf, dryBuf;

    std::atomic<float>* pBypass = nullptr; std::atomic<float>* pAmount = nullptr;
    std::atomic<float>* pTrim = nullptr;   std::atomic<float>* pAllow = nullptr;
    std::atomic<float>* pMono = nullptr;
    std::atomic<float>* pType[woller::kMaxEqBands] {}; std::atomic<float>* pFreq[woller::kMaxEqBands] {};
    std::atomic<float>* pGain[woller::kMaxEqBands] {}; std::atomic<float>* pQ[woller::kMaxEqBands] {};

    void updateFilters (int numSamples);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixScoutProcessor)
};
