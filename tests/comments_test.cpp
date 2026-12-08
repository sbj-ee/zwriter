// Editing ODT comments (1.29.0).
//   I  Insert > Comment: a selection gets a range comment, a cursor a point comment
//   S  new comments survive save and reopen with author, date and text
//   E  editing a comment's text
//   Y  replies, linked the LibreOffice way (loext:parent-name = the thread)
//   V  resolve / reopen (loext:resolved)
//   D  delete keeps the anchored text; Undo brings a deleted comment back
//   L  a LibreOffice file with a reply round-trips unchanged
//   O  LibreOffice reads the new comment and its reply (skipped without soffice)
//   X  Markdown, plain text, print, the joined book and EPUB carry no comments
//   W  the comments pane: list, select, edit, reply, resolve, delete (offscreen)
//   K  settings: Show Comments and the comment author persist
// Run: QT_QPA_PLATFORM=offscreen ctest -R comments --output-on-failure

#include "Annotations.hpp"
#include "BookExport.hpp"
#include "BookManifest.hpp"
#include "CommentsPane.hpp"
#include "PageWidgets.hpp"
#include "Theme.hpp"
#include "DocumentIo.hpp"
#include "OdfXml.hpp"
#include "PrintLayout.hpp"
#include "ZipPackage.hpp"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QElapsedTimer>
#include <QFocusEvent>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPageLayout>
#include <QPageSize>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTreeWidget>
#include <QtTest/QTest>

#include <cmath>
#include <cstdio>
#include <memory>

#ifndef ZW_SOURCE_DIR
#define ZW_SOURCE_DIR "."
#endif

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

const QDateTime kWhen(QDate(2026, 12, 7), QTime(3, 30, 0));
const QString kText = QStringLiteral("The quick brown fox jumps over the lazy dog.");
const QChar kZw(0x200B);

QString member(const QString &odt, const QString &name)
{
    bool ok = false;
    return QString::fromUtf8(ZipPackage::readMember(odt, name, &ok));
}

QString saveTo(QTextDocument *d, const QString &path, QString *err)
{
    return DocumentIo::save(d, path, DocumentIo::Format::Odt, err) ? member(path, QStringLiteral("content.xml")) : QString();
}

bool wellFormed(const QString &xml, QString *err)
{
    OdfXml::Node root;
    return OdfXml::parse(xml.toUtf8(), &root, err);
}

int annotationStartsIn(const QString &xml)
{
    int n = 0;
    for (int at = 0; (at = xml.indexOf(QStringLiteral("<office:annotation office:name="), at)) >= 0; ++at) {
        ++n;
    }
    return n;
}

int annotationStarts(const QString &xml)
{
    return annotationStartsIn(xml);
}

// The annotation element that starts with office:name="<name>".
QString element(const QString &xml, const QString &name)
{
    const int at = xml.indexOf(QStringLiteral("<office:annotation office:name=\"%1\"").arg(name));
    if (at < 0) {
        return QString();
    }
    const int end = xml.indexOf(QStringLiteral("</office:annotation>"), at);
    return end < 0 ? QString() : xml.mid(at, end - at + int(QStringLiteral("</office:annotation>").size()));
}

QString anchoredText(const QTextDocument &d, const QString &name)
{
    for (const Annotations::Data &a : Annotations::all(&d)) {
        if (a.name == name && a.anchorStart >= 0) {
            QTextCursor c(const_cast<QTextDocument *>(&d));
            c.setPosition(a.anchorStart);
            c.setPosition(a.anchorEnd, QTextCursor::KeepAnchor);
            QString s = c.selectedText();
            s.remove(kZw);
            return s;
        }
    }
    return QStringLiteral("<none>");
}

Annotations::Data find(const QTextDocument &d, const QString &name)
{
    for (const Annotations::Data &a : Annotations::all(&d)) {
        if (a.name == name) {
            return a;
        }
    }
    return {};
}

// A document with "The quick brown fox ..." and two new comments: a range on
// "brown fox" and a point after "dog.".
struct Fixture {
    QTextDocument doc;
    QString range;
    QString point;
};

void build(Fixture *f)
{
    f->doc.setPlainText(kText);
    QTextCursor c(&f->doc);
    const int at = kText.indexOf(QStringLiteral("brown fox"));
    c.setPosition(at);
    c.setPosition(at + 9, QTextCursor::KeepAnchor);
    f->range = Annotations::insertComment(&c, QStringLiteral("Stephen B. Johnson"), QStringLiteral("Check this phrase."), kWhen);
    QTextCursor p(&f->doc);
    p.movePosition(QTextCursor::End);
    f->point = Annotations::insertComment(&p, QStringLiteral("Stephen B. Johnson"), QStringLiteral("First line\nSecond line"),
                                          kWhen.addSecs(60));
}

QString sofficePath()
{
    return QStandardPaths::findExecutable(QStringLiteral("soffice"), {QStringLiteral("/usr/bin"), QStringLiteral("/usr/local/bin"),
                                                                     QStringLiteral("/opt/libreoffice/program")});
}

// LibreOffice's own reading of `odt`, as flat ODF; empty when it can't run.
QString libreOfficeFlat(const QString &odt, const QString &dir, QString *why)
{
    const QString soffice = sofficePath();
    if (soffice.isEmpty()) {
        *why = QStringLiteral("LibreOffice is not installed");
        return QString();
    }
    QProcess lo;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("LD_LIBRARY_PATH"));
    lo.setProcessEnvironment(env);
    lo.setWorkingDirectory(dir);
    lo.setProcessChannelMode(QProcess::MergedChannels);
    lo.start(soffice, {QStringLiteral("--headless"), QStringLiteral("-env:UserInstallation=file://") + dir + QStringLiteral("/lo-profile"),
                       QStringLiteral("--convert-to"), QStringLiteral("fodt"), QStringLiteral("--outdir"), dir + QStringLiteral("/lo"), odt});
    const bool finished = lo.waitForFinished(120000);
    QFile f(dir + QStringLiteral("/lo/") + QFileInfo(odt).completeBaseName() + QStringLiteral(".fodt"));
    const QString flat = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    if (flat.isEmpty()) {
        *why = finished ? QStringLiteral("no output: ") + QString::fromLocal8Bit(lo.readAll()).trimmed() : QStringLiteral("timeout");
    }
    return flat;
}

