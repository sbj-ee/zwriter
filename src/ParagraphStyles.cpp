#include "ParagraphStyles.hpp"
#include "DocumentIo.hpp"
#include "StyleFonts.hpp"

#include <QTextBlock>
#include <QTextCursor>
#include <QTextList>
#include <QTextDocument>

namespace ParagraphStyles {

const QList<Style> &named()
{
    static const QList<Style> styles = [] {
        QList<Style> s;
        Style title;
        title.name = QStringLiteral("Title");
        title.display = QStringLiteral("Title");
        title.align = Qt::AlignHCenter;
        title.bottom = ptToPx(12);
        title.pointSize = 26;
        title.weight = 700;
        s << title;
        Style subtitle;
        subtitle.name = QStringLiteral("Subtitle");
        subtitle.display = QStringLiteral("Subtitle");
        subtitle.align = Qt::AlignHCenter;
        subtitle.bottom = ptToPx(12);
        subtitle.pointSize = 16;
        subtitle.italic = true;
        s << subtitle;
        Style quote;
        quote.name = QStringLiteral("Quotations");
        quote.display = QStringLiteral("Block Quote");
        quote.left = cmToPx(1.27);
        quote.right = cmToPx(1.27);
        quote.top = ptToPx(6);
        quote.bottom = ptToPx(6);
        s << quote;
        Style caption;
        caption.name = QStringLiteral("Caption");
        caption.display = QStringLiteral("Caption");
        caption.align = Qt::AlignHCenter;
        caption.top = ptToPx(4);
        caption.bottom = ptToPx(8);
        caption.pointSize = 10;
        caption.italic = true;
        s << caption;
        Style bib;
        bib.name = QStringLiteral("Bibliography");
        bib.display = QStringLiteral("Bibliography");
        bib.left = cmToPx(1.27);
        bib.indent = -cmToPx(1.27); // hanging indent
        bib.bottom = ptToPx(6);
        s << bib;
        // Code Block (1.27.0): LibreOffice's "Preformatted Text". Zero vertical
        // margins so neighbouring code paragraphs form one shaded block; a
        // little side margin keeps the text off the shading's edge.
        Style code;
        code.name = codeBlockName();
        code.display = QStringLiteral("Code Block");
        code.odfDisplay = QStringLiteral("Preformatted Text");
        code.left = ptToPx(6);
        code.right = ptToPx(6);
        code.pointSize = 11;
        code.code = true;
        s << code;
        return s;
    }();
    return styles;
}

const Style *find(const QString &name)
{
    for (const Style &s : named()) {
        if (s.name == name || s.display == name || (!s.odfDisplay.isEmpty() && s.odfDisplay == name)) {
            return &s;
        }
    }
    return nullptr;
}

QString styleOf(const QTextBlockFormat &format)
{
    const QString n = format.property(StyleNameProperty).toString();
    return find(n) ? find(n)->name : QString();
}

template<typename F>
static void forEachBlock(QTextCursor cursor, F f)
{
    QTextDocument *doc = cursor.document();
    QTextBlock b = doc->findBlock(cursor.selectionStart());
    const QTextBlock last = doc->findBlock(cursor.selectionEnd());
    cursor.beginEditBlock();
    while (b.isValid()) {
        QTextCursor c(b);
        f(c, b);
        if (b == last) {
            break;
        }
        b = b.next();
    }
    cursor.endEditBlock();
}

void apply(QTextCursor cursor, const QString &name)
{
    const Style *s = find(name);
    forEachBlock(cursor, [s](QTextCursor &c, const QTextBlock &b) {
        QTextBlockFormat bf = b.blockFormat();
        const bool had = !styleOf(bf).isEmpty();
        const bool hadCode = isCodeBlock(bf);
        QTextCharFormat cf;
        if (s) {
            bf.setProperty(StyleNameProperty, s->name);
            bf.setHeadingLevel(0);
            bf.setAlignment(s->align);
            bf.setLeftMargin(s->left);
            bf.setRightMargin(s->right);
            bf.setTextIndent(s->indent);
            bf.setTopMargin(s->top);
            bf.setBottomMargin(s->bottom);
            // Family and size from the style fonts (1.15.0, Format > Styles…).
            const StyleFonts::Entry fe = StyleFonts::entry(StyleFonts::active(), s->name);
            cf.setFontPointSize(fe.pointSize);
            if (s->code) {
                // Monospace whatever the body face is; the paragraph is code
                // as a whole, so no run in it is a separate code span.
                cf.setFontFamilies(StyleFonts::families(StyleFonts::active(), s->name, QStringList(), QStringList()));
                cf.setProperty(CodeSpanProperty, false);
            } else if (!fe.family.isEmpty()) {
                cf.setFontFamilies(QStringList{fe.family});
            } else if (hadCode) {
                cf.setFontFamilies(faceFor(QTextBlockFormat())); // out of a Code Block: the body face
            }
            cf.setFontWeight(s->weight);
            cf.setFontItalic(s->italic);
        } else {
            bf.clearProperty(StyleNameProperty);
            if (had) { // leaving a named style: back to plain geometry
                bf.setAlignment(Qt::AlignLeft);
                bf.setLeftMargin(0);
                bf.setRightMargin(0);
                bf.setTextIndent(0);
                bf.setTopMargin(0);
                bf.setBottomMargin(0);
                cf.setFontItalic(false);
            }
            if (hadCode) { // leaving a Code Block: the body face and size come back
                cf.setFontFamilies(faceFor(QTextBlockFormat()));
                cf.setFontPointSize(StyleFonts::entry(StyleFonts::active(), QStringLiteral("Body")).pointSize);
                cf.setProperty(CodeSpanProperty, false);
            }
        }
        c.setBlockFormat(bf);
        if (cf.propertyCount() > 0) {
            c.mergeBlockCharFormat(cf);
            QTextCursor text(b);
            text.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            text.mergeCharFormat(cf);
        }
    });
}

bool isCodeBlock(const QTextBlockFormat &format)
{
    return styleOf(format) == codeBlockName();
}

bool isCodeSpan(const QTextCharFormat &format)
{
    return format.property(CodeSpanProperty).toBool();
}

bool inCode(const QTextBlockFormat &block, const QTextCharFormat &typing)
{
    return isCodeBlock(block) || isCodeSpan(typing);
}

QStringList faceFor(const QTextBlockFormat &block)
{
    const QString key = StyleFonts::keyFor(block.headingLevel(), styleOf(block));
    QStringList fams = StyleFonts::families(StyleFonts::active(), key, DocumentIo::defaultFontFamilies(),
                                            DocumentIo::headingFontFamilies());
    if (fams.isEmpty()) { // a named style with no face of its own: the body's
        fams = StyleFonts::families(StyleFonts::active(), QStringLiteral("Body"), DocumentIo::defaultFontFamilies(),
                                    DocumentIo::headingFontFamilies());
    }
    return fams;
}

QTextCharFormat codeSpanFormat(bool on)
{
    QTextCharFormat f;
    f.setProperty(CodeSpanProperty, on);
    if (on) {
        f.setFontFamilies(DocumentIo::monospaceFontFamilies());
    }
    return f;
}

bool allCodeSpan(const QTextCursor &cursor)
{
    if (!cursor.hasSelection()) {
        return isCodeSpan(cursor.charFormat());
    }
    QTextDocument *doc = cursor.document();
    const int from = cursor.selectionStart();
    const int to = cursor.selectionEnd();
    bool any = false;
    for (QTextBlock b = doc->findBlock(from); b.isValid() && b.position() < to; b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (frag.position() + frag.length() <= from || frag.position() >= to) {
                continue;
            }
            any = true;
            if (!isCodeSpan(frag.charFormat())) {
                return false;
            }
        }
    }
    return any;
}

