#include "PluginEditor.h"

using namespace woller;

// ---------------------------------------------------------------------------
void MiniSpectrum::setData (const AnalysisSnapshot& s, const FixData& f, float amt, bool on)
{
    snap = s; fix = f; amount = amt; fixOn = on;
    repaint();
}

void MiniSpectrum::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawGlossPanel (g, r, 6.0f);
    auto plot = r.reduced (8.0f, 6.0f).withTrimmedBottom (12.0f);
    const float lo = std::log10 (20.0f), hi = std::log10 (20000.0f);
    auto xOf = [&] (float f) { return plot.getX() + (std::log10 (f) - lo) / (hi - lo) * plot.getWidth(); };
    const float dbTop = 0.0f, dbBot = -72.0f;
    auto yOf = [&] (float db) { return plot.getY() + (dbTop - juce::jlimit (dbBot, dbTop, db)) / (dbTop - dbBot) * plot.getHeight(); };

    // zone dividers
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    const float edges[] = { 20, 60, 250, 800, 2500, 6000, 20000 };
    for (int z = 0; z < kNumZones; ++z)
    {
        const float x0 = xOf (edges[z]), x1 = xOf (edges[z + 1]);
        if (z > 0) { g.setColour (Colours::edge); g.drawVerticalLine ((int) x0, plot.getY(), plot.getBottom()); }
        g.setColour (Colours::textDim);
        g.drawText (zoneName (z), juce::Rectangle<float> (x0, plot.getBottom() + 1, x1 - x0, 11).toNearestInt(), juce::Justification::centred);
    }

    auto curve = [&] (const float* bandsDb, bool closed)
    {
        juce::Path p;
        for (int b = 0; b < kNumBands; ++b)
        {
            const float x = xOf (bandCentres()[b]), y = yOf (bandsDb[b]);
            if (b == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        if (closed)
        {
            p.lineTo (xOf (20000.0f), plot.getBottom());
            p.lineTo (xOf (20.0f), plot.getBottom());
            p.closeSubPath();
        }
        return p;
    };

    // pre (faint) + post (neon)
    g.setColour (Colours::textDim.withAlpha (0.6f));
    g.strokePath (curve (snap.pre, false), juce::PathStrokeType (1.0f));
    auto post = curve (snap.post, true);
    g.setGradientFill (juce::ColourGradient (Colours::neon.withAlpha (0.35f), 0, plot.getY(), Colours::neon.withAlpha (0.02f), 0, plot.getBottom(), false));
    g.fillPath (post);
    g.setColour (Colours::neon);
    g.strokePath (curve (snap.post, false), juce::PathStrokeType (1.6f));

    // fix response (dashed white, centred at -36 dB line)
    if (fixOn)
    {
        juce::Path p;
        for (int i = 0; i <= 120; ++i)
        {
            const float f = std::pow (10.0f, lo + (hi - lo) * i / 120.0f);
            const float y = yOf (-36.0f + fixResponseDb (fix, f, amount) * 2.0f);
            if (i == 0) p.startNewSubPath (xOf (f), y); else p.lineTo (xOf (f), y);
        }
        juce::Path dashed;
        const float dash[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, p, dash, 2);
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.fillPath (dashed);
    }
}

// ---------------------------------------------------------------------------
MixScoutEditor::MixScoutEditor (MixScoutProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);

    nameBox.setTextToShowWhenEmpty ("(track name)", Colours::textDim);
    nameBox.setText (proc.getUserName(), false);
    nameBox.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    nameBox.setInputRestrictions (31);
    nameBox.onTextChange = [this] { proc.setUserName (nameBox.getText()); };
    addAndMakeVisible (nameBox);

    int n = 0;
    auto* t = roleTable (n);
    int fam = -1;
    for (int i = 0; i < n; ++i)
    {
        if (t[i].family != fam) { fam = t[i].family; roleBox.addSectionHeading (familyName (fam)); }
        roleBox.addItem (t[i].name, t[i].id);
    }
    roleBox.setSelectedId (isKnownRole (proc.getRole()) ? proc.getRole() : RoleCustom, juce::dontSendNotification);
    roleBox.onChange = [this] { if (roleBox.getSelectedId() > 0) proc.setRole (roleBox.getSelectedId()); };
    addAndMakeVisible (roleBox);

    addAndMakeVisible (spectrum);

    amountKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    amountKnob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 16);
    amountKnob.setTextValueSuffix (" %");
    amountKnob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    amountAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "amount", amountKnob);
    amountKnob.setNumDecimalPlacesToDisplay (0);
    addAndMakeVisible (amountKnob);

    abButton.setClickingTogglesState (true);
    abButton.setTooltip ("A = with fix, B = original sound");
    abAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bypass", abButton);
    addAndMakeVisible (abButton);

    resetButton.onClick = [this] { proc.resetFix(); };
    addAndMakeVisible (resetButton);

    allowAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "allow", allowToggle);
    addAndMakeVisible (allowToggle);

    fixLabel.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    fixLabel.setColour (juce::Label::textColourId, Colours::text);
    fixLabel.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (fixLabel);
    originLabel.setFont (juce::FontOptions (11.5f));
    originLabel.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (originLabel);
    liveLabel.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    liveLabel.setColour (juce::Label::textColourId, Colours::neon);
    addAndMakeVisible (liveLabel);

    setSize (460, 330);
    startTimerHz (24);
}

