#include "Scripts.hpp"

#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <cmath>

namespace Scripts {

namespace {
const QString kMarkerPrefix = QStringLiteral("zw-script:");
constexpr double kOdfRaise = 33.0;  // LibreOffice's default raise / lowering, % of the enclosing size
constexpr double kOdfSize = 0.58;   // LibreOffice's default relative size
constexpr double kNestedScale = 0.62; // display: each level inside the first

QChar outerOf(const QTextCharFormat &cf)
{
    switch (cf.verticalAlignment()) {
    case QTextCharFormat::AlignSuperScript:
        return kSuper;
    case QTextCharFormat::AlignSubScript:
        return kSub;
    default:
        return QChar();
    }
}
} // namespace

bool isValidStack(const QString &stack)
{
    if (stack.size() > kMaxDepth) {
        return false;
    }
    for (const QChar c : stack) {
        if (c != kSuper && c != kSub) {
            return false;
        }
    }
    return true;
}

QString stackOf(const QTextCharFormat &cf)
{
    const QChar outer = outerOf(cf);
    if (outer.isNull()) {
        return QString();
    }
    if (cf.hasProperty(StackProperty)) {
        const QString s = cf.property(StackProperty).toString();
        if (s.size() >= 2 && isValidStack(s) && s.at(0) == outer) {
            return s;
        }
    }
    return QString(outer);
}

void setStack(QTextCharFormat *cf, const QString &stack)
{
    if (!cf) {
        return;
    }
    // Drop characters that are not levels, then keep at most kMaxDepth.
    QString s;
    for (const QChar c : stack) {
        if ((c == kSuper || c == kSub) && s.size() < kMaxDepth) {
            s += c;
        }
    }
    if (s.isEmpty()) {
        cf->setVerticalAlignment(QTextCharFormat::AlignNormal);
    } else {
        cf->setVerticalAlignment(s.at(0) == kSuper ? QTextCharFormat::AlignSuperScript
                                                   : QTextCharFormat::AlignSubScript);
    }
    if (s.size() >= 2) {
        cf->setProperty(StackProperty, s);
    } else {
        cf->clearProperty(StackProperty);
    }
}

QString toggled(const QString &stack, QChar key)
{
    if (stack.isEmpty()) {
        return QString(key);
    }
    if (stack.endsWith(key)) {
        return stack.left(stack.size() - 1);
    }
    return stack.size() < kMaxDepth ? stack + key : stack;
}

Op opFor(const QString &stackAtCursor, QChar key)
{
    if (stackAtCursor.isEmpty()) {
        return Op::Apply;
    }
    return stackAtCursor.endsWith(key) ? Op::Remove : Op::Nest;
}

QString applyOp(Op op, const QString &stack, QChar key)
{
    switch (op) {
    case Op::Apply:
        return QString(key);
    case Op::Remove:
        return stack.endsWith(key) ? stack.left(stack.size() - 1) : stack;
    case Op::Nest:
        if (stack.isEmpty()) {
            return QString(key);
        }
        return !stack.endsWith(key) && stack.size() < kMaxDepth ? stack + key : stack;
    }
    return stack;
}

// ---------------------------------------------------------------- ODF

Position odfPosition(const QString &stack)
{
    Position p;
    for (const QChar c : stack) {
        p.raise += (c == kSuper ? kOdfRaise : -kOdfRaise) * p.size / 100.0;
        p.size *= kOdfSize;
    }
    return p;
}

QString odfTextPosition(const QString &stack)
{
    if (stack.size() < 2) {
        return stack.isEmpty() ? QString() : (stack.at(0) == kSuper ? QStringLiteral("super") : QStringLiteral("sub"));
    }
    const Position p = odfPosition(stack);
    return QStringLiteral("%1% %2%").arg(qRound(p.raise)).arg(qRound(p.size));
}

QString stackFromOdf(const QString &textPosition)
{
    const QString pos = textPosition.trimmed().toLower();
    if (pos.isEmpty()) {
        return QString();
    }
    // The keywords are always one level ("super 58%", "sub", ...).
    if (pos.startsWith(QLatin1String("super"))) {
        return QString(kSuper);
    }
    if (pos.startsWith(QLatin1String("sub"))) {
        return QString(kSub);
    }
    const QStringList parts = pos.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    bool ok = false;
    const double raise = QString(parts.value(0)).remove(QLatin1Char('%')).toDouble(&ok);
    if (!ok || raise == 0) {
        return QString();
    }
    double size = 100;
    if (parts.size() > 1) {
        bool sizeOk = false;
        const double s = QString(parts.at(1)).remove(QLatin1Char('%')).toDouble(&sizeOk);
        if (sizeOk && s > 0) {
            size = s;
        }
    }
    // One level unless the size is clearly below LibreOffice's 58% (the
    // midpoint to the 34% of two levels): what 1.13.0 to 1.30.0 did.
    if (size >= 46) {
        return QString(raise > 0 ? kSuper : kSub);
    }
    const int depth = qBound(2, int(std::lround(std::log(size / 100.0) / std::log(kOdfSize))), kMaxDepth);
    QString best;
    double bestDistance = 1e9;
    for (int bits = 0; bits < (1 << depth); ++bits) {
        QString s;
        for (int i = 0; i < depth; ++i) {
            s += (bits >> (depth - 1 - i)) & 1 ? kSub : kSuper;
        }
        const double d = std::abs(odfPosition(s).raise - raise);
        if (d < bestDistance - 1e-9) {
            bestDistance = d;
            best = s;
        }
    }
    return best;
}

// ---------------------------------------------------------------- display

double displayScale(int depth)
{
    if (depth <= 0) {
        return 1.0;
    }
    return (2.0 / 3.0) * std::pow(kNestedScale, depth - 1);
}

QTextCharFormat displayFormat(const QTextCharFormat &cf, const QFont &docFont)
{
    const QString stack = stackOf(cf);
    if (stack.size() < 2) {
        return QTextCharFormat();
    }
    QFont base = cf.font().resolve(docFont);
    qreal pt = base.pointSizeF();
    if (pt <= 0) {
        pt = docFont.pointSizeF() > 0 ? docFont.pointSizeF() : 12.0;
        base.setPointSizeF(pt);
    }
    const QFontMetricsF fm(base);
    const double a = fm.ascent();
    const double d = fm.descent();
    const double h = a + d;
    if (h <= 0) {
        return QTextCharFormat();
    }
    // Baseline y (up is +) in pixels of the base font, level by level.
    double y = 0;
    double z = 1.0;
    for (int i = 0; i < stack.size(); ++i) {
        const double parent = z;
        z = displayScale(i + 1);
        const bool up = stack.at(i) == kSuper;
        if (i == 0) {
            // Qt's own first level: super/subScriptBaseline percent of the
            // script's own height.
            const double itemH = h * z;
            y = up ? itemH * cf.superScriptBaseline() / 100.0 : -itemH * cf.subScriptBaseline() / 100.0;
        } else {
            // Inside a script: up by a third of the enclosing level's height
            // (as Qt raises the first level), down by a little over a fifth.
            y += up ? h * parent / 3.0 : -h * parent * 0.22;
        }
    }
    // Stay in the line box of the base font: nothing above its ascent,
    // nothing below its descent (2% to spare for hinting).
    y = qBound(-d * (1.0 - z) * 0.98, y, a * (1.0 - z) * 0.98);
    QTextCharFormat out;
    out.setVerticalAlignment(QTextCharFormat::AlignNormal);
    out.setFontPointSize(pt * z);
    out.setBaselineOffset(100.0 * y / (h * z));
    return out;
}

void bakeDisplay(QTextDocument *doc)
{
    if (!doc || !anyNested(doc)) {
        return;
    }
    struct Run {
        int pos, len;
        QTextCharFormat fmt;
    };
    QList<Run> runs;
    const QFont docFont = doc->defaultFont();
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid()) {
                continue;
            }
            const QTextCharFormat cf = frag.charFormat();
            const QTextCharFormat overlay = displayFormat(cf, docFont);
            if (overlay.properties().isEmpty()) {
                continue;
            }
            QTextCharFormat f = cf;
            f.merge(overlay);
            runs.append({frag.position(), frag.length(), f});
        }
    }
    QTextCursor c(doc);
    c.beginEditBlock();
    for (const Run &r : std::as_const(runs)) {
        c.setPosition(r.pos);
        c.setPosition(r.pos + r.len, QTextCursor::KeepAnchor);
        c.setCharFormat(r.fmt);
    }
    c.endEditBlock();
}