void testInsert()
{
    Fixture f;
    build(&f);
    check(!f.range.isEmpty() && !f.point.isEmpty() && f.range != f.point, "I two comments inserted with distinct names",
          f.range + QLatin1Char(' ') + f.point);
    check(Annotations::plainTextWithoutComments(&f.doc) == kText, "I the document text is unchanged (marks aside)",
          Annotations::plainTextWithoutComments(&f.doc));
    const Annotations::Data r = find(f.doc, f.range);
    const Annotations::Data p = find(f.doc, f.point);
    check(r.range && anchoredText(f.doc, f.range) == QStringLiteral("brown fox"), "I the selection became a range comment",
          anchoredText(f.doc, f.range));
    check(!p.range && f.doc.toPlainText().endsWith(kZw), "I no selection: a point comment (one zero-width mark)");
    check(r.creator == QLatin1String("Stephen B. Johnson") && r.date == QLatin1String("2026-12-07T03:30:00")
              && r.text == QLatin1String("Check this phrase.") && !r.resolved && !r.isReply,
          "I author, date (local, LibreOffice style) and text are set", r.creator + QLatin1Char(' ') + r.date + QLatin1Char(' ') + r.text);
    check(p.text == QLatin1String("First line\nSecond line"), "I a two-line comment keeps both lines", p.text);
    check(f.doc.isModified(), "I inserting a comment marks the document modified");
    check(Annotations::all(&f.doc).size() == 2 && Annotations::all(&f.doc).first().name == f.range,
          "I comments are listed in document order");
    f.doc.undo();
    check(Annotations::all(&f.doc).size() == 1 && Annotations::plainTextWithoutComments(&f.doc) == kText
              && !f.doc.toPlainText().contains(kZw),
          "I Undo removes the point comment and its mark in one step", QString::number(Annotations::all(&f.doc).size()));
    // Text typed after a point comment inherits its format; a range comment
    // on that text must still anchor (1.29.0 bug found while testing the pane).
    {
        QTextDocument d;
        d.setPlainText(QStringLiteral("Start"));
        QTextCursor c(&d);
        c.movePosition(QTextCursor::End);
        const QString pt = Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("point"), kWhen);
        c.insertText(QStringLiteral(" typed after"));
        QTextCursor sel(&d);
        const int at = d.toPlainText().indexOf(QStringLiteral("typed"));
        sel.setPosition(at);
        sel.setPosition(at + 5, QTextCursor::KeepAnchor);
        const QString rg = Annotations::insertComment(&sel, QStringLiteral("A"), QStringLiteral("range"), kWhen);
        check(anchoredText(d, rg) == QStringLiteral("typed"), "I a range comment on text typed after a point comment anchors",
              anchoredText(d, rg));
        check(find(d, pt).name == pt && !find(d, pt).range && Annotations::all(&d).size() == 2,
              "I ... and the point comment is still a point comment");
        QTemporaryDir td;
        QString err;
        const QString xml = saveTo(&d, td.filePath(QStringLiteral("inh.odt")), &err);
        check(xml.contains(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(rg)), "I ... and it is saved with its end mark");
        QTextDocument back;
        check(DocumentIo::load(&back, td.filePath(QStringLiteral("inh.odt")), &err) && anchoredText(back, rg) == QStringLiteral("typed"),
              "I ... and reopens on 'typed'", err);
    }
    QTextDocument empty;
    QTextCursor ec(&empty);
    check(!Annotations::insertComment(&ec, QStringLiteral("A"), QString(), kWhen).isEmpty() && Annotations::all(&empty).size() == 1,
          "I a comment can be inserted into an empty document");
}

void testSaveReload(const QString &dir)
{
    Fixture f;
    build(&f);
    QString err;
    const QString out = dir + QStringLiteral("/new.odt");
    const QString xml = saveTo(&f.doc, out, &err);
    check(!xml.isEmpty() && wellFormed(xml, &err), "S saved content.xml is well-formed", err);
    const QString re = element(xml, f.range);
    check(re.contains(QStringLiteral("<dc:creator>Stephen B. Johnson</dc:creator>"))
              && re.contains(QStringLiteral("<dc:date>2026-12-07T03:30:00</dc:date>"))
              && re.contains(QStringLiteral("<text:p>Check this phrase.</text:p>")),
          "S the range comment has dc:creator, dc:date and text:p", re);
    check(xml.contains(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(f.range)),
          "S the range comment has its office:annotation-end");
    const QString pe = element(xml, f.point);
    check(pe.contains(QStringLiteral("<text:p>First line</text:p>")) && pe.contains(QStringLiteral("<text:p>Second line</text:p>"))
              && !xml.contains(QStringLiteral("office:annotation-end office:name=\"%1\"").arg(f.point)),
          "S the point comment: one text:p per line, no end mark", pe);
    check(!xml.contains(kZw), "S the zero-width mark is not written to the file");
    QTextDocument again;
    check(DocumentIo::load(&again, out, &err), "S reopened", err);
    check(Annotations::plainTextWithoutComments(&again) == kText, "S text intact after reopening",
          Annotations::plainTextWithoutComments(&again));
    const Annotations::Data r = find(again, f.range);
    check(r.text == QLatin1String("Check this phrase.") && r.date == QLatin1String("2026-12-07T03:30:00")
              && anchoredText(again, f.range) == QStringLiteral("brown fox"),
          "S range comment reopens on 'brown fox' with its text and date", anchoredText(again, f.range));
    check(find(again, f.point).text == QLatin1String("First line\nSecond line"), "S point comment reopens with both lines");
}

void testEditReplyResolve(const QString &dir)
{
    Fixture f;
    build(&f);
    f.doc.setModified(false);
    check(Annotations::setCommentText(&f.doc, f.range, QStringLiteral("Edited & <checked>.")), "E text edited");
    check(find(f.doc, f.range).text == QLatin1String("Edited & <checked>.") && f.doc.isModified(),
          "E the new text is listed and the document is modified");
    check(!Annotations::setCommentText(&f.doc, QStringLiteral("nope"), QStringLiteral("x")), "E an unknown name is refused");

    const QString r1 = Annotations::addReply(&f.doc, f.range, QStringLiteral("Alice"), QStringLiteral("A reply."), kWhen.addSecs(120));
    const QString r2 = Annotations::addReply(&f.doc, r1, QStringLiteral("Bob"), QStringLiteral("Reply to the reply."), kWhen.addSecs(180));
    check(!r1.isEmpty() && !r2.isEmpty(), "Y two replies added");
    const QList<Annotations::Data> all = Annotations::all(&f.doc);
    QStringList order;
    for (const Annotations::Data &a : all) {
        order << a.name;
    }
    check(order == QStringList{f.range, r1, r2, f.point}, "Y replies follow their thread in document order", order.join(QLatin1Char(',')));
    const Annotations::Data y1 = find(f.doc, r1);
    const Annotations::Data y2 = find(f.doc, r2);
    check(y1.isReply && y1.parent == f.range && y1.thread == f.range && y1.creator == QLatin1String("Alice"),
          "Y a reply is linked to its thread", y1.parent);
    check(y2.isReply && y2.parent == f.range, "Y a reply to a reply links to the thread's first comment (as LibreOffice does)", y2.parent);
    check(y1.anchorStart == find(f.doc, f.range).anchorStart, "Y a reply shares its thread's anchor");

    check(Annotations::setResolved(&f.doc, f.range, true) && find(f.doc, f.range).resolved, "V resolved");
    check(Annotations::setResolved(&f.doc, f.point, true) && Annotations::setResolved(&f.doc, f.point, false)
              && !find(f.doc, f.point).resolved,
          "V resolved then reopened");

    QString err;
    const QString out = dir + QStringLiteral("/replies.odt");
    const QString xml = saveTo(&f.doc, out, &err);
    check(wellFormed(xml, &err), "Y saved file is well-formed", err);
    const QString e1 = element(xml, r1);
    check(e1.contains(QStringLiteral("loext:parent-name=\"%1\"").arg(f.range)) && e1.contains(QStringLiteral("<text:p>A reply.</text:p>")),
          "Y the reply is written with loext:parent-name", e1);
    const int start = xml.indexOf(QStringLiteral("<office:annotation office:name=\"%1\"").arg(f.range));
    const int rep1 = xml.indexOf(QStringLiteral("<office:annotation office:name=\"%1\"").arg(r1));
    const int rep2 = xml.indexOf(QStringLiteral("<office:annotation office:name=\"%1\"").arg(r2));
    const int end = xml.indexOf(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(f.range));
    const int fox = xml.indexOf(QStringLiteral("brown fox"));
    check(start >= 0 && start < rep1 && rep1 < rep2 && rep2 < fox && fox < end,
          "Y replies sit right after the thread's start, before the anchored text (LibreOffice's layout)");
    check(!xml.contains(QStringLiteral("office:annotation-end office:name=\"%1\"").arg(r1)), "Y a reply has no end mark");
    check(element(xml, f.range).contains(QStringLiteral("loext:resolved=\"true\""))
              && element(xml, f.point).contains(QStringLiteral("loext:resolved=\"false\"")),
          "V loext:resolved is written");
    check(element(xml, f.range).contains(QStringLiteral("Edited &amp; &lt;checked&gt;.")), "E edited text is escaped in the file",
          element(xml, f.range));
    QTextDocument again;
    check(DocumentIo::load(&again, out, &err), "Y reopened", err);
    check(Annotations::all(&again).size() == 4 && find(again, r2).isReply && find(again, r2).parent == f.range
              && find(again, f.range).resolved && find(again, r1).text == QLatin1String("A reply."),
          "Y replies and resolved state survive a reopen", QString::number(Annotations::all(&again).size()));
}

