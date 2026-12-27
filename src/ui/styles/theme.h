#pragma once
#include <QColor>
#include <QString>
#include "config.h"

// ─── Design Token System ────────────────────────────────────────────────────
// All semantic colors live here.

struct ThemeColors {
    // ── Surface ──
    QString bgWindow;          // Main window background
    QString bgPanel;           // Panel / card background
    QString bgSurface;         // Elevated surface (control bar, overlays)
    QString bgSurfaceAlpha;    // Semi-transparent surface (PiP overlay)
    QString bgInput;           // Text input background

    // ── Sidebar ──
    QString sidebarGradStart;  // Sidebar gradient top
    QString sidebarGradEnd;    // Sidebar gradient bottom
    QString sidebarBorder;     // Sidebar right border

    // ── Text ──
    QString textPrimary;       // Main body text
    QString textSecondary;     // Muted / secondary text
    QString textDimmed;        // Section header text (accessible contrast in both themes)
    QString textOnAccent;      // Text on accent-colored backgrounds

    // ── Accent ──
    QString accent;            // Primary accent color
    QString accentAlpha;       // Accent with transparency (pressed states)
    QString accentSelectedBg;  // List item selected background

    // ── Semantic ──
    QString success;           // Green / teal (add button, progress)
    QString error;             // Red (delete, error, live badge)
    QString errorAlpha;        // Red with alpha (live badge bg, recording)
    QString warning;           // Gold (favorites)

    // ── Borders & Separators ──
    QString border;            // Standard border
    QString borderSubtle;      // Very subtle border / separator
    QString separator;         // Control bar separators

    // ── Interactive ──
    QString hoverBg;           // Hover background
    QString pressedBg;         // Pressed background (uses accent alpha)

    // ── Scrollbar / Slider ──
    QString scrollBg;
    QString scrollHover;
    QString sliderGroove;

    // ── Status Bar ──
    QString statusBarBg;

    // ── EPG ──
    QString epgProgressBg;     // EPG progress bar background
    QString epgProgressChunk;  // EPG progress bar fill

    // ── Icon default color ──
    QColor iconDefault;        // Default icon tint
    QColor iconAccent;         // Accent-tinted icons (play button)
    QColor iconMuted;          // Muted icons (volume)
    QColor iconSuccess;        // Success-colored icons (add)
    QColor iconError;          // Error-colored icons (delete, record active)
    QColor iconRecord;         // Record icon default
    QColor iconFavActive;      // Favorite star when active
};

class Theme {
public:
    static QString toRgba(const QString &hex, double alpha)
    {
        QColor c(hex);
        if (!c.isValid())
            c = QColor(QStringLiteral("#BB86FC"));
        return QStringLiteral("rgba(%1,%2,%3,%4)")
            .arg(c.red()).arg(c.green()).arg(c.blue())
            .arg(alpha, 0, 'f', 2);
    }

