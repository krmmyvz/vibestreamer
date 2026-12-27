#pragma once
#include "config.h"
#include "epgmanager.h"
#include "fuzzyproxymodel.h"
#include "models.h"
#include "theme.h"

#include <QComboBox>
#include <QCompleter>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMainWindow>
#include <QMetaObject>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStringListModel>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QToolButton>

class ChannelItemDelegate;
class ChannelListModel;
class MpvWidget;
class MultiViewWidget;
class QNetworkAccessManager;
class QStackedWidget;
class SleepInhibitor;
class XtreamClient;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

public slots:
    void toggleFullScreen();

protected:
    void closeEvent(QCloseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
    // Sources
    void onSourceChanged(int index);
    void onAddSource();
    void onEditSource();
    void onRemoveSource();
    void onRefreshSource();
    void onOpenSettings();

    // Navigation & Sorting
    void onStreamTypeChanged(int tab);
    void onCategorySelected(const QModelIndex &idx);
    void onChannelSelected(const QModelIndex &idx);
    void onChannelDoubleClicked(const QModelIndex &idx);
    void onSearchTextChanged(const QString &text);
    void onCycleCategorySort();
    void onCycleChannelSort();

    // Player controls
    void onPlayPause();
    void onToggleMute();
    void onVolumeChanged(int value);
    void onPositionChanged(double secs);
    void onDurationChanged(double secs);
    void onPauseChanged(bool paused);
    void onBufferingChanged(bool buffering);
    void onToggleFavorite();
    void onToggleEpg();
    void onSpeedChanged(int index);
    void onToggleRecord();
    void onRecordPauseResume();
    void onRecordStop();
    void onViewModeChanged(int index);

    // Additional player controls
    void onSkipBack();
    void onSkipForward();
    void onPrevChannel();
    void onNextChannel();
    void onShowAudioMenu();
    void onShowSubMenu();
    void onShowMediaInfo();
    void onTogglePip();
    void onOpenMultiView();
    void onMultiViewActiveChanged(int newIndex, int oldIndex);

    // EPG refresh
    void refreshEpg();

    // Auto update
    void checkUpdateSchedules();

private:
    void setupUI();
    void setupTrayIcon();
    void setupMenuBar();
    void setupSidebar();
    void setupPlayerPanel();
    void setupControlBar();
    void applyTheme();
    void applyInlineStyles();
    void applyLayoutDirection();
    void retranslateUi();
    void setupShortcuts();

    void loadSourceList();
    void loadCategories(const QString &sourceId, StreamType type);
    void loadChannels(const QString &categoryId);
    void populateCategoryModel(const QList<Category> &rawCats);
    void populateChannelModel(QList<Channel> channels);
    void applySearchFilter();
    void playChannel(const Channel &ch);
    void openSeriesPicker(const Channel &seriesCh);
    void updateEpgPanel(const Channel &ch);
    void updateInfoPanel(const Channel &ch);
    void updateFavoriteButton(const Channel &ch);
    void updateChannelListEpg();
    void updateVolumeIcon(int vol);
    void updateSortButtons();
    void updateRefreshTooltip();
    void updateEmptyState();
    void setFullscreenControlsVisible(bool visible);
    void repositionOverlays();
    void applyMpvConfigTo(MpvWidget *mpv);
    bool isTextInputFocused() const;
    QString formatTime(double secs) const;
    void updateStyle();
    QString t(const QString &key) const;

    Source *currentSource();
    const Source *currentSource() const;
    MpvWidget* activeMpv() const;
    void connectActiveMpvSignals();
    void disconnectActiveMpvSignals();

    // Prevent system sleep / screen lock while a video is actively playing.
    void updateSleepInhibit();

    // ── Cache key helpers ──────────────────────────────────────────────
    struct CacheKey {
        QString sourceId;
        StreamType type;
        QString categoryId;
        bool operator==(const CacheKey &o) const {
            return sourceId == o.sourceId && type == o.type && categoryId == o.categoryId;
        }
    };
    friend size_t qHash(const CacheKey &k, size_t seed = 0) {
        return qHash(k.sourceId, seed) ^ qHash(int(k.type), seed) ^ qHash(k.categoryId, seed);
    }

    void invalidateCache();
    void clearSourceCaches(const QString &sourceId, bool removeDiskCache);
    void finishManualRefresh(bool ok, const QString &err = QString());

    // ── State ──────────────────────────────────────────────────────────
    Config          m_config;
    ThemeColors     m_theme;
    EpgManager     *m_epg = nullptr;
    XtreamClient   *m_client = nullptr;

    QList<Category> m_rawCategories; // in provider order for instant re-sort
    QList<Channel>  m_rawChannels;   // in provider order for instant re-sort
    Channel         m_currentChannel;
    StreamType      m_streamType = StreamType::Live;
    bool            m_seeking    = false;
    bool            m_loadingChannels = false;
    bool            m_resumePending   = true;
    bool            m_pipMode         = false;
    bool            m_multiViewMode   = false;
    bool            m_isRecording     = false;
    bool            m_recordPaused    = false;
    bool            m_playbackActive  = false;
    bool            m_forceQuit       = false;
    bool            m_manualRefreshActive = false;
    int             m_volumeBeforeMute    = 100;
    QString         m_recordFilePath;
    int             m_recordSegment = 0;
    QPointer<MpvWidget> m_recordingMpv;
    QList<int>      m_savedSplitterSizes;
    QList<QMetaObject::Connection> m_activeMpvConnections;
    QList<QShortcut*> m_shortcuts;

    QProgressBar   *m_loadingProgress = nullptr;
    QHash<CacheKey, QList<Category>>  m_categoryCache;
    QHash<CacheKey, QList<Channel>>   m_channelCache;
    QHash<QString, QList<Channel>>    m_m3uCache;
    QHash<QString, QString>           m_m3uEpgUrls; // sourceId → embedded url-tvg
    QNetworkAccessManager            *m_m3uNam = nullptr;

    // ── Widgets ────────────────────────────────────────────────────────
    QSplitter      *m_mainSplitter = nullptr;

    // Sidebar
    QWidget            *m_sidebar = nullptr;
    QComboBox          *m_sourceCombo = nullptr;
    QToolButton        *m_refreshSourceBtn = nullptr;
    QToolButton        *m_addSourceBtn = nullptr;
    QToolButton        *m_editSourceBtn = nullptr;
    QToolButton        *m_delSourceBtn = nullptr;
    QTabWidget         *m_typeTab = nullptr;
    QLabel             *m_categoryHeaderLabel = nullptr;
    QToolButton        *m_catSortBtn = nullptr;
    QListView          *m_categoryList = nullptr;
    QStandardItemModel *m_catModel = nullptr;
    QLabel             *m_channelHeaderLabel = nullptr;
    QToolButton        *m_chanSortBtn = nullptr;
    QLineEdit          *m_searchEdit = nullptr;
    QTimer             *m_searchDebounceTimer = nullptr;
    QCompleter         *m_searchCompleter = nullptr;
    QStringListModel   *m_searchModel = nullptr;
    QComboBox          *m_viewModeCombo = nullptr;
    QListView          *m_channelList = nullptr;
    ChannelListModel   *m_chanModel = nullptr;
    FuzzyProxyModel    *m_proxyModel = nullptr;
    ChannelItemDelegate *m_channelDelegate = nullptr;

    // Player panel
    QWidget         *m_playerPanel = nullptr;
    QStackedWidget  *m_playerStack = nullptr;
    MpvWidget       *m_mpv = nullptr;
    QWidget         *m_emptyStatePage = nullptr;
    QLabel          *m_emptyStateTitle = nullptr;
    QLabel          *m_emptyStateSub = nullptr;
    QPushButton     *m_emptyAddBtn = nullptr;
    QLabel          *m_bufferingOverlay = nullptr;
    MultiViewWidget *m_multiViewWidget = nullptr;
    Channel          m_multiViewChannels[4];
    int              m_multiViewRetryDelay[4] = {2, 2, 2, 2};
    int              m_m3uParseGeneration = 0;
    QTimer          *m_epgListTimer = nullptr;
    QTimer          *m_fsHideTimer = nullptr;

    // Control bar
    QToolButton    *m_playPauseBtn = nullptr;
    QToolButton    *m_skipBackBtn = nullptr;
    QToolButton    *m_skipFwdBtn = nullptr;
    QToolButton    *m_prevChBtn = nullptr;
    QToolButton    *m_nextChBtn = nullptr;
    QSlider        *m_seekSlider = nullptr;
    QLabel         *m_timeLabel = nullptr;
    QLabel         *m_liveLabel = nullptr;
    QToolButton    *m_volIcon = nullptr;
    QSlider        *m_volumeSlider = nullptr;
    QComboBox      *m_speedCombo = nullptr;
    QToolButton    *m_audioBtn = nullptr;
    QToolButton    *m_subBtn = nullptr;
    QToolButton    *m_infoBtn = nullptr;
    QToolButton    *m_pipBtn = nullptr;
    QToolButton    *m_fullscreenBtn = nullptr;
    QToolButton    *m_favoriteBtn = nullptr;
    QToolButton    *m_recordBtn = nullptr;
    QToolButton    *m_recordPauseBtn = nullptr;
    QToolButton    *m_recordStopBtn  = nullptr;
    QToolButton    *m_multiViewBtn = nullptr;
    QToolButton    *m_epgToggleBtn = nullptr;

    // EPG / info panel
    QWidget        *m_epgPanel = nullptr;
    QLabel         *m_epgCurrentLabel = nullptr;
    QLabel         *m_epgNextLabel = nullptr;
    QProgressBar   *m_epgProgress = nullptr;

    // System Tray
    QSystemTrayIcon *m_trayIcon = nullptr;

    // Keeps the machine awake / screen unlocked during playback
    SleepInhibitor *m_sleepInhibitor = nullptr;

    // Auto Update Timer
    QTimer         *m_autoUpdateTimer = nullptr;

    // Control bar widget (for fullscreen hide/show)
    QWidget        *m_controlBar = nullptr;

    // PiP overlay + saved state
    QWidget        *m_pipOverlay = nullptr;
    QLabel         *m_pipChannelLabel = nullptr;
    QRect           m_savedGeometry;
    Qt::WindowFlags m_savedWindowFlags;
    QSize           m_savedMinSize;
    QSize           m_savedMaxSize;

    // PiP manual drag/resize fallback
    bool            m_pipDragging  = false;
    QPoint          m_pipDragPos;
    bool            m_pipResizing  = false;
    Qt::Edges       m_pipResizeEdges;
    QPoint          m_pipResizeOrigin;
    QRect           m_pipResizeGeom;
};
