// Bus analyser: 31-band spectrum (pre + post), short-term loudness, peak, crest,
// stereo width/correlation. The audio thread only pushes samples into a lock-free
// FIFO; all maths happens on a background thread calling process().
#pragma once
#include <juce_dsp/juce_dsp.h>
#include "WollerDSP.h"

namespace woller
{
struct AnalysisSnapshot
{
    float pre[kNumBands], post[kNumBands];
    float preSide[kNumBands], preL[kNumBands], preR[kNumBands];
    float step[kZones][kSteps];
    float zoneFast[kZones];
    float lufsPre = -100, lufsPost = -100, rmsDb = -100, peakDb = -100, crestDb = 0;
    float widthSub = 0, widthLow = 0, widthFull = 0, corrSub = 1, corrLow = 1, corrFull = 1;
    AnalysisSnapshot()
    {
        for (int b = 0; b < kNumBands; ++b) pre[b] = post[b] = preSide[b] = preL[b] = preR[b] = -100.0f;
        for (auto& z : step) for (auto& v : z) v = -100.0f;
        for (auto& v : zoneFast) v = -100.0f;
    }
};

// Precomputed FFT-bin -> third-octave-band weights (fractional bin overlap).
class BandMapper
{
public:
    void prepare (double fs, int fftSize)
    {
        const int nBins = fftSize / 2;
        const double df = fs / fftSize;
        for (int b = 0; b < kNumBands; ++b)
        {
            weights[b].clear();
            const double lo = bandCentres()[b] * std::pow (2.0, -1.0 / 6.0);
            const double hi = bandCentres()[b] * std::pow (2.0, 1.0 / 6.0);
            for (int k = 1; k < nBins; ++k)
            {
                const double bl = (k - 0.5) * df, bh = (k + 0.5) * df;
                const double ov = std::min (bh, hi) - std::max (bl, lo);
                if (ov > 0) weights[b].push_back ({ k, (float) (ov / df) });
            }
            if (weights[b].empty())    // band narrower than a bin: take nearest bin, scaled
            {
                const int k = std::clamp ((int) std::round (bandCentres()[b] / df), 1, nBins - 1);
                weights[b].push_back ({ k, (float) ((hi - lo) / df) });
            }
        }
    }

    // power[k] = mean-square power per bin; returns band power (mean square)
    void map (const float* power, float* bandPow) const
    {
        for (int b = 0; b < kNumBands; ++b)
        {
            double s = 0;
            for (auto& w : weights[b]) s += power[w.first] * w.second;
            bandPow[b] = (float) s;
        }
    }

private:
    std::vector<std::pair<int, float>> weights[kNumBands];
};

// Offline third-octave spectrum of a whole buffer region (used for reference tracks).
inline void offlineSpectrum (const juce::AudioBuffer<float>& buf, int start, int length, double fs, float* outDb)
{
    constexpr int order = 13, N = 1 << order;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> win (N, juce::dsp::WindowingFunction<float>::hann, false);
    BandMapper mapper; mapper.prepare (fs, N);
    double winPow = 0; { std::vector<float> w (N, 1.0f); win.multiplyWithWindowingTable (w.data(), N); for (auto v : w) winPow += v * v; }
    std::vector<float> data (2 * N), power (N / 2);
    double acc[kNumBands] {};
    int frames = 0;
    const int chans = buf.getNumChannels();
    for (int pos = start; pos + N <= start + length; pos += N / 2)
    {
        std::fill (data.begin(), data.end(), 0.0f);
        for (int i = 0; i < N; ++i)
        {
            float s = 0;
            for (int c = 0; c < chans; ++c) s += buf.getSample (c, pos + i);
            data[(size_t) i] = s / (float) chans;
        }
        win.multiplyWithWindowingTable (data.data(), N);
        fft.performFrequencyOnlyForwardTransform (data.data(), true);
        for (int k = 0; k < N / 2; ++k) power[(size_t) k] = (float) (2.0 * data[(size_t) k] * data[(size_t) k] / (N * winPow));
        float bp[kNumBands];
        mapper.map (power.data(), bp);
        for (int b = 0; b < kNumBands; ++b) acc[b] += bp[b];
        ++frames;
    }
    for (int b = 0; b < kNumBands; ++b) outDb[b] = frames ? powToDb (acc[b] / frames) : -100.0f;
}

// Ungated K-weighted loudness of a region (good enough to match levels for A/B).
inline float offlineLoudness (const juce::AudioBuffer<float>& buf, int start, int length, double fs)
{
    double sum = 0;
    for (int c = 0; c < std::min (2, buf.getNumChannels()); ++c)
    {
        KWeighting k; k.prepare (fs);
        double ms = 0;
        for (int i = 0; i < length; ++i) { const float y = k.process (buf.getSample (c, start + i)); ms += (double) y * y; }
        sum += ms / std::max (1, length);
    }
    if (buf.getNumChannels() == 1) sum *= 2.0;
    return (float) (-0.691 + 10.0 * std::log10 (std::max (sum, 1e-12)));
}

class BusAnalyzer
{
public:
    static constexpr int fftOrder = 13, fftSize = 1 << fftOrder, hop = 4096;
    static constexpr int fifoSize = 1 << 17;