void testDelete(const QString &dir)
{
    Fixture f;
    build(&f);
    const QString r1 = Annotations::addReply(&f.doc, f.range, QStringLiteral("Alice"), QStringLiteral("A reply."), kWhen);
    const QString r2 = Annotations::addReply(&f.doc, f.range, QStringLiteral("Bob"), QStringLiteral("Another."), kWhen);
    check(Annotations::removeComment(&f.doc, r1) && Annotations::all(&f.doc).size() == 3 && find(f.doc, r1).name.isEmpty(),
          "D deleting a reply leaves the thread and the other reply");
    check(Annotations::removeComment(&f.doc, f.range), "D deleted the range comment");
    check(Annotations::plainTextWithoutComments(&f.doc) == kText && f.doc.toPlainText().count(kZw) == 1,
          "D the anchored text stays", Annotations::plainTextWithoutComments(&f.doc));
    check(find(f.doc, f.range).name.isEmpty() && find(f.doc, r2).name.isEmpty() && Annotations::all(&f.doc).size() == 1,
          "D the comment and its replies are gone from the list", QString::number(Annotations::all(&f.doc).size()));
    check(Annotations::removeComment(&f.doc, f.point) && !f.doc.toPlainText().contains(kZw)
              && Annotations::plainTextWithoutComments(&f.doc) == kText && !Annotations::present(&f.doc),
          "D deleting a point comment removes its mark, nothing else");
    QString err;
    const QString xml = saveTo(&f.doc, dir + QStringLiteral("/deleted.odt"), &err);
    check(!xml.isEmpty() && !xml.contains(QStringLiteral("office:annotation")) && xml.contains(QStringLiteral("brown fox")),
          "D saved: no annotation left, the text is there");
    f.doc.undo(); // the point delete
    f.doc.undo(); // the range delete
    check(find(f.doc, f.range).range && anchoredText(f.doc, f.range) == QStringLiteral("brown fox") && !find(f.doc, f.point).name.isEmpty(),
          "D Undo brings deleted comments back on their anchors", anchoredText(f.doc, f.range));
    check(!find(f.doc, r2).name.isEmpty(), "D ... with the thread's remaining reply");
}

void testLibreOfficeReplies(const QString &dir)
{
    const QString fixture = QStringLiteral(ZW_SOURCE_DIR "/tests/data/comments-replies-libreoffice.odt");
    const QString src = member(fixture, QStringLiteral("content.xml"));
    check(src.contains(QStringLiteral("loext:parent-name=\"__Annotation__p1\"")), "L the LibreOffice fixture has a reply");
    QTextDocument d;
    QString err;
    check(DocumentIo::load(&d, fixture, &err), "L loaded", err);
    const QList<Annotations::Data> all = Annotations::all(&d);
    check(all.size() == 2 && all.at(0).name == QLatin1String("__Annotation__p1") && all.at(1).isReply
              && all.at(1).parent == QLatin1String("__Annotation__p1") && all.at(1).creator == QLatin1String("Alice")
              && all.at(1).resolved,
          "L the thread and its reply are listed, the reply linked and resolved", QString::number(all.size()));
    check(Annotations::plainTextWithoutComments(&d) == QStringLiteral("The quick brown fox jumps."),
          "L the reply's text is not imported as document text", Annotations::plainTextWithoutComments(&d));
    const QString xml = saveTo(&d, dir + QStringLiteral("/lo-replies.odt"), &err);
    for (const char *name : {"__Annotation__p1", "__Annotation__r1"}) {
        check(element(xml, QLatin1String(name)) == element(src, QLatin1String(name)),
              qPrintable(QStringLiteral("L %1 is written back unchanged").arg(QLatin1String(name))), element(xml, QLatin1String(name)));
    }
    const int p = xml.indexOf(QStringLiteral("office:name=\"__Annotation__p1\""));
    const int r = xml.indexOf(QStringLiteral("office:name=\"__Annotation__r1\""));
    const int e = xml.indexOf(QStringLiteral("<office:annotation-end office:name=\"__Annotation__p1\"/>"));
    check(p >= 0 && p < r && r < xml.indexOf(QStringLiteral("brown fox")) && xml.indexOf(QStringLiteral("brown fox")) < e,
          "L reply right after the parent's start; the range still covers 'brown fox'");
}

void testLibreOfficeReadsNew(const QString &dir)
{
    Fixture f;
    build(&f);
    const QString reply = Annotations::addReply(&f.doc, f.range, QStringLiteral("Alice"), QStringLiteral("Agreed."), kWhen.addSecs(300));
    Annotations::setResolved(&f.doc, reply, true);
    QString err;
    const QString out = dir + QStringLiteral("/for-lo.odt");
    saveTo(&f.doc, out, &err);
    QString why;
    const QString flat = libreOfficeFlat(out, dir, &why);
    if (flat.isEmpty()) {
        std::printf("SKIP  O %s\n", qPrintable(why));
        return;
    }
    // LibreOffice renames comments on load; match by content.
    const QRegularExpression ann(QStringLiteral("<office:annotation( [^>]*)?>(.*?)</office:annotation>"),
                                 QRegularExpression::DotMatchesEverythingOption);
    QString parentName, replyAttrs, rangeBody, pointBody, replyBody;
    for (auto it = ann.globalMatch(flat); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        const QString attrs = m.captured(1);
        const QString body = m.captured(2);
        const QString name = QRegularExpression(QStringLiteral("office:name=\"([^\"]+)\"")).match(attrs).captured(1);
        if (body.contains(QLatin1String("Check this phrase."))) {
            rangeBody = body;
            parentName = name;
        } else if (body.contains(QLatin1String("Agreed."))) {
            replyBody = body;
            replyAttrs = attrs;
        } else if (body.contains(QLatin1String("Second line"))) {
            pointBody = body;
        }
    }
    check(rangeBody.contains(QLatin1String("Stephen B. Johnson")) && rangeBody.contains(QLatin1String("2026-12-07T03:30:00")),
          "O LibreOffice reads the new range comment with author and date", rangeBody);
    check(!parentName.isEmpty() && flat.contains(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(parentName)),
          "O ... and its range end", parentName);
    QString mid;
    {
        const QRegularExpression re(QStringLiteral("Check this phrase\\..*?</office:annotation>(.*?)<office:annotation-end"),
                                    QRegularExpression::DotMatchesEverythingOption);
        mid = re.match(flat).captured(1);
        mid.remove(QRegularExpression(QStringLiteral("<office:annotation .*?</office:annotation>"),
                                      QRegularExpression::DotMatchesEverythingOption));
        mid.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    }
    check(mid == QStringLiteral("brown fox"), "O LibreOffice anchors it on 'brown fox'", mid);
    check(pointBody.contains(QLatin1String("First line")), "O LibreOffice reads the point comment", pointBody);
    check(replyBody.contains(QLatin1String("Alice")) && replyAttrs.contains(QStringLiteral("loext:parent-name=\"%1\"").arg(parentName))
              && replyAttrs.contains(QLatin1String("loext:resolved=\"true\"")),
          "O LibreOffice reads the reply as a reply to that comment, resolved", replyAttrs);
}

