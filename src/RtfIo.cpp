// DocumentIo, part: RTF. RTF -> HTML import (rtfToHtml) and the RTF writer (documentToRtf).
// Moved verbatim from DocumentIo.cpp (1.35.2); no behaviour change.
#include "DocumentIo.hpp"
#include "Annotations.hpp"
#include "Images.hpp"
#include "PrintLayout.hpp"
#include "ParagraphStyles.hpp"
#include "Scripts.hpp"
#include "StyleFonts.hpp"
#include "Alignment.hpp"
#include "OdfXml.hpp"
#include "ZipPackage.hpp"
#include <algorithm>

#include <QStringView>

#include <QDir>
#include <cctype>
#include <QImage>
#include <QBuffer>
#include <QFile>
#include <QMap>
#include <QHash>
#include <QIODevice>
#include <QFileInfo>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QGuiApplication>
#include <QStringDecoder>
#include <QVariant>

#include <memory>
#include <atomic>
#include <QList>
#include <QTextBlock>
#include <QStringList>
#include <QBrush>
#include <QColor>
#include <QTextTableFormat>
#include <QTextTable>
#include <QTextFrame>
#include <QXmlStreamReader>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <cstdio>
#include <sys/stat.h>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <QSet>
#include <QTextList>
#include <QTextFragment>
#include <QUrl>
#include <cmath>
#include <functional>
#include <QtGlobal>

#include "DocumentIoInternal.hpp"

