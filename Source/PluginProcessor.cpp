#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace woller;

static juce::String bandId (int i, const char* what) { return "b" + juce::String (i + 1) + what; }
static const juce::StringArray kTypeNames { "Off", "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut" };

juce::AudioProcessorValueTreeState::ParameterLayout MixScoutProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "A/B Original", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Amount",
                                                  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "trim", 1 }, "Trim",
                                                  NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "allow", 1 }, "Allow Command", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mono", 1 }, "Mono Below",
                                                  NormalisableRange<float> (0.0f, 200.0f, 1.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("Hz")));
    for (int i = 0; i < kMaxEqBands; ++i)
    {
        const String n = "Band " + String (i + 1) + " ";
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { bandId (i, "type"), 1 }, n + "Type", kTypeNames, 0));
        NormalisableRange<float> fr (20.0f, 20000.0f, 0.1f);
        fr.setSkewForCentre (1000.0f);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (i, "freq"), 1 }, n + "Freq", fr, 1000.0f,
                                                      AudioParameterFloatAttributes().withLabel ("Hz")));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (i, "gain"), 1 }, n + "Gain",
                                                      NormalisableRange<float> (-9.0f, 9.0f, 0.01f), 0.0f,
                                                      AudioParameterFloatAttributes().withLabel ("dB")));
        NormalisableRange<float> qr (0.3f, 10.0f, 0.01f);
        qr.setSkewForCentre (1.0f);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (i, "q"), 1 }, n + "Q", qr, 0.707f));
    }
    return l;
}

MixScoutProcessor::MixScoutProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      Thread ("MIX Scout analysis"),
      apvts (*this, nullptr, "MixScout", createLayout())
{
    pBypass = apvts.getRawParameterValue ("bypass");
    pAmount = apvts.getRawParameterValue ("amount");
    pTrim   = apvts.getRawParameterValue ("trim");
    pAllow  = apvts.getRawParameterValue ("allow");
    pMono   = apvts.getRawParameterValue ("mono");
    for (int i = 0; i < kMaxEqBands; ++i)
    {
        pType[i] = apvts.getRawParameterValue (bandId (i, "type"));
        pFreq[i] = apvts.getRawParameterValue (bandId (i, "freq"));
        pGain[i] = apvts.getRawParameterValue (bandId (i, "gain"));
        pQ[i]    = apvts.getRawParameterValue (bandId (i, "q"));
    }
    analyzer.prepare (48000.0);
    claim();
    startThread (juce::Thread::Priority::low);
    startTimerHz (15);
}

MixScoutProcessor::~MixScoutProcessor()
{
    stopTimer();
    stopThread (2000);
    std::lock_guard<std::mutex> lk (claimMutex);
    link.releaseSlot (slotIndex.load(), scoutId.load());
    if (idRegistered) Link::unregisterId (scoutId.load());
}

bool MixScoutProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void MixScoutProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    sampleRateNow = sampleRate;
    analyzer.prepare (sampleRate);
    const int n = std::max (samplesPerBlock, 512);
    preBuf.setSize (2, n);
    dryBuf.setSize (2, n);
    for (auto& b : bands) { for (int c = 0; c < 2; ++c) { b.s1[c].reset(); b.s2[c].reset(); } b.type = -1; }
    for (auto& m : monoHp) m.reset();
    monoFreqCur = 0;
    trimGain.reset (sampleRate, 0.05);
    wetMix.reset (sampleRate, 0.03);
    trimGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pTrim->load() * pAmount->load() * 0.01f));
    wetMix.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
}

