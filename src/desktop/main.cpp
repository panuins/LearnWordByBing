#include <QApplication>
#include <QWebEngineProfile>

#include "crash_dump.h"
#include "ui/main_window.h"

int main(int argc, char* argv[]) {
    DesktopCrashDump::install();
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("learnWordsByBing"));

    MainWindow window;
    window.show();
    const int rc = app.exec();
    QWebEngineProfile::defaultProfile()->setUrlRequestInterceptor(nullptr);
    return rc;
}
