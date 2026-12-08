#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <functional>


// Hover tooltips for misspelled words (1.30.0).
//
// SuggestionCache remembers the suggestions Hunspell computed for a word, so a
// word is looked up at most once until the dictionary changes. Hunspell's
// suggest() is slow (it tries edits, phonetic rules and so on), and a tooltip
// can be asked for repeatedly while the pointer rests on one word.
//
// Keys are case-sensitive: "Teh" and "teh" can get different suggestions.
// The cache is bounded (oldest entry dropped first) so a long session with
// many typos cannot grow it without limit.
class SuggestionCache
{
public:
    static constexpr int kDefaultCapacity = 256;

    explicit SuggestionCache(int capacity = kDefaultCapacity);

    // The cached suggestions for `word`, computing them with `compute` on a
    // miss. An empty result is cached too (so "No suggestions" is cheap).
    QStringList get(const QString &word, const std::function<QStringList(const QString &)> &compute);

    void clear();
    bool contains(const QString &word) const { return m_entries.contains(word); }
    int size() const { return int(m_entries.size()); }
    // How many times `compute` ran (cache misses), for tests.
    int computations() const { return m_computations; }

private:
    struct Entry {
        QStringList suggestions;
        quint64 stamp = 0;
    };
    QHash<QString, Entry> m_entries;
    int m_capacity;
    quint64 m_clock = 0;
    int m_computations = 0;
};

namespace SpellTooltip {

// Words shown in a hover tooltip: the top 3 to 5 suggestions.
constexpr int kMaxSuggestions = 5;

// The tooltip for a misspelled word: "Suggestions: a, b, c" (at most
// kMaxSuggestions, in the order Hunspell ranked them), or "No suggestions".
QString formatSuggestions(const QStringList &suggestions);

// The word (letters and inner apostrophes, as the spell-check highlighter
// splits words) that covers `index` in `text`, a block's plain text.
// `index` is a character offset in the block. Empty when `index` is not on
// a word. Leading and trailing apostrophes are stripped, as in the
// highlighter, and `start`/`end` (optional) receive the stripped range.
QString wordAt(const QString &text, int index, int *start = nullptr, int *end = nullptr);

} // namespace SpellTooltip
