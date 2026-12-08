#include "Annotations.hpp"
#include "OdfXml.hpp"

#include <algorithm>
#include <limits>
#include <QAbstractTextDocumentLayout>
#include <QHash>
#include <QPainter>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextLayout>
#include <QVariantMap>
#include <QDateTime>
#include <functional>

namespace Annotations {
namespace {

constexpr auto kXmlMapProperty = "zwriter.annotations"; // QVariantMap: name -> xml
constexpr auto kDcNs = "http://purl.org/dc/elements/1.1/";
constexpr auto kLoextNs = "urn:org:documentfoundation:names:experimental:office:xmlns:loext:1.0";

QStringList namesOf(const QTextCharFormat &f, int property)
{
    return f.property(property).toStringList();
}

// Names a fragment really anchors. Text typed right after a point comment
// inherits its character format; only the zero-width mark itself counts.
QStringList anchoredNames(const QTextFragment &frag)
{
    const QTextCharFormat f = frag.charFormat();
    if (f.boolProperty(PointProperty) && !frag.text().contains(QChar(kPointMark))) {
        return {};
    }
    return namesOf(f, NamesProperty);
}

void addName(QStringList *list, const QString &name)
{
    if (!name.isEmpty() && !list->contains(name)) {
        list->append(name);
    }
}

QVariantMap xmlMap(const QTextDocument *doc)
{
    return doc ? doc->property(kXmlMapProperty).toMap() : QVariantMap();
}

void bumpRevision(QTextDocument *doc);

void storeXml(QTextDocument *doc, const QString &name, const QString &xml)
{
    QVariantMap map = xmlMap(doc);
    map.insert(name, xml);
    doc->setProperty(kXmlMapProperty, map);
    bumpRevision(doc);
}

// Replies (1.29.0): LibreOffice writes a reply as its own office:annotation
// with loext:parent-name = the office:name of the thread's first comment, right
// after that comment. A reply has no anchor of its own; it is listed here, in
// order, under its parent and written back after the parent's start.
constexpr auto kRepliesProperty = "zwriter.annotationReplies"; // QVariantMap: parent -> QStringList

constexpr auto kGenerationProperty = "zwriter.annotationsGeneration";
constexpr auto kRevisionProperty = "zwriter.annotationsRevision";

// Counts changes to the stored comment data (text, replies), so the editor can
// rebuild its cached comment highlights only when needed. Separate from
// generation(), which only counts loads: the Comments pane uses generation()
// to tell whether its text box still belongs to the loaded document.
void bumpRevision(QTextDocument *doc)
{
    doc->setProperty(kRevisionProperty, doc->property(kRevisionProperty).toInt() + 1);
}

QVariantMap repliesMap(const QTextDocument *doc)
{
    return doc ? doc->property(kRepliesProperty).toMap() : QVariantMap();
}

void addReplyName(QTextDocument *doc, const QString &parent, const QString &name)
{
    QVariantMap map = repliesMap(doc);
    QStringList list = map.value(parent).toStringList();
    if (!list.contains(name)) {
        list.append(name);
    }
    map.insert(parent, list);
    doc->setProperty(kRepliesProperty, map);
    bumpRevision(doc);
}

// The replies of `name` (and theirs, depth first), in order. One visited set
// is shared by the whole walk, so duplicate names and cycles in a hostile file
// cost linear time, and each name is listed once.
constexpr int kReplyDepthLimit = 32;
constexpr int kReplyCountLimit = 20000;

void replyChainInto(const QVariantMap &replies, const QString &name, int depth, QSet<QString> *seen, QStringList *out)
{
    if (depth > kReplyDepthLimit) {
        return;
    }
    for (const QString &r : replies.value(name).toStringList()) {
        if (out->size() >= kReplyCountLimit || seen->contains(r)) {
            continue;
        }
        seen->insert(r);
        out->append(r);
        replyChainInto(replies, r, depth + 1, seen, out);
    }
}

QStringList replyChain(const QVariantMap &replies, const QString &name)
{
    QStringList out;
    QSet<QString> seen{name};
    replyChainInto(replies, name, 0, &seen, &out);
    return out;
}

QString bodyOf(const OdfXml::Node &ann)
{
    QStringList parts;
    auto walk = [&](auto &&self, const OdfXml::Node &n) -> void {
        if (n.isElement(QStringLiteral("text:p")) || n.isElement(QStringLiteral("text:h"))) {
            const QString t = n.innerText().trimmed();
            if (!t.isEmpty()) {
                parts.append(t);
            }
            return;
        }
        for (const OdfXml::Node &c : n.children) {
            if (c.kind == OdfXml::Node::Element) {
                self(self, c);
            }
        }
    };
    walk(walk, ann);
    return parts.join(QLatin1Char('\n'));
}

Data dataFromNode(const OdfXml::Node &ann, int *generated)
{
    Data d;
    d.name = ann.attribute(QStringLiteral("office:name"));
    if (d.name.isEmpty()) {
        d.name = QStringLiteral("__Annotation__zwriter_%1").arg(++*generated);
    }
    if (const OdfXml::Node *c = const_cast<OdfXml::Node &>(ann).child(QStringLiteral("dc:creator"))) {
        d.creator = c->innerText();
    }
    if (const OdfXml::Node *c = const_cast<OdfXml::Node &>(ann).child(QStringLiteral("dc:date"))) {
        d.date = c->innerText();
    }
    d.text = bodyOf(ann);
    d.xml = OdfXml::serializeNode(ann);
    // A name stored on a nameless element must go back out so a later
    // annotation-end (or a round trip) can find it.
    if (!ann.hasAttribute(QStringLiteral("office:name")) && !d.xml.contains(QStringLiteral("office:name="))) {
        d.xml.replace(QStringLiteral("<office:annotation"),
                      QStringLiteral("<office:annotation office:name=\"%1\"").arg(d.name));
    }
    return d;
}

void collectParagraphs(const OdfXml::Node &n, std::vector<const OdfXml::Node *> *out)
{
    if (n.isElement(QStringLiteral("office:annotation"))
        || n.isElement(QStringLiteral("office:annotation-end"))) {
        return;
    }
    if (n.isElement(QStringLiteral("text:p")) || n.isElement(QStringLiteral("text:h"))) {
        out->push_back(&n);
        return;
    }
    for (const OdfXml::Node &c : n.children) {
        if (c.kind == OdfXml::Node::Element) {
            collectParagraphs(c, out);
        }
    }
}

const OdfXml::Node *officeText(const OdfXml::Node &root)
{
    const OdfXml::Node *body = const_cast<OdfXml::Node &>(root).child(QStringLiteral("office:body"));
    if (!body) {
        return nullptr;
    }
    return const_cast<OdfXml::Node *>(body)->child(QStringLiteral("office:text"));
}

// Merge a name onto every character in [start, end] inclusive (document positions).
void markRange(QTextDocument *doc, int start, int end, const QString &name, bool point)
{
    if (start < 0 || end < start || start >= doc->characterCount() - 1) {
        return;
    }
    end = qMin(end, doc->characterCount() - 2); // last position is the document end
    if (!point) {
        // Text typed after a point comment inherits its format (point flag and
        // names) without being anchored. Selecting it for a range comment makes
        // it ordinary text first, or the range would be ignored.
        struct Run {
            int from;
            int to; // inclusive
            QTextCharFormat format;
        };
        QList<Run> runs;
        for (QTextBlock cb = doc->findBlock(start); cb.isValid() && cb.position() <= end; cb = cb.next()) {
            for (auto it = cb.begin(); !it.atEnd(); ++it) {
                const QTextFragment frag = it.fragment();
                const QTextCharFormat f = frag.charFormat();
                if (!f.boolProperty(PointProperty)) {
                    continue;
                }
                QTextCharFormat plain = f;
                for (const int prop : {NamesProperty, StartProperty, EndProperty, PointProperty}) {
                    plain.clearProperty(prop);
                }
                const QString text = frag.text();
                for (int i = 0; i < text.size(); ++i) {
                    const int pos = frag.position() + i;
                    if (pos < start || pos > end || isPointMark(f, text.at(i))) {
                        continue;
                    }
                    if (!runs.isEmpty() && runs.last().to == pos - 1 && runs.last().format == plain) {
                        runs.last().to = pos;
                    } else {
                        runs.append({pos, pos, plain});
                    }
                }
            }
        }
        for (const Run &r : runs) {
            QTextCursor rc(doc);
            rc.setPosition(r.from);
            rc.setPosition(r.to + 1, QTextCursor::KeepAnchor);
            rc.setCharFormat(r.format);
        }
    }
    QTextBlock b = doc->findBlock(start);
    while (b.isValid() && b.position() <= end) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const int fs = frag.position();
            const int fe = fs + frag.length() - 1;
            if (fe < start || fs > end) {
                continue;
            }
            const int from = qMax(fs, start);
            const int to = qMin(fe, end);
            QTextCharFormat f = frag.charFormat();
            if (!point && f.boolProperty(PointProperty)) {
                continue; // a range never takes over a point comment's mark
            }
            QStringList covering = namesOf(f, NamesProperty);
            addName(&covering, name);
            QStringList starts = namesOf(f, StartProperty);
            QStringList ends = namesOf(f, EndProperty);
            if (from == start) {
                addName(&starts, name);
            }
            if (to == end) {
                addName(&ends, name);
            }
            QTextCharFormat delta;
            delta.setProperty(NamesProperty, covering);
            if (!starts.isEmpty()) {
                delta.setProperty(StartProperty, starts);
            }
            if (!ends.isEmpty()) {
                delta.setProperty(EndProperty, ends);
            }
            if (point) {
                delta.setProperty(PointProperty, true);
            }
            QTextCursor c(doc);
            c.setPosition(from);
            c.setPosition(to + 1, QTextCursor::KeepAnchor);
            c.mergeCharFormat(delta);
        }
        b = b.next();
    }
}

