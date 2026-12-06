// Recovery store and cursor memory (1.24.0), no window:
//   M  manifest JSON round trip; a manifest naming any other file is refused
//   S  a session makes nothing on disk until the first copy; the folder is
//      private (0700); commit / hasCopy / clearCopy; a session with no copy
//      is removed when it ends, one with a copy is kept (that is the crash)
//   C  a live session can't be claimed; a released one can, and only once
//   O  claimOrphans(): newest first; copies older than kKeepDays deleted;
//      empty leftovers deleted only when older than a day
//   R  CursorMemory: remember / recall, and only the last kFiles kept
// Run: ctest -R recovery
#include "Recovery.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <cstdio>
#include <sys/stat.h>
#include <utime.h>

namespace {

int g_failures = 0;

void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail.isEmpty() ? "" : "  -- ",
                qPrintable(detail));
    if (!ok) {
        ++g_failures;
    }
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
}

Recovery::Manifest sampleManifest()
{
    Recovery::Manifest m;
    m.app = QStringLiteral("1.24.0");
    m.originalPath = QStringLiteral("/home/me/Novel/03 Storm.odt");
    m.originalFormat = QStringLiteral("odt");
    m.originalMtime = QDateTime(QDate(2026, 12, 6), QTime(14, 1, 55, 123)).toUTC();
    m.originalSize = 12345;
    m.copyName = QStringLiteral("document.odt");
    m.writtenAt = QDateTime::currentDateTimeUtc();
    m.words = 4123;
    m.cursor = 18234;
    m.pid = 41231;
    return m;
}

// A session folder holding a copy, written as a crashed window would leave it.
QString makeOrphan(const QDateTime &writtenAt, const QString &name)
{
    auto s = std::make_unique<Recovery::Session>();
    QString err;
    s->ensureCreated(&err);
    writeFile(s->copyPath(false), "copy");
    Recovery::Manifest m = sampleManifest();
    m.originalPath = QStringLiteral("/tmp/") + name;
    m.writtenAt = writtenAt;
    s->commit(m, false, &err);
    const QString dir = s->dir();
    s->release(); // the "crash": the lock goes with the process
    s.reset();    // the destructor keeps a folder with a copy
    return dir;
}

void setDirAge(const QString &dir, int days)
{
    const time_t t = time(nullptr) - time_t(days) * 24 * 3600;
    utimbuf times{t, t};
    utime(QFile::encodeName(dir).constData(), &times);
}

void testManifest()
{
    const Recovery::Manifest m = sampleManifest();
    Recovery::Manifest back;
    check(Recovery::Manifest::fromJson(m.toJson(), &back), "M manifest parses back");
    check(back.originalPath == m.originalPath && back.originalFormat == m.originalFormat
              && back.originalMtime.toMSecsSinceEpoch() == m.originalMtime.toMSecsSinceEpoch() && back.originalSize == m.originalSize
              && back.copyName == m.copyName && back.words == m.words && back.cursor == m.cursor
              && back.pid == m.pid && back.app == m.app
              && back.writtenAt.toMSecsSinceEpoch() == m.writtenAt.toMSecsSinceEpoch(),
          "M every field survives the round trip");
    check(back.displayName() == QStringLiteral("03 Storm.odt"), "M display name is the file name");
    Recovery::Manifest untitled = m;
    untitled.originalPath.clear();
    check(untitled.displayName() == QStringLiteral("untitled"), "M untitled display name");

    Recovery::Manifest evil = m;
    evil.copyName = QStringLiteral("../../.bashrc");
    check(!Recovery::Manifest::fromJson(evil.toJson(), &back), "M a copy name outside the folder is refused");
    check(!Recovery::Manifest::fromJson("{not json", &back), "M broken JSON is refused");
    check(!Recovery::Manifest::fromJson(R"({"version":2})", &back), "M an unknown version is refused");
}

void testSession(const QString &root)
{
    QString dir;
    {
        Recovery::Session s;
        dir = s.dir();
        check(QFileInfo(dir).absolutePath() == QDir(root).absolutePath(), "S session folder is under the root", dir);
        check(!QFileInfo::exists(dir) && !s.isCreated(), "S nothing on disk before the first copy");
        QString err;
        check(s.ensureCreated(&err) && s.isCreated(), "S ensureCreated", err);
        check((QFile::permissions(dir) & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::ExeOther))
                  == 0,
              "S session folder is private (0700)");
        check(!s.hasCopy(), "S no copy yet");
        writeFile(s.copyPath(false), "odt bytes");
        check(s.commit(sampleManifest(), false, &err) && s.hasCopy(), "S commit records an ODT copy", err);
        check((QFile::permissions(s.copyPath(false)) & (QFileDevice::ReadGroup | QFileDevice::ReadOther)) == 0,
              "S the copy is private (0600)");
        // Switching to Markdown removes the ODT copy.
        writeFile(s.copyPath(true), "# md");
        check(s.commit(sampleManifest(), true, &err) && s.hasCopy() && !QFile::exists(s.copyPath(false)),
              "S a Markdown copy replaces the ODT one");
        Recovery::Manifest m;
        check(s.readManifest(&m) && m.copyName == QStringLiteral("document.md"), "S manifest names the copy");
        s.clearCopy();
        check(!s.hasCopy() && QFileInfo::exists(dir), "S clearCopy keeps the folder");
    }
    check(!QFileInfo::exists(dir), "S a session with no copy is removed when it ends");

    QString kept;
    {
        Recovery::Session s;
        QString err;
        s.ensureCreated(&err);
        writeFile(s.copyPath(false), "odt bytes");
        s.commit(sampleManifest(), false, &err);
        kept = s.dir();
    }
    check(QFile::exists(kept + QStringLiteral("/document.odt")), "S a session with a copy is kept when it ends");
    QDir(kept).removeRecursively();
}

