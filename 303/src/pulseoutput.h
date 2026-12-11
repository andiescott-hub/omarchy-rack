#pragma once

#include <QString>
#include <atomic>
#include <cstddef>
#include <functional>

struct pa_threaded_mainloop;
struct pa_context;
struct pa_stream;

// Dedicated real-time PulseAudio/PipeWire playback engine running on libpulse's
// own native thread (`pa_threaded_mainloop`). Because audio callbacks execute
// completely outside Qt's GUI/Wayland event loop, moving or resizing instrument
// windows across Hyprland workspaces never interrupts or starves audio playback.
class PulseAudioOutput {
public:
    using RenderCallback = std::function<qint64(char *data, qint64 maxBytes)>;

    PulseAudioOutput(QString appName, QString streamName, int sampleRate, RenderCallback callback);
    ~PulseAudioOutput();

    PulseAudioOutput(const PulseAudioOutput &) = delete;
    PulseAudioOutput &operator=(const PulseAudioOutput &) = delete;

    // Connects (or switches) playback to the given PulseAudio/PipeWire sink name.
    // Empty `sinkName` connects to the default system sink. No-op if already streaming
    // cleanly on the same sink.
    bool openDevice(const QString &sinkName, QString *errorOut = nullptr);
    void close();

    bool isStreaming() const { return m_streaming.load(std::memory_order_acquire); }
    QString currentSinkName() const { return m_currentSinkName; }

private:
    static void contextStateCallback(pa_context *ctx, void *userdata);
    static void streamStateCallback(pa_stream *stream, void *userdata);
    static void streamWriteCallback(pa_stream *stream, size_t nbytes, void *userdata);

    void onStreamWrite(pa_stream *stream, size_t nbytes);
    bool ensureContextLocked(QString *errorOut);
    void teardownStreamLocked();

    QString m_appName;
    QString m_streamName;
    int m_sampleRate = 44100;
    RenderCallback m_callback;

    pa_threaded_mainloop *m_mainloop = nullptr;
    pa_context *m_context = nullptr;
    pa_stream *m_stream = nullptr;
    QString m_currentSinkName;
    std::atomic<bool> m_streaming{false};
};
