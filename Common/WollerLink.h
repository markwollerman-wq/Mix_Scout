// WollerLink - the shared-memory "language" between MIX Scout and MIX Command.
//
// FROZEN v1 RULES (never break these, so either plugin can be upgraded alone):
//   1. Fields are only ever ADDED AT THE END of Report / FixMsg.
//   2. Existing fields never move or change meaning.
//   3. Every message carries its version and size; readers take the fields they
//      know (min(size, sizeof(known struct))) and ignore the rest.
//   4. The region layout (Region / Slot) never changes. A future layout would use
//      a new shared-memory name, so old and new plugins never corrupt each other.
//
// The memory belongs to the operating system, not to Ableton, so it works whether
// the host runs plugins in one process or several.

#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <set>
#include <thread>

#if defined(_WIN32)
  #ifndef NOMINMAX
   #define NOMINMAX
  #endif
  #include <windows.h>
#else
  #include <fcntl.h>
  #include <sys/mman.h>
  #include <sys/stat.h>
  #include <unistd.h>
#endif

namespace woller
{
constexpr uint32_t kMagic           = 0x524C4F57u;   // "WOLR"
constexpr uint32_t kProtocolVersion = 2;
constexpr uint32_t kLayoutVersion   = 1;
constexpr int      kMaxSlots        = 64;
constexpr int      kNumBands        = 31;
constexpr int      kMaxEqBands      = 6;
constexpr int      kReportBytes     = 2048;   // reserved per report: room for future fields
constexpr int      kFixBytes        = 512;    // reserved per fix mailbox
constexpr uint64_t kStaleMs         = 2000;   // a Scout silent this long is gone

#if defined(_WIN32)
constexpr const char* kShmName = "Local\\WollerLink1";
#else
constexpr const char* kShmName = "/WollerLink1";   // <= 31 chars for macOS
#endif

// ---------------------------------------------------------------------------
// Message structs (plain data, fixed layout). v2 fields are appended after the v1 ones.
// ---------------------------------------------------------------------------
constexpr int kZones = 6;      // Sub, Low, Low-mid, Mid, Presence, Air
constexpr int kSteps = 16;     // 1/16 steps of one bar
constexpr int kMaxLocks = 8;

enum EqType : uint8_t { EqOff = 0, EqBell = 1, EqLowShelf = 2, EqHighShelf = 3, EqLowCut = 4, EqHighCut = 5 };

struct EqBand
{
    uint8_t type = EqOff;
    uint8_t on   = 0;
    uint8_t pad[2] {};
    float   freqHz = 1000.0f;
    float   gainDb = 0.0f;
    float   q      = 0.707f;
};

struct FixData
{
    float  trimDb      = 0.0f;
    float  monoBelowHz = 0.0f;          // 0 = off
    EqBand bands[kMaxEqBands];
};

struct Report
{
    // ===== v1 =====
    // Header
    uint32_t magic = kMagic, version = kProtocolVersion, size = sizeof (Report), scoutBuild = 0;
    // Identity
    uint64_t scoutId = 0;
    uint16_t roleId = 0;
    uint8_t  familyId = 0, nameFromTrack = 0;
    uint32_t colourARGB = 0;
    char     name[32] {};
    // Spectrum: 31 third-octave bands, dB (full-scale sine = -3 dB). pre = mono sum before the fix
    float preBands[kNumBands] {};
    float postBands[kNumBands] {};
    // Loudness (short-term, 3 s)
    float lufsPre = -100.0f, lufsPost = -100.0f, rmsDb = -100.0f, peakDb = -100.0f, crestDb = 0.0f;
    // Stereo: width = side share 0..1, correlation -1..1
    float widthSub = 0, widthLow = 0, widthFull = 0, corrSub = 1, corrLow = 1, corrFull = 1;
    // State
    uint8_t  fixActive = 0, allowCommand = 1, bypassed = 0, pad1 = 0;
    float    amount = 1.0f;
    uint32_t fixNumberApplied = 0, fixNumberRejected = 0;
    FixData  currentFix;
    // Heartbeat
    uint64_t audioCounter = 0;      // advances while Ableton feeds audio
    double   samplePos = 0, sampleRate = 0;
    float    bpm = 0;
    uint32_t flags = 0;