namespace DocumentIo {
// ---------------------------------------------------------------- RTF

// Windows-1252 bytes 0x80..0x9F (the rest of the code page is Latin-1).
QChar cp1252(int byte)
{
    static const char16_t high[32] = {
        0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
        0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178};
    if (byte >= 0x80 && byte <= 0x9F) {
        return QChar(high[byte - 0x80]);
    }
    return QChar(byte & 0xFF);
}


constexpr char16_t kRtfBlankParagraphMark = 0xE000; // same as kBlankParagraphMark below

// RTF -> simple HTML for QTextDocument: paragraphs, bold / italic / underline,
// large font sizes (headings), tables, page breaks and Unicode text. Font,
// colour and style tables, document info and every other destination are
// skipped. Body font and size follow zwriter's defaults.
QString rtfToHtml(const QByteArray &rtf, QHash<QString, QByteArray> *pictures)
{
    struct State {
        bool skip = false;
        bool bold = false;
        bool italic = false;
        bool underline = false;
        int vpos = 0; // 1 \super, -1 \sub (1.13.0)
        QString script; // nested scripts, from zwriter's {\*\zwscript ^_ 24} (1.31.0)
        int halfPoints = 24;
        int uc = 1; // chars to skip after \uN
        char align = 'l'; // paragraph alignment: \ql \qc \qr \qj (reset by \pard)
        int li = 0, ri = 0, fi = 0, sb = 0, sa = 0, sl = 0; // twips; sl with \slmult1 = 240 per line
        bool slmult = false;
        bool pict = false; // inside a \pict group: text is hex picture data
    };
    // The picture being read (\pict ... hex ... }).
    struct Pict {
        QByteArray type; // "png" / "jpeg" / other (ignored)
        int picw = 0, pich = 0, wgoal = 0, hgoal = 0, scalex = 100, scaley = 100;
        QByteArray hex;
        int level = 0; // stack depth of the \pict group
    } pict;
    int pictureCount = 0;
    struct Inline {
        bool bold = false;
        bool italic = false;
        bool underline = false;
        int halfPoints = 24;
        int vpos = 0;
        QString script;
        bool operator==(const Inline &o) const
        {
            return bold == o.bold && italic == o.italic && underline == o.underline
                && halfPoints == o.halfPoints && vpos == o.vpos && script == o.script;
        }
    };
    static const QSet<QByteArray> skipDestinations = {
        "fonttbl", "colortbl", "stylesheet", "info", "nonshppict", "header", "headerl",
        "headerr", "headerf", "footer", "footerl", "footerr", "footerf", "footnote",
        "listtable", "listoverridetable", "rsidtbl", "generator", "xmlnstbl",
        "themedata", "colorschememapping", "datastore", "latentstyles", "pgdsctbl",
        "object", "fldinst", "revtbl", "filetbl", "pntxta", "pntxtb", "userprops", "bkmkstart", "bkmkend", "ftnsep", "ftnsepc",
        "aftnsep", "aftnsepc", "operator", "author", "title", "subject", "company"};

    QList<State> stack{State{}};
    QString html = QStringLiteral("<html><body>");
    QString para;           // inline HTML of the current paragraph
    bool paraHasText = false;
    Inline emitted;         // style of the open <span>, if any
    bool spanOpen = false;
    bool inTable = false;   // paragraph properties: \intbl
    bool pendingBreak = false;
    QString cellHtml;
    QStringList rowCells;
    bool tableOpen = false;
    int skipChars = 0;      // fallback characters after \uN

    auto closeSpan = [&]() {
        if (spanOpen) {
            para += emitted.script.size() >= 2 ? QStringLiteral("</a></span>") : QStringLiteral("</span>");
            spanOpen = false;
        }
    };
    auto appendText = [&](const QString &text) {
        const State &st = stack.last();
        if (st.skip || text.isEmpty()) {
            return;
        }
        Inline want{st.bold, st.italic, st.underline, st.halfPoints, st.vpos, st.script};
        if (want.script.size() >= 2) {
            want.vpos = want.script.at(0) == Scripts::kSuper ? 1 : -1;
        }
        const bool plain = !want.bold && !want.italic && !want.underline && want.halfPoints < 26
            && want.vpos == 0;
        if (spanOpen && !(emitted == want)) {
            closeSpan();
        }
        if (!spanOpen && !plain) {
            QString css;
            if (want.bold) {
                css += QStringLiteral("font-weight:700;");
            }
            if (want.italic) {
                css += QStringLiteral("font-style:italic;");
            }
            if (want.underline) {
                css += QStringLiteral("text-decoration:underline;");
            }
            if (want.vpos != 0) {
                css += want.vpos > 0 ? QStringLiteral("vertical-align:super;") : QStringLiteral("vertical-align:sub;");
            }
            if (want.halfPoints >= 26) {
                // Only headings-sized text keeps its size; body text follows
                // zwriter's 12 pt default rather than Word's 11 pt.
                css += QStringLiteral("font-size:%1pt;").arg(want.halfPoints / 2.0);
            }
            para += QStringLiteral("<span style=\"%1\">").arg(css);
            if (want.script.size() >= 2) {
                para += QStringLiteral("<a name=\"%1\">").arg(Scripts::htmlMarkerName(want.script));
            }
            spanOpen = true;
            emitted = want;
        }
        para += htmlEscaped(text);
        paraHasText = true;
    };
    auto wrapParagraph = [&]() -> QString {
        closeSpan();
        QString css = QStringLiteral("margin:0px;white-space:pre-wrap;");
        // The align attribute, not CSS text-align: Qt's HTML importer ignores
        // "text-align:justify".
        QString alignAttr;
        switch (stack.last().align) {
        case 'c':
            alignAttr = QStringLiteral(" align=\"center\"");
            break;
        case 'r':
            alignAttr = QStringLiteral(" align=\"right\"");
            break;
        case 'j':
            alignAttr = QStringLiteral(" align=\"justify\"");
            break;
        default:
            break;
        }
        if (pendingBreak) {
            css += QStringLiteral("page-break-before:always;");
            pendingBreak = false;
        }
        {
            const State &ps = stack.last();
            auto px = [](int twips) { return QString::number(twips / 15.0, 'f', 2) + QStringLiteral("px"); };
            if (ps.li) css += QStringLiteral("margin-left:%1;").arg(px(ps.li));
            if (ps.ri) css += QStringLiteral("margin-right:%1;").arg(px(ps.ri));
            if (ps.fi) css += QStringLiteral("text-indent:%1;").arg(px(ps.fi));
            if (ps.sb) css += QStringLiteral("margin-top:%1;").arg(px(ps.sb));
            if (ps.sa) css += QStringLiteral("margin-bottom:%1;").arg(px(ps.sa));
            if (ps.slmult && ps.sl > 0 && ps.sl != 240) {
                css += QStringLiteral("line-height:%1%;").arg(qRound(ps.sl * 100.0 / 240));
            }
        }
        const QString body = paraHasText ? para : QString(QChar(kRtfBlankParagraphMark));
        para.clear();
        paraHasText = false;
        return QStringLiteral("<p style=\"%1\"%2>%3</p>").arg(css, alignAttr, body);
    };
    auto closeTable = [&]() {
        if (tableOpen) {
            html += QStringLiteral("</table>");
            tableOpen = false;
        }
    };
    auto endParagraph = [&]() {
        if (inTable) {
            cellHtml += wrapParagraph();
        } else {
            closeTable();
            html += wrapParagraph();
        }
    };
    auto endCell = [&]() {
        if (paraHasText || cellHtml.isEmpty()) {
            cellHtml += wrapParagraph();
        } else {
            closeSpan();
            para.clear();
        }
        rowCells.append(cellHtml);
        cellHtml.clear();
    };
    auto endRow = [&]() {
        if (paraHasText) {
            endCell();
        }
        if (rowCells.isEmpty()) {
            return;
        }
        if (!tableOpen) {
            html += QStringLiteral("<table>");
            tableOpen = true;
        }
        html += QStringLiteral("<tr>");
        for (const QString &cell : std::as_const(rowCells)) {
            html += QStringLiteral("<td>") + cell + QStringLiteral("</td>");
        }
        html += QStringLiteral("</tr>");
        rowCells.clear();
    };

    const int n = int(rtf.size());
    int i = 0;
    bool groupStart = false; // the next control word is the first in its group
    while (i < n) {
        const char c = rtf.at(i);
        if (c == '{') {
            State st = stack.last();
            stack.append(st);
            groupStart = true;
            skipChars = 0;
            ++i;
            continue;
        }
        if (c == '}') {
            if (pict.level > 0 && int(stack.size()) == pict.level) {
                const QByteArray data = QByteArray::fromHex(pict.hex);
                const QImage img = QImage::fromData(data);
                if ((pict.type == "png" || pict.type == "jpeg") && !img.isNull() && pictures
                    && !stack.at(stack.size() - 2).skip) {
                    const QString name = QStringLiteral("rtf-picture-%1.%2")
                                             .arg(++pictureCount)
                                             .arg(QString::fromLatin1(pict.type));
                    pictures->insert(name, data);
                    const qreal w = pict.wgoal > 0 ? pict.wgoal / 15.0 * pict.scalex / 100.0 : img.width();
                    const qreal h = pict.hgoal > 0 ? pict.hgoal / 15.0 * pict.scaley / 100.0 : img.height();
                    closeSpan();
                    para += QStringLiteral("<img src=\"%1\" width=\"%2\" height=\"%3\" />")
                                .arg(name).arg(qRound(w)).arg(qRound(h));
                    paraHasText = true;
                }
                pict = Pict{};
            }
            if (stack.size() > 1) {
                stack.removeLast();
            }
            groupStart = false;
            skipChars = 0;
            ++i;
            continue;
        }
        if (c == '\r' || c == '\n') {
            ++i;
            continue;
        }
        if (c != '\\' && stack.last().pict && !stack.last().skip) {
            while (i < n && rtf.at(i) != '\\' && rtf.at(i) != '{' && rtf.at(i) != '}') {
                const char t = rtf.at(i++);
                if (isxdigit(static_cast<unsigned char>(t))) {
                    pict.hex += t;
                }
            }
            groupStart = false;
            continue;
        }
        if (c != '\\') {
            // Plain text run (bytes are ANSI; zwriter writes ASCII + \uN).
            QString run;
            while (i < n) {
                const char t = rtf.at(i);
                if (t == '\\' || t == '{' || t == '}') {
                    break;
                }
                ++i;
                if (t == '\r' || t == '\n') {
                    continue;
                }
                if (skipChars > 0) {
                    --skipChars;
                    continue;
                }
                run += cp1252(static_cast<unsigned char>(t));
            }
            appendText(run);
            groupStart = false;
            continue;
        }
        // Backslash: control symbol or control word.
        ++i;
        if (i >= n) {
            break;
        }
        const char s = rtf.at(i);
        if (!((s >= 'a' && s <= 'z') || (s >= 'A' && s <= 'Z'))) {
            ++i;
            const bool first = groupStart;
            groupStart = false;
            if (s == '\'' && i + 1 < n) {
                bool ok = false;
                const int v = QByteArray(rtf.constData() + i, 2).toInt(&ok, 16);
                i += 2;
                if (skipChars > 0) {
                    --skipChars;
                } else if (ok) {
                    appendText(QString(cp1252(v)));
                }
            } else if (s == '*') {
                if (first) {
                    stack.last().skip = true; // unknown-destination marker
                }
            } else if (s == '~') {
                appendText(QString(QChar(0x00A0)));
            } else if (s == '_') {
                appendText(QString(QChar(0x2011)));
            } else if (s == '-') {
                // optional hyphen: nothing to show
            } else if (s == '\n' || s == '\r') {
                if (!stack.last().skip) {
                    endParagraph();
                }
            } else if (s == '\\' || s == '{' || s == '}') {
                appendText(QString(QLatin1Char(s)));
            }
            continue;
        }
        const int wordStart = i;
        while (i < n && ((rtf.at(i) >= 'a' && rtf.at(i) <= 'z') || (rtf.at(i) >= 'A' && rtf.at(i) <= 'Z'))) {
            ++i;
        }
        const QByteArray word = rtf.mid(wordStart, i - wordStart);
        bool hasParam = false;
        int param = 0;
        if (i < n && (rtf.at(i) == '-' || (rtf.at(i) >= '0' && rtf.at(i) <= '9'))) {
            const int numStart = i;
            ++i;
            while (i < n && rtf.at(i) >= '0' && rtf.at(i) <= '9') {
                ++i;
            }
            param = rtf.mid(numStart, i - numStart).toInt(&hasParam);
        }
        if (i < n && rtf.at(i) == ' ') {
            ++i; // delimiter
        }
        const bool first = groupStart;
        groupStart = false;
        State &st = stack.last();
        if (first && skipDestinations.contains(word)) {
            st.skip = true;
            continue;
        }
        if (word == "zwscript" && stack.size() >= 2) {
            // {\*\zwscript ^_ 24}: zwriter's nested scripts (1.31.0) for the
            // rest of the enclosing group, with the characters' own size in
            // half points (\up / \dn and the smaller \fs are for other readers).
            int close = int(rtf.indexOf('}', i));
            if (close < 0) {
                close = n;
            }
            const QStringList parts = QString::fromLatin1(rtf.mid(i, close - i)).simplified().split(QLatin1Char(' '));
            State &outer = stack[stack.size() - 2];
            if (Scripts::isValidStack(parts.value(0)) && parts.value(0).size() >= 2) {
                outer.script = parts.value(0);
                const int half = parts.value(1).toInt();
                if (half > 0) {
                    outer.halfPoints = half;
                }
            }
            i = close;
            continue;
        }
        if (word == "u" && hasParam) {
            if (skipChars > 0) {
                --skipChars;
                continue;
            }
            appendText(QString(QChar(char16_t(param < 0 ? param + 65536 : param))));
            skipChars = st.uc;
            continue;
        }
        skipChars = 0;
        if (word == "shppict") {
            st.skip = false; // {\*\shppict{\pict ...}}: Word's picture, keep it
            continue;
        }
        if (st.skip) {
            continue;
        }
        if (word == "pict" && pict.level == 0) {
            pict = Pict{};
            pict.level = int(stack.size());
            st.pict = true;
            continue;
        }
        if (st.pict) {
            if (word == "pngblip") {
                pict.type = "png";
            } else if (word == "jpegblip") {
                pict.type = "jpeg";
            } else if (word == "picw") {
                pict.picw = param;
            } else if (word == "pich") {
                pict.pich = param;
            } else if (word == "picwgoal") {
                pict.wgoal = param;
            } else if (word == "pichgoal") {
                pict.hgoal = param;
            } else if (word == "picscalex" && param > 0) {
                pict.scalex = param;
            } else if (word == "picscaley" && param > 0) {
                pict.scaley = param;
            }
            continue;
        }
        const bool on = !hasParam || param != 0;
        if (word == "par") {
            endParagraph();
        } else if (word == "line") {
            appendText(QString(QChar(QChar::LineSeparator)));
        } else if (word == "tab") {
            appendText(QStringLiteral("\t"));
        } else if (word == "page") {
            endParagraph();
            pendingBreak = true;
        } else if (word == "b") {
            st.bold = on;
        } else if (word == "i") {
            st.italic = on;
        } else if (word == "ul") {
            st.underline = on;
        } else if (word == "ulnone") {
            st.underline = false;
        } else if (word == "super") {
            st.vpos = on ? 1 : 0;
            st.script.clear();
        } else if (word == "sub") {
            st.vpos = on ? -1 : 0;
            st.script.clear();
        } else if (word == "nosupersub") {
            st.vpos = 0;
            st.script.clear();
        } else if (word == "fs" && hasParam && param > 0) {
            st.halfPoints = param;
        } else if (word == "plain") {
            st.bold = st.italic = st.underline = false;
            st.vpos = 0;
            st.script.clear();
            st.halfPoints = 24;
        } else if (word == "uc" && hasParam) {
            st.uc = qMax(0, param);
        } else if (word == "pard") {
            inTable = false;
            st.align = 'l';
            st.li = st.ri = st.fi = st.sb = st.sa = st.sl = 0;
            st.slmult = false;
        } else if (word == "li" && hasParam) {
            st.li = param;
        } else if (word == "ri" && hasParam) {
            st.ri = param;
        } else if (word == "fi" && hasParam) {
            st.fi = param;
        } else if (word == "sb" && hasParam) {
            st.sb = param;
        } else if (word == "sa" && hasParam) {
            st.sa = param;
        } else if (word == "sl" && hasParam) {
            st.sl = qAbs(param);
        } else if (word == "slmult") {
            st.slmult = on;
        } else if (word == "ql" || word == "qc" || word == "qr" || word == "qj") {
            st.align = word.at(1);
        } else if (word == "qd") {
            st.align = 'j'; // distributed: closest is justified
        } else if (word == "intbl") {
            inTable = true;
        } else if (word == "cell" || word == "nestcell") {
            endCell();
        } else if (word == "row" || word == "nestrow") {
            endRow();
        } else if (word == "emdash") {
            appendText(QString(QChar(0x2014)));
        } else if (word == "endash") {
            appendText(QString(QChar(0x2013)));
        } else if (word == "lquote") {
            appendText(QString(QChar(0x2018)));
        } else if (word == "rquote") {
            appendText(QString(QChar(0x2019)));
        } else if (word == "ldblquote") {
            appendText(QString(QChar(0x201C)));
        } else if (word == "rdblquote") {
            appendText(QString(QChar(0x201D)));
        } else if (word == "bullet") {
            appendText(QString(QChar(0x2022)));
        }
    }
    if (paraHasText) {
        if (inTable) {
            endCell();
            endRow();
        } else {
            endParagraph();
        }
    }
    endRow();
    closeTable();
    html += QStringLiteral("</body></html>");
    return html;
}

// RTF escaping for one run of text.
QString rtfEscaped(QStringView text)
{
    QString out;
    out.reserve(text.size() + 8);
    for (const QChar c : text) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('{') || c == QLatin1Char('}')) {
            out += QLatin1Char('\\');
            out += c;
        } else if (c == QLatin1Char('\t')) {
            out += QStringLiteral("\\tab ");
        } else if (c == QChar::LineSeparator || c == QLatin1Char('\n')) {
            out += QStringLiteral("\\line ");
        } else if (c == QChar(0x00A0)) {
            out += QStringLiteral("\\~");
        } else if (c.unicode() > 127) {
            const int v = c.unicode();
            out += QStringLiteral("\\u%1?").arg(v > 32767 ? v - 65536 : v);
        } else if (c.unicode() >= 32) {
            out += c;
        }
    }
    return out;
}

