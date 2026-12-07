// Crash recovery and cursor memory (1.24.0). See docs/design/autosave.md.
#include "MainWindow.hpp"
#include "PageWidgets.hpp"
#include "RecoveryDialog.hpp"
#include "version.hpp"

#include <QAction>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QDir>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QThread>
#include <QTimer>

namespace {

DocumentIo::Format formatFromName(const QString &name)
{
    if (name == QLatin1String("md")) {
        return DocumentIo::Format::Markdown;
    }
    if (name == QLatin1String("txt")) {
        return DocumentIo::Format::Txt;
    }
    if (name == QLatin1String("rtf")) {
        return DocumentIo::Format::Rtf;
    }
    return DocumentIo::Format::Odt;
}

} // namespace

MainWindow::~MainWindow()
{
    // m_recovery's destructor keeps a copy that is still there (the window
    // went without closeEvent deciding about its changes) and removes an
    // empty session folder.
}

bool MainWindow::recoveryTimersActive() const
{
    return (m_recoveryIdleTimer && m_recoveryIdleTimer->isActive())
        || (m_recoveryMaxTimer && m_recoveryMaxTimer->isActive());
}

void MainWindow::scheduleRecoveryCopy()
{
    if (!m_recovery || !m_keepRecoveryAction || !m_keepRecoveryAction->isChecked()) {
        return;
    }
    m_recoveryIdleTimer->start(); // restarts: Recovery::kIdleMs after the last edit
    if (!m_recoveryMaxTimer->isActive()) {
        m_recoveryMaxTimer->start(); // a long burst still gets a copy every kMaxMs
    }
}

bool MainWindow::writeRecoveryCopy()
{
    commitCommentEdits();
    m_recoveryIdleTimer->stop();
    m_recoveryMaxTimer->stop();
    if (!m_recovery || !m_keepRecoveryAction || !m_keepRecoveryAction->isChecked()) {
        return false;
    }
    // Timed from here: the unsaved-changes check below compares the whole
    // document too, and is part of the pause the writer could notice.
    QElapsedTimer clock;
    clock.start();
    if (!m_dirty || (!m_metaDirty && !m_unsavedRecovery && !contentDiffersFromClean())) {
        clearRecoveryCopy(); // nothing unsaved (e.g. typed and deleted again)
        return false;
    }
    QString error;
    const bool markdown = m_markdownMode;
    bool ok = m_recovery->ensureCreated(&error);
    if (ok) {
        QTextDocument *doc = m_editor->document();
        DocumentIo::SavePatch patch;
        if (!markdown) {
            // The same meta.xml / styles.xml a real save writes, without
            // touching the document's "last edited" (it wasn't saved).
            DocumentMeta meta = m_meta;
            meta.ensureDefaults();
            meta.styleFonts = StyleFonts::serialize(m_styleFonts);
            patch = odtSavePatch(doc, meta);
        }
        // Markdown: the bytes a real save would write. Everything else: ODT,
        // the one format that keeps all the window holds.
        ok = DocumentIo::save(doc, m_recovery->copyPath(markdown),
                              markdown ? DocumentIo::Format::Markdown : DocumentIo::Format::Odt, &error, patch,
                              /*keepBackup=*/false);
    }
    if (ok) {
        Recovery::Manifest m;
        m.app = QString::fromUtf8(zwriter::kVersionString);
        m.originalPath = m_currentPath.isEmpty() ? QString() : QFileInfo(m_currentPath).absoluteFilePath();
        m.originalFormat = DocumentIo::formatName(m_currentFormat);
        m.originalMtime = m_originalMtime;
        m.originalSize = m_originalSize;
        m.writtenAt = QDateTime::currentDateTimeUtc();
        updateStats();
        m.words = m_wordCount;
        m.cursor = m_editor->textCursor().position();
        m.pid = QCoreApplication::applicationPid();
        ok = m_recovery->commit(m, markdown, &error);
    }
    m_lastRecoveryCopyMs = clock.elapsed();
    if (!ok) {
        if (!m_recoveryWarned) {
            m_recoveryWarned = true;
            statusBar()->showMessage(QStringLiteral("Couldn’t write a recovery copy of your changes (%1). "
                                                    "Save soon; zwriter will keep trying.")
                                         .arg(error.isEmpty() ? QStringLiteral("disk full?") : error),
                                     10000);
        }
        scheduleRecoveryCopy(); // try again later
        return false;
    }
    m_recoveryWarned = false;
    return true;
}

void MainWindow::clearRecoveryCopy()
{
    if (m_recoveryIdleTimer) {
        m_recoveryIdleTimer->stop();
        m_recoveryMaxTimer->stop();
    }
    if (m_recovery && m_recovery->isCreated()) {
        m_recovery->clearCopy();
    }
}