    // ===== v2 =====
    float  preSide[kNumBands] {}, preL[kNumBands] {}, preR[kNumBands] {};   // before the fix, dB
    float  zoneStep[kZones][kSteps] {};      // rhythm fingerprint (before the fix), dB per 1/16 step
    float  zoneFast[kZones] {};              // zone levels over the last ~40 ms (before the fix), dB
    double ppq = 0;                          // Ableton song position, beats
    float  beatsPerBar = 4;
    uint8_t playing = 0, duckOn = 0, pad2[2] {};
    float  adaptScale[kMaxEqBands] {};       // live amount of each adaptive band, 0..1
    float  duckGainDb = 0;                   // live duck reduction (for display)
    float  widthNow = 1.0f;
    uint8_t lockedNow = 0, flipNow = 0, pad3[2] {};
};

struct FixMsg
{
    // ===== v1 =====
    uint32_t version = kProtocolVersion, size = sizeof (FixMsg), fixNumber = 0, pad = 0;   // pad bit 0 = must understand
    FixData  fix;
    char     origin[32] {};

    // ===== v2 =====
    struct Adaptive { uint64_t partnerId = 0; float refDb = 0; uint8_t loBand = 0, hiBand = 0, mode = 0, pad = 0; };
    Adaptive adaptive[kMaxEqBands];          // mode 1 = band follows the partner Scout
    struct Duck
    {
        uint8_t on = 0, pad[3] {};
        float depthDb = 0, freqHz = 0, releaseMs = 100, curve = 1.6f;   // freqHz 0 = whole bus
        uint8_t steps[kSteps] {};            // 0..255 duck amount on each 1/16 step
        uint64_t triggerId = 0;
    } duck;
    float width = 1.0f;                      // side level, 1 = unchanged
    float makeupDb = 0;                      // already included in fix.trimDb (shown for info)
    struct Lock { float startBeat = 0, endBeat = 0; } locks[kMaxLocks];
    uint32_t numLocks = 0;
    uint8_t flipRight = 0, pad5[3] {};       // invert the right channel's polarity (fixes out-of-phase stereo)
};

constexpr uint32_t kReportSizeV1 = (uint32_t) offsetof (Report, preSide);
constexpr uint32_t kFixSizeV1    = (uint32_t) offsetof (FixMsg, adaptive);

static_assert (sizeof (Report) <= kReportBytes, "report too big");
static_assert (sizeof (FixMsg) <= kFixBytes, "fix too big");
static_assert (std::atomic<uint64_t>::is_always_lock_free, "need lock-free 64-bit atomics");

// ---------------------------------------------------------------------------
// Shared region layout (never changes for this name)
// ---------------------------------------------------------------------------
struct Slot
{
    std::atomic<uint64_t> owner;          // Scout ID, 0 = free
    std::atomic<uint64_t> heartbeatMs;
    std::atomic<uint32_t> reportSeq;      // seqlock: odd while writing
    std::atomic<uint32_t> fixSeq;
    alignas (8) unsigned char report[kReportBytes];
    alignas (8) unsigned char fix[kFixBytes];
};

struct Region
{
    uint32_t magic;
    uint32_t layoutVersion;
    uint32_t slotCount;
    uint32_t slotBytes;
    std::atomic<uint32_t> initState;      // 0 = fresh, 1 = initialising, 2 = ready
    std::atomic<uint32_t> commandVersion; // protocol version of the running MIX Command
    std::atomic<uint64_t> commandHeartbeatMs;
    std::atomic<uint64_t> commandOwner;
    uint64_t reserved[8];
    Slot slots[kMaxSlots];
};

inline uint64_t nowMs()
{
    using namespace std::chrono;
    return (uint64_t) duration_cast<milliseconds> (steady_clock::now().time_since_epoch()).count();
}

// ---------------------------------------------------------------------------
// Seqlock helpers
// ---------------------------------------------------------------------------
inline void seqWrite (std::atomic<uint32_t>& seq, void* dst, const void* src, size_t n)
{
    const uint32_t s = seq.load (std::memory_order_relaxed);
    seq.store (s + 1, std::memory_order_relaxed);
    std::atomic_thread_fence (std::memory_order_release);
    std::memcpy (dst, src, n);
    std::atomic_thread_fence (std::memory_order_release);
    seq.store (s + 2, std::memory_order_release);
}

inline bool seqRead (const std::atomic<uint32_t>& seq, void* dst, const void* src, size_t n)
{
    for (int attempt = 0; attempt < 64; ++attempt)
    {
        const uint32_t s1 = seq.load (std::memory_order_acquire);
        if (s1 & 1u) continue;
        std::memcpy (dst, src, n);
        std::atomic_thread_fence (std::memory_order_acquire);
        if (seq.load (std::memory_order_relaxed) == s1) return true;
    }
    return false;
}

// Reads a report of any version: copies the fields this build knows about.
inline bool readReport (const Slot& slot, Report& out)
{
    unsigned char raw[kReportBytes];
    if (! seqRead (slot.reportSeq, raw, slot.report, sizeof (raw))) return false;
    Report tmp;
    uint32_t magic = 0, size = 0;
    std::memcpy (&magic, raw, 4);
    std::memcpy (&size, raw + 8, 4);
    if (magic != kMagic || size < 64) return false;
    std::memcpy (&tmp, raw, std::min<size_t> (size, sizeof (Report)));   // newer = extra fields ignored
    tmp.size = size;   // keep the sender's size so callers can see "newer"/"older"
    out = tmp;
    return true;
}

inline bool readFix (const Slot& slot, FixMsg& out)
{
    unsigned char raw[kFixBytes];
    if (! seqRead (slot.fixSeq, raw, slot.fix, sizeof (raw))) return false;
    FixMsg tmp;
    uint32_t size = 0;
    std::memcpy (&size, raw + 4, 4);
    if (size < 16) { out = FixMsg(); out.fixNumber = 0; return true; }
    std::memcpy (&tmp, raw, std::min<size_t> (size, sizeof (FixMsg)));
    out = tmp;
    return true;
}

// ---------------------------------------------------------------------------
// Connection to the shared region
// ---------------------------------------------------------------------------
class Link
{
public:
    Link()  { open(); }
    ~Link() { close(); }