void testNoLeak(const QString &dir)
{
    Fixture f;
    build(&f);
    Annotations::addReply(&f.doc, f.range, QStringLiteral("Alice"), QStringLiteral("A reply."), kWhen);
    QString err;
    const QString odt = dir + QStringLiteral("/leak.odt");
    saveTo(&f.doc, odt, &err);
    QTextDocument d;
    check(DocumentIo::load(&d, odt, &err), "X reopened a file with new comments", err);
    auto clean = [](const QString &s) {
        return !s.contains(QLatin1String("Check this phrase")) && !s.contains(QLatin1String("First line"))
            && !s.contains(QLatin1String("A reply.")) && !s.contains(QLatin1String("Stephen B. Johnson")) && !s.contains(kZw);
    };
    for (const auto &[fmt, ext] : {std::pair{DocumentIo::Format::Markdown, "md"}, std::pair{DocumentIo::Format::Txt, "txt"}}) {
        const QString p = dir + QStringLiteral("/leak.") + QLatin1String(ext);
        check(DocumentIo::save(&d, p, fmt, &err), "X saved", err);
        QFile file(p);
        const QString s = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        check(s.contains(kText) && clean(s), qPrintable(QStringLiteral("X %1: text, no comments, no marks").arg(QLatin1String(ext))), s);
    }
    std::unique_ptr<QTextDocument> pc(PrintLayout::copyForPrint(d));
    check(pc->toPlainText().contains(kText) && clean(pc->toPlainText()), "X print / PDF copy: no comments, no marks");
    const QString bdir = dir + QStringLiteral("/book");
    QDir().mkpath(bdir);
    QFile::copy(odt, bdir + QStringLiteral("/01 Comments.odt"));
    BookManifest book = BookManifest::fromFolder(bdir);
    book.setTitle(QStringLiteral("Comments"));
    const QPageLayout layout(QPageSize(QPageSize::A5), QPageLayout::Portrait, QMarginsF(15, 15, 15, 20), QPageLayout::Millimeter);
    PrintLayout::Page page;
    page.sheetMm = PrintLayout::sheetSizeMm(layout);
    page.marginsMm = layout.margins(QPageLayout::Millimeter);
    BookExport::Options opt;
    BookExport::Result r = BookExport::build(book, opt, page, QFont(QStringLiteral("Sans Serif"), 12));
    const QString joined = r.doc ? r.doc->toPlainText() : QString();
    check(joined.contains(QStringLiteral("brown fox")) && clean(joined), "X joined book (print/PDF): no comments, no marks");
    const QString epub = dir + QStringLiteral("/leak.epub");
    check(BookExport::writeEpub(book, opt, epub, &err), "X EPUB written", err);
    const QString ch = member(epub, QStringLiteral("OEBPS/ch01.xhtml"));
    check(ch.contains(QStringLiteral("brown fox")) && clean(ch), "X EPUB chapter: no comments, no marks");
}

void testPane(const QString &dir)
{
    QTextEdit editor;
    editor.resize(500, 300);
    Fixture f;
    build(&f);
    editor.setDocument(&f.doc);
    CommentsPane pane;
    pane.resize(280, 420);
    check(pane.commentCount() == 0 && !pane.emptyLabel()->isHidden(), "W no editor: empty state shown");
    QSignalSpy rebuilt(&pane, &CommentsPane::rebuilt);
    pane.attachEditor(&editor);
    check(pane.commentCount() == 2 && pane.tree()->topLevelItemCount() == 2 && pane.emptyLabel()->isHidden(),
          "W two comments listed", QString::number(pane.commentCount()));
    check(pane.tree()->topLevelItem(0)->text(0).startsWith(QStringLiteral("Stephen B. Johnson · 2026-12-07 03:30"))
              && pane.tree()->topLevelItem(0)->text(0).contains(QStringLiteral("Check this phrase.")),
          "W an entry shows author, date and text", pane.tree()->topLevelItem(0)->text(0));
    check(!pane.textEdit()->isEnabled(), "W nothing selected: the edit controls are off");

    QSignalSpy activated(&pane, &CommentsPane::commentActivated);
    check(pane.selectComment(f.range), "W selected the range comment");
    check(editor.textCursor().selectedText() == QStringLiteral("brown fox") && activated.count() == 1,
          "W selecting a comment selects its anchor in the page", editor.textCursor().selectedText());
    check(pane.textEdit()->toPlainText() == QLatin1String("Check this phrase.") && pane.textEdit()->isEnabled(),
          "W the text box shows the comment");

    check(pane.editCurrent(QStringLiteral("Changed in the pane.")) && find(f.doc, f.range).text == QLatin1String("Changed in the pane."),
          "W Save Text edits the comment");
    pane.replyEdit()->setText(QStringLiteral("Pane reply"));
    pane.findChild<QPushButton *>(QStringLiteral("commentsReplyButton"))->click();
    check(pane.commentCount() == 3 && pane.tree()->topLevelItem(0)->childCount() == 1 && pane.replyEdit()->text().isEmpty(),
          "W Reply adds a reply under the thread and clears the box", QString::number(pane.commentCount()));
    const QString reply = pane.currentName();
    check(find(f.doc, reply).isReply && find(f.doc, reply).creator == CommentsPane::author(),
          "W the new reply is selected and written by the Preferences author", find(f.doc, reply).creator);

    check(pane.selectComment(f.range) && pane.resolveButton()->text() == QLatin1String("Resolve"), "W Resolve offered");
    pane.resolveButton()->click();
    check(find(f.doc, f.range).resolved && pane.resolveButton()->text() == QLatin1String("Reopen")
              && pane.tree()->topLevelItem(0)->text(0).contains(QStringLiteral("Resolved")),
          "W Resolve marks it resolved, then offers Reopen", pane.resolveButton()->text());
    pane.resolveButton()->click();
    check(!find(f.doc, f.range).resolved, "W Reopen");

    // Typing in the page refreshes the list after the debounce.
    rebuilt.clear();
    QTextCursor c(&f.doc);
    c.movePosition(QTextCursor::End);
    c.insertText(QStringLiteral(" More."));
    QTextCursor sel(&f.doc);
    const int at = Annotations::plainTextWithoutComments(&f.doc).indexOf(QStringLiteral("More"));
    sel.setPosition(at + 1);
    sel.setPosition(at + 5, QTextCursor::KeepAnchor);
    Annotations::insertComment(&sel, QStringLiteral("Z"), QStringLiteral("late"), kWhen);
    check(pane.commentCount() == 3, "W not rebuilt on every keystroke");
    check(rebuilt.wait(2000) && pane.commentCount() == 4, "W rebuilt after the debounce", QString::number(pane.commentCount()));

    check(pane.selectComment(f.range), "W selected the thread again");
    pane.findChild<QPushButton *>(QStringLiteral("commentsDelete"))->click();
    check(pane.commentCount() == 2 && Annotations::plainTextWithoutComments(&f.doc).startsWith(kText),
          "W Delete removes the thread with its reply; the text stays", QString::number(pane.commentCount()));

    // Screenshot for the pull request (not a test).
    if (!qEnvironmentVariableIsEmpty("ZW_COMMENTS_SHOT")) {
        pane.grab().save(qEnvironmentVariable("ZW_COMMENTS_SHOT"));
    }
    Q_UNUSED(dir);
}

