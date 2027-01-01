#include "chart.h"
#include "controller.h"
#include "netview.h"

#include <QApplication>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("NetworkRoutingSim");
    QQuickStyle::setStyle("Basic");
    for (const char *f : {"IBMPlexSans-Regular", "IBMPlexSans-Medium", "IBMPlexSans-SemiBold",
                          "JetBrainsMono-Regular", "JetBrainsMono-Bold"})
        QFontDatabase::addApplicationFont(QString(":/fonts/%1.ttf").arg(f));
    app.setFont(QFont("IBM Plex Sans", 10));
    qmlRegisterType<NetView>("Sim", 1, 0, "NetView");
    qmlRegisterType<Chart>("Sim", 1, 0, "Chart");
    qmlRegisterUncreatableType<Controller>("Sim", 1, 0, "Controller", "created in C++");

    Controller controller;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("app", &controller);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    return engine.rootObjects().isEmpty() ? 1 : app.exec();
}
