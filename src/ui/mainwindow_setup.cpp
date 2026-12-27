#include "mainwindow.h"
#include "channeldelegate.h"
#include "channellistmodel.h"
#include "icons.h"
#include "localization.h"
#include "mpvwidget.h"
#include "multiviewwidget.h"
#include "theme.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QStringListModel>
#include <QSvgRenderer>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

void MainWindow::setupUI()
{
    auto *central = new QWidget(this);
    setCentralWidget(central);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_mainSplitter = new QSplitter(Qt::Horizontal, central);
    rootLayout->addWidget(m_mainSplitter);

    setupSidebar();
    setupPlayerPanel();

    m_mainSplitter->addWidget(m_sidebar);
    m_mainSplitter->addWidget(m_playerPanel);
    m_mainSplitter->setStretchFactor(0, 0);
    m_mainSplitter->setStretchFactor(1, 1);
    m_mainSplitter->setSizes({320, 960});

    applyInlineStyles();
}

void MainWindow::setupSidebar()
{
    m_sidebar = new QWidget;
    m_sidebar->setMinimumWidth(240);
    m_sidebar->setMaximumWidth(440);
    m_sidebar->setObjectName(QStringLiteral("sidebar"));
    auto *lay = new QVBoxLayout(m_sidebar);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);

    // ── Source selector row ──────────────────────────────────────────
    auto *srcRow = new QHBoxLayout;
    srcRow->setSpacing(4);
    m_sourceCombo = new QComboBox;
    m_sourceCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto makeSrcBtn = [](const QIcon &icon, const QString &tip) {
        auto *btn = new QToolButton;
        btn->setIcon(icon);
        btn->setIconSize(QSize(16, 16));
        btn->setToolTip(tip);
        btn->setFixedSize(30, 30);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    m_refreshSourceBtn = makeSrcBtn(Icons::refresh(m_theme.iconAccent), t(QStringLiteral("refresh_playlist")));
    m_addSourceBtn     = makeSrcBtn(Icons::add(m_theme.iconSuccess),    t(QStringLiteral("add_source")));
    m_editSourceBtn    = makeSrcBtn(Icons::edit(m_theme.iconDefault),   t(QStringLiteral("edit_source")));
    m_delSourceBtn     = makeSrcBtn(Icons::trash(m_theme.iconError),    t(QStringLiteral("delete_source")));

    srcRow->addWidget(m_sourceCombo, 1);
    srcRow->addWidget(m_refreshSourceBtn);
    srcRow->addWidget(m_addSourceBtn);
    srcRow->addWidget(m_editSourceBtn);
    srcRow->addWidget(m_delSourceBtn);
    lay->addLayout(srcRow);

    // Progress Bar for Loading
    m_loadingProgress = new QProgressBar;
    m_loadingProgress->setTextVisible(false);
    m_loadingProgress->setFixedHeight(4);
    m_loadingProgress->setVisible(false);
    lay->addWidget(m_loadingProgress);

    // Stream type tabs
    m_typeTab = new QTabWidget;
    m_typeTab->setDocumentMode(true);
    m_typeTab->addTab(new QWidget, t(QStringLiteral("tab_live")));
    m_typeTab->addTab(new QWidget, t(QStringLiteral("tab_movies")));
    m_typeTab->addTab(new QWidget, t(QStringLiteral("tab_series")));
    lay->addWidget(m_typeTab);

    // Inner splitter: category panel | channel panel
    auto *innerSplit = new QSplitter(Qt::Vertical);

    // ── Category panel (header + sort button + list) ─────────────────
    auto *catPanel = new QWidget;
    auto *catLay   = new QVBoxLayout(catPanel);
    catLay->setContentsMargins(0, 0, 0, 0);
    catLay->setSpacing(4);

    auto *catHeaderRow = new QHBoxLayout;
    catHeaderRow->setContentsMargins(0, 2, 0, 0);
    m_categoryHeaderLabel = new QLabel(t(QStringLiteral("categories")));
    m_catSortBtn = new QToolButton;
    m_catSortBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_catSortBtn->setIconSize(QSize(13, 13));
    m_catSortBtn->setCursor(Qt::PointingHandCursor);
    catHeaderRow->addWidget(m_categoryHeaderLabel, 1);
    catHeaderRow->addWidget(m_catSortBtn);
    catLay->addLayout(catHeaderRow);

    m_categoryList = new QListView;
    m_catModel = new QStandardItemModel(this);
    m_categoryList->setModel(m_catModel);
    m_categoryList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_categoryList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_categoryList->setTextElideMode(Qt::ElideRight);
    m_categoryList->setAlternatingRowColors(false);
    m_categoryList->setSpacing(1);
    catLay->addWidget(m_categoryList, 1);
    innerSplit->addWidget(catPanel);

    // ── Channel panel (header + sort button + search/view + list) ────
    auto *chPanel = new QWidget;
    auto *chLay   = new QVBoxLayout(chPanel);
    chLay->setContentsMargins(0, 0, 0, 0);
    chLay->setSpacing(4);

    auto *chHeaderRow = new QHBoxLayout;
    chHeaderRow->setContentsMargins(0, 4, 0, 0);
    m_channelHeaderLabel = new QLabel(t(QStringLiteral("channels")));
    m_chanSortBtn = new QToolButton;
    m_chanSortBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_chanSortBtn->setIconSize(QSize(13, 13));
    m_chanSortBtn->setCursor(Qt::PointingHandCursor);
    chHeaderRow->addWidget(m_channelHeaderLabel, 1);
    chHeaderRow->addWidget(m_chanSortBtn);
    chLay->addLayout(chHeaderRow);

    auto *filterLay = new QHBoxLayout;
    filterLay->setContentsMargins(0, 0, 0, 0);
    filterLay->setSpacing(4);

    m_searchEdit = new QLineEdit;
    m_searchEdit->setPlaceholderText(t(QStringLiteral("search_channel")));
    m_searchEdit->setClearButtonEnabled(true);

    m_searchModel = new QStringListModel(m_config.searchHistory, this);
    m_searchCompleter = new QCompleter(m_searchModel, this);
    m_searchCompleter->setCaseSensitivity(Qt::CaseInsensitive);
    m_searchCompleter->setFilterMode(Qt::MatchContains);
    m_searchEdit->setCompleter(m_searchCompleter);

    // 150 ms debounce avoids re-filtering 30,000 rows on every keystroke
    m_searchDebounceTimer = new QTimer(this);
    m_searchDebounceTimer->setSingleShot(true);
    m_searchDebounceTimer->setInterval(150);
    connect(m_searchDebounceTimer, &QTimer::timeout, this, &MainWindow::applySearchFilter);

    connect(m_searchEdit, &QLineEdit::returnPressed, this, [this]() {
        m_searchDebounceTimer->stop();
        applySearchFilter();
        const QString text = m_searchEdit->text().trimmed();
        if (!text.isEmpty()) {
            m_config.searchHistory.removeAll(text);
            m_config.searchHistory.prepend(text);
            if (m_config.searchHistory.size() > 20)
                m_config.searchHistory.removeLast();
            m_searchModel->setStringList(m_config.searchHistory);
            m_config.save();
        }
    });

    filterLay->addWidget(m_searchEdit, 1);

    m_viewModeCombo = new QComboBox;
    m_viewModeCombo->addItem(t(QStringLiteral("list")));
    m_viewModeCombo->addItem(t(QStringLiteral("grid")));
    m_viewModeCombo->setToolTip(t(QStringLiteral("view_mode")));
    filterLay->addWidget(m_viewModeCombo);

    chLay->addLayout(filterLay);

    m_channelList = new QListView;
    m_chanModel = new ChannelListModel(m_epg, this);
    m_proxyModel = new FuzzyProxyModel(this);
    m_proxyModel->setMatchRole(ChannelNameRole);
    m_proxyModel->setSourceModel(m_chanModel);
    m_channelList->setModel(m_proxyModel);
    m_channelList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_channelList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_channelList->setTextElideMode(Qt::ElideRight);
    m_channelList->setUniformItemSizes(false);
    m_channelDelegate = new ChannelItemDelegate(m_channelList);
    m_channelDelegate->setAccentColor(QColor(m_theme.accent));
    m_channelList->setItemDelegate(m_channelDelegate);
    m_channelList->setAlternatingRowColors(false);
    m_channelList->setSpacing(1);
    m_channelList->setIconSize(QSize(26, 26));
    m_channelList->setContextMenuPolicy(Qt::CustomContextMenu);
    chLay->addWidget(m_channelList, 1);

    innerSplit->addWidget(chPanel);
    innerSplit->setSizes({190, 420});
    lay->addWidget(innerSplit, 1);

    // Connections
    connect(m_sourceCombo,      &QComboBox::currentIndexChanged, this, &MainWindow::onSourceChanged);
    connect(m_typeTab,          &QTabWidget::currentChanged,     this, &MainWindow::onStreamTypeChanged);
    connect(m_categoryList,     &QListView::clicked,             this, &MainWindow::onCategorySelected);
    connect(m_channelList,      &QListView::clicked,             this, &MainWindow::onChannelSelected);
    connect(m_channelList,      &QListView::doubleClicked,       this, &MainWindow::onChannelDoubleClicked);
    connect(m_searchEdit,       &QLineEdit::textChanged,         this, &MainWindow::onSearchTextChanged);
    connect(m_viewModeCombo,    &QComboBox::currentIndexChanged, this, &MainWindow::onViewModeChanged);
    connect(m_refreshSourceBtn, &QToolButton::clicked,           this, &MainWindow::onRefreshSource);
    connect(m_addSourceBtn,     &QToolButton::clicked,           this, &MainWindow::onAddSource);
    connect(m_editSourceBtn,    &QToolButton::clicked,           this, &MainWindow::onEditSource);
    connect(m_delSourceBtn,     &QToolButton::clicked,           this, &MainWindow::onRemoveSource);
    connect(m_catSortBtn,       &QToolButton::clicked,           this, &MainWindow::onCycleCategorySort);
    connect(m_chanSortBtn,      &QToolButton::clicked,           this, &MainWindow::onCycleChannelSort);

    // Context menu for multi-view routing & favorite toggle
    connect(m_channelList, &QListView::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QModelIndex proxyIdx = m_channelList->indexAt(pos);
        if (!proxyIdx.isValid()) return;
        const QModelIndex srcIdx = m_proxyModel->mapToSource(proxyIdx);
        const Channel *chPtr = m_chanModel->channelAt(srcIdx.row());
        if (!chPtr) return;
        const Channel ch = *chPtr;

        QMenu menu(this);
        auto *mvMenu = menu.addMenu(Icons::gridView(m_theme.iconDefault), t(QStringLiteral("send_to_multiview")));

        for (int i = 0; i < 4; ++i) {
            auto *action = mvMenu->addAction(t(QStringLiteral("screen_n")).arg(i + 1));
            connect(action, &QAction::triggered, this, [this, ch, i]() {
                if (ch.streamUrl.isEmpty()) return;
                if (!m_multiViewMode) onOpenMultiView();
                if (!m_multiViewWidget) return;

                m_multiViewRetryDelay[i] = 2;
                m_multiViewWidget->player(i)->play(ch.streamUrl, ch.httpUserAgent, ch.httpReferrer);
                m_multiViewChannels[i] = ch;
                m_multiViewWidget->setCellTitle(i, ch.name);
                m_multiViewWidget->setActiveIndex(i);
            });
        }
        menu.exec(m_channelList->mapToGlobal(pos));
    });

    updateSortButtons();
}

