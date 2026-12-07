#include "PageSetup.hpp"

#include <QSettings>
#include <QtGlobal>

namespace PageSetup {

Unit rulerUnit()
{
    const QString v = QSettings().value(QLatin1String(kRulerUnitsKey), QStringLiteral("in")).toString();
    return v == QLatin1String("cm") ? Unit::Cm : Unit::Inch;
}

void setRulerUnit(Unit unit)
{
    QSettings().setValue(QLatin1String(kRulerUnitsKey), unitSuffix(unit));
}

QString unitSuffix(Unit unit)
{
    return unit == Unit::Cm ? QStringLiteral("cm") : QStringLiteral("in");
}

QString unitName(Unit unit)
{
    return unit == Unit::Cm ? QStringLiteral("Centimeters") : QStringLiteral("Inches");
}

QPageSize::PageSizeId newDocumentSizeId()
{
    const int v = QSettings().value(QLatin1String(kNewDocSizeKey), int(QPageSize::Letter)).toInt();
    const auto id = static_cast<QPageSize::PageSizeId>(v);
    return offeredSizes().contains(id) ? id : QPageSize::Letter;
}

void setNewDocumentSizeId(QPageSize::PageSizeId id)
{
    QSettings().setValue(QLatin1String(kNewDocSizeKey), int(id));
}

QMarginsF factoryMarginsMm()
{
    return QMarginsF(kFactoryMarginMm, kFactoryMarginMm, kFactoryMarginMm, kFactoryMarginMm);
}

QMarginsF defaultMarginsMm()
{
    const QSettings s;
    auto side = [&s](const char *key, const char *legacyKey) {
        for (const char *k : {key, legacyKey}) {
            bool ok = false;
            const qreal mm = s.value(QLatin1String(k)).toDouble(&ok);
            if (ok && mm >= 0.0) {
                return qMin(mm, kMaxMarginMm);
            }
        }
        return kFactoryMarginMm;
    };
    return QMarginsF(side(kNewDocMarginLeftKey, "print/marginLeftMm"),
                     side(kNewDocMarginTopKey, "print/marginTopMm"),
                     side(kNewDocMarginRightKey, "print/marginRightMm"),
                     side(kNewDocMarginBottomKey, "print/marginBottomMm"));
}

void setDefaultMarginsMm(const QMarginsF &m)
{
    QSettings s;
    s.setValue(QLatin1String(kNewDocMarginLeftKey), qBound(0.0, m.left(), kMaxMarginMm));
    s.setValue(QLatin1String(kNewDocMarginTopKey), qBound(0.0, m.top(), kMaxMarginMm));
    s.setValue(QLatin1String(kNewDocMarginRightKey), qBound(0.0, m.right(), kMaxMarginMm));
    s.setValue(QLatin1String(kNewDocMarginBottomKey), qBound(0.0, m.bottom(), kMaxMarginMm));
}

qreal maxMarginMm(qreal oppositeMm, qreal sheetExtentMm)
{
    return qMax(0.0, qMin(kMaxMarginMm, sheetExtentMm - kMinTextAreaMm - oppositeMm));
}

namespace {
// One axis: both sides in 0..max, together leaving at least kMinTextAreaMm.
void clampAxis(qreal *first, qreal *second, qreal extentMm)
{
    *first = qBound(0.0, *first, kMaxMarginMm);
    *second = qBound(0.0, *second, kMaxMarginMm);
    const qreal room = qMax(0.0, extentMm - kMinTextAreaMm);
    const qreal sum = *first + *second;
    if (sum > room && sum > 0.0) {
        const qreal k = room / sum;
        *first *= k;
        *second *= k;
    }
}
} // namespace

QMarginsF clampMarginsMm(const QMarginsF &m, const QSizeF &sheetMm)
{
    qreal l = m.left(), r = m.right(), t = m.top(), b = m.bottom();
    clampAxis(&l, &r, sheetMm.width());
    clampAxis(&t, &b, sheetMm.height());
    return QMarginsF(l, t, r, b);
}

bool sameMarginsMm(const QMarginsF &a, const QMarginsF &b)
{
    auto closeTo = [](qreal x, qreal y) { return qAbs(x - y) < 0.005; };
    return closeTo(a.left(), b.left()) && closeTo(a.top(), b.top()) && closeTo(a.right(), b.right())
        && closeTo(a.bottom(), b.bottom());
}

qreal mmToUnit(qreal mm, Unit unit)
{
    return unit == Unit::Cm ? mm / 10.0 : mm / 25.4;
}

qreal unitToMm(qreal value, Unit unit)
{
    return unit == Unit::Cm ? value * 10.0 : value * 25.4;
}

QList<QPageSize::PageSizeId> offeredSizes()
{
    return {QPageSize::Letter, QPageSize::A4, QPageSize::Legal, QPageSize::A5};
}

QString sizeLabel(QPageSize::PageSizeId id)
{
    switch (id) {
    case QPageSize::Letter:
        return QStringLiteral("US Letter (8.5 × 11 in)");
    case QPageSize::Legal:
        return QStringLiteral("US Legal (8.5 × 14 in)");
    case QPageSize::A4:
        return QStringLiteral("A4 (210 × 297 mm)");
    case QPageSize::A5:
        return QStringLiteral("A5 (148 × 210 mm)");
    default:
        break;
    }
    const QPageSize ps(id);
    const QSizeF mm = ps.size(QPageSize::Millimeter);
    return QStringLiteral("%1 (%2 × %3 mm)").arg(ps.name()).arg(qRound(mm.width())).arg(qRound(mm.height()));
}

QPageSize sizeFromMm(const QSizeF &sheetMm)
{
    const qreal w = qMin(sheetMm.width(), sheetMm.height());
    const qreal h = qMax(sheetMm.width(), sheetMm.height());
    const QList<QPageSize::PageSizeId> known = {QPageSize::Letter, QPageSize::A4, QPageSize::Legal,
                                                QPageSize::A5, QPageSize::A3, QPageSize::B5,
                                                QPageSize::Executive};
    for (QPageSize::PageSizeId id : known) {
        const QSizeF mm = QPageSize(id).size(QPageSize::Millimeter);
        if (qAbs(mm.width() - w) <= 1.0 && qAbs(mm.height() - h) <= 1.0) {
            return QPageSize(id);
        }
    }
    return QPageSize(QSizeF(w, h), QPageSize::Millimeter, QStringLiteral("Custom"), QPageSize::ExactMatch);
}

RulerScale rulerScale(Unit unit)
{
    if (unit == Unit::Cm) {
        return {96.0 / 2.54, 2, 0, 96.0 / 2.54 / 4.0};
    }
    return {96.0, 8, 4, 96.0 / 16.0};
}

qreal unitToPx(qreal value, Unit unit)
{
    return value * rulerScale(unit).pxPerUnit;
}

qreal pxToUnit(qreal px, Unit unit)
{
    return px / rulerScale(unit).pxPerUnit;
}

} // namespace PageSetup