int insertPointMark(QTextDocument *doc, int pos)
{
    pos = qBound(0, pos, qMax(0, doc->characterCount() - 1));
    QTextCursor c(doc);
    c.setPosition(pos);
    QTextCharFormat f;
    f.setProperty(PointProperty, true);
    c.insertText(QString(QChar(kPointMark)), f);
    return pos;
}

// Walk one XML paragraph's inline content, reporting annotations and how many
// document characters it should correspond to (after the load-time skip).
struct Pending {
    Data data;
    int startPos = -1;
};

// Characters a text:s run stands for on load: capped as the importer caps it
// (DocumentIo.cpp, qMin(count, 10000)).
int spaceCountForLoad(const OdfXml::Node &n)
{
    int c = n.attribute(QStringLiteral("text:c")).toInt();
    if (c < 1) {
        c = 1;
    }
    return qMin(c, 10000);
}

// On save, count text:c as Qt wrote it. A cap of 10000 would under-count a
// long run (Qt writes text:c="19999" for 20,000 spaces) and emit
// annotation-end before the start. toLongLong avoids overflow on huge values.
qint64 spaceCountAsWritten(const OdfXml::Node &n)
{
    bool ok = false;
    const qint64 c = n.attribute(QStringLiteral("text:c")).toLongLong(&ok);
    return (!ok || c < 1) ? 1 : c;
}

void addOffset(int *offset, qint64 n)
{
    if (!offset || n <= 0) {
        return;
    }
    *offset = int(qMin(qint64(*offset) + n, qint64(std::numeric_limits<int>::max())));
}

// Qt's ODF writer puts a text:tab in front of every text:line-break; the
// importer drops that tab, so the pair is one character (the line break).
bool isQtTabBeforeBreak(const OdfXml::Node &n, const OdfXml::Node *next)
{
    return n.isElement(QStringLiteral("text:tab")) && next && next->isElement(QStringLiteral("text:line-break"));
}

