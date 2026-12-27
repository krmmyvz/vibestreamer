#include "settingsdialog.h"
#include "localization.h"

#include <QColor>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(const Config &config, QWidget *parent)
    : QDialog(parent)
{
    const auto &i = I18n::instance();
    setWindowTitle(i.get(QStringLiteral("pref_title")));
    setMinimumWidth(460);

    auto *mainLay = new QVBoxLayout(this);
    auto *tabs = new QTabWidget(this);
    mainLay->addWidget(tabs);

    auto *generalTab = new QWidget;
    auto *lay = new QVBoxLayout(generalTab);

    // ── Player group ──────────────────────────────────────────────────
    auto *playerGroup = new QGroupBox(i.get(QStringLiteral("pref_player")));
    auto *pf          = new QFormLayout(playerGroup);

    m_languageCombo = new QComboBox;
    m_languageCombo->addItem(QStringLiteral("Türkçe"), QStringLiteral("tr"));
    m_languageCombo->addItem(QStringLiteral("English"), QStringLiteral("en"));
    m_languageCombo->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
    m_languageCombo->addItem(QStringLiteral("Italiano"), QStringLiteral("it"));
    m_languageCombo->addItem(QStringLiteral("Français"), QStringLiteral("fr"));
    m_languageCombo->addItem(QStringLiteral("Português"), QStringLiteral("pt"));
    m_languageCombo->addItem(QStringLiteral("العربية"), QStringLiteral("ar"));
    const int langIdx = m_languageCombo->findData(config.language);
    m_languageCombo->setCurrentIndex(langIdx >= 0 ? langIdx : 0);
    pf->addRow(i.get(QStringLiteral("pref_language")), m_languageCombo);

    m_hwDecodeCombo = new QComboBox;
    const QStringList hwOptions = {
        QStringLiteral("auto-safe"),
        QStringLiteral("auto"),
        QStringLiteral("vaapi"),
        QStringLiteral("vdpau"),
        QStringLiteral("nvdec"),
        QStringLiteral("videotoolbox"),
        QStringLiteral("d3d11va"),
        QStringLiteral("no"),
    };
    m_hwDecodeCombo->addItems(hwOptions);
    m_hwDecodeCombo->setCurrentText(config.mpvHwDecode);
    pf->addRow(i.get(QStringLiteral("pref_hw_decode")), m_hwDecodeCombo);

    m_extraArgsEdit = new QLineEdit(config.mpvExtraArgs);
    m_extraArgsEdit->setPlaceholderText(QStringLiteral("key=value key2=value2 …"));
    pf->addRow(i.get(QStringLiteral("pref_extra_mpv")), m_extraArgsEdit);

    m_minimizeTrayCheck = new QCheckBox(i.get(QStringLiteral("pref_minimize_tray")));
    m_minimizeTrayCheck->setChecked(config.minimizeToTray);
    pf->addRow(m_minimizeTrayCheck);

    m_statePersistenceCheck = new QCheckBox(i.get(QStringLiteral("pref_state_persistence")));
    m_statePersistenceCheck->setChecked(config.statePersistence);
    pf->addRow(m_statePersistenceCheck);

    auto *recordPathRow = new QHBoxLayout;
    m_recordPathEdit = new QLineEdit(config.recordPath);
    m_recordPathEdit->setPlaceholderText(i.get(QStringLiteral("pref_record_path_placeholder")));
    auto *browseRecordBtn = new QPushButton(i.get(QStringLiteral("pref_browse")));
    connect(browseRecordBtn, &QPushButton::clicked, this, &SettingsDialog::onBrowseRecordPath);
    recordPathRow->addWidget(m_recordPathEdit);
    recordPathRow->addWidget(browseRecordBtn);
    pf->addRow(i.get(QStringLiteral("pref_record_path")), recordPathRow);

    lay->addWidget(playerGroup);

    // ── Theme group ───────────────────────────────────────────────────
    auto *themeGroup = new QGroupBox(i.get(QStringLiteral("pref_appearance")));
    auto *tf         = new QFormLayout(themeGroup);

    m_themeModeCombo = new QComboBox;
    m_themeModeCombo->addItem(i.get(QStringLiteral("pref_dark_theme")), 0);
    m_themeModeCombo->addItem(i.get(QStringLiteral("pref_light_theme")), 1);
    m_themeModeCombo->setCurrentIndex(config.themeMode);
    tf->addRow(i.get(QStringLiteral("pref_theme")), m_themeModeCombo);

    // Accent color picker + swatch + presets
    auto *accentCol = new QVBoxLayout;
    accentCol->setSpacing(6);

    auto *accentRow = new QHBoxLayout;
    accentRow->setSpacing(6);
    m_accentSwatchBtn = new QPushButton;
    m_accentSwatchBtn->setFixedSize(32, 32);
    m_accentSwatchBtn->setCursor(Qt::PointingHandCursor);
    m_accentSwatchBtn->setToolTip(i.get(QStringLiteral("pref_pick_color")));
    connect(m_accentSwatchBtn, &QPushButton::clicked, this, &SettingsDialog::onPickAccentColor);

    m_accentColorEdit = new QLineEdit(config.accentColor);
    m_accentColorEdit->setPlaceholderText(i.get(QStringLiteral("pref_accent_placeholder")));
    connect(m_accentColorEdit, &QLineEdit::textChanged, this, &SettingsDialog::updateColorSwatch);

    accentRow->addWidget(m_accentSwatchBtn);
    accentRow->addWidget(m_accentColorEdit, 1);
    accentCol->addLayout(accentRow);

    // Curated preset accent swatches
    auto *presetsRow = new QHBoxLayout;
    presetsRow->setSpacing(6);
    const QStringList presets = {
        QStringLiteral("#BB86FC"), // Purple (default)
        QStringLiteral("#6366F1"), // Indigo
        QStringLiteral("#03DAC6"), // Teal
        QStringLiteral("#3B82F6"), // Blue
        QStringLiteral("#EC4899"), // Pink
        QStringLiteral("#F59E0B"), // Amber
        QStringLiteral("#10B981"), // Emerald
    };
    for (const QString &hex : presets) {
        auto *chip = new QPushButton;
        chip->setFixedSize(22, 22);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setToolTip(hex);
        chip->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; border-radius: 11px; border: 1px solid rgba(128,128,128,0.4); padding: 0px; }"
            "QPushButton:hover { border: 2px solid white; }").arg(hex));
        connect(chip, &QPushButton::clicked, this, [this, hex]() {
            m_accentColorEdit->setText(hex);
        });
        presetsRow->addWidget(chip);
    }
    presetsRow->addStretch();
    accentCol->addLayout(presetsRow);

    tf->addRow(i.get(QStringLiteral("pref_accent_color")), accentCol);
    updateColorSwatch(config.accentColor);

    lay->addWidget(themeGroup);
    lay->addStretch();
    tabs->addTab(generalTab, i.get(QStringLiteral("pref_general")));

    // ── Shortcuts Tab ─────────────────────────────────────────────────
    auto *shortcutsTab = new QWidget;
    auto *scLay        = new QFormLayout(shortcutsTab);

    struct ShortcutItem { QString id; QString key; };
    const QList<ShortcutItem> scNames = {
        {QStringLiteral("play_pause"),       QStringLiteral("sc_play_pause")},
        {QStringLiteral("fullscreen"),       QStringLiteral("sc_fullscreen")},
        {QStringLiteral("mute"),             QStringLiteral("sc_mute")},
        {QStringLiteral("vol_up"),           QStringLiteral("sc_vol_up")},
        {QStringLiteral("vol_down"),         QStringLiteral("sc_vol_down")},
        {QStringLiteral("ch_next"),          QStringLiteral("sc_ch_next")},
        {QStringLiteral("ch_prev"),          QStringLiteral("sc_ch_prev")},
        {QStringLiteral("info"),             QStringLiteral("sc_info")},
        {QStringLiteral("audio"),            QStringLiteral("sc_audio")},
        {QStringLiteral("subs"),             QStringLiteral("sc_subs")},
        {QStringLiteral("favorite"),         QStringLiteral("sc_favorite")},
        {QStringLiteral("refresh_playlist"), QStringLiteral("sc_refresh_playlist")},
    };

    for (const auto &item : scNames) {
        auto *edit = new QKeySequenceEdit(shortcutsTab);
        edit->setKeySequence(QKeySequence::fromString(config.shortcuts.value(item.id)));
        m_shortcutEdits.insert(item.id, edit);
        scLay->addRow(i.get(item.key) + QStringLiteral(":"), edit);
    }
    tabs->addTab(shortcutsTab, i.get(QStringLiteral("pref_shortcuts")));

    // Buttons (localized via I18n)
    auto *btns = new QDialogButtonBox;
    auto *okBtn     = btns->addButton(i.get(QStringLiteral("ok")), QDialogButtonBox::AcceptRole);
    auto *cancelBtn = btns->addButton(i.get(QStringLiteral("cancel")), QDialogButtonBox::RejectRole);
    okBtn->setObjectName(QStringLiteral("primaryBtn"));
    okBtn->setDefault(true);
    mainLay->addWidget(btns);

    connect(okBtn,     &QPushButton::clicked, this, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
}