    explicit BusAnalyzer (bool withPost = true) : hasPost (withPost) {}

    void prepare (double sampleRate)
    {
        const juce::SpinLock::ScopedLockType sl (prepareLock);
        fs = sampleRate > 0 ? sampleRate : 48000.0;
        mapper.prepare (fs, fftSize);
        window = std::make_unique<juce::dsp::WindowingFunction<float>> (fftSize, juce::dsp::WindowingFunction<float>::hann, false);
        std::vector<float> w ((size_t) fftSize, 1.0f);
        window->multiplyWithWindowingTable (w.data(), fftSize);
        winPow = 0; for (auto v : w) winPow += v * v;
        for (auto& c : ring) c.assign ((size_t) fifoSize, 0.0f);
        fifo.setTotalSize (fifoSize);
        fifo.reset();
        for (auto& h : hist) h.assign ((size_t) fftSize, 0.0f);
        histPos = 0; sinceHop = 0;
        for (int i = 0; i < 4; ++i) kw[i].prepare (fs);
        blockLen = (int) (fs * 0.1);
        blockCount = 0;
        std::fill (std::begin (msPre), std::end (msPre), 0.0);
        std::fill (std::begin (msPost), std::end (msPost), 0.0);
        std::fill (std::begin (msRaw), std::end (msRaw), 0.0);
        std::fill (std::begin (pkBlock), std::end (pkBlock), 0.0f);
        for (auto& r : stereoRing) for (auto& v : r) v = 0;
        for (int i = 0; i < 2; ++i)
        {
            subLp[i][0].set (EqHighCut, fs, 60, 0, kBW4q1); subLp[i][1].set (EqHighCut, fs, 60, 0, kBW4q2);
            lowHp[i].set (EqLowCut, fs, 60, 0, 0.707); lowLp[i].set (EqHighCut, fs, 250, 0, 0.707);
        }
        for (int b = 0; b < kNumBands; ++b) smPre[b] = smPost[b] = smSide[b] = smL[b] = smR[b] = 1e-12;
        zf[0].set (EqHighCut, fs, 60, 0, 0.707);
        zf[1].set (EqLowCut, fs, 60, 0, 0.707);    zf[2].set (EqHighCut, fs, 250, 0, 0.707);
        zf[3].set (EqLowCut, fs, 250, 0, 0.707);   zf[4].set (EqHighCut, fs, 800, 0, 0.707);
        zf[5].set (EqLowCut, fs, 800, 0, 0.707);   zf[6].set (EqHighCut, fs, 2500, 0, 0.707);
        zf[7].set (EqLowCut, fs, 2500, 0, 0.707);  zf[8].set (EqHighCut, fs, 6000, 0, 0.707);
        zf[9].set (EqLowCut, fs, 6000, 0, 0.707);  zf[10].setIdentity();
        for (auto& z : stepAcc) z = 0;
        for (auto& r : stepE) for (auto& v : r) v = 1e-12;
        stepN = 0; curStep = -1;
        for (auto& v : zfast) v = 1e-12;
        fastAlpha = 1.0 - std::exp (-1.0 / (0.04 * fs));
        hopAlpha = 1.0 - std::exp (-(hop / fs) / 0.45);
        resetAccumulators();
        prepared = true;
    }