void MainWindow::setupPlayerPanel()
{
    m_playerPanel = new QWidget;
    m_playerPanel->setMouseTracking(true);
    m_playerPanel->installEventFilter(this);

    auto *lay = new QVBoxLayout(m_playerPanel);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    try {
        m_mpv = new MpvWidget;
        applyMpvConfigTo(m_mpv);
        m_mpv->setMouseTracking(true);
        m_mpv->installEventFilter(this);
        connect(m_mpv, &MpvWidget::doubleClicked, this, [this]() {
            if (m_pipMode)
                onTogglePip();
            else
                toggleFullScreen();
        });
    } catch (const std::exception &e) {
        QMessageBox::critical(this, t(QStringLiteral("critical_error")),
                              t(QStringLiteral("player_init_error")).arg(QString::fromUtf8(e.what())));
        m_mpv = nullptr;
    }

    m_playerStack = new QStackedWidget;

    if (m_mpv) {
        m_playerStack->addWidget(m_mpv);
        connectActiveMpvSignals();
    } else {
        auto *errLbl = new QLabel(t(QStringLiteral("player_load_failed")));
        errLbl->setAlignment(Qt::AlignCenter);
        errLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 16px; font-weight: bold;").arg(m_theme.error));
        m_playerStack->addWidget(errLbl);
    }

    // Empty / Welcome state page shown until a stream begins playing
    m_emptyStatePage = new QWidget;
    auto *emptyLay = new QVBoxLayout(m_emptyStatePage);
    emptyLay->setAlignment(Qt::AlignCenter);
    emptyLay->setSpacing(12);

    auto *logoLbl = new QLabel;
    logoLbl->setAlignment(Qt::AlignCenter);
    logoLbl->setPixmap(QIcon(QStringLiteral(":/logo_concept1.svg")).pixmap(84, 84));
    emptyLay->addWidget(logoLbl);

    m_emptyStateTitle = new QLabel(t(QStringLiteral("empty_welcome_title")));
    m_emptyStateTitle->setAlignment(Qt::AlignCenter);
    emptyLay->addWidget(m_emptyStateTitle);

    m_emptyStateSub = new QLabel(t(QStringLiteral("empty_welcome_subtitle")));
    m_emptyStateSub->setAlignment(Qt::AlignCenter);
    m_emptyStateSub->setWordWrap(true);
    m_emptyStateSub->setMaximumWidth(420);
    emptyLay->addWidget(m_emptyStateSub);

    m_emptyAddBtn = new QPushButton(t(QStringLiteral("add_source")));
    m_emptyAddBtn->setObjectName(QStringLiteral("primaryBtn"));
    m_emptyAddBtn->setCursor(Qt::PointingHandCursor);
    m_emptyAddBtn->setFixedHeight(38);
    m_emptyAddBtn->setStyleSheet(QStringLiteral("padding: 8px 24px; border-radius: 8px;"));
    connect(m_emptyAddBtn, &QPushButton::clicked, this, &MainWindow::onAddSource);
    emptyLay->addWidget(m_emptyAddBtn, 0, Qt::AlignCenter);

    m_playerStack->addWidget(m_emptyStatePage);
    if (m_mpv)
        m_playerStack->setCurrentWidget(m_emptyStatePage);

    lay->addWidget(m_playerStack, 1);

    // Floating buffering indicator pill
    m_bufferingOverlay = new QLabel(t(QStringLiteral("buffering")), m_playerPanel);
    m_bufferingOverlay->setAlignment(Qt::AlignCenter);
    m_bufferingOverlay->setStyleSheet(QStringLiteral(
        "background: rgba(0, 0, 0, 0.72); color: #FFFFFF; border-radius: 14px; "
        "padding: 6px 16px; font-size: 12px; font-weight: 600;"));
    m_bufferingOverlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_bufferingOverlay->setVisible(false);

    // EPG panel
    m_epgPanel = new QWidget;
    m_epgPanel->setObjectName(QStringLiteral("epgPanel"));
    auto *epgLay = new QVBoxLayout(m_epgPanel);
    epgLay->setContentsMargins(16, 8, 16, 8);
    epgLay->setSpacing(4);

    m_epgCurrentLabel = new QLabel;
    m_epgNextLabel = new QLabel;
    m_epgProgress = new QProgressBar;
    m_epgProgress->setTextVisible(false);
    m_epgProgress->setFixedHeight(4);
    m_epgProgress->setVisible(false);

    epgLay->addWidget(m_epgCurrentLabel);
    epgLay->addWidget(m_epgProgress);
    epgLay->addWidget(m_epgNextLabel);
    lay->addWidget(m_epgPanel);

    setupControlBar();

    m_epgPanel->setVisible(false); // Shown automatically once a channel/item is selected
    setupTrayIcon();
    updateEmptyState();
}

