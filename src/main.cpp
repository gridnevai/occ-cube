#include "ui/mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QStyleFactory>
#include <QTimer>

namespace
{
//! Тёмная тема: чистый QSS, без ресурсов и картинок.
QString darkStyleSheet()
{
  return QStringLiteral(R"(
    QMainWindow, QDialog { background-color: #14181f; }
    QWidget { color: #e6e9ef; font-size: 13px; }
    QToolBar { background: #1b2029; border: none; padding: 5px; spacing: 4px; }
    QToolButton { color: #e6e9ef; background: transparent; padding: 6px 10px; border-radius: 6px; }
    QToolButton:hover { background: #262d39; }
    QToolButton:pressed { background: #313947; }
    QToolButton:checked { background: #2f6fb0; color: #ffffff; }
    QComboBox { background: #1b2029; color: #e6e9ef; border: 1px solid #2b3340;
                border-radius: 6px; padding: 4px 8px; min-width: 90px; }
    QComboBox:hover { border-color: #3a4656; }
    QComboBox QAbstractItemView { background: #1b2029; color: #e6e9ef;
                                  selection-background-color: #2f6fb0;
                                  border: 1px solid #2b3340; }
    QPushButton { background: #1b2029; color: #e6e9ef; border: 1px solid #2b3340;
                  border-radius: 6px; padding: 5px 14px; }
    QPushButton:hover { background: #262d39; }
    QPushButton:pressed { background: #313947; }
    QStatusBar { background: #11151b; color: #9aa4b2; }
    QDockWidget { color: #e6e9ef; }
    QDockWidget::title { background: #1b2029; padding: 6px 8px; }
    QTreeWidget, QTreeView { background: #151a22; alternate-background-color: #1a2029;
                             color: #dfe5ee; border: none; outline: 0; }
    QTreeView::item { padding: 3px 4px; }
    QTreeView::item:selected { background: #2f6fb0; color: #ffffff; }
    QTreeView::branch { background: #151a22; }
    QHeaderView::section { background: #1b2029; color: #9aa4b2; border: none;
                           padding: 5px 6px; }
    QMenuBar { background: #1b2029; padding: 2px 4px; }
    QMenuBar::item { padding: 4px 10px; border-radius: 4px; }
    QMenuBar::item:selected { background: #262d39; }
    QMenu { background: #1b2029; border: 1px solid #2b3340; }
    QMenu::item:selected { background: #2f6fb0; }
  )");
}
} // namespace

int main(int argc, char* argv[])
{
#if defined(Q_OS_UNIX)
  // OCCT на Linux рисует через GLX/X11, поэтому при наличии X-сервера
  // (в том числе XWayland) используем платформу xcb, а не wayland.
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")
      && !qEnvironmentVariableIsEmpty("DISPLAY"))
  {
    qputenv("QT_QPA_PLATFORM", "xcb");
  }
#endif

  QApplication app(argc, argv);
  QApplication::setApplicationName(QStringLiteral("OccCube"));
  QApplication::setApplicationDisplayName(QStringLiteral("Куб — Qt 6 + OpenCASCADE"));
  QApplication::setOrganizationName(QStringLiteral("Andrey"));
  app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
  app.setStyleSheet(darkStyleSheet());

  QCommandLineParser aParser;
  aParser.setApplicationDescription(
      QStringLiteral("Куб, построенный в OpenCASCADE, в окне Qt."));
  aParser.addHelpOption();
  aParser.addVersionOption();

  QCommandLineOption aShotOption(QStringLiteral("shot"),
                                 QStringLiteral("Сохранить кадр в файл и выйти."),
                                 QStringLiteral("file"));
  aParser.addOption(aShotOption);

  QCommandLineOption aDelayOption(QStringLiteral("delay"),
                                  QStringLiteral("Задержка перед снимком, мс."),
                                  QStringLiteral("ms"), QStringLiteral("1500"));
  aParser.addOption(aDelayOption);

  aParser.process(app);

  MainWindow aWindow;
  aWindow.show();

  // Окно уже получило реальный размер — вписываем модель.
  QTimer::singleShot(0, &aWindow, [&aWindow] { aWindow.fitAll(); });

  if (aParser.isSet(aShotOption))
  {
    const QString aPath = aParser.value(aShotOption);
    const int aDelay = aParser.value(aDelayOption).toInt();
    QTimer::singleShot(aDelay, &aWindow, [&aWindow, aPath] {
      aWindow.fitAll();
      const bool isOk = aWindow.saveImage(aPath);
      qInfo("screenshot %s: %s", qUtf8Printable(aPath), isOk ? "ok" : "failed");
      QCoreApplication::exit(isOk ? 0 : 1);
    });
  }

  return app.exec();
}
