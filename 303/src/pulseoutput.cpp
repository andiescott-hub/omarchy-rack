#include "pulseoutput.h"

#include <pulse/pulseaudio.h>
#include <algorithm>
#include <cstring>
#include <vector>

PulseAudioOutput::PulseAudioOutput(QString appName, QString streamName, int sampleRate,
                                   RenderCallback callback)
    : m_appName(std::move(appName)),
      m_streamName(std::move(streamName)),
      m_sampleRate(sampleRate),
      m_callback(std::move(callback)) {}

PulseAudioOutput::~PulseAudioOutput() {
    close();
}

void PulseAudioOutput::contextStateCallback(pa_context *, void *userdata) {
    auto *self = static_cast<PulseAudioOutput *>(userdata);
    if (self && self->m_mainloop)
        pa_threaded_mainloop_signal(self->m_mainloop, 0);
}

void PulseAudioOutput::streamStateCallback(pa_stream *stream, void *userdata) {
    auto *self = static_cast<PulseAudioOutput *>(userdata);
    if (!self)
        return;
    const pa_stream_state_t st = pa_stream_get_state(stream);
    if (st == PA_STREAM_READY)
        self->m_streaming.store(true, std::memory_order_release);
    else if (st == PA_STREAM_FAILED || st == PA_STREAM_TERMINATED)
        self->m_streaming.store(false, std::memory_order_release);
    if (self->m_mainloop)
        pa_threaded_mainloop_signal(self->m_mainloop, 0);
}

void PulseAudioOutput::streamWriteCallback(pa_stream *stream, size_t nbytes, void *userdata) {
    auto *self = static_cast<PulseAudioOutput *>(userdata);
    if (self)
        self->onStreamWrite(stream, nbytes);
}

void PulseAudioOutput::onStreamWrite(pa_stream *stream, size_t nbytes) {
    if (!stream || nbytes == 0)
        return;

    size_t remaining = nbytes;
    while (remaining > 0) {
        void *dest = nullptr;
        size_t chunkBytes = remaining;
        if (pa_stream_begin_write(stream, &dest, &chunkBytes) < 0 || !dest || chunkBytes == 0) {
            // Fallback stack/heap buffer if begin_write fails transiently.
            const size_t fallbackBytes = std::min<size_t>(remaining, 4096) & ~size_t(3);
            if (fallbackBytes == 0)
                break;
            std::vector<char> tmp(fallbackBytes, 0);
            if (m_callback)
                m_callback(tmp.data(), static_cast<qint64>(fallbackBytes));
            pa_stream_write(stream, tmp.data(), fallbackBytes, nullptr, 0, PA_SEEK_RELATIVE);
            remaining -= fallbackBytes;
            continue;
        }

        // Align to 4-byte stereo Int16 frames.
        const size_t aligned = chunkBytes & ~size_t(3);
        if (aligned == 0) {
            pa_stream_cancel_write(stream);
            break;
        }

        qint64 written = 0;
        if (m_callback)
            written = m_callback(static_cast<char *>(dest), static_cast<qint64>(aligned));
        if (written < static_cast<qint64>(aligned)) {
            std::memset(static_cast<char *>(dest) + std::max<qint64>(0, written), 0,
                        aligned - static_cast<size_t>(std::max<qint64>(0, written)));
        }

        pa_stream_write(stream, dest, aligned, nullptr, 0, PA_SEEK_RELATIVE);
        remaining = remaining > aligned ? (remaining - aligned) : 0;
    }
}

