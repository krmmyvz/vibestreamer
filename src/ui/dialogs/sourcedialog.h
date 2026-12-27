#pragma once
#include "models.h"

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QRadioButton>
#include <QStackedWidget>

class SourceDialog : public QDialog {
    Q_OBJECT
public:
    explicit SourceDialog(QWidget *parent = nullptr);
    explicit SourceDialog(const Source &source, QWidget *parent = nullptr);

    Source source() const;

private slots:
    void onTypeToggled();
    void onTestConnection();
    void onBrowseFile();
    void onAcceptClicked();

private:
    void buildUi(const Source *existing);
    QString t(const QString &key) const;

    QLineEdit      *m_nameEdit = nullptr;
    QRadioButton   *m_xtreamRadio = nullptr;
    QRadioButton   *m_m3uRadio = nullptr;
    QStackedWidget *m_stack = nullptr;

    // Xtream fields
    QLineEdit *m_serverEdit = nullptr;
    QLineEdit *m_userEdit = nullptr;
    QLineEdit *m_passEdit = nullptr;

    // M3U fields
    QLineEdit *m_m3uEdit = nullptr;

    // Common EPG & settings
    QLineEdit *m_epgEdit = nullptr;
    QComboBox *m_autoUpdateCombo = nullptr;
    QLabel    *m_lastUpdatedLabel = nullptr;

    // Preserved fields when editing an existing source
    QString    m_sourceId;
    qint64     m_lastUpdated = 0;
    SortOrder  m_categorySortOrder = SortOrder::Provider;
    SortOrder  m_channelSortOrder  = SortOrder::Provider;
};
