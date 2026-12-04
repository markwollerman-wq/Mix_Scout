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
    static constexpr uint32_t kBuild = 150;   // 1.5.0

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
    uint64_t getScoutId() const { return scoutId.load(); }

    enum class LinkState { NoLink, Waiting, Linked };
    LinkState getLinkState() const;
    juce::String getFixOrigin() const;
    uint32_t getFixNumberApplied() const { return fixApplied.load(); }

    // v2 extras that are not plugin parameters (partners, duck pattern, locks)
    struct ExtState
    {
        woller::FixMsg::Adaptive adaptive[woller::kMaxEqBands];
        woller::FixMsg::Duck duck;
        woller::FixMsg::Lock locks[woller::kMaxLocks];
        uint32_t numLocks = 0;
    };
    ExtState getExt() const;

    woller::FixData currentFixFromParams() const;
    woller::FixMsg currentFixMsg() const;               // params + extras, as a full message
    void applyFixMsg (const woller::FixMsg&, const juce::String& origin);   // message thread
    void applyFix (const woller::FixData& f, const juce::String& origin);   // v1-style fix
    void resetFix();
    void pollFixMailbox();          // called by timer; public for tests

    float getAdaptScale (int band) const { return adaptCur[band].load(); }
    float getDuckGainDb() const { return duckNowDb.load(); }
    bool  isLockedNow() const { return lockedNow.load(); }

    static juce::String describeFix (const woller::FixData&);
    juce::String describeCurrentFix() const;

private:
    void run() override;            // analysis + publish
    void timerCallback() override { pollFixMailbox(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void claim();
    void publish();
    void updateAdaptiveTargets();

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
    ExtState ext;
    mutable juce::SpinLock extLock;

    // adaptive following
    std::atomic<float> adaptTarget[woller::kMaxEqBands] {}, adaptCur[woller::kMaxEqBands] {};
    float partnerPeak[woller::kMaxEqBands] {};

    // transport / heartbeat
    std::atomic<uint64_t> audioCounter { 0 };
    std::atomic<double> samplePos { 0 }, sampleRateNow { 0 }, ppqNow { 0 };
    std::atomic<float> bpm { 0 }, beatsPerBar { 4 };
    std::atomic<bool> playing { false }, lockedNow { false };
    std::atomic<float> duckNowDb { 0 };

    // ---- DSP ----
    struct BandState
    {
        woller::Biquad s1[2], s2[2];
        int type = woller::EqOff;
        float freq = 1000, gain = 0, q = 0.707f;
        bool active = false;
    };
    BandState bands[woller::kMaxEqBands];
    float adaptSm[woller::kMaxEqBands] {};
    woller::Biquad monoHp[2];
    float monoFreqCur = 0;
    woller::Biquad duckLp[2][2];
    float duckFreqCur = -1;
    juce::SmoothedValue<float> trimGain, wetMix, widthSm;
    double fs = 48000.0;
    juce::AudioBuffer<float> preBuf;
    std::vector<float> phaseBuf;
    ExtState extAudio;              // audio-thread copy

    std::atomic<float>* pBypass = nullptr; std::atomic<float>* pAmount = nullptr;
    std::atomic<float>* pTrim = nullptr;   std::atomic<float>* pAllow = nullptr;
    std::atomic<float>* pMono = nullptr;   std::atomic<float>* pWidth = nullptr;   std::atomic<float>* pFlip = nullptr;
    std::atomic<float>* pDuckDepth = nullptr; std::atomic<float>* pDuckRelease = nullptr; std::atomic<float>* pDuckFreq = nullptr;
    std::atomic<float>* pType[woller::kMaxEqBands] {}; std::atomic<float>* pFreq[woller::kMaxEqBands] {};
    std::atomic<float>* pGain[woller::kMaxEqBands] {}; std::atomic<float>* pQ[woller::kMaxEqBands] {};
    std::atomic<float>* pAdapt[woller::kMaxEqBands] {};

    void updateFilters (int numSamples);
    float duckGainAt (double beat, double bpmNow) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixScoutProcessor)
};