void walkInline(const OdfXml::Node &n, const OdfXml::Node *next, QTextDocument *doc, const QTextBlock &block,
                int *offset, QHash<QString, Pending> *open, int *generated)
{
    if (n.kind == OdfXml::Node::Text) {
        *offset += n.text.size();
        return;
    }
    if (n.kind != OdfXml::Node::Element) {
        return;
    }
    if (n.isElement(QStringLiteral("office:annotation"))) {
        Data d = dataFromNode(n, generated);
        const QString parent = n.attribute(QStringLiteral("loext:parent-name"));
        if (!parent.isEmpty() && parent != d.name && xmlMap(doc).contains(parent)) {
            // A reply: no anchor of its own, kept with its thread.
            storeXml(doc, d.name, d.xml);
            addReplyName(doc, parent, d.name);
            return;
        }
        storeXml(doc, d.name, d.xml);
        Pending p;
        p.data = d;
        p.startPos = block.position() + *offset;
        open->insert(d.name, p);
        return; // the comment body is not in the document text
    }
    if (n.isElement(QStringLiteral("office:annotation-end"))) {
        const QString name = n.attribute(QStringLiteral("office:name"));
        auto it = open->find(name);
        if (it != open->end()) {
            const int endPos = block.position() + *offset - 1;
            it->data.range = true;
            if (endPos >= it->startPos) {
                markRange(doc, it->startPos, endPos, name, false);
            } else {
                // Empty range: treat as a point comment at the cursor.
                const int mark = insertPointMark(doc, it->startPos);
                markRange(doc, mark, mark, name, true);
            }
            open->erase(it);
        }
        return;
    }
    if (n.isElement(QStringLiteral("text:s"))) {
        addOffset(offset, spaceCountForLoad(n));
        return;
    }
    if (isQtTabBeforeBreak(n, next)) {
        return; // the importer drops this tab
    }
    if (n.isElement(QStringLiteral("text:tab")) || n.isElement(QStringLiteral("text:line-break"))
        || n.isElement(QStringLiteral("draw:frame")) || n.isElement(QStringLiteral("draw:image"))) {
        *offset += 1;
        return;
    }
    if (n.isElement(QStringLiteral("text:soft-page-break")) || n.isElement(QStringLiteral("text:bookmark"))
        || n.isElement(QStringLiteral("text:bookmark-start")) || n.isElement(QStringLiteral("text:bookmark-end"))
        || n.isElement(QStringLiteral("text:reference-mark")) || n.isElement(QStringLiteral("text:reference-mark-start"))
        || n.isElement(QStringLiteral("text:reference-mark-end"))) {
        return;
    }
    for (size_t i = 0; i < n.children.size(); ++i) {
        walkInline(n.children[i], i + 1 < n.children.size() ? &n.children[i + 1] : nullptr, doc, block, offset, open,
                   generated);
    }
}

// One comment boundary to write: where (document offset in the block), and
// whether it is the start (the office:annotation element) or a range end.
struct Event {
    int pos = 0;
    bool isEnd = false;
    QString name;
    QString xml;
    QStringList replyXml; // written right after the start, in order
    bool done = false;
};

// What to write, block by block, for the whole document. A comment gets its
// start exactly once, in the first block that carries it, and its end exactly
// once, in the last block of that first contiguous run. Text that carries the
// name somewhere else (a paste of anchored text) is not a second comment:
// office:name stays unique, and the first occurrence in the document wins.
struct Plan {
    QHash<int, QList<Event>> events; // by block index
    QHash<int, QSet<int>> marks;     // in-block offsets of point-comment marks
};

struct RunState {
    bool started = false;
    bool open = false;   // the run reached the end of the last block it was seen in
    bool closed = false;
    int lastBlock = -1;
    int lastEnd = 0;
};

Plan planFor(const QTextDocument *doc, const QVariantMap &xmls)
{
    Plan plan;
    QHash<QString, RunState> state;
    const QVariantMap replies = repliesMap(doc);
    auto addStart = [&](int bi, int pos, const QString &name) {
        Event e;
        e.pos = pos;
        e.name = name;
        e.xml = xmls.value(name).toString();
        for (const QString &r : replyChain(replies, name)) {
            const QString x = xmls.value(r).toString();
            if (!x.isEmpty()) {
                e.replyXml.append(x);
            }
        }
        plan.events[bi].append(e);
    };
    auto addEnd = [&](int bi, int pos, const QString &name) {
        Event e;
        e.pos = pos;
        e.isEnd = true;
        e.name = name;
        plan.events[bi].append(e);
    };
    int bi = 0;
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next(), ++bi) {
        const int len = block.length() - 1;
        const int base = block.position();
        QStringList seen;
        QHash<QString, QList<QPair<int, int>>> segs;
        QHash<QString, int> markAt;
        // Point marks and text typed after one are not part of any range, but
        // they do not break one either (a point comment inside 'bro|wn').
        QSet<int> marksHere;
        QSet<int> neutral;
        auto allIn = [](const QSet<int> &set, int from, int to) {
            for (int q = from; q < to; ++q) {
                if (!set.contains(q)) {
                    return false;
                }
            }
            return true;
        };
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QTextCharFormat f = frag.charFormat();
            const QStringList covering = namesOf(f, NamesProperty);
            if (covering.isEmpty() && !f.hasProperty(PointProperty)) {
                continue;
            }
            for (int i = 0; i < frag.length(); ++i) {
                const int pos = frag.position() + i - base;
                const bool mark = isPointMark(f, frag.text().at(i));
                if (mark) {
                    plan.marks[bi].insert(pos);
                    marksHere.insert(pos);
                    neutral.insert(pos);
                }
                if (f.boolProperty(PointProperty) && !mark) {
                    neutral.insert(pos);
                    continue; // typed after a point comment: inherited, not anchored
                }
                for (const QString &name : covering) {
                    if (!seen.contains(name)) {
                        seen.append(name);
                    }
                    if (mark) {
                        if (!markAt.contains(name)) {
                            markAt.insert(name, pos);
                        }
                        continue;
                    }
                    QList<QPair<int, int>> &list = segs[name];
                    if (!list.isEmpty() && (list.last().second == pos || allIn(neutral, list.last().second, pos))) {
                        list.last().second = pos + 1;
                    } else {
                        list.append({pos, pos + 1});
                    }
                }
            }
        }
        // A run that was open and does not continue here ends where it stopped
        // (an empty paragraph in between does not break a run).
        for (auto it = state.begin(); it != state.end(); ++it) {
            if (it->open && !segs.contains(it.key()) && len > 0) {
                addEnd(it->lastBlock, it->lastEnd, it.key());
                it->open = false;
                it->closed = true;
            }
        }
        for (const QString &name : seen) {
            RunState &s = state[name];
            if (s.closed || xmls.value(name).toString().isEmpty()) {
                continue;
            }
            if (markAt.contains(name)) { // a point comment: one mark, no end
                if (!s.started) {
                    s.started = true;
                    s.closed = true;
                    addStart(bi, markAt.value(name), name);
                }
                continue;
            }
            const QList<QPair<int, int>> &list = segs[name];
            if (list.isEmpty()) {
                continue;
            }
            const bool toEnd = list.size() == 1 && (list.first().second == len || allIn(marksHere, list.first().second, len));
            const bool fromStart = list.first().first == 0 || allIn(marksHere, 0, list.first().first);
            if (!s.started) {
                s.started = true;
                addStart(bi, list.first().first, name);
            } else if (s.open && !fromStart) {
                addEnd(s.lastBlock, s.lastEnd, name); // a gap: the run ended in an earlier block
                s.open = false;
                s.closed = true;
                continue;
            }
            if (toEnd) {
                s.open = true;
                s.lastBlock = bi;
                s.lastEnd = len;
            } else {
                addEnd(bi, list.first().second, name);
                s.open = false;
                s.closed = true;
            }
        }
    }
    for (auto it = state.begin(); it != state.end(); ++it) {
        if (it->open) {
            addEnd(it->lastBlock, it->lastEnd, it.key());
        }
    }
    return plan;
}