    // Audio thread. post may be null (Command: analyses the master only).
    void push (const float* preL, const float* preR, const float* postL, const float* postR, int n,
               const float* barPhase = nullptr) noexcept
    {
        if (! prepared) return;
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        auto put = [&] (int dst, int src, int cnt)
        {
            for (int i = 0; i < cnt; ++i)
            {
                ring[0][(size_t) (dst + i)] = preL[src + i];
                ring[1][(size_t) (dst + i)] = preR[src + i];
                ring[2][(size_t) (dst + i)] = postL ? postL[src + i] : preL[src + i];
                ring[3][(size_t) (dst + i)] = postR ? postR[src + i] : preR[src + i];
                ring[4][(size_t) (dst + i)] = barPhase ? barPhase[src + i] : -1.0f;
            }
        };
        if (n1 > 0) put (s1, 0, n1);
        if (n2 > 0) put (s2, n1, n2);
        fifo.finishedWrite (n1 + n2);
    }

    // Background thread: consumes the FIFO. Returns true if a new snapshot was made.
    bool process (AnalysisSnapshot& out)
    {
        const juce::SpinLock::ScopedTryLockType sl (prepareLock);
        if (! sl.isLocked() || ! prepared) return false;
        bool updated = false;
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        auto run = [&] (int start, int cnt)
        {
            for (int i = 0; i < cnt; ++i)
                updated |= consume (ring[0][(size_t) (start + i)], ring[1][(size_t) (start + i)],
                                    ring[2][(size_t) (start + i)], ring[3][(size_t) (start + i)],
                                    ring[4][(size_t) (start + i)]);
        };
        if (n1 > 0) run (s1, n1);
        if (n2 > 0) run (s2, n2);
        fifo.finishedRead (n1 + n2);
        if (updated) out = snap;
        return updated;
    }

private:
    bool hasPost;
    bool prepared = false;
    juce::SpinLock prepareLock;
    double fs = 48000.0, winPow = 1.0, hopAlpha = 0.1;
    juce::AbstractFifo fifo { fifoSize };
    std::vector<float> ring[5];
    std::vector<float> hist[3];      // pre mid / pre side / post mono history for FFT
    int histPos = 0, sinceHop = 0;
    juce::dsp::FFT fft { fftOrder };
    std::unique_ptr<juce::dsp::WindowingFunction<float>> window;
    BandMapper mapper;
    double smPre[kNumBands] {}, smPost[kNumBands] {}, smSide[kNumBands] {}, smL[kNumBands] {}, smR[kNumBands] {};
    std::vector<float> work2 = std::vector<float> ((size_t) fftSize * 2), pS = std::vector<float> ((size_t) fftSize / 2),
                       pL = std::vector<float> ((size_t) fftSize / 2), pR = std::vector<float> ((size_t) fftSize / 2);
    // rhythm fingerprint
    Biquad zf[11];
    double stepAcc[kZones] {}; int stepN = 0, curStep = -1;
    double stepE[kZones][kSteps] {};
    double zfast[kZones] {}; double fastAlpha = 0.0005; int fastCount = 0;
    std::vector<float> work = std::vector<float> ((size_t) fftSize * 2), power = std::vector<float> ((size_t) fftSize / 2);

    // Loudness: 100 ms blocks, 30-block (3 s) rings
    static constexpr int nBlocks = 30;
    KWeighting kw[4];
    int blockLen = 4800, blockPos = 0, blockCount = 0, blockIdx = 0;
    double accPre = 0, accPost = 0, accRaw = 0; float accPk = 0;
    double msPre[nBlocks] {}, msPost[nBlocks] {}, msRaw[nBlocks] {}; float pkBlock[nBlocks] {};

    // Stereo: sums of LL, RR, LR per range in 100 ms blocks, 10-block (1 s) ring
    Biquad subLp[2][2], lowHp[2], lowLp[2];
    double st[3][3] {};              // [range][LL,RR,LR] accumulating
    double stereoRing[10][9] {};
    int stereoIdx = 0;

    AnalysisSnapshot snap;

    void resetAccumulators()
    {
        blockPos = 0; blockIdx = 0; accPre = accPost = accRaw = 0; accPk = 0;
        for (auto& r : st) for (auto& v : r) v = 0;
        stereoIdx = 0;
    }

