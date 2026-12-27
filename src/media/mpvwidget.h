#pragma once
#include <QOpenGLWidget>
#include <QString>
#include <atomic>

#include <mpv/client.h>
#include <mpv/render_gl.h>

struct TrackInfo {
    int64_t id = 0;
    QString type;     // "video", "audio", "sub"
    QString title;
    QString lang;
    QString codec;
    bool selected = false;
};

class MpvWidget : public QOpenGLWidget {
    Q_OBJECT
public:
    explicit MpvWidget(QWidget *parent = nullptr);
    ~MpvWidget() override;

    void play(const QString &url,
              const QString &userAgent = QString(),
              const QString &referrer  = QString());
    void stop();
    void setVolume(int v);       // 0–200
    int  volume() const;
    void setPause(bool paused);
    bool isPaused() const;
    void seek(double seconds);
    double duration() const;
    double position() const;

    void setSpeed(double speed); // 0.5 – 2.0

    // Track selection
    QList<TrackInfo> trackList() const;
    void setAudioTrack(int64_t id);
    void setSubtitleTrack(int64_t id);

    // Media info
    int videoWidth() const;
    int videoHeight() const;
    QString videoCodec() const;
    QString audioCodec() const;

    // Pass extra options before first play (only works pre-init, avoid after construction)
    void setOption(const QString &name, const QString &value);

    // Set mpv property at runtime (works after init — use for hwdec, stream-record, etc.)
    void setMpvProperty(const QString &name, const QString &value);

signals:
    void durationChanged(double secs);
    void positionChanged(double secs);
    void pauseChanged(bool paused);
    void volumeChanged(int vol);
    void bufferingChanged(bool buffering);
    void playbackStarted();
    void playbackFinished();
    void errorOccurred(const QString &message);
    void trackListChanged();
    void doubleClicked();

protected:
    void initializeGL() override;
    void paintGL()      override;
    void resizeGL(int w, int h) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private slots:
    void onMpvEvents();

private:
    static void onMpvUpdate(void *ctx);
    static void onMpvWakeup(void *ctx);
    void handleMpvEvent(mpv_event *event);
    void observeProperties();

    mpv_handle         *m_mpv   = nullptr;
    mpv_render_context *m_gl    = nullptr;
    std::atomic_bool    m_glReady{false};
    std::atomic_bool    m_eventsQueued{false};
    std::atomic_bool    m_renderQueued{false};
};
