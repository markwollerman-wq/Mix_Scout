#pragma once
#include "PluginProcessor.h"
#include "../Common/WollerLook.h"

class MiniSpectrum : public juce::Component
{
public:
    void setData (const woller::AnalysisSnapshot& s, const woller::FixData& fix, float amount, bool fixOn);
    void paint (juce::Graphics&) override;
private:
    woller::AnalysisSnapshot snap;
    woller::FixData fix;
    float amount = 1.0f;
    bool fixOn = false;
};

class MixScoutEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MixScoutEditor (MixScoutProcessor&);
    ~MixScoutEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    MixScoutProcessor& proc;
    woller::Look look;
    juce::TextEditor nameBox;
    juce::ComboBox roleBox;
    MiniSpectrum spectrum;
    juce::Slider amountKnob;
    juce::TextButton abButton { "A/B" }, resetButton { "RESET" };
    juce::ToggleButton allowToggle { "ALLOW COMMAND" };
    juce::Label fixLabel, originLabel, liveLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amountAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> abAtt, allowAtt;
    MixScoutProcessor::LinkState linkState = MixScoutProcessor::LinkState::NoLink;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixScoutEditor)
};
