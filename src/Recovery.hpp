#pragma once

// Crash recovery (1.24.0, docs/design/autosave.md): while a window has unsaved
// changes, a copy of its document is kept in a private folder, never in the
// writer's own file. A copy left behind means a window ended without a
// decision about its changes (a crash, a kill), and the next start offers it.
//
//   <root>/<session-id>/session.lock   QLockFile, held while the window lives
//                       manifest.json  what the copy is (Manifest)
//                       document.odt   or document.md: the copy itself
//
// No widgets here: MainWindow writes the copy (it owns the document and the
// ODT save patch) and RecoveryDialog asks the writer.

#include <QDateTime>
#include <QString>

#include <memory>
#include <vector>

class QLockFile;

namespace Recovery {

// After the last edit, a copy is written once typing stops for kIdleMs, and
// at least every kMaxMs during a long burst.
inline constexpr int kIdleMs = 5000;
inline constexpr int kMaxMs = 60000;
// Copies older than this are not offered again (and are deleted at startup).
inline constexpr int kKeepDays = 30;

struct Manifest {
    QString originalPath;   // absolute; empty for an untitled document
    QString originalFormat; // "odt", "rtf", "txt" or "md"
    QDateTime originalMtime; // the original file when it was opened / last saved
    qint64 originalSize = -1;
    QString copyName;       // "document.odt" or "document.md"
    QDateTime writtenAt;
    int words = 0;
    int cursor = 0;
    QString app;            // zwriter version that wrote it
    qint64 pid = 0;

    QByteArray toJson() const;
    static bool fromJson(const QByteArray &json, Manifest *out);
    // "03 Storm.odt", or "untitled".
    QString displayName() const;
};

// <AppLocalDataLocation>/recovery, or the folder a test set.
QString rootDir();
void setRootDirForTesting(const QString &dir);
// Off for --capture-screenshots: no copies, nothing offered.
void setDisabledForProcess(bool disabled);
bool disabledForProcess();

class Session
{
public:
    // A new session with a fresh id. Nothing is created on disk until the
    // first copy (ensureCreated()).
    Session();
    // Unlocks. Removes the folder unless it still holds a copy: a copy left
    // behind is the whole point.
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    // Claims an existing session folder (an orphan): takes its lock.
    // nullptr if a live process holds it.
    static std::unique_ptr<Session> claim(const QString &dir);

    QString dir() const { return m_dir; }
    QString id() const;
    bool isCreated() const;

    // Makes the folder (0700) and takes its lock.
    bool ensureCreated(QString *error);
    // Where the next copy goes: document.md or document.odt.
    QString copyPath(bool markdown) const;
    // Records a copy just written to copyPath(markdown): writes the manifest
    // atomically and removes the copy of the other kind, if any.
    bool commit(const Manifest &manifest, bool markdown, QString *error);
    bool hasCopy() const;
    bool readManifest(Manifest *out) const;
    // The copy and its manifest go; the folder and lock stay.
    void clearCopy();
    // Everything goes, the folder too; the lock is released.
    void removeAll();
    // Unlocks but leaves every file (another process may claim it).
    void release();

private:
    explicit Session(const QString &dir);
    QString m_dir;
    std::unique_ptr<QLockFile> m_lock;
};

struct Orphan {
    std::unique_ptr<Session> session; // claimed (locked) by this process
    Manifest manifest;
    QString copyPath;
};

// Claims every orphaned session under rootDir() that holds a copy, newest
// first. Deletes copies older than kKeepDays and leftover folders with no
// copy (older than a day, so a session being created is never touched).
std::vector<Orphan> claimOrphans();

} // namespace Recovery

// Where the caret was in recently closed files (the last kFiles), so
// reopening one puts it back.
namespace CursorMemory {
inline constexpr int kFiles = 100;
void remember(const QString &path, int position);
// False if nothing is stored for the file.
bool recall(const QString &path, int *position);
} // namespace CursorMemory
