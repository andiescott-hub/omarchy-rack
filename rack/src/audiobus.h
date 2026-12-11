#pragma once

#include <atomic>
#include <cstdint>

// Lock-free POSIX shared-memory stereo audio bus connecting modular instruments
// (`808`, `303`, ...) to `rack`'s real-time Tape Delay & Chorus FX busses.
//
// Each connected instrument gets its own dedicated SPSC (single-producer,
// single-consumer) slot so multiple native `libpulse` audio threads can feed
// both FX busses concurrently with zero mutex locking on the audio path.
namespace RackAudioBus {

inline constexpr const char *kShmName = "/omarchy_rack_audio_v1";
const char *defaultShmName();
inline constexpr uint32_t kMagic = 0x5241434Bu; // "RACK"
inline constexpr uint32_t kVersion = 1u;
inline constexpr int kMaxSlots = 16;
inline constexpr int kRingFrames = 8192; // power of two (~185 ms @ 44.1 kHz)
inline constexpr uint32_t kRingMask = kRingFrames - 1;

enum RouteMode : int {
    RouteMain = 0,   // Dry to Main Out + parallel Aux Sends to Tape & Chorus
    RouteTape = 1,   // 100% routed to Tape Delay bus (dry bypassed) + Chorus send
    RouteChorus = 2, // 100% routed to Chorus bus (dry bypassed) + Tape send
    RouteBoth = 3    // 100% routed to both Tape & Chorus busses (dry bypassed)
};

struct alignas(64) BusSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint32_t> writePos{0};
    std::atomic<uint32_t> readPos{0};
    float tapeStereo[kRingFrames * 2];
    float chorusStereo[kRingFrames * 2];
};

struct SharedBusRegion {
    uint32_t magic;
    uint32_t version;
    std::atomic<uint32_t> hubAlive;
    BusSlot channels[kMaxSlots];
};

// Owned by `rack` (consumer): creates/maps the shared memory segment, allocates
// slot indices to registering instruments, and sums all active slots into the
// Tape Delay and Chorus FX input buffers on the native audio thread.
class Host {
public:
    Host() = default;
    ~Host();

    Host(const Host &) = delete;
    Host &operator=(const Host &) = delete;

    bool open(const char *shmName = nullptr);
    void close();
    bool isOpen() const { return m_region != nullptr; }

    int allocateSlot();
    void releaseSlot(int slotIndex);

    // Sums `frames` stereo floats from all active instrument slots into
    // `outTapeStereo` and `outChorusStereo` (caller must zero-initialize or we zero them).
    void consumeAndSum(float *outTapeStereo, float *outChorusStereo, int frames);

private:
    int m_fd = -1;
    SharedBusRegion *m_region = nullptr;
    char m_name[128] = {};
    bool m_slotUsed[kMaxSlots] = {};
};

// Owned by each instrument (`808`, `303`, ...): attaches read/write to `rack`'s
// shared memory segment and pushes stereo frames into its assigned slot.
class Producer {
public:
    Producer() = default;
    ~Producer();

    Producer(const Producer &) = delete;
    Producer &operator=(const Producer &) = delete;

    bool attach(const char *shmName = nullptr);
    void detach();
    bool isAttached() const { return m_region != nullptr; }
    bool isHubAlive() const;

    void pushFrames(int slotIndex, const float *tapeStereo, const float *chorusStereo, int frames);

private:
    int m_fd = -1;
    SharedBusRegion *m_region = nullptr;
};

} // namespace RackAudioBus
