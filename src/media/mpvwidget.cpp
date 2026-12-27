#include "mpvwidget.h"

#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <stdexcept>

// ─── OpenGL proc-address helper ──────────────────────────────────────────────

static void *getProcAddress(void * /*ctx*/, const char *name)
{
    const QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (!ctx) return nullptr;
    return reinterpret_cast<void *>(ctx->getProcAddress(name));
}

// ─── MpvWidget ───────────────────────────────────────────────────────────────

MpvWidget::MpvWidget(QWidget *parent)
    : QOpenGLWidget(parent)
{
    m_mpv = mpv_create();
    if (!m_mpv)
        throw std::runtime_error("Failed to create mpv context");

    // Basic options
    mpv_set_option_string(m_mpv, "terminal",    "no");
    mpv_set_option_string(m_mpv, "vo",           "libmpv");
    mpv_set_option_string(m_mpv, "hwdec",        "auto-safe");
    mpv_set_option_string(m_mpv, "cache",        "yes");
    mpv_set_option_string(m_mpv, "cache-secs",   "30");
    mpv_set_option_string(m_mpv, "volume-max",   "200");

    // Fail fast on dead connections: if no data arrives for 10s, emit error
    // instead of spinning the demuxer thread indefinitely (fixes multiview CPU spike)
    mpv_set_option_string(m_mpv, "network-timeout", "10");

    // Reduce idle CPU: only render when mpv signals a new frame
    mpv_set_option_string(m_mpv, "video-timing-offset", "0");
    mpv_set_option_string(m_mpv, "idle",         "yes");

    if (mpv_initialize(m_mpv) < 0) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
        throw std::runtime_error("Failed to initialize mpv");
    }

    mpv_set_wakeup_callback(m_mpv, MpvWidget::onMpvWakeup, this);

    observeProperties();

    connect(this, &QOpenGLWidget::frameSwapped, this, [this]() {
        if (m_glReady.load(std::memory_order_acquire) && m_gl)
            mpv_render_context_report_swap(m_gl);
    });

    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(320, 180);
}

MpvWidget::~MpvWidget()
{
    // Atomically disable callbacks before tearing down GL/mpv contexts
    m_glReady.store(false, std::memory_order_release);

    if (m_mpv)
        mpv_set_wakeup_callback(m_mpv, nullptr, nullptr);

    if (m_gl) {
        mpv_render_context_set_update_callback(m_gl, nullptr, nullptr);
        if (context()) {
            makeCurrent();
            mpv_render_context_free(m_gl);
            doneCurrent();
        } else {
            mpv_render_context_free(m_gl);
        }
        m_gl = nullptr;
    }

    if (m_mpv) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
}

// ─── GL lifecycle ────────────────────────────────────────────────────────────

void MpvWidget::initializeGL()
{
    mpv_opengl_init_params glParams{};
    glParams.get_proc_address = getProcAddress;

    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE,           const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glParams},
        {MPV_RENDER_PARAM_INVALID,            nullptr}
    };

    if (mpv_render_context_create(&m_gl, m_mpv, params) < 0) {
        emit errorOccurred(QStringLiteral("Failed to create OpenGL video render context"));
        return;
    }

    mpv_render_context_set_update_callback(m_gl, MpvWidget::onMpvUpdate, this);
    m_glReady.store(true, std::memory_order_release);
}

void MpvWidget::paintGL()
{
    auto *ctx = QOpenGLContext::currentContext();
    if (!m_glReady.load(std::memory_order_acquire) || !m_gl) {
        if (ctx) {
            auto *funcs = ctx->functions();
            funcs->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            funcs->glClear(GL_COLOR_BUFFER_BIT);
        }
        return;
    }

    // Drain any pending OpenGL errors left by Qt so libmpv's glGetError() check
    // doesn't see stale errors. Bounded loop prevents infinite spin on bad drivers.
    if (ctx) {
        auto *funcs = ctx->functions();
        for (int i = 0; i < 8 && funcs->glGetError() != 0; ++i) {}
    }

    const qreal dpr = devicePixelRatio();
    mpv_opengl_fbo fbo{};
    fbo.fbo             = static_cast<int>(defaultFramebufferObject());
    fbo.w               = static_cast<int>(width()  * dpr);
    fbo.h               = static_cast<int>(height() * dpr);
    fbo.internal_format = 0;

    int flipY = 1;
    int blockForTargetTime = 0; // Never block Qt's GUI thread during paintGL
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO,            &fbo},
        {MPV_RENDER_PARAM_FLIP_Y,                &flipY},
        {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &blockForTargetTime},
        {MPV_RENDER_PARAM_INVALID,               nullptr}
    };

    mpv_render_context_render(m_gl, params);
}

void MpvWidget::resizeGL(int /*w*/, int /*h*/)
{
    update();
}

// ─── mpv update callback (called from mpv's render thread) ───────────────────

