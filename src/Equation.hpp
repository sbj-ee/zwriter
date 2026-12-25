#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QSizeF>
#include <QString>

#include <memory>

class QPainter;

// A LaTeX math formula, laid out and ready to paint. Rendered in process by
// MicroTeX (third_party/microtex); no TeX installation is involved.
// Sizes are in points. GUI thread only.
class Equation
{
public:
    // Display: on a line of its own (large operators, limits above and below).
    // Inline: compact, for use within a line of text.
    enum class Style { Display, Inline };

    // Longest accepted source, and the largest side of a laid-out formula: the
    // source can ask for any size (\rule{99999cm}{1cm}).
    static constexpr int kMaxSourceLength = 10000;
    static constexpr qreal kMaxSide = 4000.0;
    // Largest side of toImage() in px (the same as Images::kMaxImageSide).
    static constexpr int kMaxImageSide = 4000;

    Equation() = default;

    // Never throws. A source with a mistake gives an error() and, where
    // possible, still something to paint: what a live preview shows while the
    // user is typing. Only insert an equation whose isValid() is true.
    static Equation parse(const QString &latex, qreal pointSize, Style style = Style::Display);

    bool isNull() const { return !m_layout; }               // nothing to paint
    bool isValid() const { return m_layout && m_error.isEmpty(); }
    QString error() const { return m_error; }               // one line, "" if none

    // Includes a small margin, as glyphs can reach out of their boxes. Inline,
    // it is as narrow as they allow left and right, where the text's spaces are.
    QSizeF size() const { return m_size; }
    // How far the bottom edge is below the text baseline.
    qreal descent() const { return m_descent; }

    void paint(QPainter *painter, const QPointF &topLeft, const QColor &color = Qt::black) const;

    // At `dpi`, or less if a side would exceed kMaxImageSide. The image's
    // dotsPerMeter gives its physical size back.
    QImage toImage(int dpi, const QColor &color = Qt::black, const QColor &background = Qt::transparent) const;

private:
    struct Layout;
    std::shared_ptr<const Layout> m_layout;
    QString m_error;
    QSizeF m_size;
    qreal m_margin = 0.0;     // above and below
    qreal m_leftMargin = 0.0;
    qreal m_descent = 0.0;
};