void MainWindow::setupControlBar()
{
    if (!m_mpv) return;

    m_controlBar = new QWidget;
    m_controlBar->setObjectName(QStringLiteral("controlBar"));
    m_controlBar->setFixedHeight(48);

    auto *lay = new QHBoxLayout(m_controlBar);
    lay->setContentsMargins(10, 4, 10, 4);
    lay->setSpacing(6);

    const QSize iconSz(18, 18);
    auto makeBtn = [&](const QIcon &icon, const QString &tip, int w = 32) {
        auto *btn = new QToolButton;
        btn->setIcon(icon);
        btn->setIconSize(iconSz);
        btn->setToolTip(tip);
        btn->setFixedSize(w, 32);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    auto makeSep = [this]() {
        auto *sep = new QFrame(m_controlBar);
        sep->setFrameShape(QFrame::VLine);
        sep->setFixedWidth(1);
        sep->setFixedHeight(22);
        return sep;
    };

    // ── Playback group ──
    m_prevChBtn      = makeBtn(Icons::skipPrevious(m_theme.iconDefault), t(QStringLiteral("prev_channel")), 30);
    m_skipBackBtn    = makeBtn(Icons::rewind(m_theme.iconDefault),       t(QStringLiteral("back_10s")), 30);
    m_playPauseBtn   = makeBtn(Icons::play(m_theme.iconAccent),          t(QStringLiteral("play_pause")), 36);
    m_skipFwdBtn     = makeBtn(Icons::fastForward(m_theme.iconDefault),  t(QStringLiteral("forward_10s")), 30);
    m_recordBtn      = makeBtn(Icons::record(m_theme.iconRecord),        t(QStringLiteral("start_recording")), 30);
    m_recordPauseBtn = makeBtn(Icons::pause(m_theme.iconDefault),        t(QStringLiteral("pause_recording")), 30);
    m_recordStopBtn  = makeBtn(Icons::stop(m_theme.iconError),           t(QStringLiteral("stop_recording")), 30);
    m_recordPauseBtn->setVisible(false);
    m_recordStopBtn->setVisible(false);
    m_nextChBtn      = makeBtn(Icons::skipNext(m_theme.iconDefault),     t(QStringLiteral("next_channel")), 30);

    // ── Seek + time ──
    m_seekSlider = new QSlider(Qt::Horizontal);
    m_seekSlider->setRange(0, 1000);

    m_timeLabel = new QLabel(QStringLiteral("0:00 / 0:00"));
    m_timeLabel->setAlignment(Qt::AlignCenter);

    m_liveLabel = new QLabel(t(QStringLiteral("live_badge")));
    m_liveLabel->setAlignment(Qt::AlignCenter);
    m_liveLabel->setVisible(false);

    // ── Volume group (clickable mute button + 0-200 softvol slider) ──
    m_volIcon = makeBtn(Icons::volumeUp(m_theme.iconMuted), t(QStringLiteral("mute_unmute")), 28);
    m_volIcon->setIconSize(QSize(16, 16));

    const int initVol = m_config.statePersistence ? qBound(0, m_config.volume, 200) : 100;
    m_volumeBeforeMute = initVol > 0 ? initVol : 100;

    m_volumeSlider = new QSlider(Qt::Horizontal);
    m_volumeSlider->setRange(0, 200);
    m_volumeSlider->setValue(initVol);
    m_volumeSlider->setFixedWidth(84);
    m_volumeSlider->setToolTip(t(QStringLiteral("volume_status")).arg(initVol));

    // ── Track / tools group ──
    m_audioBtn = makeBtn(Icons::audioTrack(m_theme.iconDefault),    t(QStringLiteral("select_audio")), 32);
    m_subBtn   = makeBtn(Icons::closedCaption(m_theme.iconDefault), t(QStringLiteral("select_subtitle")), 32);
    m_infoBtn  = makeBtn(Icons::info(m_theme.iconDefault),          t(QStringLiteral("media_info")), 28);

    m_speedCombo = new QComboBox;
    m_speedCombo->addItems({QStringLiteral("0.5x"), QStringLiteral("0.75x"),
                            QStringLiteral("1x"),   QStringLiteral("1.25x"),
                            QStringLiteral("1.5x"), QStringLiteral("2x")});
    m_speedCombo->setCurrentIndex(2);
    m_speedCombo->setFixedWidth(74);
    m_speedCombo->setStyleSheet(QStringLiteral(
        "QComboBox { padding: 4px 20px 4px 8px; }"));
    m_speedCombo->setToolTip(t(QStringLiteral("playback_speed")));

    // ── Utility group ──
    m_favoriteBtn   = makeBtn(Icons::starOutline(m_theme.iconDefault),      t(QStringLiteral("toggle_favorite")), 32);
    m_multiViewBtn  = makeBtn(Icons::gridView(m_theme.iconDefault),         t(QStringLiteral("multi_view")), 32);
    m_multiViewBtn->setCheckable(true);
    m_epgToggleBtn  = makeBtn(Icons::tvGuide(m_theme.iconDefault),          t(QStringLiteral("epg_toggle")), 32);
    m_pipBtn        = makeBtn(Icons::pictureInPicture(m_theme.iconDefault), t(QStringLiteral("pip")), 32);
    m_fullscreenBtn = makeBtn(Icons::fullscreen(m_theme.iconDefault),       t(QStringLiteral("fullscreen")), 32);

    // ── Layout ──
    lay->addWidget(m_prevChBtn);
    lay->addWidget(m_skipBackBtn);
    lay->addWidget(m_playPauseBtn);
    lay->addWidget(m_skipFwdBtn);
    lay->addWidget(m_nextChBtn);
    lay->addWidget(makeSep());

    lay->addWidget(m_seekSlider, 1);
    lay->addWidget(m_liveLabel);
    lay->addWidget(m_timeLabel);
    lay->addWidget(makeSep());

    lay->addWidget(m_volIcon);
    lay->addWidget(m_volumeSlider);
    lay->addWidget(makeSep());

    lay->addWidget(m_audioBtn);
    lay->addWidget(m_subBtn);
    lay->addWidget(m_speedCombo);
    lay->addWidget(makeSep());

    lay->addWidget(m_recordBtn);
    lay->addWidget(m_recordPauseBtn);
    lay->addWidget(m_recordStopBtn);
    lay->addWidget(m_infoBtn);
    lay->addWidget(m_favoriteBtn);
    lay->addWidget(m_multiViewBtn);
    lay->addWidget(m_epgToggleBtn);
    lay->addWidget(m_pipBtn);
    lay->addWidget(m_fullscreenBtn);

    auto *playerLay = static_cast<QVBoxLayout *>(m_playerPanel->layout());
    playerLay->addWidget(m_controlBar);

    // Connections
    connect(m_prevChBtn,      &QToolButton::clicked,        this, &MainWindow::onPrevChannel);
    connect(m_skipBackBtn,    &QToolButton::clicked,        this, &MainWindow::onSkipBack);
    connect(m_playPauseBtn,   &QToolButton::clicked,        this, &MainWindow::onPlayPause);
    connect(m_skipFwdBtn,     &QToolButton::clicked,        this, &MainWindow::onSkipForward);
    connect(m_nextChBtn,      &QToolButton::clicked,        this, &MainWindow::onNextChannel);
    connect(m_volIcon,        &QToolButton::clicked,        this, &MainWindow::onToggleMute);
    connect(m_volumeSlider,   &QSlider::valueChanged,       this, &MainWindow::onVolumeChanged);
    connect(m_seekSlider,     &QSlider::sliderPressed,      this, [this]{ m_seeking = true; });
    connect(m_seekSlider,     &QSlider::sliderReleased,     this, [this]{
        m_seeking = false;
        if (MpvWidget *mpv = activeMpv())
            mpv->seek(m_seekSlider->value() / 1000.0 * mpv->duration());
    });
    connect(m_audioBtn,       &QToolButton::clicked,        this, &MainWindow::onShowAudioMenu);
    connect(m_subBtn,         &QToolButton::clicked,        this, &MainWindow::onShowSubMenu);
    connect(m_infoBtn,        &QToolButton::clicked,        this, &MainWindow::onShowMediaInfo);
    connect(m_favoriteBtn,    &QToolButton::clicked,        this, &MainWindow::onToggleFavorite);
    connect(m_multiViewBtn,   &QToolButton::clicked,        this, &MainWindow::onOpenMultiView);
    connect(m_recordBtn,      &QToolButton::clicked,        this, &MainWindow::onToggleRecord);
    connect(m_recordPauseBtn, &QToolButton::clicked,        this, &MainWindow::onRecordPauseResume);
    connect(m_recordStopBtn,  &QToolButton::clicked,        this, &MainWindow::onRecordStop);
    connect(m_epgToggleBtn,   &QToolButton::clicked,        this, &MainWindow::onToggleEpg);
    connect(m_pipBtn,         &QToolButton::clicked,        this, &MainWindow::onTogglePip);
    connect(m_fullscreenBtn,  &QToolButton::clicked,        this, &MainWindow::toggleFullScreen);
    connect(m_speedCombo,     &QComboBox::currentIndexChanged, this, &MainWindow::onSpeedChanged);

    m_mpv->setVolume(initVol);
    updateVolumeIcon(initVol);
}

void MainWindow::setupMenuBar()
{
    auto *fileMenu = menuBar()->addMenu(t(QStringLiteral("menu_file")));
    fileMenu->addAction(t(QStringLiteral("menu_refresh_playlist")), this, &MainWindow::onRefreshSource);
    fileMenu->addSeparator();
    fileMenu->addAction(t(QStringLiteral("menu_add_source")),    this, &MainWindow::onAddSource);
    fileMenu->addAction(t(QStringLiteral("menu_edit_source")),   this, &MainWindow::onEditSource);
    fileMenu->addAction(t(QStringLiteral("menu_delete_source")), this, &MainWindow::onRemoveSource);
    fileMenu->addSeparator();
    fileMenu->addAction(t(QStringLiteral("exit")), this, [this]() {
        m_forceQuit = true;
        close();
    });

    auto *viewMenu = menuBar()->addMenu(t(QStringLiteral("menu_view")));
    viewMenu->addAction(t(QStringLiteral("menu_fullscreen")), this, &MainWindow::toggleFullScreen);
    viewMenu->addAction(t(QStringLiteral("menu_epg_toggle")), this, &MainWindow::onToggleEpg);
    viewMenu->addAction(t(QStringLiteral("menu_pip")),        this, &MainWindow::onTogglePip);

    auto *settingsMenu = menuBar()->addMenu(t(QStringLiteral("menu_settings")));
    settingsMenu->addAction(t(QStringLiteral("menu_preferences")), this, &MainWindow::onOpenSettings);

    auto *helpMenu = menuBar()->addMenu(t(QStringLiteral("menu_help")));
    helpMenu->addAction(t(QStringLiteral("menu_shortcuts")), this, [this]() {
        QMessageBox::information(this, t(QStringLiteral("menu_shortcuts")),
                                 t(QStringLiteral("shortcuts_body")));
    });
    helpMenu->addSeparator();
    helpMenu->addAction(t(QStringLiteral("menu_about")), this, [this]() {
        const QString ver = QCoreApplication::applicationVersion().isEmpty()
            ? QStringLiteral("1.3.5")
            : QCoreApplication::applicationVersion();
        QMessageBox::about(this, QStringLiteral("Vibestreamer"),
            QStringLiteral("Vibestreamer v%1\nC++17 · Qt6 · libmpv").arg(ver));
    });
}

void MainWindow::setupShortcuts()
{
    // Clear existing shortcuts so changes from Settings apply immediately without duplicates
    for (QShortcut *s : m_shortcuts) {
        if (s) s->deleteLater();
    }
    m_shortcuts.clear();

    if (!m_mpv) return;

    auto addSc = [this](const QString &keyStr, bool blockWhenEditing, auto fn) {
        if (keyStr.trimmed().isEmpty()) return;
        auto *s = new QShortcut(QKeySequence::fromString(keyStr), this);
        m_shortcuts.append(s);
        connect(s, &QShortcut::activated, this, [this, blockWhenEditing, fn]() {
            if (blockWhenEditing && isTextInputFocused())
                return;
            fn();
        });
    };

    // Function/system shortcuts
    addSc(m_config.shortcuts.value(QStringLiteral("fullscreen")), false, [this]() { toggleFullScreen(); });
#if defined(Q_OS_MACOS)
    addSc(QStringLiteral("Ctrl+Meta+F"), false, [this]() { toggleFullScreen(); });
#endif
    addSc(m_config.shortcuts.value(QStringLiteral("refresh_playlist")), false, [this]() { onRefreshSource(); });
    addSc(QStringLiteral("Esc"), false, [this]() {
        if (isFullScreen()) toggleFullScreen();
        else if (m_pipMode) onTogglePip();
    });

    // Playback & navigation shortcuts — all blocked while typing in search/input fields!
    addSc(m_config.shortcuts.value(QStringLiteral("play_pause")), true, [this]() { onPlayPause(); });
    addSc(m_config.shortcuts.value(QStringLiteral("mute")),       true, [this]() { onToggleMute(); });
    addSc(QStringLiteral("Right"),                                true, [this]() { onSkipForward(); });
    addSc(QStringLiteral("Left"),                                 true, [this]() { onSkipBack(); });
    addSc(m_config.shortcuts.value(QStringLiteral("vol_up")),     true, [this]() {
        if (m_volumeSlider) m_volumeSlider->setValue(qMin(200, m_volumeSlider->value() + 5));
    });
    addSc(m_config.shortcuts.value(QStringLiteral("vol_down")),   true, [this]() {
        if (m_volumeSlider) m_volumeSlider->setValue(qMax(0, m_volumeSlider->value() - 5));
    });
    addSc(m_config.shortcuts.value(QStringLiteral("favorite")),   true, [this]() { onToggleFavorite(); });
    addSc(m_config.shortcuts.value(QStringLiteral("ch_next")),    true, [this]() { onNextChannel(); });
    addSc(m_config.shortcuts.value(QStringLiteral("ch_prev")),    true, [this]() { onPrevChannel(); });
    addSc(m_config.shortcuts.value(QStringLiteral("info")),       true, [this]() { onShowMediaInfo(); });
    addSc(m_config.shortcuts.value(QStringLiteral("audio")),      true, [this]() { onShowAudioMenu(); });
    addSc(m_config.shortcuts.value(QStringLiteral("subs")),       true, [this]() { onShowSubMenu(); });
}

void MainWindow::setupTrayIcon()
{
    m_trayIcon = new QSystemTrayIcon(this);
    m_trayIcon->setIcon(QIcon(QStringLiteral(":/logo_concept1.svg")));
    m_trayIcon->setToolTip(QStringLiteral("Vibestreamer"));

    auto *trayMenu = new QMenu(this);

    auto *toggleAct = new QAction(t(QStringLiteral("show_hide_interface")), trayMenu);
    connect(toggleAct, &QAction::triggered, this, [this]() {
        if (isVisible()) hide();
        else { showNormal(); raise(); activateWindow(); }
    });

    auto *muteAct = new QAction(t(QStringLiteral("mute_unmute")), trayMenu);
    connect(muteAct, &QAction::triggered, this, &MainWindow::onToggleMute);

    auto *quitAct = new QAction(t(QStringLiteral("exit")), trayMenu);
    connect(quitAct, &QAction::triggered, this, [this]() {
        m_forceQuit = true;
        close();
    });

    trayMenu->addAction(toggleAct);
    trayMenu->addAction(muteAct);
    trayMenu->addSeparator();
    trayMenu->addAction(quitAct);

    m_trayIcon->setContextMenu(trayMenu);
    m_trayIcon->setVisible(m_config.minimizeToTray);

    connect(m_trayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            if (isVisible()) hide();
            else { showNormal(); raise(); activateWindow(); }
        }
    });
}

