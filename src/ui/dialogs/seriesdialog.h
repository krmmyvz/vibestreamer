#pragma once
#include "models.h"

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QListWidget>

class SeriesDialog : public QDialog {
    Q_OBJECT
public:
    explicit SeriesDialog(const SeriesInfo &info, QWidget *parent = nullptr);

    SeriesEpisode selectedEpisode() const { return m_selected; }
    bool hasSelection() const { return m_hasSelection; }

private slots:
    void onSeasonChanged(int index);
    void onEpisodeDoubleClicked(QListWidgetItem *item);
    void onPlayClicked();

private:
    void populateEpisodes(int seasonNum);

    SeriesInfo    m_info;
    QComboBox    *m_seasonCombo = nullptr;
    QListWidget  *m_episodeList = nullptr;
    QLabel       *m_plotLabel   = nullptr;
    SeriesEpisode m_selected;
    bool          m_hasSelection = false;
};
