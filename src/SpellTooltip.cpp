#include "SpellTooltip.hpp"

SuggestionCache::SuggestionCache(int capacity)
    : m_capacity(qMax(1, capacity))
{
}

QStringList SuggestionCache::get(const QString &word, const std::function<QStringList(const QString &)> &compute)
{
    auto it = m_entries.find(word);
    if (it != m_entries.end()) {
        it->stamp = ++m_clock;
        return it->suggestions;
    }
    ++m_computations;
    const QStringList result = compute ? compute(word) : QStringList();
    if (m_entries.size() >= m_capacity) {
        // Drop the least recently used entry.
        auto oldest = m_entries.begin();
        for (auto i = m_entries.begin(); i != m_entries.end(); ++i) {
            if (i->stamp < oldest->stamp) {
                oldest = i;
            }
        }
        m_entries.erase(oldest);
    }
    m_entries.insert(word, Entry{result, ++m_clock});
    return result;
}

void SuggestionCache::clear()
{
    m_entries.clear();
}

namespace SpellTooltip {

QString formatSuggestions(const QStringList &suggestions)
{
    QStringList shown;
    for (const QString &s : suggestions) {
        const QString t = s.trimmed();
        if (!t.isEmpty() && !shown.contains(t)) {
            shown.append(t);
        }
        if (shown.size() >= kMaxSuggestions) {
            break;
        }
    }
    if (shown.isEmpty()) {
        return QStringLiteral("No suggestions");
    }
    return QStringLiteral("Suggestions: ") + shown.join(QStringLiteral(", "));
}

static bool isWordChar(QChar c)
{
    return c.isLetter() || c == QLatin1Char('\'');
}

QString wordAt(const QString &text, int index, int *start, int *end)
{
    const int n = int(text.size());
    if (index < 0 || index >= n || !isWordChar(text.at(index))) {
        return {};
    }
    int a = index;
    while (a > 0 && isWordChar(text.at(a - 1))) {
        --a;
    }
    int b = index + 1;
    while (b < n && isWordChar(text.at(b))) {
        ++b;
    }
    while (a < b && text.at(a) == QLatin1Char('\'')) {
        ++a;
    }
    while (b > a && text.at(b - 1) == QLatin1Char('\'')) {
        --b;
    }
    if (a >= b) {
        return {};
    }
    if (start) {
        *start = a;
    }
    if (end) {
        *end = b;
    }
    return text.mid(a, b - a);
}

} // namespace SpellTooltip