    static ThemeColors colors(const Config &config)
    {
        const bool isLight = (config.themeMode == 1);
        const QColor accentCheck(config.accentColor);
        const QString accent = accentCheck.isValid()
            ? accentCheck.name().toUpper()
            : QStringLiteral("#BB86FC");

        ThemeColors t;
        t.accent        = accent;
        t.iconAccent    = QColor(accent);
        t.iconFavActive = QColor(accent);

        if (isLight) {
            t.bgWindow         = QStringLiteral("#F5F5F7");
            t.bgPanel          = QStringLiteral("#FFFFFF");
            t.bgSurface        = QStringLiteral("rgba(245,245,247,0.96)");
            t.bgSurfaceAlpha   = QStringLiteral("rgba(20,20,28,0.72)");
            t.bgInput          = QStringLiteral("#FFFFFF");

            t.sidebarGradStart = QStringLiteral("#F0F0F5");
            t.sidebarGradEnd   = QStringLiteral("#E7E7EE");
            t.sidebarBorder    = QStringLiteral("rgba(0,0,0,0.10)");

            t.textPrimary      = QStringLiteral("#14141A");
            t.textSecondary    = QStringLiteral("#555566");
            t.textDimmed       = QStringLiteral("#5C5C70");
            t.textOnAccent     = QStringLiteral("#FFFFFF");

            t.accentAlpha      = toRgba(accent, 0.28);
            t.accentSelectedBg = toRgba(accent, 0.16);

            t.success          = QStringLiteral("#00897B");
            t.error            = QStringLiteral("#D32F2F");
            t.errorAlpha       = QStringLiteral("rgba(211,47,47,0.12)");
            t.warning          = QStringLiteral("#E68900");

            t.border           = QStringLiteral("#D4D4DC");
            t.borderSubtle     = QStringLiteral("rgba(0,0,0,0.08)");
            t.separator        = QStringLiteral("rgba(0,0,0,0.12)");

            t.hoverBg          = QStringLiteral("rgba(0,0,0,0.06)");
            t.pressedBg        = toRgba(accent, 0.20);

            t.scrollBg         = QStringLiteral("#CFCFD8");
            t.scrollHover      = QStringLiteral("#B4B4C2");
            t.sliderGroove     = QStringLiteral("#D0D0DC");

            t.statusBarBg      = QStringLiteral("#ECECF0");

            t.epgProgressBg    = QStringLiteral("#DCDCE4");
            t.epgProgressChunk = accent;

            t.iconDefault      = QColor(72, 72, 92);
            t.iconMuted        = QColor(108, 108, 128);
            t.iconSuccess      = QColor(0, 150, 136);
            t.iconError        = QColor(211, 47, 47);
            t.iconRecord       = QColor(211, 47, 47);
        } else {
            t.bgWindow         = QStringLiteral("#121218");
            t.bgPanel          = QStringLiteral("#1E1E26");
            t.bgSurface        = QStringLiteral("rgba(18,18,24,0.96)");
            t.bgSurfaceAlpha   = QStringLiteral("rgba(0,0,0,0.68)");
            t.bgInput          = QStringLiteral("rgba(255,255,255,0.06)");

            t.sidebarGradStart = QStringLiteral("#16161F");
            t.sidebarGradEnd   = QStringLiteral("#101018");
            t.sidebarBorder    = QStringLiteral("rgba(255,255,255,0.06)");

            t.textPrimary      = QStringLiteral("#E6E6EE");
            t.textSecondary    = QStringLiteral("#9494B0");
            t.textDimmed       = QStringLiteral("#8484A0");
            t.textOnAccent     = QStringLiteral("#121218");

            t.accentAlpha      = toRgba(accent, 0.30);
            t.accentSelectedBg = toRgba(accent, 0.16);

            t.success          = QStringLiteral("#03DAC6");
            t.error            = QStringLiteral("#FF5555");
            t.errorAlpha       = QStringLiteral("rgba(255,68,68,0.16)");
            t.warning          = QStringLiteral("#FFD700");

            t.border           = QStringLiteral("rgba(255,255,255,0.09)");
            t.borderSubtle     = QStringLiteral("rgba(255,255,255,0.07)");
            t.separator        = QStringLiteral("rgba(255,255,255,0.12)");

            t.hoverBg          = QStringLiteral("rgba(255,255,255,0.10)");
            t.pressedBg        = toRgba(accent, 0.30);

            t.scrollBg         = QStringLiteral("#333344");
            t.scrollHover      = QStringLiteral("#55556B");
            t.sliderGroove     = QStringLiteral("#2D2D3D");

            t.statusBarBg      = QStringLiteral("#111116");

            t.epgProgressBg    = QStringLiteral("#2A2A38");
            t.epgProgressChunk = accent;

            t.iconDefault      = QColor(206, 206, 218);
            t.iconMuted        = QColor(156, 156, 178);
            t.iconSuccess      = QColor(3, 218, 198);
            t.iconError        = QColor(255, 85, 85);
            t.iconRecord       = QColor(230, 62, 62);
        }

        return t;
    }

