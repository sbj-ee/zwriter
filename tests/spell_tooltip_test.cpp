// Spell-check hover tooltip (1.30.0): the per-word suggestion cache, the
// tooltip text, and the editor deciding whether the pointer is on a word with
// a spell-check underline. Runs offscreen and needs no Hunspell: a test backend
// stands in for it and counts its calls.
#include "PageWidgets.hpp"
#include "SpellChecker.hpp"
#include "Annotations.hpp"
#include "SpellTooltip.hpp"
#include "WritingHighlighter.hpp"

#include <QApplication>
#include <QHelpEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>
#include <QToolTip>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QStandardPaths>

#include <cstdio>

static int g_failures = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s %s%s\n", ok ? "PASS" : "FAIL", what,
                detail.isEmpty() ? "" : qPrintable(QStringLiteral(" -- ") + detail));
    if (!ok) {
        ++g_failures;
    }
}

// A stand-in dictionary: "teh", "recieve" and "zzzz" are wrong.
struct FakeDict {
    int spellCalls = 0;
    int suggestCalls = 0;
    bool spell(const QString &w)
    {
        ++spellCalls;
        const QString l = w.toLower();
        return !(l == QLatin1String("teh") || l == QLatin1String("recieve") || l == QLatin1String("zzzz"));
    }
    QStringList suggest(const QString &w)
    {
        ++suggestCalls;
        const QString l = w.toLower();
        if (l == QLatin1String("teh")) {
            return {QStringLiteral("the"), QStringLiteral("ten"), QStringLiteral("tech"),
                    QStringLiteral("tea"), QStringLiteral("eh"), QStringLiteral("ah"),
                    QStringLiteral("oh")};
        }
        if (l == QLatin1String("recieve")) {
            return {QStringLiteral("receive"), QStringLiteral("relieve"), QStringLiteral("reprieve")};
        }
        return {};
    }
};

static void cacheTests()
{
    SuggestionCache cache(3);
    int calls = 0;
    auto compute = [&](const QString &w) {
        ++calls;
        return QStringList{w + QStringLiteral("!")};
    };
    check(cache.get(QStringLiteral("a"), compute) == QStringList{QStringLiteral("a!")} && calls == 1,
          "C1 first lookup computes");
    cache.get(QStringLiteral("a"), compute);
    cache.get(QStringLiteral("a"), compute);
    check(calls == 1 && cache.computations() == 1, "C2 repeated lookups of one word hit the cache");
    check(cache.get(QStringLiteral("A"), compute) == QStringList{QStringLiteral("A!")} && calls == 2,
          "C3 keys are case-sensitive");
    cache.get(QStringLiteral("b"), compute);
    // a, A, b are cached (capacity 3). Touch "a" so "A" is the oldest.
    cache.get(QStringLiteral("a"), compute);
    cache.get(QStringLiteral("c"), compute);
    check(cache.size() == 3 && cache.contains(QStringLiteral("a")) && cache.contains(QStringLiteral("b"))
              && cache.contains(QStringLiteral("c")) && !cache.contains(QStringLiteral("A")),
          "C4 bounded: the least recently used entry is dropped");
    cache.clear();
    check(cache.size() == 0 && !cache.contains(QStringLiteral("a")), "C5 clear empties the cache");
    const int before = cache.computations();
    cache.get(QStringLiteral("a"), compute);
    check(cache.computations() == before + 1, "C6 after clear the word is computed again");

    SuggestionCache empty;
    int none = 0;
    auto noSuggestions = [&](const QString &) {
        ++none;
        return QStringList();
    };
    empty.get(QStringLiteral("zzzz"), noSuggestions);
    empty.get(QStringLiteral("zzzz"), noSuggestions);
    check(none == 1, "C7 an empty suggestion list is cached too");
}

