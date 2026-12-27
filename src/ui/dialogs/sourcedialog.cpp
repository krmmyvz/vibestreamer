#include "sourcedialog.h"
#include "localization.h"
#include "security.h"
#include "xtreamclient.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

SourceDialog::SourceDialog(QWidget *parent)
    : QDialog(parent)
{
    buildUi(nullptr);
}

SourceDialog::SourceDialog(const Source &source, QWidget *parent)
    : QDialog(parent)
    , m_sourceId(source.id)
    , m_lastUpdated(source.lastUpdated)
    , m_categorySortOrder(source.categorySortOrder)
    , m_channelSortOrder(source.channelSortOrder)
{
    buildUi(&source);
}

QString SourceDialog::t(const QString &key) const
{
    return I18n::instance().get(key);
}

void SourceDialog::buildUi(const Source *existing)
{
    setWindowTitle(existing ? t(QStringLiteral("src_edit_title"))
                            : t(QStringLiteral("src_add_title")));
    setMinimumWidth(450);

    auto *lay = new QVBoxLayout(this);

    // Name
    auto *nameForm = new QFormLayout;
    m_nameEdit = new QLineEdit;
    m_nameEdit->setPlaceholderText(QStringLiteral("My IPTV"));
    nameForm->addRow(t(QStringLiteral("src_name")), m_nameEdit);
    lay->addLayout(nameForm);

    // Type selection
    auto *typeBox = new QGroupBox(t(QStringLiteral("src_type")));
    auto *typeRow = new QHBoxLayout(typeBox);
    m_xtreamRadio = new QRadioButton(QStringLiteral("Xtream Codes"));
    m_m3uRadio    = new QRadioButton(QStringLiteral("M3U / M3U8 URL"));
    m_xtreamRadio->setChecked(true);
    typeRow->addWidget(m_xtreamRadio);
    typeRow->addWidget(m_m3uRadio);
    lay->addWidget(typeBox);

    // Stacked pages
    m_stack = new QStackedWidget;

    // Page 0: Xtream
    auto *xtreamPage = new QWidget;
    auto *xf         = new QFormLayout(xtreamPage);
    m_serverEdit = new QLineEdit; m_serverEdit->setPlaceholderText(QStringLiteral("http://server.com:8080"));
    m_userEdit   = new QLineEdit;
    m_passEdit   = new QLineEdit; m_passEdit->setEchoMode(QLineEdit::Password);
    xf->addRow(t(QStringLiteral("src_server_url")), m_serverEdit);
    xf->addRow(t(QStringLiteral("src_username")),   m_userEdit);
    xf->addRow(t(QStringLiteral("src_password")),   m_passEdit);
    auto *testBtn = new QPushButton(t(QStringLiteral("src_test_connection")));
    xf->addRow(QString{}, testBtn);
    m_stack->addWidget(xtreamPage);

    // Page 1: M3U (URL or local file)
    auto *m3uPage = new QWidget;
    auto *mf      = new QFormLayout(m3uPage);
    auto *m3uRow  = new QHBoxLayout;
    m_m3uEdit = new QLineEdit;
    m_m3uEdit->setPlaceholderText(t(QStringLiteral("src_m3u_placeholder")));
    auto *browseBtn = new QPushButton(t(QStringLiteral("src_browse")));
    browseBtn->setFixedWidth(84);
    m3uRow->addWidget(m_m3uEdit);
    m3uRow->addWidget(browseBtn);
    mf->addRow(t(QStringLiteral("src_m3u_label")), m3uRow);
    m_stack->addWidget(m3uPage);

    lay->addWidget(m_stack);

    // Common: EPG & Auto-update
    auto *commonForm = new QFormLayout;
    m_epgEdit = new QLineEdit; m_epgEdit->setPlaceholderText(t(QStringLiteral("src_epg_placeholder")));
    commonForm->addRow(QStringLiteral("EPG URL:"), m_epgEdit);

    m_autoUpdateCombo = new QComboBox;
    m_autoUpdateCombo->addItem(t(QStringLiteral("src_update_off")), 0);
    m_autoUpdateCombo->addItem(t(QStringLiteral("src_update_1h")), 1);
    m_autoUpdateCombo->addItem(t(QStringLiteral("src_update_4h")), 4);
    m_autoUpdateCombo->addItem(t(QStringLiteral("src_update_12h")), 12);
    m_autoUpdateCombo->addItem(t(QStringLiteral("src_update_24h")), 24);
    m_autoUpdateCombo->addItem(t(QStringLiteral("src_update_168h")), 168);
    commonForm->addRow(t(QStringLiteral("src_auto_update")), m_autoUpdateCombo);

    auto *updateHint = new QLabel(t(QStringLiteral("src_update_hint")));
    updateHint->setWordWrap(true);
    updateHint->setStyleSheet(QStringLiteral("font-size: 11px; opacity: 0.72;"));
    commonForm->addRow(QString{}, updateHint);

    if (existing) {
        const QString tsText = existing->lastUpdated > 0
            ? QDateTime::fromSecsSinceEpoch(existing->lastUpdated).toLocalTime()
                  .toString(QStringLiteral("yyyy-MM-dd HH:mm"))
            : t(QStringLiteral("never_updated"));
        m_lastUpdatedLabel = new QLabel(tsText);
        m_lastUpdatedLabel->setStyleSheet(QStringLiteral("font-size: 12px; opacity: 0.85;"));
        commonForm->addRow(t(QStringLiteral("last_updated_label")), m_lastUpdatedLabel);
    }

    lay->addLayout(commonForm);

    // Buttons (localized via I18n instead of OS locale)
    auto *btns = new QDialogButtonBox;
    auto *okBtn     = btns->addButton(t(QStringLiteral("ok")), QDialogButtonBox::AcceptRole);
    auto *cancelBtn = btns->addButton(t(QStringLiteral("cancel")), QDialogButtonBox::RejectRole);
    okBtn->setObjectName(QStringLiteral("primaryBtn"));
    okBtn->setDefault(true);
    lay->addWidget(btns);

    // Populate if editing
    if (existing) {
        m_nameEdit->setText(existing->name);
        m_epgEdit->setText(existing->epgUrl);
        int comboIdx = m_autoUpdateCombo->findData(existing->autoUpdateIntervalHours);
        if (comboIdx >= 0) m_autoUpdateCombo->setCurrentIndex(comboIdx);
        if (existing->sourceType == SourceType::M3U) {
            m_m3uRadio->setChecked(true);
            m_stack->setCurrentIndex(1);
            m_m3uEdit->setText(existing->m3uUrl);
        } else {
            m_serverEdit->setText(existing->serverUrl);
            m_userEdit->setText(existing->username);
            m_passEdit->setText(existing->password);
        }
    }

    connect(m_xtreamRadio, &QRadioButton::toggled, this, &SourceDialog::onTypeToggled);
    connect(browseBtn,     &QPushButton::clicked,  this, &SourceDialog::onBrowseFile);
    connect(testBtn,       &QPushButton::clicked,  this, &SourceDialog::onTestConnection);
    connect(okBtn,         &QPushButton::clicked,  this, &SourceDialog::onAcceptClicked);
    connect(cancelBtn,     &QPushButton::clicked,  this, &QDialog::reject);
}