    bool isOpen() const noexcept { return region != nullptr; }
    Region* get() const noexcept { return region; }

    // Scout side -------------------------------------------------------------
    int claimSlot (uint64_t& scoutId)
    {
        if (! region || scoutId == 0) return -1;
        const uint64_t now = nowMs();
        for (int pass = 0; pass < 3; ++pass)
        {
            for (int i = 0; i < kMaxSlots; ++i)
            {
                auto& s = region->slots[i];
                uint64_t cur = s.owner.load();
                const bool stale = now - s.heartbeatMs.load() > kStaleMs;
                const bool want = (pass == 0 && cur == scoutId && stale)   // our own old slot
                               || (pass == 1 && cur == 0)
                               || (pass == 2 && cur != 0 && stale);
                if (want && s.owner.compare_exchange_strong (cur, scoutId))
                {
                    s.heartbeatMs.store (nowMs());
                    if (pass != 0)
                    {
                        FixMsg blank;   // a new owner never inherits someone else's fix
                        blank.fixNumber = 0;
                        seqWrite (s.fixSeq, s.fix, &blank, sizeof (blank));
                    }
                    return i;
                }
            }
        }
        return -1;
    }

    // A duplicated Ableton track copies the Scout's saved ID: registering gives the
    // copy a fresh one. Each Scout registers its ID once and unregisters it once.
    static void registerId (uint64_t& id)
    {
        std::lock_guard<std::mutex> lk (idMutex());
        while (id == 0 || idsInProcess().count (id) > 0) id = randomId();
        idsInProcess().insert (id);
    }
    static void unregisterId (uint64_t id)
    {
        std::lock_guard<std::mutex> lk (idMutex());
        idsInProcess().erase (id);
    }

    void releaseSlot (int index, uint64_t scoutId)
    {
        if (! region || index < 0) return;
        auto& s = region->slots[index];
        uint64_t cur = scoutId;
        s.owner.compare_exchange_strong (cur, 0);
    }

    // Returns false if this slot was taken over (we went stale).
    bool publishReport (int index, uint64_t scoutId, const Report& r)
    {
        if (! region || index < 0) return false;
        auto& s = region->slots[index];
        if (s.owner.load() != scoutId) return false;
        s.heartbeatMs.store (nowMs());
        seqWrite (s.reportSeq, s.report, &r, sizeof (r));
        return true;
    }

    bool commandPresent() const
    {
        return region && region->commandHeartbeatMs.load() != 0
                      && nowMs() - region->commandHeartbeatMs.load() < kStaleMs;
    }

