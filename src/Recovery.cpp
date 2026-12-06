#include "Recovery.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

namespace Recovery {

namespace {

QString g_rootOverride;
bool g_disabled = false;

constexpr auto kLockName = "session.lock";
constexpr auto kManifestName = "manifest.json";
constexpr auto kOdtCopy = "document.odt";
constexpr auto kMarkdownCopy = "document.md";

void makePrivateDir(const QString &path)
{
    QDir().mkpath(path);
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

QString isoUtc(const QDateTime &t)
{
    return t.isValid() ? t.toUTC().toString(Qt::ISODateWithMs) : QString();
}

} // namespace

QByteArray Manifest::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("version"), 1);
    o.insert(QStringLiteral("app"), app);
    o.insert(QStringLiteral("originalPath"), originalPath);
    o.insert(QStringLiteral("originalFormat"), originalFormat);
    o.insert(QStringLiteral("originalMtime"), isoUtc(originalMtime));
    o.insert(QStringLiteral("originalSize"), double(originalSize));
    o.insert(QStringLiteral("copy"), copyName);
    o.insert(QStringLiteral("writtenAt"), isoUtc(writtenAt));
    o.insert(QStringLiteral("words"), words);
    o.insert(QStringLiteral("cursor"), cursor);
    o.insert(QStringLiteral("pid"), double(pid));
    return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

bool Manifest::fromJson(const QByteArray &json, Manifest *out)
{
    QJsonParseError err{};
    const QJsonDocument d = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !d.isObject()) {
        return false;
    }
    const QJsonObject o = d.object();
    if (o.value(QStringLiteral("version")).toInt() != 1) {
        return false;
    }
    Manifest m;
    m.app = o.value(QStringLiteral("app")).toString();
    m.originalPath = o.value(QStringLiteral("originalPath")).toString();
    m.originalFormat = o.value(QStringLiteral("originalFormat")).toString();
    m.originalMtime = QDateTime::fromString(o.value(QStringLiteral("originalMtime")).toString(), Qt::ISODateWithMs);
    m.originalSize = qint64(o.value(QStringLiteral("originalSize")).toDouble(-1));
    m.copyName = o.value(QStringLiteral("copy")).toString();
    m.writtenAt = QDateTime::fromString(o.value(QStringLiteral("writtenAt")).toString(), Qt::ISODateWithMs);
    m.words = o.value(QStringLiteral("words")).toInt();
    m.cursor = o.value(QStringLiteral("cursor")).toInt();
    m.pid = qint64(o.value(QStringLiteral("pid")).toDouble());
    // Only our own two names: the manifest never points outside its folder.
    if (m.copyName != QLatin1String(kOdtCopy) && m.copyName != QLatin1String(kMarkdownCopy)) {
        return false;
    }
    if (!m.writtenAt.isValid()) {
        return false;
    }
    *out = m;
    return true;
}

QString Manifest::displayName() const
{
    return originalPath.isEmpty() ? QStringLiteral("untitled") : QFileInfo(originalPath).fileName();
}

QString rootDir()
{
    if (!g_rootOverride.isEmpty()) {
        return g_rootOverride;
    }
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/recovery");
}

void setRootDirForTesting(const QString &dir)
{
    g_rootOverride = dir;
}

void setDisabledForProcess(bool disabled)
{
    g_disabled = disabled;
}

bool disabledForProcess()
{
    return g_disabled;
}

Session::Session()
    : m_dir(rootDir() + QLatin1Char('/') + QUuid::createUuid().toString(QUuid::WithoutBraces))
{
}

Session::Session(const QString &dir)
    : m_dir(dir)
{
}

Session::~Session()
{
    if (isCreated() && !hasCopy()) {
        removeAll();
    } else {
        release();
    }
}

std::unique_ptr<Session> Session::claim(const QString &dir)
{
    std::unique_ptr<Session> s(new Session(dir));
    s->m_lock = std::make_unique<QLockFile>(dir + QLatin1Char('/') + QLatin1String(kLockName));
    // Never stale by age: only a dead owner (QLockFile checks its PID) frees it.
    s->m_lock->setStaleLockTime(0);
    if (!s->m_lock->tryLock(0)) {
        s->m_lock.reset();
        return nullptr;
    }
    return s;
}

QString Session::id() const
{
    return QFileInfo(m_dir).fileName();
}

bool Session::isCreated() const
{
    return m_lock && m_lock->isLocked();
}