qint64 xmlAdvance(const OdfXml::Node &n, const OdfXml::Node *next)
{
    if (n.kind == OdfXml::Node::Text) {
        return (n.text.contains(QLatin1Char('\n')) && n.text.trimmed().isEmpty()) ? 0 : n.text.size();
    }
    if (n.isElement(QStringLiteral("text:s"))) {
        return spaceCountAsWritten(n);
    }
    if (isQtTabBeforeBreak(n, next)) {
        return 0; // Qt's tab before a line break is one character with it
    }
    if (n.isElement(QStringLiteral("text:tab")) || n.isElement(QStringLiteral("text:line-break"))
        || n.isElement(QStringLiteral("draw:frame")) || n.isElement(QStringLiteral("draw:image"))) {
        return 1;
    }
    return 0;
}

bool pendingAt(const QList<Event> &ev, int offset)
{
    for (const Event &e : ev) {
        if (!e.done && e.pos <= offset) {
            return true;
        }
    }
    return false;
}

// Emit every boundary not yet written at or before `offset`: range ends first,
// then starts, each exactly once.
void emitUpTo(QList<Event> *ev, int offset, std::vector<OdfXml::Node> *out)
{
    for (const bool ends : {true, false}) {
        for (Event &e : *ev) {
            if (e.done || e.pos > offset || e.isEnd != ends) {
                continue;
            }
            e.done = true;
            if (e.isEnd) {
                out->push_back(OdfXml::Node::element(QStringLiteral("office:annotation-end"),
                                                     {{QStringLiteral("office:name"), e.name}}));
            } else {
                std::vector<OdfXml::Node> nodes;
                if (!e.xml.isEmpty() && OdfXml::parseFragment(e.xml, &nodes) && !nodes.empty()) {
                    out->push_back(std::move(nodes.front()));
                    for (const QString &r : e.replyXml) {
                        std::vector<OdfXml::Node> rn;
                        if (OdfXml::parseFragment(r, &rn) && !rn.empty()) {
                            out->push_back(std::move(rn.front()));
                        }
                    }
                }
            }
        }
    }
}

bool isIndentWhitespace(const OdfXml::Node &n)
{
    // Qt's writer indents child elements; that is not document text.
    return n.kind == OdfXml::Node::Text && n.text.contains(QLatin1Char('\n')) && n.text.trimmed().isEmpty();
}

// Rebuild children, writing comment boundaries at their document offsets and
// dropping the point-mark zero-width spaces (only those: a zero-width space the
// user typed is text and stays).
void splice(OdfXml::Node &parent, int *offset, QList<Event> *ev, const QSet<int> &marks)
{
    std::vector<OdfXml::Node> out;
    std::vector<OdfXml::Node> old = std::move(parent.children);
    for (size_t k = 0; k < old.size(); ++k) {
        OdfXml::Node &child = old[k];
        // The next sibling that is content: Qt indents some children with
        // newline whitespace that is not text.
        const OdfXml::Node *next = nullptr;
        for (size_t j = k + 1; j < old.size(); ++j) {
            if (!isIndentWhitespace(old[j])) {
                next = &old[j];
                break;
            }
        }
        if (isIndentWhitespace(child)) {
            out.push_back(std::move(child));
            continue;
        }
        if (child.kind == OdfXml::Node::Text) {
            QString piece;
            for (int i = 0; i < child.text.size(); ++i) {
                if (pendingAt(*ev, *offset)) {
                    if (!piece.isEmpty()) {
                        out.push_back(OdfXml::Node::textNode(piece));
                        piece.clear();
                    }
                    emitUpTo(ev, *offset, &out);
                }
                if (!(child.text.at(i) == QChar(kPointMark) && marks.contains(*offset))) {
                    piece += child.text.at(i);
                }
                *offset += 1;
            }
            if (!piece.isEmpty()) {
                out.push_back(OdfXml::Node::textNode(piece));
            }
            continue;
        }
        if (pendingAt(*ev, *offset)) {
            emitUpTo(ev, *offset, &out);
        }
        const bool container = child.kind == OdfXml::Node::Element
            && !child.isElement(QStringLiteral("office:annotation"))
            && !child.isElement(QStringLiteral("office:annotation-end"));
        const qint64 adv = xmlAdvance(child, next);
        if (adv > 0) {
            addOffset(offset, adv);
        } else if (container && !child.children.empty() && !child.isElement(QStringLiteral("text:tab"))) {
            splice(child, offset, ev, marks);
        }
        out.push_back(std::move(child));
    }
    parent.children = std::move(out);
}

void ensureNamespaces(OdfXml::Node &root)
{
    if (!root.hasAttribute(QStringLiteral("xmlns:dc"))) {
        root.setAttribute(QStringLiteral("xmlns:dc"), QString::fromUtf8(kDcNs));
    }
    if (!root.hasAttribute(QStringLiteral("xmlns:loext"))) {
        root.setAttribute(QStringLiteral("xmlns:loext"), QString::fromUtf8(kLoextNs));
    }
}