void MixScoutProcessor::updateFilters (int n)
{
    const float amount = pAmount->load() * 0.01f;
    const float k = 1.0f - std::exp (-(float) n / (0.03f * (float) fs));
    for (int i = 0; i < kMaxEqBands; ++i)
    {
        auto& b = bands[i];
        int type = (int) std::lround (pType[i]->load());
        const bool gainType = type == EqBell || type == EqLowShelf || type == EqHighShelf;
        if (! gainType && amount <= 0.001f) type = EqOff;
        const float tf = pFreq[i]->load(), tq = pQ[i]->load();
        const float tg = gainType ? pGain[i]->load() * amount : 0.0f;

        bool recalc = false;
        if (type != b.type)
        {
            b.type = type;
            b.freq = tf; b.gain = tg; b.q = tq;
            for (int c = 0; c < 2; ++c) { b.s1[c].reset(); b.s2[c].reset(); }
            recalc = true;
        }
        else
        {
            if (std::abs (b.freq - tf) > 0.01f) { b.freq *= std::pow (tf / b.freq, k); if (std::abs (b.freq - tf) < 0.05f) b.freq = tf; recalc = true; }
            if (std::abs (b.gain - tg) > 0.001f) { b.gain += (tg - b.gain) * k; if (std::abs (b.gain - tg) < 0.002f) b.gain = tg; recalc = true; }
            if (std::abs (b.q - tq) > 0.001f) { b.q += (tq - b.q) * k; recalc = true; }
        }
        b.active = type != EqOff && ! (gainType && std::abs (b.gain) < 0.005f && std::abs (tg) < 0.005f);
        if (recalc && b.active)
        {
            for (int c = 0; c < 2; ++c)
            {
                if (type == EqLowCut || type == EqHighCut)
                {
                    b.s1[c].set (type, fs, b.freq, 0, kBW4q1);
                    b.s2[c].set (type, fs, b.freq, 0, kBW4q2);
                }
                else b.s1[c].set (type, fs, b.freq, b.gain, b.q);
            }
        }
    }

    const float monoTarget = amount > 0.001f ? pMono->load() : 0.0f;
    if (monoTarget < 1.0f) monoFreqCur = 0;
    else if (std::abs (monoFreqCur - monoTarget) > 0.01f)
    {
        if (monoFreqCur < 1.0f) { monoFreqCur = monoTarget; for (auto& m : monoHp) m.reset(); }
        else monoFreqCur *= std::pow (monoTarget / monoFreqCur, k);
        monoHp[0].set (EqLowCut, fs, monoFreqCur, 0, kBW4q1);
        monoHp[1].set (EqLowCut, fs, monoFreqCur, 0, kBW4q2);
    }

    trimGain.setTargetValue (juce::Decibels::decibelsToGain (pTrim->load() * amount));
    wetMix.setTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
}

void MixScoutProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = std::min (buffer.getNumChannels(), 2);
    const int total = buffer.getNumSamples();
    if (numCh == 0 || total == 0) return;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = (float) *b;
            if (auto t = pos->getTimeInSamples()) samplePos = (double) *t;
        }

    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int start = 0; start < total; )
    {
        const int chunk = std::min (total - start, preBuf.getNumSamples());
        float* pl = preBuf.getWritePointer (0); float* pr = preBuf.getWritePointer (1);
        for (int i = 0; i < chunk; ++i) { pl[i] = L[start + i]; pr[i] = R ? R[start + i] : L[start + i]; }

        for (int sub = 0; sub < chunk; sub += 32)
        {
            const int n = std::min (32, chunk - sub);
            updateFilters (n);
            const bool mono = monoFreqCur >= 1.0f && R != nullptr;
            for (int i = sub; i < sub + n; ++i)
            {
                const float g = trimGain.getNextValue(), w = wetMix.getNextValue();
                float x[2] = { pl[i] * g, pr[i] * g };
                for (auto& b : bands)
                {
                    if (! b.active) continue;
                    const bool twoStage = b.type == EqLowCut || b.type == EqHighCut;
                    for (int c = 0; c < 2; ++c)
                    {
                        x[c] = b.s1[c].process (x[c]);
                        if (twoStage) x[c] = b.s2[c].process (x[c]);
                    }
                }
                if (mono)
                {
                    const float m = 0.5f * (x[0] + x[1]);
                    float s = 0.5f * (x[0] - x[1]);
                    s = monoHp[1].process (monoHp[0].process (s));
                    x[0] = m + s; x[1] = m - s;
                }
                L[start + i] = pl[i] + w * (x[0] - pl[i]);
                if (R) R[start + i] = pr[i] + w * (x[1] - pr[i]);
            }
        }
        analyzer.push (pl, pr, L + start, R ? R + start : L + start, chunk);
        start += chunk;
    }
    audioCounter.fetch_add ((uint64_t) total);
}