// A point comment inside a range, a range over a point comment (cross-review
// of 1.29.0): neither may change the other.
void testPointAndRange(const QString &dir)
{
    QString err;
    {
        QTextDocument d;
        d.setPlainText(kText);
        QTextCursor c(&d);
        const int at = kText.indexOf(QStringLiteral("brown fox"));
        c.setPosition(at);
        c.setPosition(at + 9, QTextCursor::KeepAnchor);
        const QString rg = Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("range"), kWhen);
        QTextCursor p(&d);
        p.setPosition(at + 3); // bro|wn
        const QString pt = Annotations::insertComment(&p, QStringLiteral("A"), QStringLiteral("point"), kWhen);
        check(anchoredText(d, rg) == QStringLiteral("brown fox") && !find(d, pt).range && find(d, rg).range,
              "P a point comment inside a range leaves the range on 'brown fox'", anchoredText(d, rg));
        const QString out = dir + QStringLiteral("/pir.odt");
        const QString xml = saveTo(&d, out, &err);
        const int start = xml.indexOf(QStringLiteral("<office:annotation office:name=\"%1\"").arg(rg));
        const int pnt = xml.indexOf(QStringLiteral("<office:annotation office:name=\"%1\"").arg(pt));
        const int end = xml.indexOf(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(rg));
        check(start >= 0 && start < pnt && pnt < end, "P saved: range start, then the point inside it, then the range end");
        const int fox = xml.indexOf(QStringLiteral("fox"));
        check(fox >= 0 && fox < end && xml.indexOf(QStringLiteral("jumps")) > end, "P the range ends right after 'fox'");
        QTextDocument back;
        check(DocumentIo::load(&back, out, &err), "P reopened", err);
        check(anchoredText(back, rg) == QStringLiteral("brown fox") && !find(back, pt).range && Annotations::all(&back).size() == 2,
              "P after reload the range is still 'brown fox' and the point is a point", anchoredText(back, rg));
        const QString xml2 = saveTo(&back, dir + QStringLiteral("/pir2.odt"), &err);
        check(xml2.contains(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(rg)) && annotationStarts(xml2) == 2,
              "P and it saves again unchanged in shape");
        // Type inside the range, around the point: the range keeps growing.
        QTextCursor t(&back);
        t.setPosition(Annotations::all(&back).first().anchorStart + 1);
        t.insertText(QStringLiteral("X"));
        check(anchoredText(back, rg).contains(QLatin1Char('X')) && anchoredText(back, rg).endsWith(QStringLiteral("fox")),
              "P typing inside the range keeps it covering its end", anchoredText(back, rg));
    }
    {
        // A range over an existing point mark.
        QTextDocument d;
        d.setPlainText(QStringLiteral("Hello world"));
        QTextCursor p(&d);
        p.setPosition(5);
        const QString pt = Annotations::insertComment(&p, QStringLiteral("A"), QStringLiteral("point"), kWhen);
        QTextCursor c(&d);
        c.setPosition(0);
        c.setPosition(d.characterCount() - 1, QTextCursor::KeepAnchor);
        const QString rg = Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("range"), kWhen);
        check(find(d, rg).range && anchoredText(d, rg) == QStringLiteral("Hello world"),
              "R a range over a point mark anchors on the text", anchoredText(d, rg));
        check(!find(d, pt).range && Annotations::all(&d).size() == 2, "R ... and the point comment stays a point comment");
        const QString out = dir + QStringLiteral("/rop.odt");
        const QString xml = saveTo(&d, out, &err);
        check(annotationStartsIn(xml) == 2 && xml.contains(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(rg))
                  && !xml.contains(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(pt)),
              "R saved: the range has an end, the point has none");
        QTextDocument back;
        check(DocumentIo::load(&back, out, &err) && find(back, rg).range && !find(back, pt).range
                  && anchoredText(back, rg) == QStringLiteral("Hello world"),
              "R reopened with a range and a point", err);
        // A selection that is only the mark makes a point comment, not an orphan.
        QTextDocument e;
        e.setPlainText(QStringLiteral("ab"));
        QTextCursor ec(&e);
        ec.setPosition(1);
        const QString mk = Annotations::insertComment(&ec, QStringLiteral("A"), QStringLiteral("p"), kWhen);
        QTextCursor only(&e);
        only.setPosition(1);
        only.setPosition(2, QTextCursor::KeepAnchor);
        const QString second = Annotations::insertComment(&only, QStringLiteral("A"), QStringLiteral("q"), kWhen);
        check(!second.isEmpty() && !find(e, second).range && !find(e, mk).range && Annotations::all(&e).size() == 2
                  && e.toPlainText().count(kZw) == 2,
              "R selecting only a comment mark gives a point comment of its own");
    }
}

void testHostileReplies(const QString &dir)
{
    Q_UNUSED(dir);
    QTextDocument d;
    d.setPlainText(kText);
    QTextCursor c(&d);
    c.setPosition(4);
    c.setPosition(9, QTextCursor::KeepAnchor);
    const QString root = Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("root"), kWhen);
    QStringList names;
    for (int i = 0; i < 38; ++i) {
        names << Annotations::addReply(&d, root, QStringLiteral("B"), QStringLiteral("r%1").arg(i), kWhen);
    }
    const char *prop = "zwriter.annotationReplies";
    // A cycle, no root: r0 -> r1 -> r0. Adding a reply must stop walking up.
    QVariantMap cycle;
    cycle.insert(names[0], QStringList{names[1]});
    cycle.insert(names[1], QStringList{names[0]});
    d.setProperty(prop, cycle);
    QElapsedTimer t;
    t.start();
    const QString viaCycle = Annotations::addReply(&d, names[0], QStringLiteral("C"), QStringLiteral("x"), kWhen);
    check(!viaCycle.isEmpty() && t.elapsed() < 2000, "H a reply to a comment in a reply cycle terminates", QString::number(t.elapsed()));
    // A diamond chain 18 levels deep: each level lists the next two, both of which list the next two.
    QVariantMap diamond;
    diamond.insert(root, QStringList{names[0], names[1]});
    for (int level = 0; level < 18; ++level) {
        const int a = level * 2, b = level * 2 + 1;
        if (a + 3 >= names.size()) {
            break;
        }
        const QStringList next{names[a + 2], names[a + 3]};
        diamond.insert(names[a], next);
        diamond.insert(names[b], next);
    }
    d.setProperty(prop, diamond);
    t.restart();
    const QList<Annotations::Data> listed = Annotations::all(&d);
    QString err;
    const QString xml = saveTo(&d, QDir(dir).filePath(QStringLiteral("hostile.odt")), &err);
    check(t.elapsed() < 3000 && listed.size() <= 40 && !xml.isEmpty(),
          "H a 18-level duplicate-name reply tree lists and saves quickly", QString::number(t.elapsed()) + QStringLiteral(" ms, ")
              + QString::number(listed.size()) + QStringLiteral(" listed"));
    int starts = 0;
    for (int at = 0; (at = xml.indexOf(QStringLiteral("<office:annotation office:name="), at)) >= 0; ++at) {
        ++starts;
    }
    check(starts <= 40, "H each comment is written once", QString::number(starts));
}