QList<OdfXml::Node *> paragraphNodes(OdfXml::Node &n, QList<OdfXml::Node *> *out)
{
    if (n.isElement(QStringLiteral("office:annotation"))
        || n.isElement(QStringLiteral("office:annotation-end"))) {
        return *out;
    }
    if (n.isElement(QStringLiteral("text:p")) || n.isElement(QStringLiteral("text:h"))) {
        out->append(&n);
        return *out;
    }
    for (OdfXml::Node &c : n.children) {
        if (c.kind == OdfXml::Node::Element) {
            paragraphNodes(c, out);
        }
    }
    return *out;
}

} // namespace

void applyFromOdt(QTextDocument *doc, const QByteArray &contentXml)
{
    if (!doc || contentXml.isEmpty()) {
        return;
    }
    OdfXml::Node root;
    if (!OdfXml::parse(contentXml, &root)) {
        return;
    }
    const OdfXml::Node *text = officeText(root);
    if (!text) {
        return;
    }
    // A fresh load: forget comments of a document this one replaced.
    doc->setProperty(kGenerationProperty, generation(doc) + 1);
    doc->setProperty(kXmlMapProperty, QVariantMap());
    doc->setProperty(kRepliesProperty, QVariantMap());
    std::vector<const OdfXml::Node *> paras;
    collectParagraphs(*text, &paras);
    QHash<QString, Pending> open;
    int generated = 0;
    QTextBlock block = doc->begin();
    for (const OdfXml::Node *p : paras) {
        if (!block.isValid()) {
            break;
        }
        int offset = 0;
        for (size_t i = 0; i < p->children.size(); ++i) {
            walkInline(p->children[i], i + 1 < p->children.size() ? &p->children[i + 1] : nullptr, doc, block, &offset,
                       &open, &generated);
        }
        block = block.next();
    }
    // Point comments (no annotation-end) and anything left open at EOF.
    // Insert marks from the end so earlier positions stay valid.
    QList<Pending> leftover = open.values();
    std::sort(leftover.begin(), leftover.end(),
              [](const Pending &a, const Pending &b) { return a.startPos > b.startPos; });
    for (const Pending &p : leftover) {
        int mark = p.startPos;
        // If the comment sits at or past the end of its paragraph, or on no
        // character, give it a point mark of its own.
        const QTextBlock b = doc->findBlock(qBound(0, mark, qMax(0, doc->characterCount() - 2)));
        if (!b.isValid() || mark >= b.position() + b.length() - 1) {
            mark = insertPointMark(doc, qMin(mark, qMax(0, doc->characterCount() - 1)));
        } else {
            // Still a point comment: keep it off the neighbouring letter.
            mark = insertPointMark(doc, mark);
        }
        markRange(doc, mark, mark, p.data.name, true);
    }
}

bool present(const QTextDocument *doc)
{
    if (!doc) {
        return false;
    }
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            if (!anchoredNames(it.fragment()).isEmpty()) {
                return true;
            }
        }
    }
    return false;
}

void insertIntoOdt(OdfXml::Node &root, const QTextDocument *doc)
{
    if (!doc || !present(doc)) {
        return;
    }
    ensureNamespaces(root);
    OdfXml::Node *text = nullptr;
    if (OdfXml::Node *body = root.child(QStringLiteral("office:body"))) {
        text = body->child(QStringLiteral("office:text"));
    }
    if (!text) {
        return;
    }
    QList<OdfXml::Node *> paras;
    paragraphNodes(*text, &paras);
    const Plan plan = planFor(doc, xmlMap(doc));
    int bi = 0;
    for (OdfXml::Node *p : paras) {
        if (bi >= doc->blockCount() || !p) {
            break;
        }
        QList<Event> ev = plan.events.value(bi);
        const QSet<int> marks = plan.marks.value(bi);
        if (!ev.isEmpty() || !marks.isEmpty()) {
            int offset = 0;
            splice(*p, &offset, &ev, marks);
            emitUpTo(&ev, std::numeric_limits<int>::max(), &p->children); // anything at the paragraph end
        }
        ++bi;
    }
}

namespace {
Data dataFor(const QVariantMap &xmls, const QString &name)
{
    Data d;
    d.name = name;
    d.xml = xmls.value(name).toString();
    if (!d.xml.isEmpty()) {
        std::vector<OdfXml::Node> nodes;
        if (OdfXml::parseFragment(d.xml, &nodes) && !nodes.empty()) {
            int gen = 0;
            d = dataFromNode(nodes.front(), &gen);
            d.name = name;
            d.resolved = nodes.front().attribute(QStringLiteral("loext:resolved")) == QLatin1String("true");
            d.parent = nodes.front().attribute(QStringLiteral("loext:parent-name"));
        }
    }
    return d;
}
} // namespace

qint64 g_allCalls = 0;

QList<Data> all(const QTextDocument *doc)
{
    ++g_allCalls;
    QList<Data> out;
    if (!doc) {
        return out;
    }
    const QVariantMap xmls = xmlMap(doc);
    const QVariantMap replies = repliesMap(doc);
    QStringList order;
    QHash<QString, QPair<int, int>> span; // first anchored position, end of the last one
    QHash<QString, bool> isPoint;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            for (const QString &name : anchoredNames(frag)) {
                if (!span.contains(name)) {
                    order.append(name);
                    span.insert(name, {frag.position(), frag.position() + frag.length()});
                    isPoint.insert(name, frag.charFormat().boolProperty(PointProperty));
                } else {
                    span[name].second = frag.position() + frag.length();
                }
            }
        }
    }
    for (const QString &name : order) {
        if (!xmls.contains(name)) {
            continue;
        }
        Data d = dataFor(xmls, name);
        d.range = !isPoint.value(name);
        d.thread = name;
        d.anchorStart = span.value(name).first;
        d.anchorEnd = span.value(name).second;
        out.append(d);
        for (const QString &r : replyChain(replies, name)) {
            if (!xmls.contains(r)) {
                continue;
            }
            Data rd = dataFor(xmls, r);
            rd.thread = name;
            rd.isReply = true;
            if (rd.parent.isEmpty()) {
                rd.parent = name;
            }
            rd.anchorStart = d.anchorStart;
            rd.anchorEnd = d.anchorEnd;
            out.append(rd);
        }
    }
    return out;
}