bool Session::ensureCreated(QString *error)
{
    if (isCreated()) {
        return true;
    }
    makePrivateDir(rootDir());
    makePrivateDir(m_dir);
    m_lock = std::make_unique<QLockFile>(m_dir + QLatin1Char('/') + QLatin1String(kLockName));
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(0)) {
        m_lock.reset();
        if (error) {
            *error = QStringLiteral("cannot lock %1").arg(QDir::toNativeSeparators(m_dir));
        }
        return false;
    }
    return true;
}

QString Session::copyPath(bool markdown) const
{
    return m_dir + QLatin1Char('/') + QLatin1String(markdown ? kMarkdownCopy : kOdtCopy);
}

bool Session::commit(const Manifest &manifest, bool markdown, QString *error)
{
    const QString copy = copyPath(markdown);
    QFile::setPermissions(copy, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    Manifest m = manifest;
    m.copyName = QFileInfo(copy).fileName();
    QSaveFile out(m_dir + QLatin1Char('/') + QLatin1String(kManifestName));
    const QByteArray json = m.toJson();
    if (!out.open(QIODevice::WriteOnly) || out.write(json) != json.size() || !out.commit()) {
        if (error) {
            *error = out.errorString();
        }
        return false;
    }
    QFile::remove(copyPath(!markdown));
    return true;
}

bool Session::hasCopy() const
{
    Manifest m;
    return readManifest(&m) && QFile::exists(m_dir + QLatin1Char('/') + m.copyName);
}

bool Session::readManifest(Manifest *out) const
{
    QFile f(m_dir + QLatin1Char('/') + QLatin1String(kManifestName));
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    return Manifest::fromJson(f.read(64 * 1024), out);
}

void Session::clearCopy()
{
    // Manifest first: without it, a half-removed copy is never offered.
    QFile::remove(m_dir + QLatin1Char('/') + QLatin1String(kManifestName));
    QFile::remove(copyPath(false));
    QFile::remove(copyPath(true));
}

void Session::removeAll()
{
    clearCopy();
    release();
    QDir(m_dir).removeRecursively();
}

void Session::release()
{
    if (m_lock) {
        m_lock->unlock();
        m_lock.reset();
    }
}

std::vector<Orphan> claimOrphans()
{
    std::vector<Orphan> out;
    if (g_disabled) {
        return out;
    }
    const QDir root(rootDir());
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const QFileInfo &entry : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        // Before claim(): taking the lock writes into the folder, which makes
        // it look new.
        const qint64 ageSecs = entry.lastModified().secsTo(QDateTime::currentDateTime());
        std::unique_ptr<Session> s = Session::claim(entry.absoluteFilePath());
        if (!s) {
            continue; // a running window
        }
        Manifest m;
        if (!s->readManifest(&m) || !QFile::exists(entry.absoluteFilePath() + QLatin1Char('/') + m.copyName)) {
            // No copy: a window that never wrote one, or one being set up right
            // now in another process (it locks just after making the folder).
            if (ageSecs > 24 * 3600) {
                s->removeAll();
            } else {
                s->release(); // not ours: ~Session() must not remove it
            }
            continue;
        }
        if (m.writtenAt.daysTo(now) > kKeepDays) {
            s->removeAll();
            continue;
        }
        Orphan o;
        o.copyPath = entry.absoluteFilePath() + QLatin1Char('/') + m.copyName;
        o.manifest = m;
        o.session = std::move(s);
        out.push_back(std::move(o));
    }
    std::sort(out.begin(), out.end(), [](const Orphan &a, const Orphan &b) {
        return a.manifest.writtenAt > b.manifest.writtenAt;
    });
    return out;
}

} // namespace Recovery

namespace CursorMemory {

namespace {

QString keyFor(const QString &path)
{
    const QByteArray abs = QFileInfo(path).absoluteFilePath().toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(abs, QCryptographicHash::Sha1).toHex());
}

} // namespace

void remember(const QString &path, int position)
{
    if (path.isEmpty() || position < 0) {
        return;
    }
    const QString key = keyFor(path);
    QSettings s;
    QStringList order = s.value(QStringLiteral("cursors/order")).toStringList();
    order.removeAll(key);
    order.prepend(key);
    while (order.size() > kFiles) {
        s.remove(QStringLiteral("cursors/") + order.takeLast());
    }
    s.setValue(QStringLiteral("cursors/order"), order);
    s.setValue(QStringLiteral("cursors/") + key, position);
}

bool recall(const QString &path, int *position)
{
    if (path.isEmpty()) {
        return false;
    }
    QSettings s;
    const QVariant v = s.value(QStringLiteral("cursors/") + keyFor(path));
    bool ok = false;
    const int pos = v.toInt(&ok);
    if (!v.isValid() || !ok || pos < 0) {
        return false;
    }
    *position = pos;
    return true;
}

} // namespace CursorMemory