// The comment text box (cross-review of 1.29.0): it belongs to one comment of
// one document, and writes only what the user typed.
void testPaneBox(const QString &dir)
{
    auto focusOut = [](CommentsPane &pane) {
        QFocusEvent ev(QEvent::FocusOut);
        QApplication::sendEvent(pane.textEdit(), &ev);
    };
    auto user = [](CommentsPane &pane, const QString &text) { pane.textEdit()->setPlainText(text); };
    QTextEdit editor;
    Fixture f;
    build(&f);
    editor.setDocument(&f.doc);
    CommentsPane pane;
    pane.show();
    pane.attachEditor(&editor);
    const QString aText = find(f.doc, f.range).text;
    const QString bText = find(f.doc, f.point).text;

    // Typing, then leaving the box, saves into that comment; leaving without typing writes nothing.
    pane.selectComment(f.range);
    check(pane.textEdit()->toPlainText() == aText && !pane.boxIsDirty(), "B selecting a comment loads its text, clean");
    f.doc.setModified(false);
    focusOut(pane);
    check(!f.doc.isModified() && find(f.doc, f.range).text == aText, "B leaving an untouched box writes nothing");
    user(pane, QStringLiteral("typed in A"));
    check(pane.boxIsDirty(), "B typing marks the box edited");
    focusOut(pane);
    check(find(f.doc, f.range).text == QLatin1String("typed in A") && !pane.boxIsDirty()
              && pane.tree()->topLevelItem(0)->text(0).contains(QStringLiteral("typed in A")),
          "B leaving an edited box saves it, and the list shows it");

    // Keyboard Down to the other comment: the box shows B, and Tab in/out does not touch B.
    pane.selectComment(f.range);
    pane.tree()->setFocus();
    QTest::keyClick(pane.tree(), Qt::Key_Down);
    check(pane.currentName() == f.point && pane.textEdit()->toPlainText() == bText && !pane.boxIsDirty(),
          "B arrow Down loads the next comment into the box", pane.currentName());
    focusOut(pane);
    check(find(f.doc, f.point).text == bText && find(f.doc, f.range).text == QLatin1String("typed in A"),
          "B Down then Tab in and out changes neither comment");

    // Edited A, then select B from the list: A keeps the typing, B is unchanged.
    pane.selectComment(f.range);
    user(pane, QStringLiteral("A again"));
    pane.selectComment(f.point);
    check(find(f.doc, f.range).text == QLatin1String("A again") && find(f.doc, f.point).text == bText
              && pane.textEdit()->toPlainText() == bText,
          "B switching comments commits to the one that was edited, never to the new one");

    // Reply, then focus-out: the reply and its thread are unchanged.
    pane.selectComment(f.range);
    const QString reply = pane.replyToCurrent(QStringLiteral("a reply"));
    check(pane.currentName() == reply && pane.textEdit()->toPlainText() == QLatin1String("a reply") && !pane.boxIsDirty(),
          "B after Reply the box shows the new reply");
    focusOut(pane);
    check(find(f.doc, reply).text == QLatin1String("a reply") && find(f.doc, f.range).text == QLatin1String("A again"),
          "B Reply then focus-out changes neither the reply nor the thread");

    // Delete clears and disables the box.
    pane.selectComment(f.point);
    pane.deleteCurrent();
    check(pane.textEdit()->toPlainText().isEmpty() || pane.currentName().isEmpty() == false, "B after Delete the box is not stale");
    pane.selectComment(f.range);
    pane.deleteCurrent();
    check(pane.commentCount() == 0 && pane.textEdit()->toPlainText().isEmpty() && !pane.textEdit()->isEnabled(),
          "B with no comments the box is empty and disabled");

    // Document switch inside the 300 ms window: nothing is written across.
    {
        QTextDocument a;
        a.setPlainText(kText);
        QTextCursor ac(&a);
        ac.setPosition(4);
        ac.setPosition(9, QTextCursor::KeepAnchor);
        const QString name = Annotations::insertComment(&ac, QStringLiteral("A"), QStringLiteral("doc A"), kWhen);
        QTextDocument b;
        b.setPlainText(kText);
        QTextCursor bc(&b);
        bc.setPosition(4);
        bc.setPosition(9, QTextCursor::KeepAnchor);
        const QString nameB = Annotations::insertComment(&bc, QStringLiteral("B"), QStringLiteral("doc B"), kWhen);
        check(name == nameB, "B (setup) both documents have a comment of the same name", name + QLatin1Char('/') + nameB);
        QString err;
        const QString fileB = dir + QStringLiteral("/docb.odt");
        check(DocumentIo::save(&b, fileB, DocumentIo::Format::Odt, &err), "B (setup) saved document B", err);

        // (1) a different QTextDocument is set on the editor
        QTextEdit ed2;
        ed2.setDocument(&a);
        CommentsPane p2;
        p2.attachEditor(&ed2);
        p2.selectComment(name);
        p2.textEdit()->setPlainText(QStringLiteral("typed for A"));
        ed2.setDocument(&b);
        QFocusEvent out(QEvent::FocusOut);
        QApplication::sendEvent(p2.textEdit(), &out);
        check(find(b, nameB).text == QLatin1String("doc B") && find(a, name).text == QLatin1String("doc A"),
              "B document switched before the refresh: nothing written into either document");

        // (2) the same QTextDocument object gets another file loaded into it
        QTextEdit ed3;
        ed3.setDocument(&a);
        CommentsPane p3;
        p3.attachEditor(&ed3);
        p3.selectComment(name);
        p3.textEdit()->setPlainText(QStringLiteral("typed for A again"));
        check(DocumentIo::load(&a, fileB, &err), "B (setup) loaded B into the same document object", err);
        QApplication::sendEvent(p3.textEdit(), &out);
        check(find(a, name).text == QLatin1String("doc B"),
              "B a file loaded into the same document object during the window: no write across", find(a, name).text);
    }
}

// 1.29.1 polish: pane fields follow the app theme; anchored ranges are highlighted.
double contrast(const QColor &a, const QColor &b)
{
    auto lum = [](const QColor &c) {
        auto f = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * f(c.redF()) + 0.7152 * f(c.greenF()) + 0.0722 * f(c.blueF());
    };
    const double la = lum(a), lb = lum(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

void testPaneTheme()
{
    const QPalette savedAppPalette = QApplication::palette();
    for (const char *id : {"paper", "dark", "inverse"}) {
        const ThemeColors c = Theme::colors(QLatin1String(id));
        CommentsPane pane;
        pane.resize(280, 420);
        pane.applyTheme(c);
        pane.show();
        QApplication::processEvents();
        const QString tag = QStringLiteral("[%1] ").arg(QLatin1String(id));
        check(pane.inputBackground() == c.inputBg && pane.inputTextColor() == c.fg && pane.placeholderColor() == c.muted,
              qPrintable(tag + QStringLiteral("T the pane's fields use the app theme's input, text and placeholder colours")),
              pane.inputBackground().name() + QLatin1Char(' ') + pane.inputTextColor().name() + QLatin1Char(' ')
                  + pane.placeholderColor().name() + QStringLiteral(" want ") + c.inputBg.name() + QLatin1Char(' ') + c.fg.name());
        // Rendered: the text box and the Reply field are the theme's input colour.
        const QImage img = pane.grab().toImage();
        auto sample = [&](QWidget *w) {
            const QPoint at = w->mapTo(&pane, QPoint(w->width() - 12, w->height() / 2));
            return img.pixelColor(at);
        };
        const QColor box = sample(pane.textEdit());
        const QColor reply = sample(pane.replyEdit());
        check(box == c.inputBg && reply == c.inputBg,
              qPrintable(tag + QStringLiteral("T rendered text box and Reply field are the theme input colour")),
              box.name() + QLatin1Char(' ') + reply.name());
        check(contrast(c.muted, c.inputBg) >= 3.0,
              qPrintable(tag + QStringLiteral("T the placeholder colour contrasts with the field (at least 3:1)")),
              QString::number(contrast(c.muted, c.inputBg), 'f', 2));
        // The system switches appearance: the rendered fields keep the app theme.
        QPalette foreign = QApplication::palette();
        foreign.setColor(QPalette::Base, QColor(0, 0, 0));
        foreign.setColor(QPalette::PlaceholderText, QColor(20, 20, 20));
        QApplication::setPalette(foreign);
        QApplication::processEvents();
        const QImage after = pane.grab().toImage();
        auto sampleAfter = [&](QWidget *w) {
            const QPoint at = w->mapTo(&pane, QPoint(w->width() - 12, w->height() / 2));
            return after.pixelColor(at);
        };
        check(sampleAfter(pane.textEdit()) == c.inputBg && sampleAfter(pane.replyEdit()) == c.inputBg,
              qPrintable(tag + QStringLiteral("T rendered after a system palette change: still the app theme")),
              sampleAfter(pane.textEdit()).name());
        // Restyling is bounded: the palette change (and anything restyling
        // itself causes) leads to a small, fixed number of styleInputs() calls.
        const int before = pane.styleInputsCalls();
        QApplication::setPalette(savedAppPalette);
        for (int i = 0; i < 5; ++i) {
            QApplication::processEvents();
        }
        const int calls = pane.styleInputsCalls() - before;
        check(calls <= 3, qPrintable(tag + QStringLiteral("T one system palette change: a bounded number of restyles")),
              QString::number(calls));
        const int beforeTheme = pane.styleInputsCalls();
        pane.applyTheme(Theme::colors(QLatin1String(id)));
        for (int i = 0; i < 5; ++i) {
            QApplication::processEvents();
        }
        const int themeCalls = pane.styleInputsCalls() - beforeTheme;
        check(themeCalls <= 3, qPrintable(tag + QStringLiteral("T re-applying the zwriter theme: a bounded number of restyles")),
              QString::number(themeCalls));
        QApplication::setPalette(savedAppPalette);
    }
    QApplication::setPalette(savedAppPalette);
    check(QApplication::palette() == savedAppPalette, "T the application palette is restored after the test");
}

// How much `img` differs from `base`: the summed colour distance (a stronger
// tint, or a tint plus an underline, always gives a larger number; a pixel
// count can stay the same when both already exceed a threshold).
qint64 differenceSum(const QImage &img, const QImage &base)
{
    qint64 n = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const QColor a = img.pixelColor(x, y), b = base.pixelColor(x, y);
            n += std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue());
        }
    }
    return n;
}