static void textTests()
{
    check(SpellTooltip::formatSuggestions({QStringLiteral("the"), QStringLiteral("ten"), QStringLiteral("tech")})
              == QLatin1String("Suggestions: the, ten, tech"),
          "T1 three suggestions");
    check(SpellTooltip::formatSuggestions({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"),
                                           QStringLiteral("d"), QStringLiteral("e"), QStringLiteral("f"),
                                           QStringLiteral("g")})
              == QLatin1String("Suggestions: a, b, c, d, e"),
          "T2 at most five suggestions");
    check(SpellTooltip::formatSuggestions({}) == QLatin1String("No suggestions"), "T3 none: \"No suggestions\"");
    check(SpellTooltip::formatSuggestions({QString(), QStringLiteral("  ")}) == QLatin1String("No suggestions"),
          "T4 blank entries do not count");
    check(SpellTooltip::formatSuggestions({QStringLiteral("the"), QStringLiteral("the"), QStringLiteral("ten")})
              == QLatin1String("Suggestions: the, ten"),
          "T5 duplicates are dropped");

    const QString text = QStringLiteral("Say teh, 'quoted' and don't.");
    int a = -1;
    int b = -1;
    check(SpellTooltip::wordAt(text, 5, &a, &b) == QLatin1String("teh") && a == 4 && b == 7, "W1 word in the middle");
    check(SpellTooltip::wordAt(text, 4) == QLatin1String("teh") && SpellTooltip::wordAt(text, 6) == QLatin1String("teh"),
          "W2 any character of the word gives it");
    check(SpellTooltip::wordAt(text, 7).isEmpty(), "W3 punctuation is not a word");
    check(SpellTooltip::wordAt(text, 3).isEmpty(), "W4 a space is not a word");
    check(SpellTooltip::wordAt(text, 11) == QLatin1String("quoted"), "W5 surrounding quotes are stripped");
    check(SpellTooltip::wordAt(text, 22) == QLatin1String("don't"), "W6 an inner apostrophe stays");
    check(SpellTooltip::wordAt(text, -1).isEmpty() && SpellTooltip::wordAt(text, text.size()).isEmpty(),
          "W7 out of range");
}

static void checkerTests()
{
    FakeDict dict;
    SpellChecker checker;
    checker.setBackendForTest([&](const QString &w) { return dict.spell(w); },
                              [&](const QString &w) { return dict.suggest(w); });

    check(checker.tooltipFor(QStringLiteral("teh")) == QLatin1String("Suggestions: the, ten, tech, tea, eh"),
          "S1 misspelled word: top five suggestions", checker.tooltipFor(QStringLiteral("teh")));
    const int lookups = checker.suggestionLookups();
    for (int i = 0; i < 20; ++i) {
        checker.tooltipFor(QStringLiteral("teh"));
    }
    check(checker.suggestionLookups() == lookups && dict.suggestCalls == 1,
          "S2 hovering the same word again does not ask for suggestions again",
          QString::number(dict.suggestCalls));
    check(checker.tooltipFor(QStringLiteral("zzzz")) == QLatin1String("No suggestions"), "S3 no suggestions");
    check(checker.tooltipFor(QStringLiteral("hello")).isEmpty(), "S4 a correct word has no tooltip");
    check(checker.tooltipFor(QString()).isEmpty(), "S5 empty word");

    // Adding to the user dictionary clears the cache.
    const int before = checker.suggestionLookups();
    checker.addToUserDictionary(QStringLiteral("teh"));
    checker.tooltipFor(QStringLiteral("recieve"));
    check(checker.suggestionLookups() == before + 1, "S6 user-dictionary change clears the cache");

    // Turning spell check off: nothing is shown, and the cache is cleared.
    checker.setEnabled(false);
    const int suggestBefore = dict.suggestCalls;
    check(checker.tooltipFor(QStringLiteral("recieve")).isEmpty() && dict.suggestCalls == suggestBefore,
          "S7 spell check off: no tooltip, no lookup");
    checker.setEnabled(true);
    checker.tooltipFor(QStringLiteral("recieve"));
    check(dict.suggestCalls == suggestBefore + 1, "S8 toggling spell check clears the cache");

    // Ignore (session) also clears it.
    const int b2 = checker.suggestionLookups();
    checker.ignoreWord(QStringLiteral("other"));
    checker.tooltipFor(QStringLiteral("recieve"));
    check(checker.suggestionLookups() == b2 + 1, "S9 ignoring a word clears the cache");
    checker.ignoreWord(QStringLiteral("recieve"));
    check(checker.tooltipFor(QStringLiteral("recieve")).isEmpty(), "S10 an ignored word has no tooltip");
}

// Finds a viewport position on the glyph at document position `pos`.
static QPoint viewportPointFor(PageTextEdit &edit, int pos)
{
    QTextCursor c(edit.document());
    c.setPosition(pos);
    const QRect r = edit.cursorRect(c);
    const QPointF doc(r.center().x() + 1, r.center().y());
    return edit.toView(QRectF(doc, QSizeF(1, 1))).topLeft();
}