void restoreStacks(const QTextDocument *source, QTextDocument *copy)
{
    if (!source || !copy || !anyNested(source) || source->characterCount() != copy->characterCount()) {
        return;
    }
    struct Seg {
        int s, e;
        QString stack;
    };
    QList<Seg> segs;
    for (QTextBlock b = source->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QString stack = frag.isValid() ? stackOf(frag.charFormat()) : QString();
            if (stack.size() >= 2) {
                segs.append({frag.position(), frag.position() + frag.length(), stack});
            }
        }
    }
    QTextCursor c(copy);
    c.beginEditBlock();
    for (const Seg &g : std::as_const(segs)) {
        c.setPosition(g.s);
        c.setPosition(g.e, QTextCursor::KeepAnchor);
        QTextCharFormat f;
        f.setProperty(StackProperty, g.stack);
        c.mergeCharFormat(f);
    }
    c.endEditBlock();
}

bool anyNested(const QTextDocument *doc)
{
    if (!doc) {
        return false;
    }
    const QList<QTextFormat> formats = doc->allFormats();
    for (const QTextFormat &f : formats) {
        if (f.isCharFormat() && f.hasProperty(StackProperty) && stackOf(f.toCharFormat()).size() >= 2) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------- HTML import

QString htmlMarkerName(const QString &stack)
{
    return kMarkerPrefix + stack;
}

void adoptHtmlMarkers(QTextDocument *doc)
{
    if (!doc) {
        return;
    }
    struct Run {
        int pos, len;
        QTextCharFormat fmt;
    };
    QList<Run> runs;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid() || !frag.charFormat().isAnchor()) {
                continue;
            }
            QTextCharFormat f = frag.charFormat();
            QStringList names = f.anchorNames();
            QString stack;
            bool marked = false;
            for (auto n = names.begin(); n != names.end();) {
                if (n->startsWith(kMarkerPrefix)) {
                    stack = n->mid(kMarkerPrefix.size());
                    marked = true;
                    n = names.erase(n);
                } else {
                    ++n;
                }
            }
            if (!marked) {
                continue;
            }
            if (names.isEmpty()) {
                f.clearProperty(QTextFormat::AnchorName);
            } else {
                f.setAnchorNames(names);
            }
            if (names.isEmpty() && f.anchorHref().isEmpty()) {
                f.clearProperty(QTextFormat::IsAnchor);
            }
            if (isValidStack(stack)) {
                setStack(&f, stack);
            }
            runs.append({frag.position(), frag.length(), f});
        }
    }
    if (runs.isEmpty()) {
        return;
    }
    QTextCursor c(doc);
    c.beginEditBlock();
    for (const Run &r : std::as_const(runs)) {
        c.setPosition(r.pos);
        c.setPosition(r.pos + r.len, QTextCursor::KeepAnchor);
        c.setCharFormat(r.fmt);
    }
    c.endEditBlock();
}