// ---------------------------------------------------------------------------
// Link: claim + publish (background thread)
// ---------------------------------------------------------------------------
void MixScoutProcessor::claim()
{
    std::lock_guard<std::mutex> lk (claimMutex);
    if (! link.isOpen()) return;
    const int old = slotIndex.load();
    link.releaseSlot (old, scoutId.load());
    slotIndex = -1;
    uint64_t id = scoutId.load();
    if (! idRegistered) { Link::registerId (id); idRegistered = true; }
    scoutId = id;
    const int idx = link.claimSlot (id);
    if (idx >= 0) lastSeenFix = link.currentFixNumber (idx);   // never re-apply an old mailbox fix
    slotIndex = idx;
}

void MixScoutProcessor::run()
{
    uint32_t lastPublish = 0, lastClaimTry = 0;
    while (! threadShouldExit())
    {
        const uint32_t now = juce::Time::getMillisecondCounter();
        if ((slotIndex.load() < 0 || needReclaim.load()) && now - lastClaimTry > 500)
        {
            lastClaimTry = now;
            needReclaim = false;
            claim();
        }
        AnalysisSnapshot s;
        if (analyzer.process (s))
        {
            const juce::SpinLock::ScopedLockType sl (snapLock);
            latest = s;
        }
        if (now - lastPublish >= 33)
        {
            lastPublish = now;
            publish();
        }
        wait (10);
    }
}

void MixScoutProcessor::publish()
{
    const int idx = slotIndex.load();
    if (idx < 0) return;
    ReportV1 r;
    r.scoutBuild = kBuild;
    r.scoutId = scoutId.load();
    r.roleId = (uint16_t) roleId.load();
    r.familyId = familyForId (r.roleId);
    {
        const juce::SpinLock::ScopedLockType sl (idLock);
        r.colourARGB = trackColour.getARGB();
        r.nameFromTrack = userName.isEmpty() && trackName.isNotEmpty();
    }
    copyName (r.name, getDisplayName().toRawUTF8());
    AnalysisSnapshot s = getSnapshot();
    std::copy (std::begin (s.pre), std::end (s.pre), r.preBands);
    std::copy (std::begin (s.post), std::end (s.post), r.postBands);
    r.lufsPre = s.lufsPre; r.lufsPost = s.lufsPost; r.rmsDb = s.rmsDb; r.peakDb = s.peakDb; r.crestDb = s.crestDb;
    r.widthSub = s.widthSub; r.widthLow = s.widthLow; r.widthFull = s.widthFull;
    r.corrSub = s.corrSub; r.corrLow = s.corrLow; r.corrFull = s.corrFull;
    r.currentFix = currentFixFromParams();
    bool any = std::abs (r.currentFix.trimDb) > 0.01f || r.currentFix.monoBelowHz > 0;
    for (auto& b : r.currentFix.bands) any |= b.on != 0;
    r.bypassed = pBypass->load() > 0.5f;
    r.fixActive = any && ! r.bypassed && pAmount->load() > 0.0f;
    r.allowCommand = pAllow->load() > 0.5f;
    r.amount = pAmount->load() * 0.01f;
    r.fixNumberApplied = fixApplied.load();
    r.fixNumberRejected = fixRejected.load();
    r.audioCounter = audioCounter.load();
    r.samplePos = samplePos.load();
    r.sampleRate = sampleRateNow.load();
    r.bpm = bpm.load();
    if (! link.publishReport (idx, r.scoutId, r))
    {
        slotIndex = -1;           // someone took the slot while we were stalled: claim again
        needReclaim = true;
    }
}

