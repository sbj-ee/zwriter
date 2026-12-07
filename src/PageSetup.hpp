#pragma once

// Page size, margins and ruler units (1.12.0, margins 1.25.0).
//
// - The ruler shows inches or centimeters (View settings, default inches) and
//   always says which ("in" / "cm") at its left end.
// - Every document has its own page size. ODT files store it in styles.xml
//   (zwriter already writes it there on every save); a file that does not say, and
//   any Markdown or plain-text file, opens on A4, the size zwriter always used
//   before, so nothing changes for existing documents.
// - New documents start on the "new document" size, US Letter by default.
// - Every document has its own page margins (1.25.0): top, bottom, left and
//   right, stored in millimeters. ODT files keep them in styles.xml
//   (fo:margin-* on the page layout); a file that does not say, and any
//   Markdown or plain-text file, uses the margins new documents start with
//   (1 in on every side until the user changes them).

#include <QList>
#include <QMarginsF>
#include <QPageSize>
#include <QSizeF>
#include <QString>

namespace PageSetup {

enum class Unit { Inch, Cm };

// Settings keys.
inline constexpr const char *kRulerUnitsKey = "view/rulerUnits";     // "in" | "cm"
inline constexpr const char *kNewDocSizeKey = "page/newDocumentSize"; // QPageSize::PageSizeId

Unit rulerUnit();             // from QSettings, default Inch
void setRulerUnit(Unit unit); // to QSettings
QString unitSuffix(Unit unit);  // "in" / "cm"
QString unitName(Unit unit);    // "Inches" / "Centimeters"

// Page size for documents created from now on (default US Letter).
QPageSize::PageSizeId newDocumentSizeId();
void setNewDocumentSizeId(QPageSize::PageSizeId id);
// Size given to a document that does not store one (legacy ODT, Markdown, text).
inline constexpr QPageSize::PageSizeId kLegacySizeId = QPageSize::A4;

// ---- Margins (1.25.0) --------------------------------------------------

inline constexpr qreal kFactoryMarginMm = 25.4;  // 1 in: what zwriter always used
inline constexpr qreal kMaxMarginMm = 76.2;      // 3 in per side
inline constexpr qreal kMinTextAreaMm = 50.8;    // 2 in of text width and height at least
inline constexpr qreal kPrinterMarginMm = 6.35;  // 0.25 in: typical unprintable area

// Settings keys: the margins new documents start with, in millimeters.
inline constexpr const char *kNewDocMarginLeftKey = "page/newDocumentMarginLeftMm";
inline constexpr const char *kNewDocMarginTopKey = "page/newDocumentMarginTopMm";
inline constexpr const char *kNewDocMarginRightKey = "page/newDocumentMarginRightMm";
inline constexpr const char *kNewDocMarginBottomKey = "page/newDocumentMarginBottomMm";

// The margins of a new document, and of any document that stores none. Order
// of precedence per side: the new-document key, the key older versions wrote
// for the one global margin (print/margin<Side>Mm), 1 in. Left, top, right
// and bottom as in QMarginsF.
QMarginsF defaultMarginsMm();
void setDefaultMarginsMm(const QMarginsF &marginsMm);
QMarginsF factoryMarginsMm();

// Each side limited to 0 .. kMaxMarginMm; when the two sides of an axis leave
// less than kMinTextAreaMm of the sheet, both are scaled down together so
// the text area is exactly that size. `sheetMm` is the oriented sheet.
QMarginsF clampMarginsMm(const QMarginsF &marginsMm, const QSizeF &sheetMm);
// The largest value one side may take given the opposite one (spin box limits).
qreal maxMarginMm(qreal oppositeMm, qreal sheetExtentMm);
bool sameMarginsMm(const QMarginsF &a, const QMarginsF &b); // within 0.005 mm

// Millimeters <-> the dialog's unit (inches or centimeters).
qreal mmToUnit(qreal mm, Unit unit);
qreal unitToMm(qreal value, Unit unit);

// Sizes offered in the settings dialog, Letter first.
QList<QPageSize::PageSizeId> offeredSizes();
// "US Letter (8.5 × 11 in)", "A4 (210 × 297 mm)", ...
QString sizeLabel(QPageSize::PageSizeId id);

// The standard size whose portrait dimensions match `portraitMm` within 1 mm
// (either orientation), else a custom QPageSize of exactly that size.
QPageSize sizeFromMm(const QSizeF &sheetMm);

// Ruler geometry, in document pixels at 96 dpi.
struct RulerScale {
    qreal pxPerUnit;  // one inch or one centimeter
    int ticksPerUnit; // 8 (1/8 in) or 2 (0.5 cm)
    int midTick;      // tick index drawn longer (4 = 1/2 in), 0 = none
    qreal snapPx;     // drag snap: 1/16 in or 0.25 cm
};
RulerScale rulerScale(Unit unit);
qreal unitToPx(qreal value, Unit unit);
qreal pxToUnit(qreal px, Unit unit);

} // namespace PageSetup