void MainWindow::updateEmptyState()
{
    if (!m_emptyStatePage) return;
    const bool hasSources = !m_config.sources.isEmpty();
    if (m_emptyStateTitle) {
        m_emptyStateTitle->setText(hasSources
            ? t(QStringLiteral("empty_select_channel_title"))
            : t(QStringLiteral("empty_welcome_title")));
    }
    if (m_emptyStateSub) {
        m_emptyStateSub->setText(hasSources
            ? t(QStringLiteral("empty_select_channel_subtitle"))
            : t(QStringLiteral("empty_welcome_subtitle")));
    }
    if (m_emptyAddBtn)
        m_emptyAddBtn->setVisible(!hasSources);
}

void MainWindow::retranslateUi()
{
    applyLayoutDirection();

    if (m_typeTab) {
        m_typeTab->setTabText(0, t(QStringLiteral("tab_live")));
        m_typeTab->setTabText(1, t(QStringLiteral("tab_movies")));
        m_typeTab->setTabText(2, t(QStringLiteral("tab_series")));
    }

    if (m_addSourceBtn)  m_addSourceBtn->setToolTip(t(QStringLiteral("add_source")));
    if (m_editSourceBtn) m_editSourceBtn->setToolTip(t(QStringLiteral("edit_source")));
    if (m_delSourceBtn)  m_delSourceBtn->setToolTip(t(QStringLiteral("delete_source")));
    updateRefreshTooltip();

    if (m_categoryHeaderLabel) m_categoryHeaderLabel->setText(t(QStringLiteral("categories")));
    if (m_channelHeaderLabel)  m_channelHeaderLabel->setText(t(QStringLiteral("channels")));
    if (m_searchEdit)          m_searchEdit->setPlaceholderText(t(QStringLiteral("search_channel")));
    updateSortButtons();

    if (m_viewModeCombo) {
        const int mode = m_viewModeCombo->currentIndex();
        m_viewModeCombo->setItemText(0, t(QStringLiteral("list")));
        m_viewModeCombo->setItemText(1, t(QStringLiteral("grid")));
        m_viewModeCombo->setToolTip(t(QStringLiteral("view_mode")));
        m_viewModeCombo->setCurrentIndex(mode);
    }

    if (m_liveLabel)        m_liveLabel->setText(t(QStringLiteral("live_badge")));
    if (m_bufferingOverlay) m_bufferingOverlay->setText(t(QStringLiteral("buffering")));
    if (m_emptyAddBtn)      m_emptyAddBtn->setText(t(QStringLiteral("add_source")));
    updateEmptyState();

    if (m_prevChBtn)    m_prevChBtn->setToolTip(t(QStringLiteral("prev_channel")));
    if (m_skipBackBtn)  m_skipBackBtn->setToolTip(t(QStringLiteral("back_10s")));
    if (m_playPauseBtn) m_playPauseBtn->setToolTip(t(QStringLiteral("play_pause")));
    if (m_skipFwdBtn)   m_skipFwdBtn->setToolTip(t(QStringLiteral("forward_10s")));
    if (m_nextChBtn)    m_nextChBtn->setToolTip(t(QStringLiteral("next_channel")));
    if (m_volIcon)      m_volIcon->setToolTip(t(QStringLiteral("mute_unmute")));
    if (m_volumeSlider) m_volumeSlider->setToolTip(t(QStringLiteral("volume_status")).arg(m_volumeSlider->value()));
    if (m_audioBtn)     m_audioBtn->setToolTip(t(QStringLiteral("select_audio")));
    if (m_subBtn)       m_subBtn->setToolTip(t(QStringLiteral("select_subtitle")));
    if (m_infoBtn)      m_infoBtn->setToolTip(t(QStringLiteral("media_info")));
    if (m_speedCombo)   m_speedCombo->setToolTip(t(QStringLiteral("playback_speed")));
    if (m_favoriteBtn)  m_favoriteBtn->setToolTip(t(QStringLiteral("toggle_favorite")));
    if (m_multiViewBtn) m_multiViewBtn->setToolTip(t(QStringLiteral("multi_view")));
    if (m_epgToggleBtn) m_epgToggleBtn->setToolTip(t(QStringLiteral("epg_toggle")));
    if (m_pipBtn)       m_pipBtn->setToolTip(t(QStringLiteral("pip")));
    if (m_fullscreenBtn) m_fullscreenBtn->setToolTip(t(QStringLiteral("fullscreen")));
    if (m_recordBtn) {
        m_recordBtn->setToolTip(m_isRecording
            ? t(QStringLiteral("recording_in_progress"))
            : t(QStringLiteral("start_recording")));
    }
    if (m_recordPauseBtn) {
        m_recordPauseBtn->setToolTip(m_recordPaused
            ? t(QStringLiteral("resume_recording"))
            : t(QStringLiteral("pause_recording")));
    }
    if (m_recordStopBtn) m_recordStopBtn->setToolTip(t(QStringLiteral("stop_recording")));

    if (m_catModel) {
        for (int i = 0; i < m_catModel->rowCount(); ++i) {
            auto *item = m_catModel->item(i);
            if (!item) continue;
            const QString key = item->data(Qt::UserRole).toString();
            if (key == QStringLiteral("__FAVORITES__"))
                item->setText(t(QStringLiteral("favorites")));
            else if (key.isEmpty())
                item->setText(t(QStringLiteral("all")));
        }
    }

    // Refresh EPG/info panel text in new language
    if (!m_currentChannel.name.isEmpty()) {
        if (m_currentChannel.streamType == StreamType::Live)
            updateEpgPanel(m_currentChannel);
        else
            updateInfoPanel(m_currentChannel);
    }

    menuBar()->clear();
    setupMenuBar();

    if (m_trayIcon) {
        m_trayIcon->setToolTip(QStringLiteral("Vibestreamer"));
        if (auto *oldMenu = m_trayIcon->contextMenu())
            oldMenu->deleteLater();

        auto *trayMenu = new QMenu(this);
        auto *toggleAct = new QAction(t(QStringLiteral("show_hide_interface")), trayMenu);
        connect(toggleAct, &QAction::triggered, this, [this]() {
            if (isVisible()) hide();
            else { showNormal(); raise(); activateWindow(); }
        });

        auto *muteAct = new QAction(t(QStringLiteral("mute_unmute")), trayMenu);
        connect(muteAct, &QAction::triggered, this, &MainWindow::onToggleMute);

        auto *quitAct = new QAction(t(QStringLiteral("exit")), trayMenu);
        connect(quitAct, &QAction::triggered, this, [this]() {
            m_forceQuit = true;
            close();
        });

        trayMenu->addAction(toggleAct);
        trayMenu->addAction(muteAct);
        trayMenu->addSeparator();
        trayMenu->addAction(quitAct);
        m_trayIcon->setContextMenu(trayMenu);
    }
}