QList<Data> at(const QTextDocument *doc, int position)
{
    QList<Data> out;
    if (!doc || position < 0) {
        return out;
    }
    const int pos = qMin(position, qMax(0, doc->characterCount() - 1));
    const QTextBlock block = doc->findBlock(pos);
    QStringList names;
    if (block.isValid()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            const int from = f.position();
            if (pos >= from && pos < from + f.length()) {
                names = anchoredNames(f);
                break;
            }
        }
        // A position on the block's implicit paragraph separator inherits the
        // last fragment's names (a point mark often sits at the end).
        if (names.isEmpty() && !block.begin().atEnd()) {
            auto it = block.begin();
            QTextFragment last;
            for (; !it.atEnd(); ++it) {
                last = it.fragment();
            }
            if (pos >= last.position() + last.length()) {
                names = anchoredNames(last);
            }
        }
    }
    if (names.isEmpty()) {
        return out;
    }
    const QList<Data> everything = all(doc);
    for (const Data &d : everything) {
        if (names.contains(d.thread)) {
            out.append(d);
        }
    }
    return out;
}

QString tooltipText(const QList<Data> &anns)
{
    QStringList lines;
    for (const Data &d : anns) {
        QString head = d.creator;
        if (!d.date.isEmpty()) {
            QString day = d.date;
            const int t = day.indexOf(QLatin1Char('T'));
            if (t > 0) {
                day = day.left(t);
            }
            head = head.isEmpty() ? day : (head + QStringLiteral(", ") + day);
        }
        QString line = head;
        if (!d.text.isEmpty()) {
            line = line.isEmpty() ? d.text : (line + QStringLiteral(": ") + d.text);
        }
        if (!line.isEmpty()) {
            lines.append(line);
        }
    }
    return lines.join(QLatin1Char('\n'));
}

bool isPointMark(const QTextCharFormat &format, QChar ch)
{
    return ch == QChar(kPointMark) && format.boolProperty(PointProperty);
}

QList<int> markPositions(const QTextDocument *doc)
{
    QList<int> out;
    if (!doc) {
        return out;
    }
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QTextCharFormat f = frag.charFormat();
            for (int i = 0; i < frag.length(); ++i) {
                if (isPointMark(f, frag.text().at(i))) {
                    out.append(frag.position() + i);
                }
            }
        }
    }
    return out;
}

void removeMarks(const QTextDocument *doc, QString *rawText)
{
    // toRawText() has one character per document position, so the positions
    // of the marks index straight into it.
    const QList<int> marks = markPositions(doc);
    for (int i = marks.size() - 1; i >= 0; --i) {
        if (marks.at(i) < rawText->size() && rawText->at(marks.at(i)) == QChar(kPointMark)) {
            rawText->remove(marks.at(i), 1);
        }
    }
}

void removeMarksFromClone(const QTextDocument *original, QTextDocument *clone)
{
    const QList<int> marks = markPositions(original);
    for (int i = marks.size() - 1; i >= 0; --i) {
        QTextCursor c(clone);
        c.setPosition(marks.at(i));
        c.setPosition(marks.at(i) + 1, QTextCursor::KeepAnchor);
        if (c.selectedText() == QString(QChar(kPointMark))) {
            c.removeSelectedText();
        }
    }
}

void setCharFormatKeepingComments(QTextCursor *cursor, const QTextCharFormat &plain)
{
    if (!cursor || !cursor->hasSelection()) {
        return;
    }
    struct Saved {
        int from;
        int to;
        QTextCharFormat props;
    };
    QList<Saved> saved;
    QTextDocument *doc = cursor->document();
    const int selStart = cursor->selectionStart();
    const int selEnd = cursor->selectionEnd();
    for (QTextBlock b = doc->findBlock(selStart); b.isValid() && b.position() < selEnd; b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QTextCharFormat f = frag.charFormat();
            if (!f.hasProperty(NamesProperty) && !f.hasProperty(PointProperty)) {
                continue;
            }
            const int from = qMax(frag.position(), selStart);
            const int to = qMin(frag.position() + frag.length(), selEnd);
            if (to <= from) {
                continue;
            }
            Saved s{from, to, QTextCharFormat()};
            for (const int prop : {NamesProperty, StartProperty, EndProperty, PointProperty}) {
                if (f.hasProperty(prop)) {
                    s.props.setProperty(prop, f.property(prop));
                }
            }
            saved.append(s);
        }
    }
    cursor->beginEditBlock();
    cursor->setCharFormat(plain);
    for (const Saved &s : saved) {
        QTextCursor c(doc);
        c.setPosition(s.from);
        c.setPosition(s.to, QTextCursor::KeepAnchor);
        c.mergeCharFormat(s.props);
    }
    cursor->endEditBlock();
}

QString plainTextWithoutComments(const QTextDocument *doc)
{
    if (!doc) {
        return QString();
    }
    QString text = doc->toRawText();
    removeMarks(doc, &text);
    text.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    text.replace(QChar::LineSeparator, QLatin1Char('\n'));
    return text;
}


// ------------------------------------------------------------- editing (1.29.0)

namespace {

QString uniqueName(const QTextDocument *doc)
{
    const QVariantMap xmls = xmlMap(doc);
    int n = xmls.size() + 1;
    QString name;
    do {
        name = QStringLiteral("__Annotation__zw%1").arg(n++);
    } while (xmls.contains(name));
    return name;
}

void setBody(OdfXml::Node *ann, const QString &text)
{
    std::erase_if(ann->children, [](const OdfXml::Node &c) {
        return c.isElement(QStringLiteral("text:p")) || c.isElement(QStringLiteral("text:h"))
            || c.isElement(QStringLiteral("text:list")) || (c.kind == OdfXml::Node::Text && c.text.trimmed().isEmpty());
    });
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        OdfXml::Node p = OdfXml::Node::element(QStringLiteral("text:p"));
        if (!line.isEmpty()) {
            p.children.push_back(OdfXml::Node::textNode(line));
        }
        ann->children.push_back(std::move(p));
    }
}