bool PulseAudioOutput::ensureContextLocked(QString *errorOut) {
    if (m_context) {
        const pa_context_state_t st = pa_context_get_state(m_context);
        if (st == PA_CONTEXT_READY)
            return true;
        pa_context_set_state_callback(m_context, nullptr, nullptr);
        pa_context_disconnect(m_context);
        pa_context_unref(m_context);
        m_context = nullptr;
    }

    pa_proplist *props = pa_proplist_new();
    pa_proplist_sets(props, PA_PROP_APPLICATION_NAME, m_appName.toUtf8().constData());
    pa_proplist_sets(props, PA_PROP_MEDIA_ROLE, "music");

    pa_mainloop_api *api = pa_threaded_mainloop_get_api(m_mainloop);
    m_context = pa_context_new_with_proplist(api, m_appName.toUtf8().constData(), props);
    pa_proplist_free(props);

    if (!m_context) {
        if (errorOut) *errorOut = QStringLiteral("Failed to create PulseAudio context");
        return false;
    }

    pa_context_set_state_callback(m_context, &PulseAudioOutput::contextStateCallback, this);
    if (pa_context_connect(m_context, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0) {
        if (errorOut) *errorOut = QString::fromUtf8(pa_strerror(pa_context_errno(m_context)));
        pa_context_set_state_callback(m_context, nullptr, nullptr);
        pa_context_unref(m_context);
        m_context = nullptr;
        return false;
    }

    while (true) {
        const pa_context_state_t st = pa_context_get_state(m_context);
        if (st == PA_CONTEXT_READY)
            return true;
        if (!PA_CONTEXT_IS_GOOD(st)) {
            if (errorOut) *errorOut = QString::fromUtf8(pa_strerror(pa_context_errno(m_context)));
            pa_context_set_state_callback(m_context, nullptr, nullptr);
            pa_context_unref(m_context);
            m_context = nullptr;
            return false;
        }
        pa_threaded_mainloop_wait(m_mainloop);
    }
}

void PulseAudioOutput::teardownStreamLocked() {
    m_streaming.store(false, std::memory_order_release);
    if (!m_stream)
        return;
    pa_stream_set_write_callback(m_stream, nullptr, nullptr);
    pa_stream_set_state_callback(m_stream, nullptr, nullptr);
    pa_stream_disconnect(m_stream);
    pa_stream_unref(m_stream);
    m_stream = nullptr;
}

bool PulseAudioOutput::openDevice(const QString &sinkName, QString *errorOut) {
    if (isStreaming() && sinkName == m_currentSinkName)
        return true;

    if (!m_mainloop) {
        m_mainloop = pa_threaded_mainloop_new();
        if (!m_mainloop) {
            if (errorOut) *errorOut = QStringLiteral("Failed to allocate PulseAudio mainloop");
            return false;
        }
        pa_threaded_mainloop_set_name(m_mainloop, (m_appName + "-audio").toUtf8().constData());
        if (pa_threaded_mainloop_start(m_mainloop) < 0) {
            pa_threaded_mainloop_free(m_mainloop);
            m_mainloop = nullptr;
            if (errorOut) *errorOut = QStringLiteral("Failed to start PulseAudio audio thread");
            return false;
        }
    }

    pa_threaded_mainloop_lock(m_mainloop);
    teardownStreamLocked();

    if (!ensureContextLocked(errorOut)) {
        pa_threaded_mainloop_unlock(m_mainloop);
        return false;
    }

    pa_sample_spec ss{};
    ss.format = PA_SAMPLE_S16LE;
    ss.rate = static_cast<uint32_t>(m_sampleRate);
    ss.channels = 2;

    pa_channel_map map{};
    pa_channel_map_init_stereo(&map);

    pa_proplist *streamProps = pa_proplist_new();
    pa_proplist_sets(streamProps, PA_PROP_MEDIA_ROLE, "music");
    pa_proplist_sets(streamProps, PA_PROP_MEDIA_NAME, m_streamName.toUtf8().constData());

    m_stream = pa_stream_new_with_proplist(m_context, m_streamName.toUtf8().constData(),
                                           &ss, &map, streamProps);
    pa_proplist_free(streamProps);

    if (!m_stream) {
        if (errorOut) *errorOut = QString::fromUtf8(pa_strerror(pa_context_errno(m_context)));
        pa_threaded_mainloop_unlock(m_mainloop);
        return false;
    }

    pa_stream_set_state_callback(m_stream, &PulseAudioOutput::streamStateCallback, this);
    pa_stream_set_write_callback(m_stream, &PulseAudioOutput::streamWriteCallback, this);

    // 8192 bytes (~46ms at 44.1 kHz stereo Int16) target buffer with 1024-byte (~5.8ms)
    // refill chunks gives crisp live trigger latency and zero glitches on workspace moves.
    pa_buffer_attr attr{};
    attr.maxlength = static_cast<uint32_t>(-1);
    attr.tlength = 8192;
    attr.prebuf = 2048;
    attr.minreq = 1024;
    attr.fragsize = static_cast<uint32_t>(-1);

    const QByteArray sinkUtf8 = sinkName.toUtf8();
    const char *dev = sinkUtf8.isEmpty() ? nullptr : sinkUtf8.constData();
    const pa_stream_flags_t flags = static_cast<pa_stream_flags_t>(
        PA_STREAM_ADJUST_LATENCY | PA_STREAM_INTERPOLATE_TIMING | PA_STREAM_AUTO_TIMING_UPDATE);

    if (pa_stream_connect_playback(m_stream, dev, &attr, flags, nullptr, nullptr) < 0) {
        if (errorOut) *errorOut = QString::fromUtf8(pa_strerror(pa_context_errno(m_context)));
        teardownStreamLocked();
        pa_threaded_mainloop_unlock(m_mainloop);
        return false;
    }

    while (true) {
        const pa_stream_state_t st = pa_stream_get_state(m_stream);
        if (st == PA_STREAM_READY) {
            m_streaming.store(true, std::memory_order_release);
            m_currentSinkName = sinkName;
            pa_threaded_mainloop_unlock(m_mainloop);
            return true;
        }
        if (!PA_STREAM_IS_GOOD(st)) {
            if (errorOut) *errorOut = QString::fromUtf8(pa_strerror(pa_context_errno(m_context)));
            teardownStreamLocked();
            pa_threaded_mainloop_unlock(m_mainloop);
            return false;
        }
        pa_threaded_mainloop_wait(m_mainloop);
    }
}

void PulseAudioOutput::close() {
    if (!m_mainloop)
        return;

    pa_threaded_mainloop_lock(m_mainloop);
    teardownStreamLocked();
    if (m_context) {
        pa_context_set_state_callback(m_context, nullptr, nullptr);
        pa_context_disconnect(m_context);
        pa_context_unref(m_context);
        m_context = nullptr;
    }
    pa_threaded_mainloop_unlock(m_mainloop);

    pa_threaded_mainloop_stop(m_mainloop);
    pa_threaded_mainloop_free(m_mainloop);
    m_mainloop = nullptr;
    m_currentSinkName.clear();
}
