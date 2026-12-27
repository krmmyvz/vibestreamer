#include "seriesdialog.h"
#include "localization.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

SeriesDialog::SeriesDialog(const SeriesInfo &info, QWidget *parent)
    : QDialog(parent)
    , m_info(info)
{
    const auto &i18n = I18n::instance();
    setWindowTitle(info.name.isEmpty() ? i18n.get(QStringLiteral("series_episodes_title")) : info.name);
    resize(560, 480);

    auto *lay = new QVBoxLayout(this);
    lay->setSpacing(10);

    // Header info
    QString meta;
    if (!info.year.isEmpty())   meta += info.year;
    if (!info.rating.isEmpty()) meta += (meta.isEmpty() ? QString{} : QStringLiteral("  ·  ")) + QStringLiteral("★ ") + info.rating;
    if (!info.genre.isEmpty())  meta += (meta.isEmpty() ? QString{} : QStringLiteral("  ·  ")) + info.genre;

    if (!meta.isEmpty()) {
        auto *metaLbl = new QLabel(meta, this);
        metaLbl->setStyleSheet(QStringLiteral("font-weight: 600; opacity: 0.85;"));
        lay->addWidget(metaLbl);
    }

    if (!info.plot.isEmpty()) {
        m_plotLabel = new QLabel(info.plot, this);
        m_plotLabel->setWordWrap(true);
        m_plotLabel->setMaximumHeight(72);
        lay->addWidget(m_plotLabel);
    }

    // Season selector row
    auto *seasonRow = new QHBoxLayout;
    auto *seasonLbl = new QLabel(i18n.get(QStringLiteral("series_season")), this);
    m_seasonCombo = new QComboBox(this);
    for (auto it = m_info.seasons.constBegin(); it != m_info.seasons.constEnd(); ++it) {
        m_seasonCombo->addItem(
            i18n.get(QStringLiteral("series_season_n")).arg(it.key()),
            it.key());
    }
    seasonRow->addWidget(seasonLbl);
    seasonRow->addWidget(m_seasonCombo, 1);
    lay->addLayout(seasonRow);

    // Episode list
    m_episodeList = new QListWidget(this);
    m_episodeList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_episodeList->setTextElideMode(Qt::ElideRight);
    lay->addWidget(m_episodeList, 1);

    // Buttons (localized via I18n)
    auto *btns = new QDialogButtonBox(this);
    auto *playBtn   = btns->addButton(i18n.get(QStringLiteral("series_play_episode")), QDialogButtonBox::AcceptRole);
    auto *cancelBtn = btns->addButton(i18n.get(QStringLiteral("cancel")), QDialogButtonBox::RejectRole);
    playBtn->setObjectName(QStringLiteral("primaryBtn"));
    playBtn->setDefault(true);
    lay->addWidget(btns);

    connect(m_seasonCombo, &QComboBox::currentIndexChanged, this, &SeriesDialog::onSeasonChanged);
    connect(m_episodeList, &QListWidget::itemDoubleClicked, this, &SeriesDialog::onEpisodeDoubleClicked);
    connect(playBtn,       &QPushButton::clicked,           this, &SeriesDialog::onPlayClicked);
    connect(cancelBtn,     &QPushButton::clicked,           this, &QDialog::reject);

    if (m_seasonCombo->count() > 0)
        populateEpisodes(m_seasonCombo->currentData().toInt());
}

void SeriesDialog::onSeasonChanged(int index)
{
    if (index < 0) return;
    populateEpisodes(m_seasonCombo->itemData(index).toInt());
}

void SeriesDialog::populateEpisodes(int seasonNum)
{
    m_episodeList->clear();
    const auto eps = m_info.seasons.value(seasonNum);
    const auto &i18n = I18n::instance();
    for (int i = 0; i < eps.size(); ++i) {
        const SeriesEpisode &ep = eps[i];
        QString label = i18n.get(QStringLiteral("series_episode_n")).arg(ep.episodeNum);
        if (!ep.title.isEmpty())
            label += QStringLiteral(" — ") + ep.title;
        if (!ep.duration.isEmpty())
            label += QStringLiteral("  (%1)").arg(ep.duration);
        auto *item = new QListWidgetItem(label, m_episodeList);
        item->setData(Qt::UserRole, i);
        if (!ep.plot.isEmpty())
            item->setToolTip(ep.plot.left(240));
    }
    if (m_episodeList->count() > 0)
        m_episodeList->setCurrentRow(0);
}

void SeriesDialog::onEpisodeDoubleClicked(QListWidgetItem *item)
{
    if (!item) return;
    const int seasonNum = m_seasonCombo->currentData().toInt();
    const int epIdx = item->data(Qt::UserRole).toInt();
    const auto eps = m_info.seasons.value(seasonNum);
    if (epIdx >= 0 && epIdx < eps.size()) {
        m_selected = eps[epIdx];
        m_hasSelection = true;
        accept();
    }
}

void SeriesDialog::onPlayClicked()
{
    onEpisodeDoubleClicked(m_episodeList->currentItem());
}