static void editorTests()
{
    FakeDict dict;
    SpellChecker checker;
    checker.setBackendForTest([&](const QString &w) { return dict.spell(w); },
                              [&](const QString &w) { return dict.suggest(w); });

    PageTextEdit edit;
    edit.resize(600, 300);
    edit.setPlainText(QStringLiteral("Say teh word here"));
    edit.show();
    QApplication::processEvents();

    WritingHighlighter hl(edit.document());
    hl.setMisspelledFunction([&](const QString &w) { return !dict.spell(w); });
    hl.refreshAll();
    QApplication::processEvents();

    edit.setSpellTooltipProvider([&](const QString &w) { return checker.tooltipFor(w); });

    const QString text = edit.document()->firstBlock().text();
    const int teh = int(text.indexOf(QLatin1String("teh")));
    const int word = int(text.indexOf(QLatin1String("word")));
    check(teh == 4 && word == 8, "E0 fixture positions", text);

    // Is the underline on the layout?
    bool underlined = false;
    for (const QTextLayout::FormatRange &r : edit.document()->firstBlock().layout()->formats()) {
        if (r.start <= teh && teh < r.start + r.length
            && r.format.underlineStyle() == QTextCharFormat::SpellCheckUnderline) {
            underlined = true;
        }
    }
    check(underlined, "E1 the misspelled word carries the spell-check underline");

    const QString tip = edit.spellTooltipAt(viewportPointFor(edit, teh + 1));
    check(tip == QLatin1String("Suggestions: the, ten, tech, tea, eh"), "E2 hovering the underlined word", tip);
    check(edit.spellTooltipAt(viewportPointFor(edit, word + 1)).isEmpty(), "E3 hovering a correct word: nothing");

    // Below the text: not on a glyph.
    check(edit.spellTooltipAt(QPoint(300, 280)).isEmpty(), "E4 empty area: nothing");

    // A real QEvent::ToolTip is handled the same way (and consumed).
    const int suggestBefore = dict.suggestCalls;
    const QPoint p = viewportPointFor(edit, teh + 1);
    QHelpEvent help(QEvent::ToolTip, p, edit.viewport()->mapToGlobal(p));
    QToolTip::hideText();
    const bool handled = QApplication::sendEvent(edit.viewport(), &help);
    check(handled && QToolTip::isVisible() && QToolTip::text().startsWith(QLatin1String("Suggestions: the"))
              && dict.suggestCalls == suggestBefore,
          "E5 ToolTip event on the underlined word shows the tooltip (cached)", QToolTip::text());
    QToolTip::hideText();
    const QPoint pc = viewportPointFor(edit, word + 1);
    // QToolTip keeps reporting the old text offscreen, so check the decision itself.
    check(edit.spellTooltipAt(pc).isEmpty(), "E5b ToolTip position on a correct word: no spell tooltip");
    QToolTip::hideText();

    // View zoom: pointer positions are scaled, the document is not.
    for (qreal z : {0.5, 1.5, 2.0}) {
        edit.setZoom(z);
        QApplication::processEvents();
        const QString zt = edit.spellTooltipAt(viewportPointFor(edit, teh + 1));
        check(zt.startsWith(QLatin1String("Suggestions: the")),
              qPrintable(QStringLiteral("E5z zoom %1: hovering the underlined word").arg(z)), zt);
    }
    edit.setZoom(1.0);
    QApplication::processEvents();

    // Scrolled document: the viewport position must be turned into document
    // coordinates with the scroll offset added.
    {
        QStringList lines;
        for (int i = 0; i < 120; ++i) {
            lines << QStringLiteral("Line %1 with teh typo and word here").arg(i);
        }
        PageTextEdit tall;
        tall.resize(600, 300);
        tall.setPlainText(lines.join(QLatin1Char('\n')));
        tall.show();
        QApplication::processEvents();
        WritingHighlighter hl2(tall.document());
        hl2.setMisspelledFunction([&](const QString &w) { return !dict.spell(w); });
        hl2.refreshAll();
        QApplication::processEvents();
        tall.setSpellTooltipProvider([&](const QString &w) { return checker.tooltipFor(w); });
        checker.setEnabled(true);
        QScrollBar *bar = tall.verticalScrollBar();
        bar->setValue(bar->maximum() / 2);
        QApplication::processEvents();
        check(bar->value() > 0, "E7 the document is scrolled", QString::number(bar->value()));
        // A block that is on screen after scrolling.
        const QTextBlock mid = tall.cursorForPosition(QPoint(20, tall.viewport()->height() / 2)).block();
        const int tehIn = int(mid.text().indexOf(QLatin1String("teh")));
        const int wordIn = int(mid.text().indexOf(QLatin1String("word")));
        const QString st = tall.spellTooltipAt(viewportPointFor(tall, mid.position() + tehIn + 1));
        check(st.startsWith(QLatin1String("Suggestions: the")), "E7 scrolled: hovering the underlined word", st);
        check(tall.spellTooltipAt(viewportPointFor(tall, mid.position() + wordIn + 1)).isEmpty(),
              "E7 scrolled: hovering a correct word shows nothing");
        // Zoomed and scrolled.
        tall.setZoom(1.5);
        QApplication::processEvents();
        bar->setValue(bar->maximum() / 3);
        QApplication::processEvents();
        const QTextBlock mid2 = tall.cursorForPosition(tall.toDocument(QPoint(20, tall.viewport()->height() / 2))).block();
        const int tehIn2 = int(mid2.text().indexOf(QLatin1String("teh")));
        const QString zt = tall.spellTooltipAt(viewportPointFor(tall, mid2.position() + tehIn2 + 1));
        check(zt.startsWith(QLatin1String("Suggestions: the")), "E7 scrolled and zoomed 1.5: hovering the underlined word", zt);
    }

    // Spell check off: the highlighter drops the underlines, so no tooltip.
    hl.setMisspelledFunction({});
    hl.refreshAll();
    checker.setEnabled(false);
    QApplication::processEvents();
    check(edit.spellTooltipAt(viewportPointFor(edit, teh + 1)).isEmpty(), "E6 spell check off: nothing");
}


