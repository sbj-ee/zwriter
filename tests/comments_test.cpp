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
#include "DocumentIo.hpp"
#include "OdfXml.hpp"
#include "PrintLayout.hpp"
#include "ZipPackage.hpp"

#include <QApplication>
#include <QDir>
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
    testPane(tmp.path());
    QSettings().clear();
    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "all passed", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