void MpvWidget::onMpvUpdate(void *ctx)
{
    auto *self = static_cast<MpvWidget *>(ctx);
    if (!self || !self->m_glReady.load(std::memory_order_acquire))
        return;

    if (self->m_renderQueued.exchange(true))
        return;

    QMetaObject::invokeMethod(self, [self]() {
        self->m_renderQueued = false;
        if (self->m_glReady.load(std::memory_order_acquire) && self->m_gl)
            self->update();
    }, Qt::QueuedConnection);
}

void MpvWidget::onMpvWakeup(void *ctx)
{
    auto *self = static_cast<MpvWidget *>(ctx);
    if (!self)
        return;

    if (self->m_eventsQueued.exchange(true))
        return;

    QMetaObject::invokeMethod(self, [self]() {
        self->m_eventsQueued = false;
        self->onMpvEvents();
    }, Qt::QueuedConnection);
}

// ─── Event handling ──────────────────────────────────────────────────────────

void MpvWidget::observeProperties()
{
    mpv_observe_property(m_mpv, 0, "duration",           MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "time-pos",           MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "pause",              MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "paused-for-cache",   MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "track-list/count",   MPV_FORMAT_INT64);
    mpv_observe_property(m_mpv, 0, "volume",             MPV_FORMAT_DOUBLE);
}

void MpvWidget::onMpvEvents()
{
    while (m_mpv) {
        mpv_event *event = mpv_wait_event(m_mpv, 0);
        if (event->event_id == MPV_EVENT_NONE)
            break;
        handleMpvEvent(event);
    }
}

void MpvWidget::handleMpvEvent(mpv_event *event)
{
    switch (event->event_id) {
    case MPV_EVENT_START_FILE:
        emit bufferingChanged(true);
        emit playbackStarted();
        break;
    case MPV_EVENT_PLAYBACK_RESTART:
        emit bufferingChanged(false);
        break;
    case MPV_EVENT_END_FILE: {
        emit bufferingChanged(false);
        const auto *ef = static_cast<mpv_event_end_file *>(event->data);
        if (ef->reason == MPV_END_FILE_REASON_ERROR) {
            emit errorOccurred(QString::fromUtf8(mpv_error_string(ef->error)));
        } else {
            emit playbackFinished();
        }
        break;
    }
    case MPV_EVENT_PROPERTY_CHANGE: {
        const auto *prop = static_cast<mpv_event_property *>(event->data);
        if (prop->format == MPV_FORMAT_DOUBLE) {
            const double val = *static_cast<double *>(prop->data);
            if (QLatin1String(prop->name) == QLatin1String("duration")) {
                emit durationChanged(val);
            } else if (QLatin1String(prop->name) == QLatin1String("time-pos")) {
                emit positionChanged(val);
            } else if (QLatin1String(prop->name) == QLatin1String("volume")) {
                emit volumeChanged(qBound(0, static_cast<int>(val + 0.5), 200));
            }
        } else if (prop->format == MPV_FORMAT_FLAG) {
            const int val = *static_cast<int *>(prop->data);
            if (QLatin1String(prop->name) == QLatin1String("pause")) {
                emit pauseChanged(val != 0);
            } else if (QLatin1String(prop->name) == QLatin1String("paused-for-cache")) {
                emit bufferingChanged(val != 0);
            }
        } else if (prop->format == MPV_FORMAT_INT64) {
            if (QLatin1String(prop->name) == QLatin1String("track-list/count"))
                emit trackListChanged();
        }
        break;
    }
    default:
        break;
    }
}

// ─── Playback controls ───────────────────────────────────────────────────────

void MpvWidget::play(const QString &url,
                     const QString &userAgent,
                     const QString &referrer)
{
    if (!m_mpv) return;
    if (!userAgent.isEmpty())
        mpv_set_property_string(m_mpv, "user-agent", userAgent.toUtf8().constData());
    else
        mpv_set_property_string(m_mpv, "user-agent", "libmpv");

    if (!referrer.isEmpty())
        mpv_set_property_string(m_mpv, "referrer", referrer.toUtf8().constData());
    else
        mpv_set_property_string(m_mpv, "referrer", "");

    const QByteArray u = url.toUtf8();
    const char *args[] = {"loadfile", u.constData(), nullptr};
    mpv_command_async(m_mpv, 0, args);
}

void MpvWidget::stop()
{
    if (!m_mpv) return;
    const char *args[] = {"stop", nullptr};
    mpv_command_async(m_mpv, 0, args);
}

void MpvWidget::setVolume(int v)
{
    if (!m_mpv) return;
    double dv = static_cast<double>(qBound(0, v, 200));
    mpv_set_property_async(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &dv);
}

int MpvWidget::volume() const
{
    if (!m_mpv) return 100;
    double v = 100.0;
    mpv_get_property(m_mpv, "volume", MPV_FORMAT_DOUBLE, &v);
    return static_cast<int>(v + 0.5);
}

void MpvWidget::setPause(bool paused)
{
    if (!m_mpv) return;
    int v = paused ? 1 : 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &v);
}

bool MpvWidget::isPaused() const
{
    if (!m_mpv) return false;
    int v = 0;
    mpv_get_property(m_mpv, "pause", MPV_FORMAT_FLAG, &v);
    return v != 0;
}

