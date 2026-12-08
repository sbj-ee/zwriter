#pragma once

#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>

#include "SpellTooltip.hpp"

class Hunspell;

// Thin Hunspell wrapper (en_US default). No-op when Hunspell is unavailable.
class SpellChecker : public QObject
{
    Q_OBJECT

public:
    explicit SpellChecker(QObject *parent = nullptr);
    ~SpellChecker() override;

    bool isAvailable() const;
    QString dictionaryId() const; // e.g. "en_US"

    bool isCorrect(const QString &word) const;
    QStringList suggestions(const QString &word, int maxSuggestions = 8) const;

    void ignoreWord(const QString &word);          // session only
    void addToUserDictionary(const QString &word); // persists

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    // Hover tooltip (1.30.0): the suggestions for a misspelled word, cached per
    // word. Empty when spell check is off, Hunspell is unavailable, or the word
    // is spelled correctly (nothing to show). Otherwise "Suggestions: a, b, c"
    // (top 3 to 5) or "No suggestions". The misspelling check itself is the
    // caller's: only ask for words that carry the spell-check underline.
    QString tooltipFor(const QString &word);

    // Test seam: replaces Hunspell for isCorrect() / suggestions() so the
    // cache and tooltip logic can be tested without a dictionary. Passing
    // empty functions restores the real backend.
    using SpellFn = std::function<bool(const QString &word)>;
    using SuggestFn = std::function<QStringList(const QString &word)>;
    void setBackendForTest(SpellFn spell, SuggestFn suggest);

    // For tests: Hunspell suggestion lookups made (cache misses).
    int suggestionLookups() const { return m_suggestionCache.computations(); }

private:
    void loadUserDictionary();
    void appendUserDictionary(const QString &word);
    QString userDictionaryPath() const;
    static QString normalizeWord(const QString &word);

    Hunspell *m_hunspell = nullptr;
    QString m_dictId;
    QSet<QString> m_ignored; // lower-cased
    bool m_enabled = true;
    SuggestionCache m_suggestionCache;
    SpellFn m_testSpell;
    SuggestFn m_testSuggest;
};
