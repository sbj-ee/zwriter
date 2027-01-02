#include "MainWindow.hpp"
#include "Recovery.hpp"
#include "UpdateManager.hpp"
#if defined(Q_OS_MACOS)
#include "MacUpdate.hpp"
#endif
#include "version.hpp"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QFontDatabase>
#include <QIcon>
#include <QProcess>
#include <QTimer>
#include <QUrl>

#include <cstdio>
#include <cstring>

namespace {

// Icon embedded in the binary (src/icons.qrc) so it is present wherever the
// app runs from: build tree, .deb install, or .dmg.
QIcon appIcon()
{
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64, 128, 256, 512}) {
        icon.addFile(QStringLiteral(":/icons/zwriter-%1.png").arg(size), QSize(size, size));
    }
    return icon;
}

// Files the OS asks a running app to open (macOS Finder / `open -a`).
class FileOpenFilter : public QObject
{
public:
    explicit FileOpenFilter(MainWindow *window) : QObject(window), m_window(window) {}

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::FileOpen) {
            const auto *open = static_cast<QFileOpenEvent *>(event);
            m_window->openExternalFile(open->file());
            return true;
        }
        return false;
    }

private:
    MainWindow *m_window;
};

// iA Writer Duo / Mono, embedded from third_party/iA-Fonts (src/fonts.qrc).
// Registered for this process only; nothing is installed on the system.
void registerBundledFonts()
{
    for (const char *name : {"iAWriterDuoS-Regular", "iAWriterDuoS-Bold", "iAWriterDuoS-Italic",
                             "iAWriterDuoS-BoldItalic", "iAWriterMonoS-Regular", "iAWriterMonoS-Bold",
                             "iAWriterMonoS-Italic", "iAWriterMonoS-BoldItalic"}) {
        const QString path = QStringLiteral(":/fonts/%1.ttf").arg(QLatin1String(name));
        if (QFontDatabase::addApplicationFont(path) < 0) {
            qWarning("zwriter: could not load bundled font %s", qPrintable(path));
        }
    }
}

} // namespace

int main(int argc, char *argv[])
{
    // Answer --version / --help before touching Qt's GUI: no window, no display needed.
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0) {
            std::printf("zwriter %s\n", zwriter::versionLabel().c_str());
            return 0;
        }
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::printf("zwriter %s — distraction-free writing\n\n"
                        "Usage: zwriter [FILE...]\n\n"
                        "  FILE...              open ODT, TXT, RTF or Markdown documents (first in this\n"
                        "                       window, each further one in its own window)\n"
                        "  -v, --version        print the version and exit\n"
                        "  -h, --help           print this help and exit\n"
                        "  --capture-screenshots DIR\n"
                        "                       write the documentation screenshots to DIR and exit\n",
                        zwriter::kVersionString);
            return 0;
        }
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("zwriter"));
    QApplication::setOrganizationName(QStringLiteral("sbj-ee"));
    QApplication::setApplicationVersion(QString::fromUtf8(zwriter::kVersionString));
    QApplication::setApplicationDisplayName(QStringLiteral("zwriter"));
    // Blink the caret at a steady 1 s cycle regardless of the desktop setting.
    QApplication::setCursorFlashTime(1000);
    // Must match zwriter.desktop: on Wayland/GNOME this is the app id the shell
    // uses to pick the dock/taskbar icon and hover name.
    QGuiApplication::setDesktopFileName(QStringLiteral("zwriter"));
    QApplication::setWindowIcon(appIcon());
    registerBundledFonts();

    // Command line: `zwriter [--capture-screenshots DIR] [--recover SESSION] [FILE...]`.
    // The desktop entry runs `zwriter %F`, so this is how a file manager hands
    // us documents. --recover is how a restore of several kept copies opens
    // each further one in a window of its own (MainWindow::offerRecovery()).
    // --no-recovery-prompt: the windows this one starts for further files
    // don't offer kept copies again (this window already did).
    QString captureDir;
    QString recoverDir;
    bool offerRecovery = true;
    QStringList files;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (arg == QLatin1String("--capture-screenshots") && i + 1 < args.size()) {
            captureDir = args.at(++i);
        } else if (arg == QLatin1String("--recover") && i + 1 < args.size()) {
            recoverDir = args.at(++i);
        } else if (arg == QLatin1String("--no-recovery-prompt")) {
            offerRecovery = false;
        } else if (arg.startsWith(QLatin1String("file:"))) {
            files << QUrl(arg).toLocalFile();
        } else if (!arg.startsWith(QLatin1Char('-'))) {
            files << arg;
        }
    }

    // Screenshots: no recovery copies, nothing offered.
    Recovery::setDisabledForProcess(!captureDir.isEmpty());
#if defined(Q_OS_MACOS)
    // Remove the previous copy kept by an in-place update once the event loop runs.
    QTimer::singleShot(0, &app, [] {
        zwriter::macupdate::recover(zwriter::macupdate::bundleOf(QCoreApplication::applicationFilePath()),
                                    QString::fromLatin1(zwriter::kVersionString));
    });
#endif

    MainWindow window;
    if (!captureDir.isEmpty()) {
        window.resize(960, 700); // fixed size for reproducible screenshots
    }
    window.show();
    app.installEventFilter(new FileOpenFilter(&window));

    if (captureDir.isEmpty()) {
        // A quiet check a few seconds after start (at most once a day; Help menu
        // turns it off).
        zwriter::UpdateManager::instance().setHost(&window);
        zwriter::UpdateManager::instance().scheduleStartupCheck(&window);
    }

    if (captureDir.isEmpty()) {
        // After the event loop starts, so any box has a visible parent. First,
        // unsaved changes kept by a window that didn't close properly (1.24.0);
        // then the files: the first in this window unless a restored document
        // is already here, each further one in a window of its own.
        QTimer::singleShot(0, &window, [&window, files, recoverDir, offerRecovery]() {
            bool restored = false;
            if (!recoverDir.isEmpty()) {
                restored = window.restoreRecoverySession(recoverDir);
            } else if (offerRecovery) {
                restored = window.offerRecovery();
            }
            for (int i = 0; i < files.size(); ++i) {
                if (i == 0 && !restored) {
                    window.openExternalFile(files.first());
                    continue;
                }
                QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                        {QStringLiteral("--no-recovery-prompt"),
                                         QFileInfo(files.at(i)).absoluteFilePath()});
            }
        });
    }

    if (!captureDir.isEmpty()) {
        QDir().mkpath(captureDir);
        QTimer::singleShot(200, &window, [&window, captureDir]() {
            window.captureDemoScreenshots(captureDir);
        });
    }

    return app.exec();
}