    // Command side -----------------------------------------------------------
    void commandHeartbeat (uint64_t commandId)
    {
        if (! region) return;
        region->commandOwner.store (commandId);
        region->commandVersion.store (kProtocolVersion);
        region->commandHeartbeatMs.store (nowMs());
    }

    bool slotAlive (int i, uint64_t& ownerOut) const
    {
        if (! region) return false;
        auto& s = region->slots[i];
        ownerOut = s.owner.load();
        return ownerOut != 0 && nowMs() - s.heartbeatMs.load() <= kStaleMs;
    }

    uint32_t currentFixNumber (int i) const
    {
        FixMsg f;
        if (! region || ! readFix (region->slots[i], f)) return 0;
        return f.fixNumber;
    }

    uint32_t sendFix (int i, const FixData& fix, const char* origin)
    {
        FixMsg m;
        m.fix = fix;
        std::strncpy (m.origin, origin, sizeof (m.origin) - 1);
        return sendFixMsg (i, m);
    }

    uint32_t sendFixMsg (int i, FixMsg m)
    {
        if (! region || i < 0 || i >= kMaxSlots) return 0;
        auto& s = region->slots[i];
        m.version = kProtocolVersion;
        m.size = sizeof (FixMsg);
        m.fixNumber = currentFixNumber (i) + 1;
        seqWrite (s.fixSeq, s.fix, &m, sizeof (m));
        return m.fixNumber;
    }

    // Find a live Scout's slot by its ID (used by Scouts to follow a partner).
    int findSlot (uint64_t id) const
    {
        if (! region || id == 0) return -1;
        for (int i = 0; i < kMaxSlots; ++i)
        {
            uint64_t o = 0;
            if (slotAlive (i, o) && o == id) return i;
        }
        return -1;
    }

    static uint64_t randomId()
    {
        static std::atomic<uint64_t> counter { 0 };
        uint64_t x = (uint64_t) std::chrono::high_resolution_clock::now().time_since_epoch().count();
        x ^= (uint64_t) (uintptr_t) &counter + 0x9E3779B97F4A7C15ull * (++counter);
        x ^= x >> 33; x *= 0xff51afd7ed558ccdull; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ull; x ^= x >> 33;
        return x == 0 ? 1 : x;
    }

private:
    Region* region = nullptr;
   #if defined(_WIN32)
    HANDLE mapping = nullptr;
   #endif

    static std::mutex& idMutex() { static std::mutex m; return m; }
    static std::set<uint64_t>& idsInProcess() { static std::set<uint64_t> s; return s; }

    void open()
    {
        const size_t bytes = sizeof (Region);
        void* mem = nullptr;
       #if defined(_WIN32)
        mapping = CreateFileMappingA (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD) bytes, kShmName);
        if (! mapping) return;
        mem = MapViewOfFile (mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes);
        if (! mem) return;
       #else
        const int fd = shm_open (kShmName, O_CREAT | O_RDWR, 0666);
        if (fd < 0) return;
        struct stat st {};
        if (fstat (fd, &st) == 0 && (size_t) st.st_size < bytes)
        {
            if (st.st_size != 0 || ftruncate (fd, (off_t) bytes) != 0)
            {
                // Size can't be set (exists with a different size): unusable.
                if (st.st_size == 0 || (size_t) st.st_size < bytes) { ::close (fd); return; }
            }
        }
        mem = mmap (nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        ::close (fd);
        if (mem == MAP_FAILED) return;
       #endif
        auto* r = static_cast<Region*> (mem);

        uint32_t expected = 0;
        if (r->initState.compare_exchange_strong (expected, 1))
        {
            r->magic = kMagic;
            r->layoutVersion = kLayoutVersion;
            r->slotCount = kMaxSlots;
            r->slotBytes = sizeof (Slot);
            r->initState.store (2);
        }
        else
        {
            for (int i = 0; i < 1000 && r->initState.load() != 2; ++i)
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }

        if (r->magic != kMagic || r->layoutVersion != kLayoutVersion || r->slotBytes != sizeof (Slot))
        {
            unmap (r);
            return;
        }
        region = r;
    }

    void unmap (Region* r)
    {
       #if defined(_WIN32)
        UnmapViewOfFile (r);
        if (mapping) CloseHandle (mapping);
        mapping = nullptr;
       #else
        munmap (r, sizeof (Region));
       #endif
    }

    void close()
    {
        if (region) unmap (region);
        region = nullptr;
    }
};

} // namespace woller
