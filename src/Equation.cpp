#include "Equation.hpp"

#include "core/core.h"
#include "core/formula.h"
#include "core/parser.h"
#include "latex.h"
#include "platform/qt/graphic_qt.h"
#include "render.h"

#include <QCoreApplication>
#include <QPainter>

#include <cmath>
#include <exception>
#include <utility>

// Outside any namespace, as Q_INIT_RESOURCE requires: the fonts are in a static
// library, where nothing else would register them.
static void initEquationFonts()
{
    Q_INIT_RESOURCE(microtex);
}

struct Equation::Layout {
    std::unique_ptr<tex::TeXRender> render;
};

namespace {

void initOnce()
{
    static const bool done = [] {
        initEquationFonts();
        tex::LaTeX::init(":/microtex");
        return true;
    }();
    Q_UNUSED(done);
}

// `lenient`: skip what can't be understood (unknown commands show in red)
// instead of throwing.
std::unique_ptr<tex::TeXRender> layOut(const std::wstring &latex, qreal pointSize, Equation::Style style, bool lenient)
{
    tex::Formula formula;
    tex::TeXParser::resetLimits();
    tex::TeXParser parser(lenient, latex, &formula);
    parser.parse();
    tex::TeXRenderBuilder builder;
    builder.setStyle(style == Equation::Style::Display ? tex::TexStyle::display : tex::TexStyle::text)
        .setTextSize(float(pointSize));
    return std::unique_ptr<tex::TeXRender>(builder.build(formula));
}

// MicroTeX closes an open "{" by itself; say so instead.
bool bracesClosed(const QString &latex)
{
    int depth = 0;
    for (qsizetype i = 0; i < latex.size(); ++i) {
        const QChar c = latex.at(i);
        if (c == QLatin1Char('\\')) {
            ++i;
        } else if (c == QLatin1Char('%')) { // a comment
            while (i + 1 < latex.size() && latex.at(i + 1) != QLatin1Char('\n')) {
                ++i;
            }
        } else if (c == QLatin1Char('{')) {
            ++depth;
        } else if (c == QLatin1Char('}')) {
            --depth;
        }
    }
    return depth <= 0;
}

// MicroTeX chains errors ("Problem with command frac at position 0:12\n caused
// by: ..."); the last one says what is wrong.
QString message(const std::exception &e)
{
    const QString all = QString::fromUtf8(e.what());
    const QString last = all.section(QStringLiteral("caused by:"), -1).simplified();
    return last.isEmpty() ? QCoreApplication::translate("Equation", "The equation is not complete") : last;
}

// How far the ink reaches out of the box left and right, in pt: slanted letters
// such as V and f do. Looked at in a small drawing of the two edges.
std::pair<qreal, qreal> overhang(tex::TeXRender &render, qreal width, qreal height, qreal pointSize)
{
    const qreal reach = pointSize / 2.0;
    const qreal scale = qMin(48.0 / pointSize, 1000.0 / (height + 2 * reach)); // 48 px per em
    const int cols = qMax(1, int(std::ceil(reach * scale)));
    const int rows = qMax(1, int(std::ceil((height + 2 * reach) * scale)));
    const auto columns = [&](qreal from) { // how many of `cols` from there have ink: first and last
        QImage strip(cols, rows, QImage::Format_ARGB32_Premultiplied);
        strip.fill(Qt::transparent);
        QPainter p(&strip);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        p.scale(scale, scale);
        p.translate(-from, reach);
        tex::Graphics2D_qt graphics(&p);
        graphics.setColor(QColor(Qt::black).rgba());
        render.draw(graphics);
        p.end();
        int first = cols;
        int last = -1;
        for (int y = 0; y < rows; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(strip.constScanLine(y));
            for (int x = 0; x < cols; ++x) {
                if (qAlpha(line[x]) > 16) {
                    first = qMin(first, x);
                    last = qMax(last, x);
                }
            }
        }
        return std::pair(first, last);
    };
    const int left = cols - columns(-cols / scale).first;
    const int right = columns(width).second + 1;
    return {left / scale, right / scale};
}

} // namespace

Equation Equation::parse(const QString &latex, qreal pointSize, Style style)
{
    Equation eq;
    if (latex.trimmed().isEmpty() || !(pointSize > 0.0)) {
        return eq;
    }
    if (latex.size() > kMaxSourceLength) {
        eq.m_error = QCoreApplication::translate("Equation", "The equation is too long");
        return eq;
    }
    initOnce();

    const std::wstring source = latex.toStdWString();
    auto layout = std::make_shared<Layout>();
    try {
        if (!bracesClosed(latex)) {
            throw tex::ex_parse(QCoreApplication::translate("Equation", "A \"{\" is not closed").toStdString());
        }
        layout->render = layOut(source, pointSize, style, false);
    } catch (const std::exception &e) {
        eq.m_error = message(e);
        try {
            layout->render = layOut(source, pointSize, style, true);
        } catch (const std::exception &) {
            return eq;
        }
    }

    const qreal w = layout->render->width();
    const qreal ascent = layout->render->ascent();
    const qreal descent = layout->render->descent();
    if (!std::isfinite(w) || !std::isfinite(ascent) || !std::isfinite(descent) || w > kMaxSide || ascent + descent > kMaxSide) {
        eq.m_error = QCoreApplication::translate("Equation", "The equation is too large");
        return eq;
    }
    if (w <= 0.0 || ascent + descent <= 0.0) {
        return eq; // "{}", "\\,": nothing visible
    }
    eq.m_margin = pointSize / 8.0;
    const qreal least = style == Style::Display ? eq.m_margin : pointSize / 20.0;
    const auto [left, right] = overhang(*layout->render, w, ascent + descent, pointSize);
    const qreal clear = pointSize / 40.0;
    eq.m_leftMargin = qMax(least, left + clear);
    eq.m_size = QSizeF(w + eq.m_leftMargin + qMax(least, right + clear), ascent + descent + 2 * eq.m_margin);
    eq.m_descent = descent + eq.m_margin;
    eq.m_layout = std::move(layout);
    return eq;
}

void Equation::paint(QPainter *painter, const QPointF &topLeft, const QColor &color) const
{
    if (!m_layout || !painter) {
        return;
    }
    painter->save();
    painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    painter->translate(topLeft + QPointF(m_leftMargin, m_margin));
    tex::Graphics2D_qt graphics(painter);
    graphics.setColor(color.rgba());
    m_layout->render->draw(graphics);
    painter->restore();
}

QImage Equation::toImage(int dpi, const QColor &color, const QColor &background) const
{
    if (!m_layout || dpi <= 0) {
        return QImage();
    }
    const qreal scale = qMin(dpi / 72.0, kMaxImageSide / qMax(m_size.width(), m_size.height()));
    const QSize px(qBound(1, int(std::ceil(m_size.width() * scale)), kMaxImageSide),
                   qBound(1, int(std::ceil(m_size.height() * scale)), kMaxImageSide));
    QImage image(px, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return image;
    }
    image.fill(background);
    QPainter painter(&image);
    painter.scale(scale, scale);
    paint(&painter, QPointF(), color);
    painter.end();
    const int perMeter = qRound(scale * 72.0 / 0.0254);
    image.setDotsPerMeterX(perMeter);
    image.setDotsPerMeterY(perMeter);
    return image;
}