void setCodeSpan(QTextCursor cursor, bool on)
{
    if (!cursor.hasSelection()) {
        return;
    }
    QTextDocument *doc = cursor.document();
    const int from = cursor.selectionStart();
    const int to = cursor.selectionEnd();
    struct Run {
        int pos, len;
        QTextCharFormat f;
    };
    QList<Run> runs; // collected first: editing merges and splits fragments
    for (QTextBlock b = doc->findBlock(from); b.isValid() && b.position() < to; b = b.next()) {
        const QStringList face = on ? DocumentIo::monospaceFontFamilies() : faceFor(b.blockFormat());
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const int a = qMax(frag.position(), from);
            const int z = qMin(frag.position() + frag.length(), to);
            if (a >= z || frag.charFormat().isImageFormat()) {
                continue;
            }
            QTextCharFormat f;
            f.setProperty(CodeSpanProperty, on);
            f.setFontFamilies(face);
            runs.append({a, z - a, f});
        }
    }
    cursor.beginEditBlock();
    for (const Run &r : std::as_const(runs)) {
        QTextCursor c(doc);
        c.setPosition(r.pos);
        c.setPosition(r.pos + r.len, QTextCursor::KeepAnchor);
        c.mergeCharFormat(r.f);
    }
    cursor.endEditBlock();
}