MixScoutProcessor::LinkState MixScoutProcessor::getLinkState() const
{
    if (! link.isOpen() || slotIndex.load() < 0) return LinkState::NoLink;
    return link.commandPresent() ? LinkState::Linked : LinkState::Waiting;
}

// ---------------------------------------------------------------------------
// Fixes
// ---------------------------------------------------------------------------
FixData MixScoutProcessor::currentFixFromParams() const
{
    FixData f;
    f.trimDb = pTrim->load();
    f.monoBelowHz = pMono->load();
    for (int i = 0; i < kMaxEqBands; ++i)
    {
        auto& b = f.bands[i];
        b.type = (uint8_t) std::lround (pType[i]->load());
        b.on = b.type != EqOff;
        b.freqHz = pFreq[i]->load();
        b.gainDb = pGain[i]->load();
        b.q = pQ[i]->load();
    }
    return f;
}

void MixScoutProcessor::applyFix (const FixData& f, const juce::String& origin)
{
    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    };
    set ("trim", juce::jlimit (-12.0f, 12.0f, f.trimDb));
    set ("mono", juce::jlimit (0.0f, 200.0f, f.monoBelowHz));
    for (int i = 0; i < kMaxEqBands; ++i)
    {
        const auto& b = f.bands[i];
        const int type = b.on ? juce::jlimit (0, 5, (int) b.type) : 0;
        set (bandId (i, "type"), (float) type);
        if (type != EqOff)
        {
            set (bandId (i, "freq"), juce::jlimit (20.0f, 20000.0f, b.freqHz));
            set (bandId (i, "gain"), juce::jlimit (-9.0f, 9.0f, b.gainDb));
            set (bandId (i, "q"), juce::jlimit (0.3f, 10.0f, b.q));
        }
    }
    const juce::SpinLock::ScopedLockType sl (originLock);
    fixOrigin = origin;
}

void MixScoutProcessor::resetFix()
{
    applyFix (FixData(), {});
}

void MixScoutProcessor::pollFixMailbox()
{
    const int idx = slotIndex.load();
    if (idx < 0 || ! link.isOpen()) return;
    FixMsgV1 m;
    if (! readFix (link.get()->slots[idx], m)) return;
    if (m.fixNumber < lastSeenFix.load()) { lastSeenFix = m.fixNumber; return; }   // mailbox was reset
    if (m.fixNumber == 0 || m.fixNumber == lastSeenFix.load()) return;
    lastSeenFix = m.fixNumber;
    const bool mustUnderstand = (m.pad & 1u) != 0;
    if (pAllow->load() < 0.5f || (m.version > kProtocolVersion && mustUnderstand))
    {
        fixRejected = m.fixNumber;
        return;
    }
    char origin[33] {};
    std::memcpy (origin, m.origin, 32);
    applyFix (m.fix, juce::String (origin) + " - fix #" + juce::String (m.fixNumber));
    fixApplied = m.fixNumber;
}

juce::String MixScoutProcessor::getFixOrigin() const
{
    const juce::SpinLock::ScopedLockType sl (originLock);
    return fixOrigin;
}