bool MainWindow::restoreFromCopy(const Recovery::Manifest &manifest, const QString &copyPath)
{
    bool opened = false;
    {
        const QScopedValueRollback guard(m_restoringCopy, true);
        opened = openPath(copyPath);
    }
    if (!opened) {
        return false;
    }
    const DocumentIo::Format format = formatFromName(manifest.originalFormat);
    const QString original = manifest.originalPath;
    const QFileInfo onDisk(original);
    const bool missing = !original.isEmpty() && !onDisk.exists();
    bool changed = false;
    if (!original.isEmpty() && !missing) {
        changed = (manifest.originalMtime.isValid()
                   && onDisk.lastModified().toMSecsSinceEpoch() != manifest.originalMtime.toMSecsSinceEpoch())
            || (manifest.originalSize >= 0 && onDisk.size() != manifest.originalSize);
    }

    // The window takes on the original file again: Ctrl+S writes it, in its
    // own format, and closing asks "Save changes?".
    setCurrentFile(missing ? QString() : original, format);
    m_originalMtime = manifest.originalMtime; // what the restored text was based on
    m_originalSize = manifest.originalSize;
    refreshBookToc();
    renumberCaptions();
    m_unsavedRecovery = true;
    m_recoveryConflict = changed;
    markDirty();
    updateWindowTitle();

    const int pos = qBound(0, manifest.cursor, m_editor->document()->characterCount() - 1);
    QTextCursor c(m_editor->document());
    c.setPosition(pos);
    m_editor->setTextCursor(c);
    revealCaretSoon();
    updateStats();

    if (missing) {
        statusBar()->showMessage(QStringLiteral("Restored unsaved changes. “%1” no longer exists: save to "
                                                "choose a place for them.")
                                     .arg(onDisk.fileName()),
                                 15000);
    } else if (changed) {
        statusBar()->showMessage(QStringLiteral("Restored unsaved changes. “%1” was changed on disk since; "
                                                "Save will ask where to save them.")
                                     .arg(onDisk.fileName()),
                                 15000);
    } else {
        statusBar()->showMessage(QStringLiteral("Restored unsaved changes to “%1”. Save to keep them.")
                                     .arg(manifest.displayName()),
                                 10000);
    }
    // This window's own copy, at once: the orphan is deleted after this.
    writeRecoveryCopy();
    return true;
}

bool MainWindow::offerRecovery()
{
    if (Recovery::disabledForProcess()) {
        return false;
    }
    std::vector<Recovery::Orphan> orphans = Recovery::claimOrphans();
    if (orphans.empty()) {
        return false;
    }
    RecoveryDialog dialog(orphans, this);
    dialog.exec();
    const QList<int> rows = dialog.checkedRows();
    if (dialog.choice() == RecoveryDialog::Choice::Discard) {
        for (int row : rows) {
            orphans[size_t(row)].session->removeAll();
        }
        return false;
    }
    if (dialog.choice() != RecoveryDialog::Choice::Restore) {
        return false; // Decide Later: the locks go with `orphans`, the copies stay
    }
    bool restoredHere = false;
    for (int row : rows) {
        Recovery::Orphan &o = orphans[size_t(row)];
        if (!restoredHere) {
            if (restoreFromCopy(o.manifest, o.copyPath)) {
                restoredHere = true;
                if (hasRecoveryCopy()) {
                    o.session->removeAll();
                }
            } else {
                QMessageBox::warning(this, QStringLiteral("Restore failed"),
                                     QStringLiteral("The kept copy of “%1” could not be opened. It is kept in %2.")
                                         .arg(o.manifest.displayName(),
                                              QDir::toNativeSeparators(o.session->dir())));
            }
            continue;
        }
        // Every further document in a window of its own.
        const QString dir = o.session->dir();
        o.session->release();
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {QStringLiteral("--recover"), dir});
    }
    return restoredHere;
}

bool MainWindow::restoreRecoverySession(const QString &sessionDir)
{
    if (Recovery::disabledForProcess()) {
        return false;
    }
    // The zwriter that started us released the lock just before; give it a
    // moment if it hasn't yet.
    std::unique_ptr<Recovery::Session> session;
    for (int attempt = 0; attempt < 20 && !session; ++attempt) {
        session = Recovery::Session::claim(sessionDir);
        if (!session) {
            QThread::msleep(100);
        }
    }
    Recovery::Manifest manifest;
    if (!session || !session->readManifest(&manifest)) {
        return false;
    }
    if (!restoreFromCopy(manifest, sessionDir + QLatin1Char('/') + manifest.copyName)) {
        return false;
    }
    if (hasRecoveryCopy()) {
        session->removeAll();
    }
    return true;
}

void MainWindow::rememberCursor()
{
    if (m_currentPath.isEmpty() || !m_restoreCursorAction || !m_restoreCursorAction->isChecked()) {
        return;
    }
    CursorMemory::remember(m_currentPath, m_editor->textCursor().position());
}

void MainWindow::recallCursor(const QString &path)
{
    if (!m_restoreCursorAction || !m_restoreCursorAction->isChecked()) {
        return;
    }
    int pos = 0;
    if (!CursorMemory::recall(path, &pos) || pos <= 0 || pos >= m_editor->document()->characterCount()) {
        return; // nothing stored, or the file is shorter now: stay at the start
    }
    QTextCursor c(m_editor->document());
    c.setPosition(pos);
    m_editor->setTextCursor(c);
    revealCaretSoon();
}

void MainWindow::revealCaretSoon()
{
    // After the page layout settles (twice: the full-page canvas resizes a
    // moment after a load).
    const auto reveal = [this]() {
        if (m_fullPageView && m_pageScroll && m_pageCanvas) {
            const QRect shown = m_editor->toView(m_editor->cursorRect());
            const QPoint c = m_editor->mapTo(m_pageCanvas, shown.center());
            m_pageScroll->ensureVisible(c.x(), c.y(), 20, m_pageScroll->viewport()->height() / 3);
        } else {
            m_editor->ensureCursorVisible();
        }
        centerCaret();
    };
    QTimer::singleShot(0, this, reveal);
    QTimer::singleShot(150, this, reveal);
}