    bool consume (float pl, float pr, float ql, float qr, float phase)
    {
        // Spectrum history
        const float mid = 0.5f * (pl + pr);
        hist[0][(size_t) histPos] = mid;
        hist[1][(size_t) histPos] = 0.5f * (pl - pr);
        hist[2][(size_t) histPos] = 0.5f * (ql + qr);
        histPos = (histPos + 1) & (fftSize - 1);

        // Zone levels: fast (40 ms) and per 1/16 step of the bar (rhythm fingerprint), pre signal
        float z[kZones];
        z[0] = zf[0].process (mid);
        z[1] = zf[2].process (zf[1].process (mid));
        z[2] = zf[4].process (zf[3].process (mid));
        z[3] = zf[6].process (zf[5].process (mid));
        z[4] = zf[8].process (zf[7].process (mid));
        z[5] = zf[9].process (mid);
        for (int k = 0; k < kZones; ++k) zfast[k] += fastAlpha * ((double) z[k] * z[k] - zfast[k]);
        if (++fastCount >= 256)
        {
            fastCount = 0;
            for (int k = 0; k < kZones; ++k) snap.zoneFast[k] = powToDb (zfast[k]);
        }
        if (phase >= 0.0f)
        {
            const int stepNow = std::clamp ((int) (phase * kSteps), 0, kSteps - 1);
            if (stepNow != curStep) finishStep (stepNow);
            for (int k = 0; k < kZones; ++k) stepAcc[k] += (double) z[k] * z[k];
            ++stepN;
        }
        else if (curStep >= 0) finishStep (-1);

        // Loudness
        const float kpl = kw[0].process (pl), kpr = kw[1].process (pr);
        const float kql = kw[2].process (ql), kqr = kw[3].process (qr);
        accPre  += (double) kpl * kpl + (double) kpr * kpr;
        accPost += (double) kql * kql + (double) kqr * kqr;
        accRaw  += 0.5 * ((double) ql * ql + (double) qr * qr);
        accPk = std::max (accPk, std::max (std::abs (ql), std::abs (qr)));

        // Stereo ranges (post signal)
        const float sl = subLp[0][1].process (subLp[0][0].process (ql)), sr = subLp[1][1].process (subLp[1][0].process (qr));
        const float ll = lowLp[0].process (lowHp[0].process (ql)),     lr = lowLp[1].process (lowHp[1].process (qr));
        st[0][0] += sl * sl; st[0][1] += sr * sr; st[0][2] += sl * sr;
        st[1][0] += ll * ll; st[1][1] += lr * lr; st[1][2] += ll * lr;
        st[2][0] += ql * ql; st[2][1] += qr * qr; st[2][2] += ql * qr;

        bool updated = fastCount == 0;
        if (++blockPos >= blockLen) { finishBlock(); updated = true; }
        if (++sinceHop >= hop) { sinceHop = 0; doFFT(); updated = true; }
        return updated;
    }

    void finishBlock()
    {
        msPre[blockIdx] = accPre / blockLen; msPost[blockIdx] = accPost / blockLen;
        msRaw[blockIdx] = accRaw / blockLen; pkBlock[blockIdx] = accPk;
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) stereoRing[stereoIdx][r * 3 + k] = st[r][k];
        for (auto& r : st) for (auto& v : r) v = 0;
        stereoIdx = (stereoIdx + 1) % 10;
        blockIdx = (blockIdx + 1) % nBlocks;
        blockCount = std::min (blockCount + 1, nBlocks);
        accPre = accPost = accRaw = 0; accPk = 0; blockPos = 0;

        double a = 0, b = 0, c = 0; float pk = 0;
        for (int i = 0; i < nBlocks; ++i) { a += msPre[i]; b += msPost[i]; c += msRaw[i]; pk = std::max (pk, pkBlock[i]); }
        const int n = std::max (1, blockCount);
        snap.lufsPre  = (float) (-0.691 + 10.0 * std::log10 (std::max (a / n, 1e-12)));
        snap.lufsPost = (float) (-0.691 + 10.0 * std::log10 (std::max (b / n, 1e-12)));
        snap.rmsDb    = powToDb (c / n);
        snap.peakDb   = 20.0f * std::log10 (std::max (pk, 1e-6f));
        snap.crestDb  = snap.peakDb - snap.rmsDb;

