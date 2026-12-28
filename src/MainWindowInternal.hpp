// Shared by the MainWindow*.cpp translation units (not a public header).
#pragma once

#include <QtGlobal>

// inline: one definition shared by every MainWindow*.cpp (an anonymous
// namespace in a header would give each translation unit its own copy).
// Reading-time assumption: average adult silent reading ~225 WPM.
inline constexpr int kReadingWpm = 225;
inline constexpr int kMaxRecentFiles = 8;
// Typewriter body density on A4 (~pica / 10 CPI). User can enlarge via the picker.
inline constexpr int kDefaultBodyPointSize = 12;
// Markdown mode (iA-style): iA Writer Duo at 13 pt, a column of about 66
// characters, 150 % line height.
inline constexpr int kMarkdownBodyPointSize = 13;
inline constexpr int kMarkdownColumnChars = 66;
inline constexpr qreal kMarkdownLineHeightPercent = 150.0;