QString newAnnotationXml(const QString &name, const QString &parent, const QString &author, const QDateTime &when,
                         const QString &text)
{
    QList<QPair<QString, QString>> attrs{{QStringLiteral("office:name"), name}};
    if (!parent.isEmpty()) {
        attrs.append({QStringLiteral("loext:parent-name"), parent});
    }
    attrs.append({QStringLiteral("loext:resolved"), QStringLiteral("false")});
    OdfXml::Node ann = OdfXml::Node::element(QStringLiteral("office:annotation"), attrs);
    OdfXml::Node creator = OdfXml::Node::element(QStringLiteral("dc:creator"));
    creator.children.push_back(OdfXml::Node::textNode(author));
    OdfXml::Node date = OdfXml::Node::element(QStringLiteral("dc:date"));
    date.children.push_back(OdfXml::Node::textNode(odfDate(when)));
    ann.children.push_back(std::move(creator));
    ann.children.push_back(std::move(date));
    setBody(&ann, text);
    return OdfXml::serializeNode(ann);
}

bool editXml(QTextDocument *doc, const QString &name, const std::function<void(OdfXml::Node *)> &fn)
{
    const QString xml = xmlMap(doc).value(name).toString();
    std::vector<OdfXml::Node> nodes;
    if (xml.isEmpty() || !OdfXml::parseFragment(xml, &nodes) || nodes.empty()) {
        return false;
    }
    fn(&nodes.front());
    storeXml(doc, name, OdfXml::serializeNode(nodes.front()));
    doc->setModified(true);
    return true;
}

// The thread a name belongs to (itself when it is not a reply).
QString threadOf(const QTextDocument *doc, const QString &name)
{
    // Walk up parent links with a visited set: a hostile file may have cycles.
    const QVariantMap replies = repliesMap(doc);
    QString current = name;
    QSet<QString> seen{current};
    while (true) {
        QString parent;
        for (auto it = replies.cbegin(); it != replies.cend(); ++it) {
            if (it.value().toStringList().contains(current)) {
                parent = it.key();
                break;
            }
        }
        if (parent.isEmpty() || seen.contains(parent)) {
            return current;
        }
        seen.insert(parent);
        current = parent;
    }
}

} // namespace

int generation(const QTextDocument *doc)
{
    return doc ? doc->property(kGenerationProperty).toInt() : 0;
}

int revision(const QTextDocument *doc)
{
    return doc ? doc->property(kRevisionProperty).toInt() : 0;
}

qint64 allCalls()
{
    return g_allCalls;
}

QString threadRoot(const QTextDocument *doc, const QString &name)
{
    return threadOf(doc, name);
}

QString stateDigest(const QTextDocument *doc)
{
    QString out;
    for (const Data &d : all(doc)) {
        out += QStringLiteral("%1|%2|%3|%4|%5|%6\n")
                   .arg(d.name, d.xml, d.thread, d.isReply ? QStringLiteral("r") : QStringLiteral("t"))
                   .arg(d.anchorStart)
                   .arg(d.anchorEnd);
    }
    return out;
}

QString odfDate(const QDateTime &when)
{
    // Local wall-clock time without an offset, as LibreOffice writes dc:date.
    // (LibreOffice reads an offset by converting to UTC, so a comment written
    // with "-06:00" would show six hours later there.)
    return when.toLocalTime().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
}

QString insertComment(QTextCursor *cursor, const QString &author, const QString &text, const QDateTime &when)
{
    if (!cursor || !cursor->document()) {
        return QString();
    }
    QTextDocument *doc = cursor->document();
    const QString name = uniqueName(doc);
    storeXml(doc, name, newAnnotationXml(name, QString(), author, when, text));
    cursor->beginEditBlock();
    bool textSelected = false;
    if (cursor->hasSelection()) {
        // A selection of nothing but comment marks has no text to anchor to.
        for (int q = cursor->selectionStart(); q < cursor->selectionEnd() && !textSelected; ++q) {
            const QChar ch = doc->characterAt(q);
            QTextCursor probe(doc);
            probe.setPosition(q + 1);
            textSelected = !isPointMark(probe.charFormat(), ch);
        }
        if (!textSelected) {
            cursor->setPosition(cursor->selectionEnd());
        }
    }
    if (textSelected) {
        markRange(doc, cursor->selectionStart(), cursor->selectionEnd() - 1, name, false);
    } else {
        const int mark = insertPointMark(doc, cursor->position());
        markRange(doc, mark, mark, name, true);
        cursor->setPosition(mark + 1);
    }
    cursor->endEditBlock();
    doc->setModified(true);
    return name;
}

QString addReply(QTextDocument *doc, const QString &to, const QString &author, const QString &text,
                 const QDateTime &when)
{
    if (!doc || !xmlMap(doc).contains(to)) {
        return QString();
    }
    const QString thread = threadOf(doc, to);
    const QString name = uniqueName(doc);
    storeXml(doc, name, newAnnotationXml(name, thread, author, when, text));
    addReplyName(doc, thread, name);
    doc->setModified(true);
    return name;
}

bool setCommentText(QTextDocument *doc, const QString &name, const QString &text)
{
    return doc && editXml(doc, name, [&](OdfXml::Node *ann) { setBody(ann, text); });
}

bool setResolved(QTextDocument *doc, const QString &name, bool resolved)
{
    return doc && editXml(doc, name, [&](OdfXml::Node *ann) {
        ann->setAttribute(QStringLiteral("loext:resolved"), resolved ? QStringLiteral("true") : QStringLiteral("false"));
    });
}

