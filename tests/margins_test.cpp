// Per-document page margins (1.25.0): the PageSetup helpers and clamping, the
// ODT read-back (inches, millimeters, legacy files, header / footer), the
// Page Size, Margins & Ruler Units dialog, and the printed geometry.
// Run headless (QT_QPA_PLATFORM=offscreen).
#include "DocumentIo.hpp"
#include "DocumentMeta.hpp"
#include "PageSetup.hpp"
#include "PageSettingsDialog.hpp"
#include "PrintLayout.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <cmath>
#include <cstdio>

namespace {
int g_failures = 0;
int g_checks = 0;
void check(bool ok, const char *what, const QString &detail = QString())
{
    ++g_checks;
    std::printf("%s  %s%s\n", ok ? "PASS" : "FAIL", what,
                detail.isEmpty() ? "" : qPrintable(QStringLiteral(" (") + detail + QLatin1Char(')')));
    if (!ok) {
        ++g_failures;
    }
}
bool near(qreal a, qreal b, qreal tol = 0.01) { return std::abs(a - b) <= tol; }
QString show(const QMarginsF &m)
{
    return QStringLiteral("L%1 T%2 R%3 B%4").arg(m.left()).arg(m.top()).arg(m.right()).arg(m.bottom());
}
bool sameMm(const QMarginsF &a, const QMarginsF &b, qreal tol = 0.01)
{
    return near(a.left(), b.left(), tol) && near(a.top(), b.top(), tol) && near(a.right(), b.right(), tol)
        && near(a.bottom(), b.bottom(), tol);
}

QByteArray stylesWith(const QString &layoutAttrs, const QString &extra = QString(), const QString &master = QString())
{
    return QStringLiteral(
               "<?xml version=\"1.0\"?><office:document-styles "
               "xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
               "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
               "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" "
               "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\">"
               "<office:automatic-styles><style:page-layout style:name=\"pm1\">"
               "<style:page-layout-properties fo:page-width=\"21cm\" fo:page-height=\"29.7cm\" %1/>%2"
               "</style:page-layout></office:automatic-styles>"
               "<office:master-styles><style:master-page style:name=\"Standard\" style:page-layout-name=\"pm1\">%3"
               "</style:master-page></office:master-styles></office:document-styles>")
        .arg(layoutAttrs, extra, master)
        .toUtf8();
}

// ---- D: PageSetup helpers ------------------------------------------------
void testHelpers(const QString &settingsDir)
{
    using namespace PageSetup;
    QSettings s;
    s.clear();
    check(sameMarginsMm(defaultMarginsMm(), factoryMarginsMm()), "D1 no setting: 1 in on every side",
          show(defaultMarginsMm()));

    setDefaultMarginsMm(QMarginsF(10, 20, 30, 40));
    check(sameMarginsMm(defaultMarginsMm(), QMarginsF(10, 20, 30, 40)), "D2 default round-trips (L,T,R,B)",
          show(defaultMarginsMm()));

    setDefaultMarginsMm(QMarginsF(-5, 500, 30, 40));
    check(sameMarginsMm(defaultMarginsMm(), QMarginsF(0, 76.2, 30, 40)), "D3 stored default is limited to 0..3 in",
          show(defaultMarginsMm()));

    // The one global margin older versions wrote seeds the default until the user sets one.
    s.clear();
    s.setValue(QStringLiteral("print/marginLeftMm"), 20.0);
    s.setValue(QStringLiteral("print/marginTopMm"), 15.0);
    check(sameMarginsMm(defaultMarginsMm(), QMarginsF(20, 15, 25.4, 25.4)), "D4 legacy print/margin*Mm seeds the default",
          show(defaultMarginsMm()));
    s.setValue(QLatin1String(kNewDocMarginLeftKey), 12.0);
    check(near(defaultMarginsMm().left(), 12.0) && near(defaultMarginsMm().top(), 15.0),
          "D5 the new key wins over the legacy key, side by side", show(defaultMarginsMm()));
    s.setValue(QLatin1String(kNewDocMarginLeftKey), QStringLiteral("junk"));
    check(near(defaultMarginsMm().left(), 20.0), "D6 an unreadable new key falls back to the legacy key",
          show(defaultMarginsMm()));
    s.clear();

    const QSizeF a4(210, 297);
    check(sameMarginsMm(clampMarginsMm(QMarginsF(25.4, 25.4, 25.4, 25.4), a4), QMarginsF(25.4, 25.4, 25.4, 25.4)),
          "D7 ordinary margins are untouched");
    check(sameMarginsMm(clampMarginsMm(QMarginsF(-3, 100, 0, 76.2), a4), QMarginsF(0, 76.2, 0, 76.2)),
          "D8 each side is limited to 0..3 in", show(clampMarginsMm(QMarginsF(-3, 100, 0, 76.2), a4)));
    const QMarginsF squeezed = clampMarginsMm(QMarginsF(76.2, 10, 76.2, 10), QSizeF(100, 150));
    check(near(squeezed.left() + squeezed.right(), 100 - kMinTextAreaMm) && near(squeezed.left(), squeezed.right()),
          "D9 two margins that leave under 2 in of width are scaled down together", show(squeezed));
    const QMarginsF tall = clampMarginsMm(QMarginsF(10, 76.2, 10, 76.2), QSizeF(210, 120));
    check(near(tall.top() + tall.bottom(), 120 - kMinTextAreaMm), "D10 the same for height", show(tall));
    check(near(maxMarginMm(10, 210), 76.2) && near(maxMarginMm(76.2, 100), 0.0) && near(maxMarginMm(30, 100), 19.2),
          "D11 maxMarginMm leaves the minimum text area",
          QStringLiteral("%1 %2 %3").arg(maxMarginMm(10, 210)).arg(maxMarginMm(76.2, 100)).arg(maxMarginMm(30, 100)));

    check(near(mmToUnit(25.4, Unit::Inch), 1.0) && near(mmToUnit(25.4, Unit::Cm), 2.54) && near(unitToMm(1.0, Unit::Inch), 25.4)
              && near(unitToMm(2.0, Unit::Cm), 20.0),
          "D12 mm <-> inch / cm conversion");
    check(unitName(Unit::Cm) == QLatin1String("Centimeters"), "D13 American spelling for the unit name",
          unitName(Unit::Cm));
    check(sameMarginsMm(QMarginsF(1, 2, 3, 4), QMarginsF(1.004, 2, 3, 4)) && !sameMarginsMm(QMarginsF(1, 2, 3, 4), QMarginsF(1.01, 2, 3, 4)),
          "D14 sameMarginsMm tolerance is 0.005 mm");
    Q_UNUSED(settingsDir);
}

// ---- O: ODT read-back ------------------------------------------------------
void testOdt(const QString &root)
{
    const QMarginsF fb(25.4, 25.4, 25.4, 25.4);
    QMarginsF got;

    // In inches (what the Letter dialog default writes) and in millimeters.
    DocumentMeta meta;
    OdtPageStyle page;
    page.sheetMm = QSizeF(215.9, 279.4);
    page.marginsMm = QMarginsF(19.05, 12.7, 31.75, 38.1); // 0.75 / 0.5 / 1.25 / 1.5 in
    bool ok = OdtMeta::parsePageMarginsXml(OdtMeta::buildStylesXml(meta, page).toUtf8(), &got, fb);
    check(ok && sameMm(got, page.marginsMm), "O1 margins in inches written then read back", show(got));
    page.marginsMm = QMarginsF(20, 30, 15, 40);
    page.sheetMm = QSizeF(210, 297);
    ok = OdtMeta::parsePageMarginsXml(OdtMeta::buildStylesXml(meta, page).toUtf8(), &got, fb);
    check(ok && sameMm(got, page.marginsMm), "O2 margins in millimeters written then read back", show(got));

    // With a header and footer the margins are split into outer part + band + gap.
    meta.headerCenter = QStringLiteral("Title");
    meta.footerRight = QStringLiteral("Page");
    page.marginsMm = QMarginsF(25.4, 25.4, 25.4, 25.4);
    ok = OdtMeta::parsePageMarginsXml(OdtMeta::buildStylesXml(meta, page).toUtf8(), &got, fb);
    check(ok && sameMm(got, page.marginsMm), "O3 header and footer bands read back as the same margins", show(got));
    const qreal line = page.fontPointSize * 25.4 / 72.0 * 1.2;
    page.marginsMm = QMarginsF(25.4, 1.0, 25.4, 0.0);
    ok = OdtMeta::parsePageMarginsXml(OdtMeta::buildStylesXml(meta, page).toUtf8(), &got, fb);
    check(ok && near(got.top(), line) && near(got.bottom(), line) && near(got.left(), 25.4),
          "O4 with a header, a margin below the header line reads back as that line (the floor)", show(got));
    meta = DocumentMeta();
    ok = OdtMeta::parsePageMarginsXml(OdtMeta::buildStylesXml(meta, page).toUtf8(), &got, fb);
    check(ok && near(got.top(), 1.0) && near(got.bottom(), 0.0), "O5 without header or footer there is no floor", show(got));

    // Files from elsewhere.
    ok = OdtMeta::parsePageMarginsXml(stylesWith(QStringLiteral("fo:margin=\"2cm\"")), &got, fb);
    check(ok && sameMm(got, QMarginsF(20, 20, 20, 20)), "O6 the fo:margin shorthand", show(got));
    ok = OdtMeta::parsePageMarginsXml(
        stylesWith(QStringLiteral("fo:margin=\"2cm\" fo:margin-left=\"0.5in\"")), &got, fb);
    check(ok && near(got.left(), 12.7) && near(got.top(), 20), "O7 a side overrides the shorthand", show(got));
    ok = OdtMeta::parsePageMarginsXml(stylesWith(QStringLiteral("fo:margin-left=\"1in\"")), &got,
                                      QMarginsF(5, 6, 7, 8));
    check(ok && sameMm(got, QMarginsF(25.4, 6, 7, 8)), "O8 sides a file leaves out come from the fallback", show(got));
    got = QMarginsF(1, 1, 1, 1);
    ok = OdtMeta::parsePageMarginsXml(stylesWith(QString()), &got, fb);
    check(!ok && sameMm(got, QMarginsF(1, 1, 1, 1)), "O9 a legacy file with no margins reports false and leaves the output");
    ok = OdtMeta::parsePageMarginsXml(QByteArray("not xml"), &got, fb);
    check(!ok, "O10 garbage reports false");
    ok = OdtMeta::parsePageMarginsXml(
        stylesWith(QStringLiteral("fo:margin=\"1cm\""),
                   QStringLiteral("<style:header-style><style:header-footer-properties fo:min-height=\"1cm\" "
                                  "fo:margin-bottom=\"0.5cm\"/></style:header-style>"),
                   QStringLiteral("<style:header><text:p>x</text:p></style:header>")),
        &got, fb);
    check(ok && near(got.top(), 25) && near(got.bottom(), 10), "O11 a header band from another producer is added to the top",
          show(got));
    ok = OdtMeta::parsePageMarginsXml(
        stylesWith(QStringLiteral("fo:margin=\"1cm\""),
                   QStringLiteral("<style:header-style><style:header-footer-properties fo:min-height=\"1cm\" "
                                  "fo:margin-bottom=\"0.5cm\"/></style:header-style>")),
        &got, fb);
    check(ok && near(got.top(), 10), "O12 a header style with no header in the master page adds nothing", show(got));

    // A real file: save with the patch MainWindow uses, then read.
    QTextDocument doc;
    doc.setPlainText(QStringLiteral("Margins"));
    OdtPageStyle ps;
    ps.sheetMm = QSizeF(215.9, 279.4);
    ps.marginsMm = QMarginsF(15.0, 18.0, 22.5, 30.0);
    DocumentMeta m2;
    m2.ensureDefaults();
    const QString path = QDir(root).filePath(QStringLiteral("m.odt"));
    QString err;
    const bool saved = DocumentIo::save(&doc, path, DocumentIo::Format::Odt, &err,
                                        [m2, ps](const QString &temp, QString *e) {
                                            QString metaErr;
                                            const bool good = OdtMeta::writeToOdt(temp, m2, &metaErr, ps);
                                            if (!good && e) {
                                                *e = metaErr;
                                            }
                                            return good;
                                        });
    check(saved, "O13 an .odt saved with margins", err);
    QMarginsF fromFile;
    const bool read = OdtMeta::readPageMarginsFromOdt(path, &fromFile, fb);
    check(read && sameMm(fromFile, ps.marginsMm), "O14 readPageMarginsFromOdt on the saved file", show(fromFile));
    check(!OdtMeta::readPageMarginsFromOdt(QDir(root).filePath(QStringLiteral("missing.odt")), &fromFile, fb),
          "O15 a missing file reports false");
}

// ---- C: the dialog ---------------------------------------------------------
void testDialog()
{
    using PageSetup::Unit;
    {
        PageSettingsDialog dlg(Unit::Inch, QPageSize(QPageSize::Letter), QPageSize::Letter,
                               QMarginsF(19.05, 12.7, 31.75, 38.1), PageSetup::factoryMarginsMm());
        check(near(dlg.leftSpin()->value(), 0.75) && near(dlg.topSpin()->value(), 0.5)
                  && near(dlg.rightSpin()->value(), 1.25) && near(dlg.bottomSpin()->value(), 1.5),
              "C1 the boxes show the document's margins in inches",
              QStringLiteral("%1 %2 %3 %4").arg(dlg.leftSpin()->value()).arg(dlg.topSpin()->value())
                  .arg(dlg.rightSpin()->value()).arg(dlg.bottomSpin()->value()));
        check(sameMm(dlg.marginsMm(), QMarginsF(19.05, 12.7, 31.75, 38.1)), "C2 marginsMm() is exact", show(dlg.marginsMm()));
        check(dlg.leftSpin()->suffix() == QLatin1String(" in") && dlg.leftSpin()->decimals() == 2, "C3 inch suffix and two decimals",
              dlg.leftSpin()->suffix());

        dlg.unitCombo()->setCurrentIndex(1);
        check(near(dlg.leftSpin()->value(), 1.905) || near(dlg.leftSpin()->value(), 1.91, 0.006),
              "C4 switching to centimeters converts the boxes", QString::number(dlg.leftSpin()->value()));
        check(dlg.leftSpin()->suffix() == QLatin1String(" cm"), "C5 cm suffix", dlg.leftSpin()->suffix());
        check(sameMm(dlg.marginsMm(), QMarginsF(19.05, 12.7, 31.75, 38.1)),
              "C6 switching units does not round the stored millimeters", show(dlg.marginsMm()));
        dlg.unitCombo()->setCurrentIndex(0);
        check(sameMm(dlg.marginsMm(), QMarginsF(19.05, 12.7, 31.75, 38.1)), "C7 and back again", show(dlg.marginsMm()));

        dlg.leftSpin()->setValue(1.0);
        check(near(dlg.marginsMm().left(), 25.4) && near(dlg.marginsMm().right(), 31.75),
              "C8 editing one side changes only that side", show(dlg.marginsMm()));
        dlg.topSpin()->setValue(9.0);
        check(near(dlg.topSpin()->value(), 3.0) && near(dlg.marginsMm().top(), 76.2),
              "C9 a side is limited to 3 in", QString::number(dlg.topSpin()->value()));
        check(near(dlg.bottomSpin()->maximum(), 3.0), "C10 the opposite box limit follows (279 mm sheet: 3 in)",
              QString::number(dlg.bottomSpin()->maximum()));

        dlg.presetCombo()->setCurrentIndex(2); // Narrow
        emit dlg.presetCombo()->activated(2);
        check(sameMm(dlg.marginsMm(), QMarginsF(12.7, 12.7, 12.7, 12.7)) && dlg.presetCombo()->currentText().startsWith(QLatin1String("Narrow")),
              "C11 the Narrow preset sets 0.5 in all around", show(dlg.marginsMm()));
        dlg.presetCombo()->setCurrentIndex(3); // Wide
        emit dlg.presetCombo()->activated(3);
        check(sameMm(dlg.marginsMm(), QMarginsF(31.75, 25.4, 31.75, 25.4)), "C12 the Wide preset", show(dlg.marginsMm()));
        dlg.leftSpin()->setValue(1.0);
        check(dlg.presetCombo()->currentText() == QLatin1String("Custom"), "C13 an edit shows Custom",
              dlg.presetCombo()->currentText());

        dlg.resetButton()->click();
        check(sameMm(dlg.marginsMm(), PageSetup::factoryMarginsMm()), "C14 Reset to defaults goes to the new-document margins",
              show(dlg.marginsMm()));
        check(!dlg.useMarginsForNewDocuments(), "C15 \"use for new documents\" starts unticked");
        dlg.newDocMarginsCheck()->setChecked(true);
        check(dlg.useMarginsForNewDocuments(), "C16 and can be ticked");
    }
    {
        // Reset goes to the stored default, not the factory margins.
        PageSettingsDialog dlg(Unit::Inch, QPageSize(QPageSize::A4), QPageSize::A4, QMarginsF(10, 10, 10, 10),
                               QMarginsF(20, 21, 22, 23));
        dlg.resetButton()->click();
        check(sameMm(dlg.marginsMm(), QMarginsF(20, 21, 22, 23)), "C17 Reset means the saved new-document default",
              show(dlg.marginsMm()));
    }
    {
        PageSettingsDialog dlg(Unit::Inch, QPageSize(QPageSize::A4), QPageSize::A4, QMarginsF(25.4, 25.4, 25.4, 25.4),
                               PageSetup::factoryMarginsMm());
        check(dlg.marginWarning()->text().isEmpty(), "C18 no warning at 1 in");
        dlg.leftSpin()->setValue(0.1);
        check(!dlg.marginWarning()->text().isEmpty() && dlg.marginWarning()->text().contains(QLatin1String("printers")),
              "C19 a margin under 0.25 in warns about printers", dlg.marginWarning()->text());
        dlg.leftSpin()->setValue(0.25);
        check(dlg.marginWarning()->text().isEmpty(), "C20 0.25 in is fine");
    }
    {
        // Small sheet: the opposite side shrinks the box limit; picking a smaller sheet re-clamps.
        PageSettingsDialog dlg(Unit::Inch, PageSetup::sizeFromMm(QSizeF(100, 150)), QPageSize::A4,
                               QMarginsF(25.4, 25.4, 25.4, 25.4), PageSetup::factoryMarginsMm());
        dlg.leftSpin()->setValue(2.5); // 63.5 mm; width 100 leaves at most 49.2 for left + right
        check(dlg.marginsMm().left() <= 49.2 + 0.01, "C21 a box cannot take the text area below 2 in",
              show(dlg.marginsMm()));
        check(dlg.marginsMm().left() + dlg.marginsMm().right() <= 100 - PageSetup::kMinTextAreaMm + 0.01,
              "C22 left + right leave the minimum width", show(dlg.marginsMm()));
    }
    {
        PageSettingsDialog dlg(Unit::Inch, QPageSize(QPageSize::Letter), QPageSize::Letter,
                               QMarginsF(70, 25.4, 70, 25.4), PageSetup::factoryMarginsMm());
        int a5 = dlg.documentCombo()->findData(int(QPageSize::A5));
        if (a5 >= 0) {
            dlg.documentCombo()->setCurrentIndex(a5);
            check(dlg.marginsMm().left() + dlg.marginsMm().right() <= 148 - PageSetup::kMinTextAreaMm + 0.01,
                  "C23 choosing a smaller sheet pulls the margins in", show(dlg.marginsMm()));
        } else {
            check(false, "C23 A5 is offered");
        }
    }
    {
        // Landscape swaps the sheet. A5 is 148 × 210 mm: the short side cannot
        // hold 3 in + 3 in (152.4 mm) and still leave 2 in of text; the long
        // side can. Portrait and landscape therefore disagree on the same
        // 3 in left and right, which proves the swap (A4's short side can
        // hold both, so it would not).
        const QMarginsF wide(76.2, 25.4, 76.2, 25.4);
        PageSettingsDialog portrait(Unit::Inch, QPageSize(QPageSize::A5), QPageSize::A5, wide,
                                    PageSetup::factoryMarginsMm(), false);
        check(portrait.marginsMm().left() + portrait.marginsMm().right()
                  <= 148 - PageSetup::kMinTextAreaMm + 0.01,
              "C24 portrait A5 cannot take 3 in on both sides (148 mm wide)", show(portrait.marginsMm()));
        PageSettingsDialog landscape(Unit::Inch, QPageSize(QPageSize::A5), QPageSize::A5, wide,
                                     PageSetup::factoryMarginsMm(), true);
        check(near(landscape.marginsMm().left(), 76.2) && near(landscape.marginsMm().right(), 76.2),
              "C25 landscape A5 (210 mm wide) allows 3 in on both sides", show(landscape.marginsMm()));
    }
}

// ---- P: printed geometry ---------------------------------------------------
struct Ink {
    bool any = false;
    qreal left = 0, top = 0, right = 0, bottom = 0; // mm
};

Ink inkExtent(const QImage &img, qreal dpi)
{
    int minX = img.width(), minY = img.height(), maxX = -1, maxY = -1;
    for (int y = 0; y < img.height(); ++y) {
        const uchar *row = img.constScanLine(y);
        for (int x = 0; x < img.width(); ++x) {
            if (row[x] < 128) {
                minX = qMin(minX, x);
                maxX = qMax(maxX, x);
                minY = qMin(minY, y);
                maxY = qMax(maxY, y);
            }
        }
    }
    Ink ink;
    if (maxX >= 0) {
        const qreal mmPerPx = 25.4 / dpi;
        ink.any = true;
        ink.left = minX * mmPerPx;
        ink.top = minY * mmPerPx;
        ink.right = (maxX + 1) * mmPerPx;
        ink.bottom = (maxY + 1) * mmPerPx;
    }
    return ink;
}

QTextDocument *blockDoc(int paragraphs)
{
    auto *doc = new QTextDocument;
    QTextCursor c(doc);
    QTextBlockFormat bf;
    bf.setBackground(Qt::black); // fills the text column edge to edge
    QTextCharFormat cf;
    cf.setForeground(Qt::black);
    for (int i = 0; i < paragraphs; ++i) {
        if (i > 0) {
            c.insertBlock(bf, cf);
        } else {
            c.setBlockFormat(bf);
            c.setCharFormat(cf);
        }
        c.insertText(QStringLiteral("Margin test line %1").arg(i), cf);
    }
    return doc;
}

void checkPageInk(const QSizeF &sheetMm, const QMarginsF &marginsMm, const char *name)
{
    constexpr qreal dpi = 600.0;
    QImage img(qRound(sheetMm.width() * dpi / 25.4), qRound(sheetMm.height() * dpi / 25.4), QImage::Format_Grayscale8);
    img.fill(255);
    QScopedPointer<QTextDocument> doc(blockDoc(260));
    PrintLayout::Page page;
    page.sheetMm = sheetMm;
    page.marginsMm = marginsMm;
    QPainter painter(&img);
    const int pages = PrintLayout::paintDocument(*doc, &painter, page, dpi, dpi, {}, {}, 1);
    painter.end();
    const Ink ink = inkExtent(img, dpi);
    const QString detail = QStringLiteral("%1 pages; ink L%2 T%3 R%4 B%5 mm; margins %6")
                               .arg(pages).arg(ink.left, 0, 'f', 3).arg(ink.top, 0, 'f', 3).arg(ink.right, 0, 'f', 3)
                               .arg(ink.bottom, 0, 'f', 3).arg(show(marginsMm));
    const qreal tol = 0.1;
    check(ink.any && near(ink.left, marginsMm.left(), tol) && near(ink.top, marginsMm.top(), tol)
              && near(ink.right, sheetMm.width() - marginsMm.right(), tol),
          name, detail);
    const qreal limit = sheetMm.height() - marginsMm.bottom();
    check(ink.any && ink.bottom <= limit + tol && ink.bottom > limit - 15.0, (std::string(name) + " (bottom edge)").c_str(), detail);
}

// /MediaBox of the first page of a PDF, in points.
bool mediaBox(const QString &path, QSizeF *pt)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QString text = QString::fromLatin1(f.readAll());
    static const QRegularExpression re(QStringLiteral(R"(/MediaBox\s*\[\s*([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s*\])"));
    const QRegularExpressionMatch m = re.match(text);
    if (!m.hasMatch()) {
        return false;
    }
    *pt = QSizeF(m.captured(3).toDouble() - m.captured(1).toDouble(), m.captured(4).toDouble() - m.captured(2).toDouble());
    return true;
}

