#pragma once

// File > Page Size, Margins & Ruler Units… (1.12.0, margins 1.25.0): the
// ruler's units, this document's page size and margins, the size new
// documents start with, and (optionally) the margins new documents start with.

#include "PageSetup.hpp"

#include <QDialog>
#include <QMarginsF>
#include <QPageSize>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;

class PageSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // `current` is the open document's page size (may be a custom size);
    // `marginsMm` its margins (left, top, right, bottom, in mm) and
    // `defaultMarginsMm` the margins new documents start with (what "Reset to
    // defaults" goes back to). `landscape` is the document's orientation.
    PageSettingsDialog(PageSetup::Unit unit, const QPageSize &current,
                       QPageSize::PageSizeId newDocDefault,
                       const QMarginsF &marginsMm = PageSetup::factoryMarginsMm(),
                       const QMarginsF &defaultMarginsMm = PageSetup::factoryMarginsMm(),
                       bool landscape = false, QWidget *parent = nullptr);

    PageSetup::Unit unit() const;
    QPageSize documentSize() const;          // unchanged custom size when not re-picked
    QPageSize::PageSizeId newDocumentSize() const;
    // The margins in mm (left, top, right, bottom), clamped to the chosen sheet.
    QMarginsF marginsMm() const;
    // "Also use these margins for new documents" is ticked.
    bool useMarginsForNewDocuments() const;

    QComboBox *unitCombo() const { return m_unit; }
    QComboBox *documentCombo() const { return m_doc; }
    QComboBox *newDocCombo() const { return m_newDoc; }
    QDoubleSpinBox *topSpin() const { return m_top; }
    QDoubleSpinBox *bottomSpin() const { return m_bottom; }
    QDoubleSpinBox *leftSpin() const { return m_left; }
    QDoubleSpinBox *rightSpin() const { return m_right; }
    QComboBox *presetCombo() const { return m_preset; }
    QPushButton *resetButton() const { return m_reset; }
    QCheckBox *newDocMarginsCheck() const { return m_useForNew; }
    QLabel *marginWarning() const { return m_warning; }

private:
    QSizeF sheetMm() const;
    void showMargins();            // spin boxes, limits, preset and warning from m_marginsMm
    void marginEdited();           // a spin box changed
    void setMargins(const QMarginsF &marginsMm);

    QComboBox *m_unit;
    QComboBox *m_doc;
    QComboBox *m_newDoc;
    QDoubleSpinBox *m_top;
    QDoubleSpinBox *m_bottom;
    QDoubleSpinBox *m_left;
    QDoubleSpinBox *m_right;
    QComboBox *m_preset;
    QPushButton *m_reset;
    QCheckBox *m_useForNew;
    QLabel *m_warning;
    QPageSize m_current;
    QMarginsF m_marginsMm;
    QMarginsF m_defaultMarginsMm;
    bool m_landscape;
    bool m_showing = false;
};