bool removeComment(QTextDocument *doc, const QString &name)
{
    if (!doc || !xmlMap(doc).contains(name)) {
        return false;
    }
    // A reply: take it out of its thread.
    QVariantMap replies = repliesMap(doc);
    for (auto it = replies.begin(); it != replies.end(); ++it) {
        QStringList list = it.value().toStringList();
        if (list.removeAll(name) > 0) {
            it.value() = list;
            doc->setProperty(kRepliesProperty, replies);
            bumpRevision(doc);
            doc->setModified(true);
            return true;
        }
    }
    // A thread: drop its anchor (the text stays; a point mark goes). The XML
    // stays in the store so Undo brings the comment back with its anchor.
    struct Change {
        int from;
        int to;
        QTextCharFormat format;
        bool removeChars;
    };
    QList<Change> changes;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            QTextCharFormat f = frag.charFormat();
            QStringList names = namesOf(f, NamesProperty);
            if (!names.contains(name)) {
                continue;
            }
            names.removeAll(name);
            const bool point = f.boolProperty(PointProperty);
            for (const int prop : {StartProperty, EndProperty}) {
                QStringList l = namesOf(f, prop);
                l.removeAll(name);
                if (l.isEmpty()) {
                    f.clearProperty(prop);
                } else {
                    f.setProperty(prop, l);
                }
            }
            if (names.isEmpty()) {
                f.clearProperty(NamesProperty);
                f.clearProperty(PointProperty);
            } else {
                f.setProperty(NamesProperty, names);
            }
            changes.append({frag.position(), frag.position() + frag.length(), f, point && names.isEmpty()});
        }
    }
    if (changes.isEmpty()) {
        return false;
    }
    QTextCursor c(doc);
    c.beginEditBlock();
    for (int i = changes.size() - 1; i >= 0; --i) {
        const Change &ch = changes.at(i);
        QTextCursor r(doc);
        r.setPosition(ch.from);
        r.setPosition(ch.to, QTextCursor::KeepAnchor);
        r.setCharFormat(ch.format);
        if (ch.removeChars) {
            // Only the zero-width marks; text typed after a point comment stays.
            const QString text = r.selectedText();
            for (int k = text.size() - 1; k >= 0; --k) {
                if (text.at(k) == QChar(kPointMark)) {
                    QTextCursor m(doc);
                    m.setPosition(ch.from + k);
                    m.setPosition(ch.from + k + 1, QTextCursor::KeepAnchor);
                    m.removeSelectedText();
                }
            }
        }
    }
    c.endEditBlock();
    doc->setModified(true);
    return true;
}

QColor rangeShade(bool darkTheme)
{
    return darkTheme ? QColor(255, 216, 80, 70) : QColor(255, 228, 120, 130);
}

QColor rangeShade(bool darkTheme, bool strong)
{
    if (strong) {
        return darkTheme ? QColor(255, 200, 40, 150) : QColor(255, 196, 40, 190);
    }
    return rangeShade(darkTheme);
}

QList<Highlight> highlights(const QTextDocument *doc, const QString &selected)
{
    QList<Highlight> out;
    if (!doc) {
        return out;
    }
    const QString selectedRoot = selected.isEmpty() ? QString() : threadOf(doc, selected);
    QSet<QString> seen;
    QList<Highlight> strong;
    for (const Data &d : all(doc)) {
        if (d.isReply || !d.range || d.anchorStart < 0 || d.anchorEnd <= d.anchorStart || seen.contains(d.name)) {
            continue;
        }
        seen.insert(d.name);
        Highlight h;
        h.start = d.anchorStart;
        h.end = qMin(d.anchorEnd, doc->characterCount() - 1);
        h.name = d.name;
        h.strong = !selectedRoot.isEmpty() && d.name == selectedRoot;
        (h.strong ? strong : out).append(h);
    }
    out += strong; // the selected range on top
    return out;
}

void paintSelectedUnderline(QPainter *p, const QTextDocument *doc, const QRectF &docClip, bool darkTheme,
                            const QList<Highlight> &highlights)
{
    if (!p || !doc) {
        return;
    }
    QAbstractTextDocumentLayout *layout = doc->documentLayout();
    if (!layout) {
        return;
    }
    const QColor color = darkTheme ? QColor(255, 196, 60) : QColor(214, 140, 0);
    for (const Highlight &h : highlights) {
        if (!h.strong) {
            continue;
        }
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
            const int bs = b.position();
            const int be = bs + b.length() - 1;
            const int from = qMax(h.start, bs);
            const int to = qMin(h.end, be);
            if (from >= to) {
                continue;
            }
            const QRectF br = layout->blockBoundingRect(b);
            if (!br.intersects(docClip) || !b.layout()) {
                continue;
            }
            QTextLayout *tl = b.layout();
            for (int li = 0; li < tl->lineCount(); ++li) {
                const QTextLine line = tl->lineAt(li);
                const int ls = bs + line.textStart();
                const int le = ls + line.textLength();
                const int a = qMax(from, ls);
                const int z = qMin(to, le);
                if (a >= z) {
                    continue;
                }
                const qreal x1 = line.cursorToX(a - bs);
                const qreal x2 = line.cursorToX(z - bs);
                const qreal y = br.top() + line.y() + line.ascent() + 2.0;
                QPen pen(color, 2.0);
                pen.setCapStyle(Qt::FlatCap);
                p->setPen(pen);
                p->drawLine(QPointF(br.left() + qMin(x1, x2), y), QPointF(br.left() + qMax(x1, x2), y));
            }
        }
    }
}

void paint(QPainter *p, const QTextDocument *doc, const QRectF &docClip, bool darkTheme)
{
    if (!p || !doc || !present(doc)) {
        return;
    }
    QAbstractTextDocumentLayout *layout = doc->documentLayout();
    if (!layout) {
        return;
    }
    const QColor mark = darkTheme ? QColor(255, 200, 60) : QColor(220, 150, 20);
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QRectF br = layout->blockBoundingRect(b);
        if (!br.intersects(docClip)) {
            continue;
        }
        QTextLayout *tl = b.layout();
        if (!tl) {
            continue;
        }
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QTextCharFormat f = frag.charFormat();
            if (!f.hasProperty(NamesProperty) && !f.hasProperty(PointProperty)) {
                continue;
            }
            for (int i = 0; i < frag.length(); ++i) {
                const int pos = frag.position() + i;
                const int rel = pos - b.position();
                const QTextLine line = tl->lineForTextPosition(rel);
                if (!line.isValid()) {
                    continue;
                }
                const qreal x1 = line.cursorToX(rel);
                const qreal x2 = line.cursorToX(rel + 1);
                const QRectF r(br.left() + qMin(x1, x2), br.top() + line.y(),
                               qMax(qAbs(x2 - x1), 2.0), line.height());
                const QChar ch = frag.text().at(i);
                if (f.boolProperty(PointProperty) && !isPointMark(f, ch)) {
                    continue; // typed after a point comment
                }
                if (isPointMark(f, ch)) {
                    // A small flag in the top-right of the mark's position.
                    QPolygonF tri;
                    const qreal cx = r.left() + 1.0;
                    const qreal cy = r.top() + 2.0;
                    tri << QPointF(cx, cy) << QPointF(cx + 5.0, cy + 2.5) << QPointF(cx, cy + 5.0);
                    p->setBrush(mark);
                    p->setPen(Qt::NoPen);
                    p->drawPolygon(tri);
                }
                // Ranges are highlighted by extra selections (1.29.1).
            }
        }
    }
}

} // namespace Annotations