QColor printCodeShade()
{
    return QColor(QStringLiteral("#eeeeee"));
}

QColor editorCodeShade(bool darkPage)
{
    return darkPage ? QColor(255, 255, 255, 22) : QColor(0, 0, 0, 16);
}

QColor editorCodeSpanShade(bool darkPage)
{
    return darkPage ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 22);
}

void changeIndent(QTextCursor cursor, int steps)
{
    forEachBlock(cursor, [steps](QTextCursor &c, const QTextBlock &b) {
        QTextBlockFormat bf = b.blockFormat();
        bf.setLeftMargin(qMax<qreal>(0.0, bf.leftMargin() + steps * kIndentStep));
        c.setBlockFormat(bf);
    });
}

void setGeometry(QTextCursor cursor, const QTextBlockFormat &src)
{
    forEachBlock(cursor, [&src](QTextCursor &c, const QTextBlock &b) {
        QTextBlockFormat bf = b.blockFormat();
        bf.setAlignment(src.alignment());
        bf.setLeftMargin(src.leftMargin());
        bf.setRightMargin(src.rightMargin());
        bf.setTextIndent(src.textIndent());
        bf.setTopMargin(src.topMargin());
        bf.setBottomMargin(src.bottomMargin());
        if (src.hasProperty(QTextFormat::LineHeightType)) {
            bf.setLineHeight(src.lineHeight(), src.lineHeightType());
        }
        c.setBlockFormat(bf);
    });
}

QString blockCss(const QTextBlockFormat &f)
{
    QString css;
    auto px = [](qreal v) { return QString::number(v, 'f', 1) + QStringLiteral("px"); };
    if (f.leftMargin() != 0) {
        css += QStringLiteral("margin-left:%1;").arg(px(f.leftMargin()));
    }
    if (f.rightMargin() != 0) {
        css += QStringLiteral("margin-right:%1;").arg(px(f.rightMargin()));
    }
    if (f.topMargin() != 0) {
        css += QStringLiteral("margin-top:%1;").arg(px(f.topMargin()));
    }
    if (f.bottomMargin() != 0) {
        css += QStringLiteral("margin-bottom:%1;").arg(px(f.bottomMargin()));
    }
    if (f.textIndent() != 0) {
        css += QStringLiteral("text-indent:%1;").arg(px(f.textIndent()));
    }
    if (f.lineHeightType() == QTextBlockFormat::ProportionalHeight && f.lineHeight() > 0 && f.lineHeight() != 100) {
        css += QStringLiteral("line-height:%1%;").arg(qRound(f.lineHeight()));
    }
    const Qt::Alignment a = f.alignment() & Qt::AlignHorizontal_Mask;
    if (a & Qt::AlignHCenter) {
        css += QStringLiteral("text-align:center;");
    } else if (a & Qt::AlignRight) {
        css += QStringLiteral("text-align:right;");
    } else if (a & Qt::AlignJustify) {
        css += QStringLiteral("text-align:justify;");
    }
    return css;
}

bool syncListItemSpacing(QTextDocument *doc)
{
    if (!doc) {
        return false;
    }
    const qreal gap = ptToPx(kListItemSpacingPt);
    auto same = [](qreal a, qreal b) { return qAbs(a - b) < 0.01; };
    bool changed = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QTextBlockFormat bf = b.blockFormat();
        const bool marked = bf.property(ListSpacingProperty).toBool();
        QTextBlockFormat nf;
        if (b.textList()) {
            if (same(bf.bottomMargin(), 0.0)) {
                nf.setBottomMargin(gap);
                nf.setProperty(ListSpacingProperty, true);
            } else if (!marked && same(bf.bottomMargin(), gap)) {
                // Already spaced: saved by 1.31.1, or a new item that copied a marked neighbour's format on Enter
                // without its in-memory mark.
                nf.setProperty(ListSpacingProperty, true);
            } else {
                continue;
            }
        } else if (marked) {
            if (same(bf.bottomMargin(), gap)) {
                // Back to the paragraph's own spacing below (a named style's, else none).
                const Style *s = find(styleOf(bf));
                nf.setBottomMargin(s ? s->bottom : 0.0);
            }
            nf.setProperty(ListSpacingProperty, false); // a merge cannot clear a property
        } else {
            continue;
        }
        QTextCursor(b).mergeBlockFormat(nf);
        changed = true;
    }
    return changed;
}

} // namespace ParagraphStyles