void MpvWidget::seek(double seconds)
{
    if (!m_mpv) return;
    const QByteArray s = QByteArray::number(qMax(0.0, seconds), 'f', 3);
    const char *args[] = {"seek", s.constData(), "absolute", nullptr};
    mpv_command_async(m_mpv, 0, args);
}

double MpvWidget::duration() const
{
    if (!m_mpv) return 0.0;
    double d = 0.0;
    mpv_get_property(m_mpv, "duration", MPV_FORMAT_DOUBLE, &d);
    return d;
}

double MpvWidget::position() const
{
    if (!m_mpv) return 0.0;
    double p = 0.0;
    mpv_get_property(m_mpv, "time-pos", MPV_FORMAT_DOUBLE, &p);
    return p;
}

void MpvWidget::setSpeed(double speed)
{
    if (!m_mpv) return;
    double s = qBound(0.1, speed, 10.0);
    mpv_set_property_async(m_mpv, 0, "speed", MPV_FORMAT_DOUBLE, &s);
}

void MpvWidget::setOption(const QString &name, const QString &value)
{
    if (!m_mpv) return;
    mpv_set_option_string(m_mpv, name.toUtf8().constData(),
                          value.toUtf8().constData());
}

void MpvWidget::setMpvProperty(const QString &name, const QString &value)
{
    if (!m_mpv) return;
    mpv_set_property_string(m_mpv, name.toUtf8().constData(), value.toUtf8().constData());
}

// ─── Track list & media info ─────────────────────────────────────────────────

QList<TrackInfo> MpvWidget::trackList() const
{
    QList<TrackInfo> list;
    if (!m_mpv) return list;
    int64_t count = 0;
    mpv_get_property(m_mpv, "track-list/count", MPV_FORMAT_INT64, &count);

    for (int64_t i = 0; i < count; ++i) {
        TrackInfo t;
        auto strProp = [&](const char *key) -> QString {
            char *val = nullptr;
            const QByteArray p = QStringLiteral("track-list/%1/%2").arg(i).arg(QLatin1String(key)).toUtf8();
            if (mpv_get_property(m_mpv, p.constData(), MPV_FORMAT_STRING, &val) >= 0 && val) {
                QString s = QString::fromUtf8(val);
                mpv_free(val);
                return s;
            }
            return {};
        };
        auto int64Prop = [&](const char *key) -> int64_t {
            int64_t val = 0;
            const QByteArray p = QStringLiteral("track-list/%1/%2").arg(i).arg(QLatin1String(key)).toUtf8();
            mpv_get_property(m_mpv, p.constData(), MPV_FORMAT_INT64, &val);
            return val;
        };
        auto flagProp = [&](const char *key) -> bool {
            int val = 0;
            const QByteArray p = QStringLiteral("track-list/%1/%2").arg(i).arg(QLatin1String(key)).toUtf8();
            mpv_get_property(m_mpv, p.constData(), MPV_FORMAT_FLAG, &val);
            return val != 0;
        };

        t.id       = int64Prop("id");
        t.type     = strProp("type");
        t.title    = strProp("title");
        t.lang     = strProp("lang");
        t.codec    = strProp("codec");
        t.selected = flagProp("selected");
        list.append(std::move(t));
    }
    return list;
}

void MpvWidget::setAudioTrack(int64_t id)
{
    if (!m_mpv) return;
    mpv_set_property_async(m_mpv, 0, "aid", MPV_FORMAT_INT64, &id);
}

void MpvWidget::setSubtitleTrack(int64_t id)
{
    if (!m_mpv) return;
    if (id <= 0) {
        mpv_set_property_string(m_mpv, "sid", "no");
    } else {
        mpv_set_property_async(m_mpv, 0, "sid", MPV_FORMAT_INT64, &id);
    }
}

int MpvWidget::videoWidth() const
{
    if (!m_mpv) return 0;
    int64_t w = 0;
    mpv_get_property(m_mpv, "video-params/w", MPV_FORMAT_INT64, &w);
    return static_cast<int>(w);
}

int MpvWidget::videoHeight() const
{
    if (!m_mpv) return 0;
    int64_t h = 0;
    mpv_get_property(m_mpv, "video-params/h", MPV_FORMAT_INT64, &h);
    return static_cast<int>(h);
}

QString MpvWidget::videoCodec() const
{
    if (!m_mpv) return {};
    char *val = nullptr;
    if (mpv_get_property(m_mpv, "video-codec", MPV_FORMAT_STRING, &val) >= 0 && val) {
        QString s = QString::fromUtf8(val);
        mpv_free(val);
        return s;
    }
    return {};
}

QString MpvWidget::audioCodec() const
{
    if (!m_mpv) return {};
    char *val = nullptr;
    if (mpv_get_property(m_mpv, "audio-codec-name", MPV_FORMAT_STRING, &val) >= 0 && val) {
        QString s = QString::fromUtf8(val);
        mpv_free(val);
        return s;
    }
    return {};
}

void MpvWidget::mouseDoubleClickEvent(QMouseEvent *e)
{
    QOpenGLWidget::mouseDoubleClickEvent(e);
    emit doubleClicked();
}