juce::String MixScoutProcessor::describeFix (const FixData& f)
{
    juce::StringArray parts;
    auto hz = [] (float v)
    {
        if (v >= 9950.0f) return juce::String (juce::roundToInt (v / 1000.0f)) + "k";
        if (v >= 999.5f)  return juce::String (v / 1000.0f, 1) + "k";
        return juce::String (juce::roundToInt (v));
    };
    if (std::abs (f.trimDb) > 0.01f) parts.add ("Trim " + juce::String (f.trimDb, 1) + " dB");
    for (auto& b : f.bands)
    {
        if (! b.on || b.type == EqOff) continue;
        switch (b.type)
        {
            case EqLowCut:    parts.add ("Cut <" + hz (b.freqHz) + " Hz"); break;
            case EqHighCut:   parts.add ("Cut >" + hz (b.freqHz) + " Hz"); break;
            case EqLowShelf:  parts.add ("Low shelf " + hz (b.freqHz) + " " + juce::String (b.gainDb, 1)); break;
            case EqHighShelf: parts.add ("High shelf " + hz (b.freqHz) + " " + juce::String (b.gainDb, 1)); break;
            default:          parts.add (hz (b.freqHz) + " Hz " + (b.gainDb > 0 ? "+" : "") + juce::String (b.gainDb, 1)); break;
        }
    }
    if (f.monoBelowHz >= 1.0f) parts.add ("Mono <" + hz (f.monoBelowHz) + " Hz");
    return parts.isEmpty() ? juce::String ("No fix applied") : parts.joinIntoString ("  |  ");
}

// ---------------------------------------------------------------------------
// Identity
// ---------------------------------------------------------------------------
AnalysisSnapshot MixScoutProcessor::getSnapshot() const
{
    const juce::SpinLock::ScopedLockType sl (snapLock);
    return latest;
}

void MixScoutProcessor::setUserName (const juce::String& n)
{
    const juce::SpinLock::ScopedLockType sl (idLock);
    userName = n.trim().substring (0, 31);
}

juce::String MixScoutProcessor::getUserName() const
{
    const juce::SpinLock::ScopedLockType sl (idLock);
    return userName;
}

juce::String MixScoutProcessor::getDisplayName() const
{
    const juce::SpinLock::ScopedLockType sl (idLock);
    if (userName.isNotEmpty()) return userName;
    if (trackName.isNotEmpty()) return trackName.substring (0, 31);
    return roleInfo (roleId.load()).name;
}

void MixScoutProcessor::setRole (int id) { roleId = id; }

juce::Colour MixScoutProcessor::getTrackColour() const
{
    const juce::SpinLock::ScopedLockType sl (idLock);
    return trackColour;
}

void MixScoutProcessor::updateTrackProperties (const TrackProperties& p)
{
    const juce::SpinLock::ScopedLockType sl (idLock);
    trackName = p.name;
    trackColour = p.colour;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
void MixScoutProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("scoutId", juce::String::toHexString ((juce::int64) scoutId.load()), nullptr);
    state.setProperty ("role", roleId.load(), nullptr);
    state.setProperty ("userName", getUserName(), nullptr);
    state.setProperty ("origin", getFixOrigin(), nullptr);
    state.setProperty ("fixApplied", (int) fixApplied.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void MixScoutProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (! xml || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (state);
    roleId = (int) state.getProperty ("role", (int) RoleCustom);
    setUserName (state.getProperty ("userName").toString());
    {
        const juce::SpinLock::ScopedLockType sl (originLock);
        fixOrigin = state.getProperty ("origin").toString();
    }
    fixApplied = (uint32_t) (int) state.getProperty ("fixApplied", 0);
    const auto idStr = state.getProperty ("scoutId").toString();
    const uint64_t savedId = (uint64_t) idStr.getHexValue64();
    if (savedId != 0 && savedId != scoutId.load())
    {
        // Re-claim under the saved ID (a duplicated track gets a fresh one instead).
        std::lock_guard<std::mutex> lk (claimMutex);
        const int old = slotIndex.exchange (-1);
        link.releaseSlot (old, scoutId.load());
        if (idRegistered) Link::unregisterId (scoutId.load());
        idRegistered = false;
        scoutId = savedId;
        needReclaim = true;
    }
}

juce::AudioProcessorEditor* MixScoutProcessor::createEditor() { return new MixScoutEditor (*this); }

#if ! WOLLER_TEST
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MixScoutProcessor(); }
#endif