        double sums[9] {};
        for (auto& row : stereoRing) for (int k = 0; k < 9; ++k) sums[k] += row[k];
        auto stereo = [] (double LL, double RR, double LR, float& width, float& corr)
        {
            const double e = LL + RR;
            if (e < 1e-9) { width = 0; corr = 1; return; }
            width = (float) std::clamp ((e - 2.0 * LR) / (2.0 * e), 0.0, 1.0);
            corr  = (float) std::clamp (LR / std::sqrt (std::max (LL * RR, 1e-18)), -1.0, 1.0);
        };
        stereo (sums[0], sums[1], sums[2], snap.widthSub,  snap.corrSub);
        stereo (sums[3], sums[4], sums[5], snap.widthLow,  snap.corrLow);
        stereo (sums[6], sums[7], sums[8], snap.widthFull, snap.corrFull);
    }

    void finishStep (int next)
    {
        if (curStep >= 0 && stepN > 32)
            for (int k = 0; k < kZones; ++k)
            {
                stepE[k][curStep] += 0.35 * (stepAcc[k] / stepN - stepE[k][curStep]);
                snap.step[k][curStep] = powToDb (stepE[k][curStep]);
            }
        for (auto& v : stepAcc) v = 0;
        stepN = 0;
        curStep = next;
    }

    void bandsFromPower (const std::vector<float>& pw, double* sm, float* dst)
    {
        float bp[kNumBands];
        mapper.map (pw.data(), bp);
        for (int b = 0; b < kNumBands; ++b)
        {
            sm[b] += hopAlpha * ((double) bp[b] - sm[b]);
            dst[b] = powToDb (sm[b]);
        }
    }

    void doFFT()
    {
        const double norm = 2.0 / (fftSize * winPow);
        // pre: complex mid + side -> mono, side, left, right
        for (int i = 0; i < fftSize; ++i)
        {
            work[(size_t) i]  = hist[0][(size_t) ((histPos + i) & (fftSize - 1))];
            work2[(size_t) i] = hist[1][(size_t) ((histPos + i) & (fftSize - 1))];
        }
        std::fill (work.begin() + fftSize, work.end(), 0.0f);
        std::fill (work2.begin() + fftSize, work2.end(), 0.0f);
        window->multiplyWithWindowingTable (work.data(), fftSize);
        window->multiplyWithWindowingTable (work2.data(), fftSize);
        fft.performRealOnlyForwardTransform (work.data(), true);
        fft.performRealOnlyForwardTransform (work2.data(), true);
        for (int k = 0; k < fftSize / 2; ++k)
        {
            const float mr = work[(size_t) (2 * k)], mi = work[(size_t) (2 * k + 1)];
            const float sr = work2[(size_t) (2 * k)], si = work2[(size_t) (2 * k + 1)];
            power[(size_t) k] = (float) (norm * (mr * mr + mi * mi));
            pS[(size_t) k]    = (float) (norm * (sr * sr + si * si));
            pL[(size_t) k]    = (float) (norm * ((mr + sr) * (mr + sr) + (mi + si) * (mi + si)));
            pR[(size_t) k]    = (float) (norm * ((mr - sr) * (mr - sr) + (mi - si) * (mi - si)));
        }
        bandsFromPower (power, smPre, snap.pre);
        bandsFromPower (pS, smSide, snap.preSide);
        bandsFromPower (pL, smL, snap.preL);
        bandsFromPower (pR, smR, snap.preR);

        if (! hasPost) { std::copy (std::begin (snap.pre), std::end (snap.pre), snap.post); return; }
        std::fill (work.begin(), work.end(), 0.0f);
        for (int i = 0; i < fftSize; ++i) work[(size_t) i] = hist[2][(size_t) ((histPos + i) & (fftSize - 1))];
        window->multiplyWithWindowingTable (work.data(), fftSize);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
        for (int k = 0; k < fftSize / 2; ++k) power[(size_t) k] = (float) (norm * work[(size_t) k] * work[(size_t) k]);
        bandsFromPower (power, smPost, snap.post);
    }
};
} // namespace woller