void SettingsDialog::updateColorSwatch(const QString &hex)
{
    if (!m_accentSwatchBtn) return;
    const QColor c(hex.trimmed());
    const QString bg = c.isValid() ? c.name() : QStringLiteral("#BB86FC");
    m_accentSwatchBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; border-radius: 6px; border: 1px solid rgba(128,128,128,0.45); padding: 0px; }").arg(bg));
}

void SettingsDialog::onPickAccentColor()
{
    const QColor initial(m_accentColorEdit->text().trimmed());
    const QColor chosen = QColorDialog::getColor(
        initial.isValid() ? initial : QColor(QStringLiteral("#BB86FC")),
        this,
        I18n::instance().get(QStringLiteral("pref_pick_color")));
    if (chosen.isValid())
        m_accentColorEdit->setText(chosen.name().toUpper());
}

void SettingsDialog::applyTo(Config &config) const
{
    config.language         = m_languageCombo->currentData().toString();
    config.mpvHwDecode      = m_hwDecodeCombo->currentText();
    config.mpvExtraArgs     = m_extraArgsEdit->text().trimmed();
    config.minimizeToTray   = m_minimizeTrayCheck->isChecked();
    config.statePersistence = m_statePersistenceCheck->isChecked();
    config.recordPath       = m_recordPathEdit->text().trimmed();
    config.themeMode        = m_themeModeCombo->currentData().toInt();

    const QString accentCandidate = m_accentColorEdit->text().trimmed();
    const QColor parsed(accentCandidate);
    config.accentColor = parsed.isValid() ? parsed.name().toUpper() : QStringLiteral("#BB86FC");

    for (auto it = m_shortcutEdits.constBegin(); it != m_shortcutEdits.constEnd(); ++it) {
        config.shortcuts.insert(it.key(), it.value()->keySequence().toString());
    }

    config.flushSave();
}

void SettingsDialog::onBrowseRecordPath()
{
    const QString dir = QFileDialog::getExistingDirectory(this,
        I18n::instance().get(QStringLiteral("pref_select_record_folder")),
        m_recordPathEdit->text());
    if (!dir.isEmpty()) {
        m_recordPathEdit->setText(dir);
    }
}
