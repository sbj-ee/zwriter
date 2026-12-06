#pragma once

// Tests that ask LibreOffice to read a file zwriter wrote (toc_preserve_test,
// book_toc_test). LibreOffice is optional, so its absence, or a LibreOffice
// that can't convert even its own fixture here, is a SKIP. If it converts the
// fixture but not zwriter's file, that's zwriter's fault: a failure, with
// LibreOffice's message (1.24.1: it refused every zwriter ODT from 1.18.0).

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QString>

struct LibreOfficeFlat {
    bool usable = false; // false: skip the LibreOffice checks (reason in `why`)
    QString flat;        // the converted .fodt text; empty if the file was refused
    QString why;
};

namespace LibreOfficeDetail {

// Converts `input` to flat ODT in `outDir`; the .fodt text, or empty with
// LibreOffice's output in *log.
inline QString toFlat(const QString &soffice, const QString &input, const QString &outDir, const QString &home,
                      QString *log)
{
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("HOME"), home); // a fresh profile, not the user's
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(home);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(soffice, {QStringLiteral("--headless"), QStringLiteral("--convert-to"), QStringLiteral("fodt"),
                      QStringLiteral("--outdir"), outDir, input});
    p.waitForFinished(120000);
    *log = QString::fromLocal8Bit(p.readAll()).trimmed();
    QFile f(QDir(outDir).filePath(QFileInfo(input).completeBaseName() + QStringLiteral(".fodt")));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

} // namespace LibreOfficeDetail

// `workDir` is scratch space (a profile and two output folders go there).
inline LibreOfficeFlat libreOfficeFlat(const QString &odt, const QString &workDir)
{
    LibreOfficeFlat out;
    const QString soffice = QStandardPaths::findExecutable(QStringLiteral("soffice"));
    if (soffice.isEmpty()) {
        out.why = QStringLiteral("LibreOffice not installed");
        return out;
    }
    const QString home = QDir(workDir).filePath(QStringLiteral("lo-home"));
    QDir().mkpath(home);
    QString log;
    const QString probe = LibreOfficeDetail::toFlat(
        soffice, QStringLiteral(ZW_SOURCE_DIR "/tests/data/toc-libreoffice.odt"),
        QDir(workDir).filePath(QStringLiteral("lo-probe")), home, &log);
    if (probe.isEmpty()) {
        out.why = QStringLiteral("LibreOffice can't convert its own fixture here: ") + log;
        return out;
    }
    out.usable = true;
    out.flat = LibreOfficeDetail::toFlat(soffice, odt, QDir(workDir).filePath(QStringLiteral("lo")), home, &log);
    if (out.flat.isEmpty()) {
        out.why = QStringLiteral("LibreOffice refused zwriter's file: ") + log;
    }
    return out;
}
