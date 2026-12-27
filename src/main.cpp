#include "mainwindow.h"
#include "devstats.h"

#include <QApplication>
#include <QIcon>
#include <QSurfaceFormat>
#include <clocale>

int main(int argc, char *argv[])
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif

#if defined(Q_OS_MACOS)
    // macOS defaults to OpenGL 2.1 Compatibility Profile unless explicitly configured.
    // libmpv's OpenGL render API requires a 3.2+ Core Profile context on macOS.
    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGL);
    fmt.setVersion(4, 1);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(fmt);
#endif

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Vibestreamer"));
    app.setOrganizationName(QStringLiteral("Vibestreamer"));
    app.setApplicationVersion(QStringLiteral("1.3.5"));
    app.setWindowIcon(QIcon(QStringLiteral(":/logo_concept1.svg")));

    DEV_STAT("app_version", app.applicationVersion());
#ifdef DEV_MODE
    DevStats::instance().init();
#endif

    // libmpv requires LC_NUMERIC="C" — must be set AFTER QApplication
    // because QApplication constructor resets the locale
    std::setlocale(LC_NUMERIC, "C");

    MainWindow w;
    w.show();

    return app.exec();
}