// QTextDocument -> RTF: paragraphs with alignment, bold / italic / underline,
// font family and size, lists (as literal bullets/numbers), page breaks and
// tables. Readable by LibreOffice, Word, TextEdit and zwriter itself.
// One picture as an RTF \pict group: PNG (or the original JPEG bytes) in hex,
// with its display size in twips (15 per CSS px). Wrap is not kept in RTF.
QString rtfPicture(const QTextDocument *doc, const QTextImageFormat &f)
{
    const QVariant v = doc->resource(QTextDocument::ImageResource, QUrl(f.name()));
    QByteArray bytes = v.typeId() == QMetaType::QImage ? QByteArray() : v.toByteArray();
    QImage img = v.typeId() == QMetaType::QImage ? v.value<QImage>() : QImage::fromData(bytes);
    if (img.isNull()) {
        return QString();
    }
    const bool jpeg = bytes.startsWith("\xFF\xD8\xFF");
    if (!jpeg && !bytes.startsWith("\x89PNG")) {
        bytes.clear();
        QBuffer buf(&bytes);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");
    }
    qreal w = f.width() > 0 ? f.width() : img.width();
    qreal h = f.height() > 0 ? f.height() : img.height();
    const Images::EquationSource equation = Images::equationSource(doc, f.name());
    if (f.width() > 0 && !equation.latex.isEmpty()) {
        w *= 96.0 / PrintLayout::layoutDpi(); // sized like text, see patchFrames()
        h *= 96.0 / PrintLayout::layoutDpi();
    }
    QString out = QStringLiteral("{\\pict%1\\picw%2\\pich%3\\picwgoal%4\\pichgoal%5\n")
                      .arg(jpeg ? QStringLiteral("\\jpegblip") : QStringLiteral("\\pngblip"))
                      .arg(img.width())
                      .arg(img.height())
                      .arg(qRound(w * 15.0))
                      .arg(qRound(h * 15.0));
    const QByteArray hex = bytes.toHex();
    for (qsizetype i = 0; i < hex.size(); i += 128) {
        out += QString::fromLatin1(hex.mid(i, 128));
        out += QLatin1Char('\n');
    }
    out += QLatin1Char('}');
    if (equation.descentPt >= 0.0) { // lowered from the baseline, in half points
        const int down = qRound(h * 72.0 / 96.0 * equation.descentPt / equation.sizePt.height() * 2.0);
        out = QStringLiteral("{\\dn%1 %2}").arg(down).arg(out);
    }
    return out;
}