void testClaim()
{
    Recovery::Session live;
    QString err;
    live.ensureCreated(&err);
    writeFile(live.copyPath(false), "x");
    live.commit(sampleManifest(), false, &err);
    check(!Recovery::Session::claim(live.dir()), "C a live session can't be claimed");
    bool listed = false;
    for (const auto &o : Recovery::claimOrphans()) {
        listed = listed || o.session->dir() == live.dir();
    }
    check(!listed, "C claimOrphans skips a live session");
    live.release();
    {
        auto first = Recovery::Session::claim(live.dir());
        check(first != nullptr, "C a released session can be claimed");
        check(!Recovery::Session::claim(live.dir()), "C ... but only once");
    }
    live.removeAll();
}

void testOrphans(const QString &root)
{
    QDir(root).removeRecursively();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString older = makeOrphan(now.addSecs(-3600), QStringLiteral("older.odt"));
    const QString newer = makeOrphan(now.addSecs(-60), QStringLiteral("newer.odt"));
    const QString stale = makeOrphan(now.addDays(-(Recovery::kKeepDays + 2)), QStringLiteral("stale.odt"));
    // Empty leftovers: one just made (another process setting up), one old.
    const QString young = root + QStringLiteral("/young-empty");
    const QString oldEmpty = root + QStringLiteral("/old-empty");
    QDir().mkpath(young);
    QDir().mkpath(oldEmpty);
    setDirAge(oldEmpty, 3);

    {
        std::vector<Recovery::Orphan> orphans = Recovery::claimOrphans();
        check(orphans.size() == 2, "O two orphans offered", QString::number(orphans.size()));
        if (orphans.size() == 2) {
            check(orphans[0].session->dir() == newer && orphans[1].session->dir() == older, "O newest first");
            check(orphans[0].manifest.originalPath.endsWith(QStringLiteral("newer.odt"))
                      && QFile::exists(orphans[0].copyPath),
                  "O orphan carries its manifest and copy path");
        }
        check(!QFileInfo::exists(stale), "O a copy older than kKeepDays is deleted");
        check(QFileInfo::exists(young), "O a young empty folder is left alone");
        check(!QFileInfo::exists(oldEmpty), "O an old empty folder is deleted");
        // While claimed here, a second scan (another zwriter) gets none.
        check(Recovery::claimOrphans().empty(), "O claimed orphans aren't offered twice");
    }
    // Released again (Decide Later): offered next time.
    check(Recovery::claimOrphans().size() == 2, "O released orphans are offered again");
    {
        Recovery::setDisabledForProcess(true);
        check(Recovery::claimOrphans().empty(), "O nothing offered when recovery is off for the process");
        Recovery::setDisabledForProcess(false);
    }
    QDir(root).removeRecursively();
}

void testCursorMemory()
{
    int pos = -1;
    check(!CursorMemory::recall(QStringLiteral("/nowhere/a.odt"), &pos), "R nothing stored for a new file");
    CursorMemory::remember(QStringLiteral("/docs/a.odt"), 1234);
    check(CursorMemory::recall(QStringLiteral("/docs/a.odt"), &pos) && pos == 1234, "R remember / recall");
    CursorMemory::remember(QStringLiteral("/docs/a.odt"), 99);
    check(CursorMemory::recall(QStringLiteral("/docs/a.odt"), &pos) && pos == 99, "R the newest position wins");
    for (int i = 0; i < CursorMemory::kFiles; ++i) {
        CursorMemory::remember(QStringLiteral("/docs/f%1.odt").arg(i), i + 1);
    }
    check(!CursorMemory::recall(QStringLiteral("/docs/a.odt"), &pos), "R the oldest file drops out after kFiles");
    check(CursorMemory::recall(QStringLiteral("/docs/f0.odt"), &pos) && pos == 1, "R the last kFiles are kept");
    QSettings s;
    check(s.value(QStringLiteral("cursors/order")).toStringList().size() == CursorMemory::kFiles,
          "R the order list is capped");
    s.beginGroup(QStringLiteral("cursors"));
    check(s.childKeys().size() == CursorMemory::kFiles + 1, "R old positions are removed from the settings",
          QString::number(s.childKeys().size()));
}

} // namespace

int main(int argc, char **argv)
{
    QTemporaryDir settingsDir;
    QTemporaryDir dataDir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("sbj-ee-test"));
    QCoreApplication::setApplicationName(QStringLiteral("zwriter-recovery-test"));
    const QString root = dataDir.path() + QStringLiteral("/recovery");
    Recovery::setRootDirForTesting(root);

    testManifest();
    testSession(root);
    testClaim();
    testOrphans(root);
    testCursorMemory();
    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "OK", g_failures, g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