// ---------------------------------------------------------------- clipboard

const char *const kMimeType = "application/x-zwriter-scripts";

namespace {
QString textOf(const QTextDocument *doc, int from, int to)
{
    QTextCursor c(const_cast<QTextDocument *>(doc));
    c.setPosition(from);
    c.setPosition(to, QTextCursor::KeepAnchor);
    return c.selectedText();
}
} // namespace

QByteArray mimePayload(const QTextDocument *doc, int from, int to)
{
    if (!doc || to <= from) {
        return QByteArray();
    }
    QJsonArray runs;
    for (QTextBlock b = doc->findBlock(from); b.isValid() && b.position() < to; b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const int s = qMax(from, frag.position());
            const int e = qMin(to, frag.position() + frag.length());
            if (!frag.isValid() || e <= s) {
                continue;
            }
            const QString stack = stackOf(frag.charFormat());
            if (stack.size() >= 2) {
                runs.append(QJsonObject{{QStringLiteral("at"), s - from}, {QStringLiteral("len"), e - s},
                                        {QStringLiteral("stack"), stack}});
            }
        }
    }
    if (runs.isEmpty()) {
        return QByteArray();
    }
    const QJsonObject o{{QStringLiteral("text"), textOf(doc, from, to)}, {QStringLiteral("runs"), runs}};
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

void applyFromMime(const QMimeData *mime, QTextDocument *doc, int from, int to)
{
    if (!mime || !doc || to <= from || !mime->hasFormat(QString::fromLatin1(kMimeType))) {
        return;
    }
    const QJsonObject o = QJsonDocument::fromJson(mime->data(QString::fromLatin1(kMimeType))).object();
    if (o.value(QStringLiteral("text")).toString() != textOf(doc, from, to)) {
        return; // what arrived is not what left (another editor, a reformat)
    }
    QTextCursor c(doc);
    c.beginEditBlock();
    const QJsonArray runs = o.value(QStringLiteral("runs")).toArray();
    for (const QJsonValue &v : runs) {
        const QJsonObject r = v.toObject();
        const QString stack = r.value(QStringLiteral("stack")).toString();
        const int at = from + r.value(QStringLiteral("at")).toInt();
        const int len = r.value(QStringLiteral("len")).toInt();
        if (!isValidStack(stack) || stack.size() < 2 || len <= 0 || at < from || at + len > to) {
            continue;
        }
        // Run by run, so each keeps its own other formatting.
        struct Seg {
            int s, e;
            QTextCharFormat f;
        };
        QList<Seg> segs;
        for (QTextBlock b = doc->findBlock(at); b.isValid() && b.position() < at + len; b = b.next()) {
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextFragment frag = it.fragment();
                const int s = qMax(at, frag.position());
                const int e = qMin(at + len, frag.position() + frag.length());
                if (frag.isValid() && e > s) {
                    QTextCharFormat f = frag.charFormat();
                    setStack(&f, stack);
                    segs.append({s, e, f});
                }
            }
        }
        for (const Seg &g : std::as_const(segs)) {
            c.setPosition(g.s);
            c.setPosition(g.e, QTextCursor::KeepAnchor);
            c.setCharFormat(g.f);
        }
    }
    c.endEditBlock();
}

} // namespace Scripts
