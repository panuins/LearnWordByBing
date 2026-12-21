#include <QApplication>

#include "ui/main_window.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("learnWordsByBing"));

    MainWindow window;
    window.show();
    return app.exec();
}
