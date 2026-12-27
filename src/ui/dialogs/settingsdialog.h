#pragma once
#include "config.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QMap>
#include <QPushButton>

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(const Config &config, QWidget *parent = nullptr);
    void applyTo(Config &config) const;

private slots:
    void onBrowseRecordPath();
    void onPickAccentColor();

private:
    void updateColorSwatch(const QString &hex);

    QComboBox  *m_languageCombo = nullptr;
    QComboBox  *m_hwDecodeCombo = nullptr;
    QLineEdit  *m_extraArgsEdit = nullptr;
    QLineEdit  *m_recordPathEdit = nullptr;
    QCheckBox  *m_minimizeTrayCheck = nullptr;
    QCheckBox  *m_statePersistenceCheck = nullptr;

    // Theme
    QComboBox   *m_themeModeCombo = nullptr;
    QLineEdit   *m_accentColorEdit = nullptr;
    QPushButton *m_accentSwatchBtn = nullptr;

    // Shortcuts
    QMap<QString, QKeySequenceEdit*> m_shortcutEdits;
};