QString documentToRtf(const QTextDocument *doc)
{
    const QFont base = doc->defaultFont();
    const QString baseFamily = base.family().isEmpty() ? defaultFontFamilies().first() : base.family();
    const qreal basePt = base.pointSizeF() > 0 ? base.pointSizeF() : 12.0;

    QStringList fonts{baseFamily};
    auto fontIndex = [&fonts](const QString &family) {
        int idx = int(fonts.indexOf(family));
        if (idx < 0) {
            fonts.append(family);
            idx = int(fonts.size()) - 1;
        }
        return idx;
    };

    auto blockRtf = [&](const QTextBlock &block, bool inCell) -> QString {
        QString out = QStringLiteral("\\pard\\plain");
        if (inCell) {
            out += QStringLiteral("\\intbl");
        }
        const QTextBlockFormat bf = block.blockFormat();
        if (bf.pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore) {
            out.prepend(QStringLiteral("\\page"));
        }
        switch (Alignment::kindOf(bf.alignment())) {
        case Alignment::Kind::Center:
            out += QStringLiteral("\\qc");
            break;
        case Alignment::Kind::Right:
            out += QStringLiteral("\\qr");
            break;
        case Alignment::Kind::Justify:
            out += QStringLiteral("\\qj");
            break;
        case Alignment::Kind::Left:
            out += QStringLiteral("\\ql");
            break;
        }
        // Indents and spacing in twips (15 per px at 96 dpi); line spacing as
        // a multiple of single (\sl240\slmult1 = single).
        auto tw = [](qreal px) { return qRound(px * 15.0); };
        if (bf.leftMargin() != 0) {
            out += QStringLiteral("\\li%1").arg(tw(bf.leftMargin()));
        }
        if (bf.rightMargin() != 0) {
            out += QStringLiteral("\\ri%1").arg(tw(bf.rightMargin()));
        }
        if (bf.textIndent() != 0) {
            out += QStringLiteral("\\fi%1").arg(tw(bf.textIndent()));
        }
        if (bf.topMargin() != 0) {
            out += QStringLiteral("\\sb%1").arg(tw(bf.topMargin()));
        }
        if (bf.bottomMargin() != 0) {
            out += QStringLiteral("\\sa%1").arg(tw(bf.bottomMargin()));
        }
        if (bf.lineHeightType() == QTextBlockFormat::ProportionalHeight && bf.lineHeight() > 0
            && bf.lineHeight() != 100) {
            out += QStringLiteral("\\sl%1\\slmult1").arg(qRound(240 * bf.lineHeight() / 100.0));
        }
        if (!Images::equationNumber(block).isEmpty()) { // centred, and at the right margin
            for (const QTextOption::Tab &t : bf.tabPositions()) {
                out += (t.type == QTextOption::RightTab ? QStringLiteral("\\tqr\\tx%1") : QStringLiteral("\\tx%1"))
                           .arg(qRound(t.position * 1440.0 / PrintLayout::layoutDpi()));
            }
        }
        out += QStringLiteral("\\f0\\fs%1 ").arg(qRound(basePt * 2));
        if (const QTextList *list = block.textList()) {
            const auto style = list->format().style();
            const bool bullet = style == QTextListFormat::ListDisc
                                || style == QTextListFormat::ListCircle
                                || style == QTextListFormat::ListSquare;
            // Qt has no marker text for bullets; RTF's \bullet is U+2022.
            out += bullet ? QStringLiteral("{\\bullet\\tab }")
                          : QStringLiteral("{%1\\tab }").arg(rtfEscaped(list->itemText(block)));
        }
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid()) {
                continue;
            }
            const QTextCharFormat cf = frag.charFormat();
            if (cf.isImageFormat()) {
                for (int k = 0; k < frag.length(); ++k) {
                    out += rtfPicture(doc, cf.toImageFormat());
                }
                continue;
            }
            QString ctl;
            const QStringList fams = cf.fontFamilies().toStringList();
            const QString fam = fams.isEmpty() ? baseFamily : fams.first();
            const int fi = fontIndex(fam);
            if (fi != 0) {
                ctl += QStringLiteral("\\f%1").arg(fi);
            }
            const qreal pt = cf.fontPointSize() > 0 ? cf.fontPointSize() : basePt;
            // Nested scripts (1.31.0): \up / \dn and \fs with the combined
            // position (as in ODT) for other readers, and the stack with the
            // characters' own size for zwriter.
            const QString scriptStack = Scripts::stackOf(cf);
            QString scriptDest;
            if (scriptStack.size() >= 2) {
                const Scripts::Position p = Scripts::odfPosition(scriptStack);
                const int shift = qRound(p.raise / 100.0 * pt * 2);
                ctl += shift >= 0 ? QStringLiteral("\\up%1").arg(shift) : QStringLiteral("\\dn%1").arg(-shift);
                ctl += QStringLiteral("\\fs%1").arg(qMax(1, qRound(pt * p.size / 100.0 * 2)));
                scriptDest = QStringLiteral("{\\*\\zwscript %1 %2}").arg(scriptStack).arg(qRound(pt * 2));
            } else if (!qFuzzyCompare(pt, basePt)) {
                ctl += QStringLiteral("\\fs%1").arg(qRound(pt * 2));
            }
            if (cf.fontWeight() >= QFont::DemiBold) {
                ctl += QStringLiteral("\\b");
            }
            if (cf.fontItalic()) {
                ctl += QStringLiteral("\\i");
            }
            if (cf.fontUnderline()) {
                ctl += QStringLiteral("\\ul");
            }
            if (cf.fontStrikeOut()) {
                ctl += QStringLiteral("\\strike");
            }
            if (!scriptDest.isEmpty()) {
                // the position is in \up / \dn
            } else if (cf.verticalAlignment() == QTextCharFormat::AlignSuperScript) {
                ctl += QStringLiteral("\\super");
            } else if (cf.verticalAlignment() == QTextCharFormat::AlignSubScript) {
                ctl += QStringLiteral("\\sub");
            }
            QString text = frag.text();
            text.remove(QChar::ObjectReplacementCharacter);
            if (ctl.isEmpty()) {
                out += rtfEscaped(text);
            } else {
                out += QStringLiteral("{%1 %2%3}").arg(ctl, scriptDest, rtfEscaped(text));
            }
        }
        return out;
    };

    QString body;
    std::function<void(QTextFrame *)> writeFrame = [&](QTextFrame *frame) {
        for (auto it = frame->begin(); !it.atEnd(); ++it) {
            if (QTextFrame *child = it.currentFrame()) {
                if (auto *table = qobject_cast<QTextTable *>(child)) {
                    const int cols = qMax(1, table->columns());
                    const int textTwips = 9360; // 6.5 in text width
                    for (int r = 0; r < table->rows(); ++r) {
                        body += QStringLiteral("\\trowd\\trgaph108\\trleft0");
                        for (int col = 0; col < cols; ++col) {
                            body += QStringLiteral(
                                        "\\clbrdrt\\brdrs\\brdrw10\\brdrcf1\\clbrdrl\\brdrs\\brdrw10\\brdrcf1"
                                        "\\clbrdrb\\brdrs\\brdrw10\\brdrcf1\\clbrdrr\\brdrs\\brdrw10\\brdrcf1"
                                        "\\cellx%1")
                                        .arg(textTwips * (col + 1) / cols);
                        }
                        body += QLatin1Char('\n');
                        for (int col = 0; col < cols; ++col) {
                            const QTextTableCell cell = table->cellAt(r, col);
                            bool firstBlock = true;
                            if (cell.isValid() && cell.row() == r && cell.column() == col) {
                                for (auto ci = cell.begin(); !ci.atEnd(); ++ci) {
                                    const QTextBlock b = ci.currentBlock();
                                    if (!b.isValid()) {
                                        continue;
                                    }
                                    if (!firstBlock) {
                                        body += QStringLiteral("\\par\n");
                                    }
                                    body += blockRtf(b, true);
                                    firstBlock = false;
                                }
                            }
                            if (firstBlock) {
                                body += QStringLiteral("\\pard\\plain\\intbl ");
                            }
                            body += QStringLiteral("\\cell\n");
                        }
                        body += QStringLiteral("\\row\n");
                    }
                    body += QStringLiteral("\\pard\n");
                } else {
                    writeFrame(child);
                }
            } else {
                const QTextBlock b = it.currentBlock();
                if (b.isValid()) {
                    body += blockRtf(b, false);
                    body += QStringLiteral("\\par\n");
                }
            }
        }
    };
    writeFrame(doc->rootFrame());

    QString fontTable;
    for (int f = 0; f < fonts.size(); ++f) {
        const bool mono = f == 0 ? base.fixedPitch() || baseFamily.contains(QLatin1String("Courier"))
                                 : fonts.at(f).contains(QLatin1String("Mono"))
                || fonts.at(f).contains(QLatin1String("Courier"));
        // RTF font family: modern = fixed pitch, swiss = sans (the default body
        // face and its Helvetica-class relatives), nil = unknown.
        const QString &name = fonts.at(f);
        const bool sans = name.contains(QLatin1String("Heros")) || name.contains(QLatin1String("Helvetica"))
            || name.contains(QLatin1String("Arial")) || name.contains(QLatin1String("Sans"))
            || name == QLatin1String("sans-serif");
        fontTable += QStringLiteral("{\\f%1\\f%2\\fcharset0 %3;}")
                         .arg(f)
                         .arg(mono ? QStringLiteral("modern") : sans ? QStringLiteral("swiss") : QStringLiteral("nil"))
                         .arg(rtfEscaped(fonts.at(f)));
    }
    return QStringLiteral("{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1\n{\\fonttbl%1}\n"
                          "{\\colortbl;\\red176\\green176\\blue176;}\n"
                          "\\paperw11906\\paperh16838\\margl1440\\margr1440\\margt1440\\margb1440\n%2}\n")
        .arg(fontTable, body);
}


} // namespace DocumentIo