MixScoutEditor::~MixScoutEditor() { setLookAndFeel (nullptr); }

void MixScoutEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);
    auto head = getLocalBounds().removeFromTop (46);
    g.setColour (Colours::textDim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("WOLLER", head.withTrimmedLeft (14).withHeight (20).translated (0, 6), juce::Justification::centredLeft);
    drawNeonText (g, "MIX SCOUT", head.withTrimmedLeft (14).withTrimmedTop (18), 22.0f);

    const bool linked = linkState == MixScoutProcessor::LinkState::Linked;
    const juce::String status = linked ? "LINKED" : (linkState == MixScoutProcessor::LinkState::Waiting ? "NO COMMAND" : "NO LINK");
    drawLed (g, { (float) getWidth() - 112.0f, 24.0f }, 5.0f, linked ? Colours::neon : Colours::textDim, linked);
    g.setColour (linked ? Colours::text : Colours::textDim);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (status, getWidth() - 100, 14, 92, 20, juce::Justification::centredLeft);

    g.setColour (Colours::textDim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("NAME", 14, 54, 40, 26, juce::Justification::centredLeft);
    g.drawText ("ROLE", 244, 54, 40, 26, juce::Justification::centredLeft);

    // fix panel
    auto fixArea = juce::Rectangle<float> (8.0f, 192.0f, (float) getWidth() - 16.0f, 130.0f);
    drawGlossPanel (g, fixArea, 8.0f);
    g.setColour (Colours::neon);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("FIX", 96, 198, 40, 16, juce::Justification::centredLeft);
}

void MixScoutEditor::resized()
{
    nameBox.setBounds (54, 54, 180, 26);
    roleBox.setBounds (282, 54, 166, 26);
    spectrum.setBounds (8, 88, getWidth() - 16, 98);
    amountKnob.setBounds (14, 198, 76, 98);
    fixLabel.setBounds (96, 214, getWidth() - 110, 22);
    originLabel.setBounds (96, 236, getWidth() - 110, 18);
    liveLabel.setBounds (96, 254, getWidth() - 110, 18);
    abButton.setBounds (96, 284, 64, 28);
    resetButton.setBounds (168, 284, 72, 28);
    allowToggle.setBounds (256, 284, 190, 28);
}

void MixScoutEditor::timerCallback()
{
    const auto fix = proc.currentFixFromParams();
    const float amount = proc.apvts.getRawParameterValue ("amount")->load() * 0.01f;
    const bool bypassed = proc.apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    spectrum.setData (proc.getSnapshot(), fix, amount, ! bypassed);

    fixLabel.setText (proc.describeCurrentFix(), juce::dontSendNotification);
    juce::StringArray live;
    for (int i = 0; i < kMaxEqBands; ++i)
        if (proc.apvts.getRawParameterValue ("b" + juce::String (i + 1) + "adapt")->load() > 0.5f && fix.bands[i].on)
            live.add ("Adaptive " + juce::String (juce::roundToInt (fix.bands[i].freqHz)) + " Hz " + juce::String (juce::roundToInt (proc.getAdaptScale (i) * 100)) + "%");
    if (proc.apvts.getRawParameterValue ("duckDepth")->load() > 0.01f) live.add ("Duck " + juce::String (proc.getDuckGainDb(), 1) + " dB");
    if (proc.isLockedNow()) live.add ("LOCKED SECTION - fix off");
    liveLabel.setText (live.joinIntoString ("   "), juce::dontSendNotification);
    const auto origin = proc.getFixOrigin();
    originLabel.setText (bypassed ? "B: listening to the original (fix bypassed)"
                                  : (origin.isNotEmpty() ? "From MIX Command: " + origin : "Fixes from MIX Command appear here"),
                         juce::dontSendNotification);

    const auto st = proc.getLinkState();
    if (st != linkState) { linkState = st; repaint (0, 0, getWidth(), 46); }
    if (roleBox.getSelectedId() != proc.getRole() && isKnownRole (proc.getRole()))
        roleBox.setSelectedId (proc.getRole(), juce::dontSendNotification);
    if (! nameBox.hasKeyboardFocus (true) && nameBox.getText() != proc.getUserName())
        nameBox.setText (proc.getUserName(), false);
    nameBox.setTextToShowWhenEmpty (proc.getDisplayName(), Colours::textDim);
}