void testPrint(const QString &root)
{
    // The text area on the printed page matches the margins within 0.1 mm,
    // including values Qt's whole-layout-pixel frame margins cannot hit.
    checkPageInk(QSizeF(210, 297), QMarginsF(25.4, 25.4, 25.4, 25.4), "P1 A4, 1 in all around: text area edges");
    checkPageInk(QSizeF(210, 297), QMarginsF(20, 30, 15, 40), "P2 A4, 20/30/15/40 mm: text area edges");
    checkPageInk(QSizeF(215.9, 279.4), QMarginsF(12.7, 12.7, 12.7, 12.7), "P3 Letter, 0.5 in all around: text area edges");
    checkPageInk(QSizeF(215.9, 279.4), QMarginsF(19.05, 33.3, 31.75, 9.1), "P4 Letter, odd margins: text area edges");
    checkPageInk(QSizeF(297, 210), QMarginsF(10, 10, 10, 10), "P5 A4 landscape, 10 mm: text area edges");

    // The PDF page box and margins through QPrinter.
    const QString pdfPath = QDir(root).filePath(QStringLiteral("page.pdf"));
    QPrinter pdf(QPrinter::HighResolution);
    pdf.setOutputFormat(QPrinter::PdfFormat);
    pdf.setOutputFileName(pdfPath);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    const QMarginsF want(20, 30, 15, 40);
    pdf.setPageMargins(want, QPageLayout::Millimeter);
    check(sameMm(pdf.pageLayout().margins(QPageLayout::Millimeter), want, 0.001), "P6 a PDF printer keeps the margins exactly",
          show(pdf.pageLayout().margins(QPageLayout::Millimeter)));
    {
        QPainter p(&pdf);
        p.drawText(100, 100, QStringLiteral("x"));
    }
    QSizeF box;
    const bool haveBox = mediaBox(pdfPath, &box);
    check(haveBox && near(box.width(), 595.28, 0.5) && near(box.height(), 841.89, 0.5), "P7 PDF /MediaBox is the sheet, in whole points",
          haveBox ? QStringLiteral("%1 x %2 pt").arg(box.width()).arg(box.height()) : QStringLiteral("no MediaBox"));
}

} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", qgetenv("QT_QPA_PLATFORM").isEmpty() ? QByteArray("offscreen") : qgetenv("QT_QPA_PLATFORM"));
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        std::printf("FAIL  could not create a temporary directory\n");
        return 1;
    }
    // Never touch the user's real settings.
    QCoreApplication::setOrganizationName(QStringLiteral("zwriter-margins-test"));
    QCoreApplication::setApplicationName(QStringLiteral("margins_test"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.filePath(QStringLiteral("settings")));
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, tmp.filePath(QStringLiteral("settings-system")));

    testHelpers(tmp.path());
    testOdt(tmp.path());
    testDialog();
    testPrint(tmp.path());

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