static void sendTip(PageTextEdit &edit, const QPoint &viewportPos)
{
    QHelpEvent help(QEvent::ToolTip, viewportPos, edit.viewport()->mapToGlobal(viewportPos));
    QApplication::sendEvent(edit.viewport(), &help);
}

// Ownership of the tooltip: each branch takes down only the tooltip it put up.
static void ownershipTests()
{
    FakeDict dict;
    SpellChecker checker;
    checker.setBackendForTest([&](const QString &w) { return dict.spell(w); },
                              [&](const QString &w) { return dict.suggest(w); });
    PageTextEdit edit;
    edit.resize(600, 300);
    edit.setPlainText(QStringLiteral("Say teh word here and more words"));
    edit.show();
    QApplication::processEvents();
    WritingHighlighter hl(edit.document());
    hl.setMisspelledFunction([&](const QString &w) { return !dict.spell(w); });
    hl.refreshAll();
    QApplication::processEvents();
    edit.setSpellTooltipProvider([&](const QString &w) { return checker.tooltipFor(w); });

    const QString text = edit.document()->firstBlock().text();
    const int teh = int(text.indexOf(QLatin1String("teh")));
    const int word = int(text.indexOf(QLatin1String("word")));
    const int more = int(text.indexOf(QLatin1String("more")));
    // A comment on "more" (a correct word).
    QTextCursor c(edit.document());
    c.setPosition(more);
    c.setPosition(more + 4, QTextCursor::KeepAnchor);
    const QString name = Annotations::insertComment(&c, QStringLiteral("Reviewer"), QStringLiteral("A comment"));
    QApplication::processEvents();
    check(!name.isEmpty(), "O0 comment inserted");

    const QPoint pTeh = viewportPointFor(edit, teh + 1);
    const QPoint pWord = viewportPointFor(edit, word + 1);
    const QPoint pMore = viewportPointFor(edit, more + 1);

    sendTip(edit, pTeh);
    check(edit.spellTooltipShown() && !edit.commentTooltipShown(), "O1 spell tooltip up on the misspelled word");
    sendTip(edit, pWord);
    check(!edit.spellTooltipShown() && !edit.commentTooltipShown(), "O2 moved to a plain word: the spell tooltip is taken down");

    sendTip(edit, pMore);
    check(edit.commentTooltipShown() && !edit.spellTooltipShown(), "O3 comment tooltip up on the commented word");
    sendTip(edit, pWord);
    check(!edit.commentTooltipShown() && !edit.spellTooltipShown(), "O4 moved to a plain word: the comment tooltip is taken down");

    sendTip(edit, pTeh);
    sendTip(edit, pMore);
    check(edit.commentTooltipShown() && !edit.spellTooltipShown(), "O5 comment tooltip replaces the spell tooltip");
    sendTip(edit, pTeh);
    check(edit.spellTooltipShown() && !edit.commentTooltipShown(), "O6 spell tooltip replaces the comment tooltip");

    // Comments switched off while their tooltip is up.
    sendTip(edit, pMore);
    edit.setShowComments(false);
    sendTip(edit, pWord);
    check(!edit.commentTooltipShown(), "O7 comments off: their tooltip is taken down");
    edit.setShowComments(true);
    QToolTip::hideText();
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    // addToUserDictionary() writes a file under AppDataLocation: keep it in a
    // temporary folder, never in the real user data.
    QTemporaryDir dataDir;
    qputenv("XDG_DATA_HOME", dataDir.path().toUtf8());
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    cacheTests();
    textTests();
    checkerTests();
    editorTests();
    ownershipTests();
    std::printf(g_failures ? "FAILED (%d failures)\n" : "OK (0 failures)\n", g_failures);
    return g_failures ? 1 : 0;
}