    static QString style(const Config &config)
    {
        const ThemeColors t = colors(config);
        const QString chevron = (config.themeMode == 1)
            ? QStringLiteral(":/assets/chevron_down_light.svg")
            : QStringLiteral(":/assets/chevron_down_dark.svg");

        return QStringLiteral(R"(
            QMainWindow, QDialog {
                background-color: %1;
            }
            QWidget {
                color: %2;
                font-family: 'Segoe UI', -apple-system, BlinkMacSystemFont, Roboto, sans-serif;
                font-size: 13px;
            }
            QMenuBar {
                background-color: %1;
                color: %2;
                border-bottom: 1px solid %5;
            }
            QMenuBar::item {
                background: transparent;
                padding: 4px 10px;
            }
            QMenuBar::item:selected {
                background: %7;
            }
            QMenuBar::item:pressed {
                background: %8;
                color: %2;
            }

            /* ─── Scrollbars ─── */
            QScrollBar:vertical {
                border: none;
                background: transparent;
                width: 9px;
                margin: 0px;
            }
            QScrollBar::handle:vertical {
                background: %9;
                min-height: 24px;
                border-radius: 4px;
                margin: 2px;
            }
            QScrollBar::handle:vertical:hover { background: %10; }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
            QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }

            QScrollBar:horizontal {
                border: none;
                background: transparent;
                height: 9px;
                margin: 0px;
            }
            QScrollBar::handle:horizontal {
                background: %9;
                min-width: 24px;
                border-radius: 4px;
                margin: 2px;
            }
            QScrollBar::handle:horizontal:hover { background: %10; }
            QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0px; }
            QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: none; }

            /* ─── Sliders ─── */
            QSlider::groove:horizontal {
                border: none;
                height: 4px;
                background: %12;
                border-radius: 2px;
            }
            QSlider::sub-page:horizontal {
                background: %3;
                border-radius: 2px;
            }
            QSlider::add-page:horizontal {
                background: %12;
                border-radius: 2px;
            }
            QSlider::handle:horizontal {
                background: %3;
                border: none;
                width: 12px;
                height: 12px;
                margin: -4px 0;
                border-radius: 6px;
            }
            QSlider::handle:horizontal:hover {
                width: 14px;
                height: 14px;
                margin: -5px 0;
                border-radius: 7px;
            }
            QSlider::handle:horizontal:disabled {
                background: %9;
            }

            /* ─── Lists ─── */
            QListView, QListWidget {
                background-color: transparent;
                border: none;
                outline: none;
                padding: 4px;
            }
            QListView::item, QListWidget::item {
                border-radius: 6px;
                padding: 7px 10px;
                margin-bottom: 2px;
            }
            QListView::item:hover, QListWidget::item:hover {
                background-color: %7;
            }
            QListView::item:selected, QListWidget::item:selected {
                background-color: %8;
                color: %2;
                font-weight: 600;
                border-left: 3px solid %3;
            }

            /* ─── Tabs ─── */
            QTabWidget::pane {
                border: none;
                border-top: 1px solid %5;
            }
            QTabBar::tab {
                background: transparent;
                color: %4;
                padding: 8px 14px;
                border-bottom: 2px solid transparent;
                font-weight: 600;
            }
            QTabBar::tab:hover {
                color: %2;
            }
            QTabBar::tab:selected {
                color: %2;
                border-bottom: 2px solid %3;
            }

            /* ─── Inputs ─── */
            QLineEdit, QKeySequenceEdit {
                background-color: %6;
                border: 1px solid %5;
                border-radius: 6px;
                padding: 6px 10px;
                color: %2;
            }
            QLineEdit:focus, QKeySequenceEdit:focus {
                border: 1px solid %3;
            }

            /* ─── Menus ─── */
            QMenu {
                background-color: %1;
                border: 1px solid %5;
                border-radius: 8px;
                padding: 5px;
                color: %2;
            }
            QMenu::item {
                padding: 6px 20px;
                border-radius: 4px;
            }
            QMenu::item:selected {
                background-color: %3;
                color: %14;
            }

            /* ─── Sidebar ─── */
            QWidget#sidebar {
                background-color: %1;
                border-right: 1px solid %5;
            }

            /* ─── ComboBoxes (true SVG chevron arrow) ─── */
            QComboBox {
                background-color: %6;
                border: 1px solid %5;
                border-radius: 6px;
                padding: 5px 26px 5px 10px;
                color: %2;
            }
            QComboBox:hover {
                border: 1px solid %3;
            }
            QComboBox::drop-down {
                subcontrol-origin: padding;
                subcontrol-position: top right;
                width: 22px;
                border: none;
            }
            QComboBox::down-arrow {
                image: url(%13);
                width: 12px;
                height: 12px;
            }
            QComboBox:on {
                border-bottom-left-radius: 0;
                border-bottom-right-radius: 0;
            }
            QComboBox QAbstractItemView {
                background-color: %1;
                border: 1px solid %5;
                border-radius: 0 0 6px 6px;
                padding: 4px;
                color: %2;
                outline: none;
                selection-background-color: %8;
                selection-color: %2;
            }
            QComboBox QAbstractItemView::item {
                padding: 6px 10px;
                border-radius: 4px;
                margin: 1px 0;
            }
            QComboBox QAbstractItemView::item:hover {
                background-color: %7;
            }
            QComboBox QAbstractItemView::item:selected {
                background-color: %8;
                color: %2;
            }

            /* ─── Buttons ─── */
            QToolButton, QPushButton {
                background-color: %6;
                border: 1px solid %5;
                border-radius: 6px;
                color: %2;
                padding: 6px 12px;
            }
            QToolButton:hover, QPushButton:hover {
                background-color: %7;
            }
            QToolButton:pressed, QPushButton:pressed {
                background-color: %3;
                color: %14;
            }
            QToolButton:checked {
                background-color: %8;
                border: 1px solid %3;
            }

            QPushButton#primaryBtn {
                background-color: %3;
                color: %14;
                border: none;
                font-weight: 600;
            }
            QPushButton#primaryBtn:hover {
                background-color: %3;
                opacity: 0.92;
            }

            /* ─── GroupBox ─── */
            QGroupBox {
                border: 1px solid %5;
                border-radius: 8px;
                margin-top: 12px;
                padding-top: 10px;
                font-weight: 600;
            }
            QGroupBox::title {
                subcontrol-origin: margin;
                left: 10px;
                padding: 0 6px;
                color: %4;
            }

            /* ─── Progress Bar ─── */
            QProgressBar {
                background-color: %6;
                border-radius: 2px;
                text-align: center;
            }
            QProgressBar::chunk {
                background-color: %3;
                border-radius: 2px;
            }

            /* ─── Splitters ─── */
            QSplitter::handle {
                background: transparent;
            }
            QSplitter::handle:horizontal {
                width: 4px;
            }
            QSplitter::handle:vertical {
                height: 6px;
            }
            QSplitter::handle:hover {
                background: %8;
            }

            /* ─── Status Bar ─── */
            QStatusBar {
                background: %11;
                color: %4;
                border-top: 1px solid %5;
            }
        )")
        .arg(t.bgWindow)          // %1
        .arg(t.textPrimary)       // %2
        .arg(t.accent)            // %3
        .arg(t.textSecondary)     // %4
        .arg(t.border)            // %5
        .arg(t.bgInput)           // %6
        .arg(t.hoverBg)           // %7
        .arg(t.accentSelectedBg)  // %8
        .arg(t.scrollBg)          // %9
        .arg(t.scrollHover)       // %10
        .arg(t.statusBarBg)       // %11
        .arg(t.sliderGroove)      // %12
        .arg(chevron)             // %13
        .arg(t.textOnAccent);     // %14
    }
};