void SourceDialog::onTypeToggled()
{
    m_stack->setCurrentIndex(m_xtreamRadio->isChecked() ? 0 : 1);
}

void SourceDialog::onBrowseFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        t(QStringLiteral("src_open_m3u")),
        QString{},
        t(QStringLiteral("src_m3u_filter"))
    );
    if (!path.isEmpty())
        m_m3uEdit->setText(QUrl::fromLocalFile(path).toString());
}

void SourceDialog::onAcceptClicked()
{
    const QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, t(QStringLiteral("src_missing_info")),
                             t(QStringLiteral("src_name_required")));
        m_nameEdit->setFocus();
        return;
    }

    if (m_xtreamRadio->isChecked()) {
        const QString server = m_serverEdit->text().trimmed();
        const QString user   = m_userEdit->text().trimmed();
        if (server.isEmpty() || user.isEmpty()) {
            QMessageBox::warning(this, t(QStringLiteral("src_missing_info")),
                                 t(QStringLiteral("src_fields_required")));
            return;
        }
        if (!Security::isSafeHttpUrl(server)) {
            QMessageBox::warning(this, t(QStringLiteral("src_error")),
                                 t(QStringLiteral("src_invalid_url")));
            m_serverEdit->setFocus();
            return;
        }
    } else {
        const QString m3u = m_m3uEdit->text().trimmed();
        if (m3u.isEmpty()) {
            QMessageBox::warning(this, t(QStringLiteral("src_missing_info")),
                                 t(QStringLiteral("src_m3u_required")));
            m_m3uEdit->setFocus();
            return;
        }
        if (!Security::isSafeHttpUrl(m3u) && !Security::isLocalM3UPath(m3u)) {
            QMessageBox::warning(this, t(QStringLiteral("src_error")),
                                 t(QStringLiteral("src_invalid_m3u")));
            m_m3uEdit->setFocus();
            return;
        }
    }

    const QString epg = m_epgEdit->text().trimmed();
    if (!epg.isEmpty()) {
        const QStringList urls = epg.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString &u : urls) {
            if (!Security::isSafeHttpUrl(u)) {
                QMessageBox::warning(this, t(QStringLiteral("src_error")),
                                     t(QStringLiteral("src_invalid_epg_url")));
                m_epgEdit->setFocus();
                return;
            }
        }
    }

    accept();
}

void SourceDialog::onTestConnection()
{
    Source src = source();
    if (src.sourceType != SourceType::Xtream) return;
    if (src.serverUrl.isEmpty() || src.username.isEmpty()) {
        QMessageBox::warning(this, t(QStringLiteral("src_missing_info")),
                             t(QStringLiteral("src_fields_required")));
        return;
    }
    auto *client = new XtreamClient(src, this);
    client->testConnection([this, client](bool ok, QString err) {
        client->deleteLater();
        if (ok)
            QMessageBox::information(this, t(QStringLiteral("src_success")),
                                     t(QStringLiteral("src_connected")));
        else
            QMessageBox::critical(this, t(QStringLiteral("src_error")),
                                  t(QStringLiteral("src_connection_error")) + err);
    });
}

Source SourceDialog::source() const
{
    Source s;
    s.id                      = m_sourceId;
    s.name                    = m_nameEdit->text().trimmed();
    s.epgUrl                  = m_epgEdit->text().trimmed();
    s.autoUpdateIntervalHours = m_autoUpdateCombo->currentData().toInt();
    s.lastUpdated             = m_lastUpdated;
    s.categorySortOrder       = m_categorySortOrder;
    s.channelSortOrder        = m_channelSortOrder;

    if (m_xtreamRadio->isChecked()) {
        s.sourceType = SourceType::Xtream;
        s.serverUrl  = m_serverEdit->text().trimmed();
        s.username   = m_userEdit->text().trimmed();
        s.password   = m_passEdit->text();
    } else {
        s.sourceType = SourceType::M3U;
        s.m3uUrl     = m_m3uEdit->text().trimmed();
    }
    return s;
}