// Count pixels in `img` that differ from `base` by more than a little.
int changedPixels(const QImage &img, const QImage &base)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const QColor a = img.pixelColor(x, y), b = base.pixelColor(x, y);
            if (std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) > 24) {
                ++n;
            }
        }
    }
    return n;
}

void testHighlight(const QString &dir)
{
    for (const bool dark : {false, true}) {
        const QString tag = dark ? QStringLiteral("[dark] ") : QStringLiteral("[light] ");
        PageTextEdit ed;
        ed.resize(700, 200);
        ed.setDarkPage(dark);
        QPalette pal = ed.palette();
        pal.setColor(QPalette::Base, dark ? QColor(20, 21, 23) : QColor(250, 247, 241));
        pal.setColor(QPalette::Text, dark ? QColor(230, 230, 230) : QColor(26, 26, 26));
        ed.setPalette(pal);
        ed.viewport()->setPalette(pal);
        ed.setStyleSheet(QStringLiteral("QTextEdit { background-color: %1; color: %2; }")
                             .arg(dark ? "#141517" : "#faf7f1", dark ? "#e6e6e6" : "#1a1a1a"));
        ed.setPlainText(kText);
        ed.show();
        QApplication::processEvents();
        const QImage plain = ed.viewport()->grab().toImage();

        QTextCursor c(ed.document());
        const int at = kText.indexOf(QStringLiteral("brown fox"));
        c.setPosition(at);
        c.setPosition(at + 9, QTextCursor::KeepAnchor);
        const QString rg = Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("range"), kWhen);
        QTextCursor z(ed.document());
        z.setPosition(0);
        ed.setTextCursor(z);
        QApplication::processEvents();
        const QImage on = ed.viewport()->grab().toImage();
        const int onPixels = changedPixels(on, plain);
        check(onPixels > 150, qPrintable(tag + QStringLiteral("L Show Comments on: the anchored range is highlighted")),
              QString::number(onPixels));
        check(ed.commentHighlights().size() == 1, qPrintable(tag + QStringLiteral("L one highlight for the range")));

        ed.setSelectedComment(rg);
        QApplication::processEvents();
        const QImage sel = ed.viewport()->grab().toImage();
        const int selPixels = changedPixels(sel, plain);
        const qint64 onSum = differenceSum(on, plain);
        const qint64 selSum = differenceSum(sel, plain);
        check(selSum > onSum + onSum / 5 && selPixels >= onPixels && ed.commentHighlights().size() == 1,
              qPrintable(tag + QStringLiteral("L selected in the pane: stronger highlight (and underline)")),
              QStringLiteral("%1 -> %2 (summed colour difference)").arg(onSum).arg(selSum));
        ed.setSelectedComment(QString());

        ed.setShowComments(false);
        QApplication::processEvents();
        const QImage off = ed.viewport()->grab().toImage();
        check(changedPixels(off, plain) < 20 && ed.commentHighlights().isEmpty(),
              qPrintable(tag + QStringLiteral("L Show Comments off: no highlight")), QString::number(changedPixels(off, plain)));
        ed.setShowComments(true);
    }

    // Saved ODT carries no highlight formatting.
    QTextDocument d;
    d.setPlainText(kText);
    QTextCursor c(&d);
    const int at = kText.indexOf(QStringLiteral("brown fox"));
    c.setPosition(at);
    c.setPosition(at + 9, QTextCursor::KeepAnchor);
    Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("range"), kWhen);
    QString err;
    const QString xml = saveTo(&d, dir + QStringLiteral("/hl.odt"), &err);
    check(!xml.isEmpty() && !xml.contains(QStringLiteral("background-color")) && !xml.contains(QStringLiteral("fo:background")),
          "L the saved ODT has no highlight / background formatting", err);
    bool bg = false;
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            bg = bg || it.fragment().charFormat().hasProperty(QTextFormat::BackgroundBrush);
        }
    }
    check(!bg, "L the document's character formats have no background");

    // Markdown output too.
    const QString md = dir + QStringLiteral("/hl.md");
    check(DocumentIo::save(&d, md, DocumentIo::Format::Markdown, &err), "L saved Markdown", err);
    QFile mf(md);
    const QString mdText = mf.open(QIODevice::ReadOnly) ? QString::fromUtf8(mf.readAll()) : QString();
    check(mdText.contains(QStringLiteral("brown fox")) && !mdText.contains(QStringLiteral("background"))
              && !mdText.contains(QStringLiteral("<mark")) && !mdText.contains(QStringLiteral("range")),
          "L the saved Markdown has no highlight markup and no comment", mdText);

    // Focus mode and the comment highlight coexist: the combiner keeps both.
    {
        PageTextEdit ed;
        ed.resize(700, 200);
        ed.setPlainText(kText);
        ed.show();
        QTextCursor c(ed.document());
        const int at = kText.indexOf(QStringLiteral("brown fox"));
        c.setPosition(at);
        c.setPosition(at + 9, QTextCursor::KeepAnchor);
        Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("range"), kWhen);
        QApplication::processEvents();
        ed.viewport()->grab();
        check(ed.extraSelections().size() == 1, "F comment highlight is an extra selection", QString::number(ed.extraSelections().size()));
        QTextEdit::ExtraSelection focus;
        focus.cursor = QTextCursor(ed.document());
        focus.cursor.setPosition(0);
        focus.cursor.setPosition(4, QTextCursor::KeepAnchor);
        focus.format.setForeground(QColor(Qt::gray));
        ed.setFocusSelections({focus});
        check(ed.extraSelections().size() == 2, "F Focus mode on: both selections are set", QString::number(ed.extraSelections().size()));
        ed.setShowComments(false);
        check(ed.extraSelections().size() == 1 && ed.extraSelections().first().format.hasProperty(QTextFormat::ForegroundBrush),
              "F Show Comments off: the focus selection stays", QString::number(ed.extraSelections().size()));
        ed.setShowComments(true);
        check(ed.extraSelections().size() == 2, "F Show Comments on again: both", QString::number(ed.extraSelections().size()));
        ed.setFocusSelections({});
        check(ed.extraSelections().size() == 1 && ed.extraSelections().first().format.hasProperty(QTextFormat::BackgroundBrush),
              "F Focus mode off: the comment highlight stays", QString::number(ed.extraSelections().size()));
    }
}

