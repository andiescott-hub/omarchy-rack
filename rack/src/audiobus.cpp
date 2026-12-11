#include "audiobus.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace RackAudioBus {

const char *defaultShmName() {
    const char *env = std::getenv("OMARCHY_RACK_AUDIO_BUS");
    if (env && env[0] == '/' && env[1] != '\0')
        return env;
    return kShmName;
}

Host::~Host() {
    close();
}

bool Host::open(const char *shmName) {
    close();
    const char *target = (shmName && shmName[0]) ? shmName : defaultShmName();
    if (!target || !target[0])
        return false;

    std::strncpy(m_name, target, sizeof(m_name) - 1);
    m_name[sizeof(m_name) - 1] = '\0';

    m_fd = shm_open(m_name, O_CREAT | O_RDWR, 0600);
    if (m_fd < 0)
        return false;

    const size_t sz = sizeof(SharedBusRegion);
    if (ftruncate(m_fd, static_cast<off_t>(sz)) != 0) {
        ::close(m_fd);
        m_fd = -1;
        return false;
    }

    void *ptr = mmap(nullptr, sz, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
    if (ptr == MAP_FAILED) {
        ::close(m_fd);
        m_fd = -1;
        return false;
    }

    m_region = static_cast<SharedBusRegion *>(ptr);
    std::memset(ptr, 0, sz);
    m_region->magic = kMagic;
    m_region->version = kVersion;
    m_region->hubAlive.store(1u, std::memory_order_release);
    std::memset(m_slotUsed, 0, sizeof(m_slotUsed));
    return true;
}

void Host::close() {
    if (m_region) {
        m_region->hubAlive.store(0u, std::memory_order_release);
        for (int i = 0; i < kMaxSlots; ++i)
            m_region->channels[i].active.store(0u, std::memory_order_release);
        munmap(m_region, sizeof(SharedBusRegion));
        m_region = nullptr;
    }
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
    if (m_name[0] != '\0') {
        shm_unlink(m_name);
        m_name[0] = '\0';
    }
    std::memset(m_slotUsed, 0, sizeof(m_slotUsed));
}

int Host::allocateSlot() {
    if (!m_region)
        return -1;
    for (int i = 0; i < kMaxSlots; ++i) {
        if (!m_slotUsed[i]) {
            m_slotUsed[i] = true;
            auto &slot = m_region->channels[i];
            slot.active.store(0u, std::memory_order_release);
            slot.writePos.store(0u, std::memory_order_release);
            slot.readPos.store(0u, std::memory_order_release);
            std::memset(slot.tapeStereo, 0, sizeof(slot.tapeStereo));
            std::memset(slot.chorusStereo, 0, sizeof(slot.chorusStereo));
            slot.active.store(1u, std::memory_order_release);
            return i;
        }
    }
    return -1;
}

void Host::releaseSlot(int slotIndex) {
    if (slotIndex < 0 || slotIndex >= kMaxSlots)
        return;
    m_slotUsed[slotIndex] = false;
    if (m_region)
        m_region->channels[slotIndex].active.store(0u, std::memory_order_release);
}

void Host::consumeAndSum(float *outTapeStereo, float *outChorusStereo, int frames) {
    if (frames <= 0)
        return;
    std::memset(outTapeStereo, 0, static_cast<size_t>(frames) * 2 * sizeof(float));
    std::memset(outChorusStereo, 0, static_cast<size_t>(frames) * 2 * sizeof(float));

    if (!m_region)
        return;

    for (int s = 0; s < kMaxSlots; ++s) {
        auto &slot = m_region->channels[s];
        if (slot.active.load(std::memory_order_acquire) == 0u)
            continue;

        const uint32_t w = slot.writePos.load(std::memory_order_acquire);
        uint32_t r = slot.readPos.load(std::memory_order_relaxed);
        uint32_t avail = w - r;

        if (avail == 0u)
            continue;

        // Keep FX bus latency tight: if producer got far ahead (e.g. startup or wake),
        // advance read pointer smoothly to maintain a small ~512-frame cushion.
        const uint32_t maxLag = static_cast<uint32_t>(std::max(frames * 3, 1536));
        if (avail > maxLag) {
            r = w - static_cast<uint32_t>(std::max(frames, 512));
            avail = w - r;
        }

        const int toRead = std::min<int>(frames, static_cast<int>(avail));
        for (int i = 0; i < toRead; ++i) {
            const uint32_t idx = (r + static_cast<uint32_t>(i)) & kRingMask;
            outTapeStereo[i * 2] += slot.tapeStereo[idx * 2];
            outTapeStereo[i * 2 + 1] += slot.tapeStereo[idx * 2 + 1];
            outChorusStereo[i * 2] += slot.chorusStereo[idx * 2];
            outChorusStereo[i * 2 + 1] += slot.chorusStereo[idx * 2 + 1];
        }

        slot.readPos.store(r + static_cast<uint32_t>(toRead), std::memory_order_release);
    }
}

Producer::~Producer() {
    detach();
}

bool Producer::attach(const char *shmName) {
    detach();
    const char *target = (shmName && shmName[0]) ? shmName : defaultShmName();
    if (!target || !target[0])
        return false;

    m_fd = shm_open(target, O_RDWR, 0600);
    if (m_fd < 0)
        return false;

    struct stat st{};
    if (fstat(m_fd, &st) != 0 || static_cast<size_t>(st.st_size) < sizeof(SharedBusRegion)) {
        ::close(m_fd);
        m_fd = -1;
        return false;
    }

    void *ptr = mmap(nullptr, sizeof(SharedBusRegion), PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
    if (ptr == MAP_FAILED) {
        ::close(m_fd);
        m_fd = -1;
        return false;
    }

    auto *region = static_cast<SharedBusRegion *>(ptr);
    if (region->magic != kMagic || region->version != kVersion) {
        munmap(ptr, sizeof(SharedBusRegion));
        ::close(m_fd);
        m_fd = -1;
        return false;
    }

    m_region = region;
    return true;
}

void Producer::detach() {
    if (m_region) {
        munmap(m_region, sizeof(SharedBusRegion));
        m_region = nullptr;
    }
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

bool Producer::isHubAlive() const {
    return m_region != nullptr && m_region->hubAlive.load(std::memory_order_acquire) != 0u;
}

void Producer::pushFrames(int slotIndex, const float *tapeStereo, const float *chorusStereo, int frames) {
    if (!m_region || slotIndex < 0 || slotIndex >= kMaxSlots || frames <= 0)
        return;
    if (m_region->hubAlive.load(std::memory_order_acquire) == 0u)
        return;

    auto &slot = m_region->channels[slotIndex];
    if (slot.active.load(std::memory_order_acquire) == 0u)
        return;

    const uint32_t w = slot.writePos.load(std::memory_order_relaxed);
    for (int i = 0; i < frames; ++i) {
        const uint32_t idx = (w + static_cast<uint32_t>(i)) & kRingMask;
        slot.tapeStereo[idx * 2] = tapeStereo[i * 2];
        slot.tapeStereo[idx * 2 + 1] = tapeStereo[i * 2 + 1];
        slot.chorusStereo[idx * 2] = chorusStereo[i * 2];
        slot.chorusStereo[idx * 2 + 1] = chorusStereo[i * 2 + 1];
    }
    slot.writePos.store(w + static_cast<uint32_t>(frames), std::memory_order_release);
}

} // namespace RackAudioBus
