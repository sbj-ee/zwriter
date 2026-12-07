#pragma once

// The part of the comment support that other modules (EPUB, print, the joined
// book) need without linking Annotations.cpp: the property ids and helpers
// that drop the zero-width mark a point comment sits on. Only a character that
// carries PointProperty is a mark; a zero-width space a user typed is text.

#include <QChar>
#include <QString>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>

namespace Annotations {

constexpr int NamesProperty = 0x100000 + 0x5D01;  // QStringList of names covering this character
constexpr int StartProperty = 0x100000 + 0x5D02;  // QStringList of names that start here
constexpr int EndProperty = 0x100000 + 0x5D03;    // QStringList of names that end here
constexpr int PointProperty = 0x100000 + 0x5D04;  // bool: this character is a point-comment mark

// Zero-width space used as the anchor of a point comment (no range).
constexpr char16_t kPointMark = 0x200B;

// Text of a fragment without comment marks.
inline QString textWithoutMarks(const QTextCharFormat &format, const QString &text)
{
    if (!format.boolProperty(PointProperty)) {
        return text;
    }
    QString out = text;
    out.remove(QChar(kPointMark));
    return out;
}

// Delete every comment mark from `doc` (a copy being printed or exported).
inline void removeAllMarks(QTextDocument *doc)
{
    if (!doc) {
        return;
    }
    QList<int> marks;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.charFormat().boolProperty(PointProperty)) {
                continue;
            }
            for (int i = 0; i < frag.length(); ++i) {
                if (frag.text().at(i) == QChar(kPointMark)) {
                    marks.append(frag.position() + i);
                }
            }
        }
    }
    for (int i = marks.size() - 1; i >= 0; --i) {
        QTextCursor c(doc);
        c.setPosition(marks.at(i));
        c.setPosition(marks.at(i) + 1, QTextCursor::KeepAnchor);
        c.removeSelectedText();
    }
}

} // namespace Annotations