// A reply selected in the pane: its thread's anchored range is strong and underlined.
void testReplySelected()
{
    PageTextEdit ed;
    ed.resize(700, 200);
    ed.setPlainText(kText);
    ed.show();
    QTextCursor c(ed.document());
    const int at = kText.indexOf(QStringLiteral("brown fox"));
    c.setPosition(at);
    c.setPosition(at + 9, QTextCursor::KeepAnchor);
    const QString rg = Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("range"), kWhen);
    const QString r1 = Annotations::addReply(ed.document(), rg, QStringLiteral("B"), QStringLiteral("reply"), kWhen.addSecs(60));
    const QString r2 = Annotations::addReply(ed.document(), r1, QStringLiteral("C"), QStringLiteral("reply to reply"), kWhen.addSecs(90));
    QTextCursor z(ed.document());
    z.setPosition(0);
    ed.setTextCursor(z);
    CommentsPane pane;
    pane.attachEditor(&ed);
    QObject::connect(&pane, &CommentsPane::currentCommentChanged, &ed,
                     [&ed](const QString &name) { ed.setSelectedComment(name); });
    QApplication::processEvents();
    const QImage on = ed.viewport()->grab().toImage();
    auto strongCount = [&]() {
        int n = 0;
        for (const Annotations::Highlight &h : Annotations::highlights(ed.document(), ed.selectedComment())) {
            n += h.strong ? 1 : 0;
        }
        return n;
    };
    check(pane.selectComment(r1), "R selected the reply in the pane");
    QApplication::processEvents();
    check(ed.selectedComment() == r1 && Annotations::threadRoot(ed.document(), r1) == rg && strongCount() == 1,
          "R a selected reply marks its thread's range strong", ed.selectedComment() + QLatin1Char(' ') + QString::number(strongCount()));
    const QImage selReply = ed.viewport()->grab().toImage();
    check(pane.selectComment(r2), "R selected the reply to the reply");
    QApplication::processEvents();
    check(strongCount() == 1, "R a nested reply marks its thread's range strong", QString::number(strongCount()));
    ed.setSelectedComment(rg);
    QApplication::processEvents();
    const QImage selRoot = ed.viewport()->grab().toImage();
    // Same emphasis whether the thread's first comment or a reply is selected.
    check(differenceSum(selReply, on) > 0 && differenceSum(selReply, selRoot) * 20 < qMax<qint64>(1, differenceSum(selRoot, on)),
          "R the reply selection draws the same stronger highlight and underline as the thread",
          QStringLiteral("on->reply %1, reply vs root %2, on->root %3")
              .arg(differenceSum(selReply, on)).arg(differenceSum(selReply, selRoot)).arg(differenceSum(selRoot, on)));
}

// Repaints do not reparse the comments: the highlights are cached and rebuilt
// only when something they depend on changes.
void testHighlightCache()
{
    PageTextEdit ed;
    ed.resize(700, 200);
    ed.setPlainText(kText);
    ed.show();
    QTextCursor c(ed.document());
    const int at = kText.indexOf(QStringLiteral("brown fox"));
    c.setPosition(at);
    c.setPosition(at + 9, QTextCursor::KeepAnchor);
    const QString rg = Annotations::insertComment(&c, QStringLiteral("A"), QStringLiteral("range"), kWhen);
    QApplication::processEvents();
    ed.viewport()->grab();
    check(ed.commentHighlights().size() == 1, "C highlight present before the repaint check");
    const qint64 all0 = Annotations::allCalls();
    const int rebuilds0 = ed.commentHighlightRebuilds();
    for (int i = 0; i < 10; ++i) {
        ed.viewport()->repaint();
        ed.viewport()->grab();
        QApplication::processEvents();
    }
    check(Annotations::allCalls() == all0 && ed.commentHighlightRebuilds() == rebuilds0,
          "C repaints with no changes: no comment parsing, no rebuild",
          QStringLiteral("all() %1 -> %2, rebuilds %3 -> %4")
              .arg(all0).arg(Annotations::allCalls()).arg(rebuilds0).arg(ed.commentHighlightRebuilds()));

    // A text change before the range moves the anchor: rebuilt once, and the
    // highlight follows without waiting for a paint.
    const int rebuilds1 = ed.commentHighlightRebuilds();
    QTextCursor ins(ed.document());
    ins.setPosition(0);
    ins.insertText(QStringLiteral("Well, "));
    QApplication::processEvents();
    const QList<Annotations::Highlight> hs = Annotations::highlights(ed.document(), QString());
    const QList<QTextEdit::ExtraSelection> cached = ed.commentHighlights();
    check(ed.commentHighlightRebuilds() == rebuilds1 + 1 && hs.size() == 1 && cached.size() == 1
              && cached.first().cursor.selectionStart() == hs.first().start && hs.first().start == at + 6,
          "C a text change before the range: one rebuild, cached highlight moved with the anchor",
          QStringLiteral("rebuilds %1 -> %2, start %3").arg(rebuilds1).arg(ed.commentHighlightRebuilds())
              .arg(hs.isEmpty() ? -1 : hs.first().start));

    // Pane selection change: one rebuild.
    const int rebuilds2 = ed.commentHighlightRebuilds();
    ed.setSelectedComment(rg);
    QApplication::processEvents();
    check(ed.commentHighlightRebuilds() == rebuilds2 + 1, "C selecting a comment: one rebuild",
          QString::number(ed.commentHighlightRebuilds() - rebuilds2));
    // Show Comments toggle: one rebuild.
    const int rebuilds3 = ed.commentHighlightRebuilds();
    ed.setShowComments(false);
    QApplication::processEvents();
    check(ed.commentHighlightRebuilds() == rebuilds3 + 1 && ed.commentHighlights().isEmpty(),
          "C Show Comments off: one rebuild, no highlight", QString::number(ed.commentHighlightRebuilds() - rebuilds3));
    ed.setShowComments(true);
    QApplication::processEvents();
    // A reply added (stored comment data only): rebuilt.
    const int rebuilds4 = ed.commentHighlightRebuilds();
    Annotations::addReply(ed.document(), rg, QStringLiteral("B"), QStringLiteral("reply"), kWhen.addSecs(60));
    QApplication::processEvents();
    check(ed.commentHighlightRebuilds() > rebuilds4, "C a reply added: rebuilt",
          QString::number(ed.commentHighlightRebuilds() - rebuilds4));
}

void testShortcuts()
{
    check(CommentsPane::insertShortcut(false) == QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_M)
              && CommentsPane::insertShortcutText(false) == QLatin1String("Ctrl+Alt+M"),
          "K Linux / Windows: Ctrl+Alt+M");
    check(CommentsPane::insertShortcut(true) == QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_A)
              && CommentsPane::insertShortcutText(true) == QLatin1String("Cmd+Option+A"),
          "K macOS: Cmd+Option+A (Cmd+Option+M is Minimize All)");
#ifdef Q_OS_MACOS
    check(CommentsPane::insertShortcut() == CommentsPane::insertShortcut(true), "K this build uses the Mac key");
#else
    check(CommentsPane::insertShortcut() == CommentsPane::insertShortcut(false), "K this build uses the Linux key");
#endif
}

void testSettings()
{
    QSettings().clear();
    check(CommentsPane::loadShowSetting(), "K Show Comments is on by default");
    CommentsPane::saveShowSetting(false);
    check(!CommentsPane::loadShowSetting() && QSettings().value(CommentsPane::showSettingsKey()).toBool() == false,
          "K Show Comments off is stored");
    CommentsPane::saveShowSetting(true);
    check(CommentsPane::loadShowSetting(), "K ... and back on");
    check(!CommentsPane::defaultAuthor().isEmpty() && CommentsPane::author() == CommentsPane::defaultAuthor(),
          "K the author defaults to the OS user", CommentsPane::defaultAuthor());
    CommentsPane::setAuthor(QStringLiteral("  Jane Q. Writer "));
    check(CommentsPane::author() == QLatin1String("Jane Q. Writer"), "K the Preferences author is used (trimmed)", CommentsPane::author());
    CommentsPane::setAuthor(QString());
    check(CommentsPane::author() == CommentsPane::defaultAuthor(), "K clearing it goes back to the default");
}

} // namespace

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("zwriter-comments-test"));
    QCoreApplication::setApplicationName(QStringLiteral("comments_test"));
    QTemporaryDir tmp;
    testInsert();
    testSaveReload(tmp.path());
    testEditReplyResolve(tmp.path());
    testDelete(tmp.path());
    testLibreOfficeReplies(tmp.path());
    testLibreOfficeReadsNew(tmp.path());
    testNoLeak(tmp.path());
    testSettings();
    testShortcuts();
    testPaneTheme();
    testHighlight(tmp.path());
    testReplySelected();
    testHighlightCache();
    testPointAndRange(tmp.path());
    testHostileReplies(tmp.path());
    testPane(tmp.path());
    testPaneBox(tmp.path());
    QSettings().clear();
    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "all passed", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
