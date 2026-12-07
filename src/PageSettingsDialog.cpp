#include "PageSettingsDialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {

struct Preset {
    const char *name;
    QMarginsF marginsMm; // left, top, right, bottom
};

const QList<Preset> &presets()
{
    static const QList<Preset> list = {
        {"Normal (1 in all around)", QMarginsF(25.4, 25.4, 25.4, 25.4)},
        {"Narrow (0.5 in all around)", QMarginsF(12.7, 12.7, 12.7, 12.7)},
        {"Wide (1.25 in left and right)", QMarginsF(31.75, 25.4, 31.75, 25.4)},
    };
    return list;
}

} // namespace

PageSettingsDialog::PageSettingsDialog(PageSetup::Unit unit, const QPageSize &current,
                                       QPageSize::PageSizeId newDocDefault, const QMarginsF &marginsMm,
                                       const QMarginsF &defaultMarginsMm, bool landscape, QWidget *parent)
    : QDialog(parent)
    , m_current(current)
    , m_defaultMarginsMm(defaultMarginsMm)
    , m_landscape(landscape)
{
    setObjectName(QStringLiteral("pageSettingsDialog"));
    setWindowTitle(QStringLiteral("Page Size, Margins & Ruler Units"));
    auto *form = new QFormLayout;

    m_unit = new QComboBox(this);
    m_unit->setObjectName(QStringLiteral("rulerUnitCombo"));
    m_unit->addItem(QStringLiteral("Inches (in)"), int(PageSetup::Unit::Inch));
    m_unit->addItem(QStringLiteral("Centimeters (cm)"), int(PageSetup::Unit::Cm));
    m_unit->setCurrentIndex(unit == PageSetup::Unit::Cm ? 1 : 0);
    form->addRow(QStringLiteral("Ruler &units:"), m_unit);

    auto fill = [](QComboBox *c) {
        for (QPageSize::PageSizeId id : PageSetup::offeredSizes()) {
            c->addItem(PageSetup::sizeLabel(id), int(id));
        }
    };
    m_doc = new QComboBox(this);
    m_doc->setObjectName(QStringLiteral("documentSizeCombo"));
    fill(m_doc);
    int at = m_doc->findData(int(current.id()));
    if (at < 0) { // a size from a file that is not in the list: keep it on offer
        const QSizeF mm = current.size(QPageSize::Millimeter);
        m_doc->insertItem(0, QStringLiteral("%1 (%2 × %3 mm)")
                                 .arg(current.id() == QPageSize::Custom ? QStringLiteral("Custom") : current.name())
                                 .arg(mm.width(), 0, 'f', 1).arg(mm.height(), 0, 'f', 1),
                          -1);
        at = 0;
    }
    m_doc->setCurrentIndex(at);
    form->addRow(QStringLiteral("&This document:"), m_doc);

    m_newDoc = new QComboBox(this);
    m_newDoc->setObjectName(QStringLiteral("newDocumentSizeCombo"));
    fill(m_newDoc);
    m_newDoc->setCurrentIndex(qMax(0, m_newDoc->findData(int(newDocDefault))));
    form->addRow(QStringLiteral("&New documents:"), m_newDoc);

    // ---- Margins (this document) -----------------------------------------
    auto *group = new QGroupBox(QStringLiteral("Margins of this document"), this);
    group->setObjectName(QStringLiteral("marginsGroup"));
    auto *grid = new QGridLayout(group);
    auto spin = [this](const char *name) {
        auto *sb = new QDoubleSpinBox(this);
        sb->setObjectName(QString::fromLatin1(name));
        sb->setAccelerated(true);
        sb->setKeyboardTracking(false);
        connect(sb, &QDoubleSpinBox::valueChanged, this, [this]() { marginEdited(); });
        return sb;
    };
    m_top = spin("marginTopSpin");
    m_bottom = spin("marginBottomSpin");
    m_left = spin("marginLeftSpin");
    m_right = spin("marginRightSpin");
    auto label = [&](const QString &text, QWidget *buddy) {
        auto *l = new QLabel(text, this);
        l->setBuddy(buddy);
        return l;
    };
    grid->addWidget(label(QStringLiteral("To&p:"), m_top), 0, 0);
    grid->addWidget(m_top, 0, 1);
    grid->addWidget(label(QStringLiteral("&Bottom:"), m_bottom), 0, 2);
    grid->addWidget(m_bottom, 0, 3);
    grid->addWidget(label(QStringLiteral("&Left:"), m_left), 1, 0);
    grid->addWidget(m_left, 1, 1);
    grid->addWidget(label(QStringLiteral("&Right:"), m_right), 1, 2);
    grid->addWidget(m_right, 1, 3);

    m_preset = new QComboBox(this);
    m_preset->setObjectName(QStringLiteral("marginPresetCombo"));
    m_preset->addItem(QStringLiteral("Custom"), -1);
    for (int i = 0; i < presets().size(); ++i) {
        m_preset->addItem(QString::fromLatin1(presets().at(i).name), i);
    }
    grid->addWidget(label(QStringLiteral("Pre&set:"), m_preset), 2, 0);
    grid->addWidget(m_preset, 2, 1, 1, 2);

    m_reset = new QPushButton(QStringLiteral("Reset to &defaults"), this);
    m_reset->setObjectName(QStringLiteral("marginResetButton"));
    m_reset->setToolTip(QStringLiteral("Go back to the margins new documents start with."));
    grid->addWidget(m_reset, 2, 3);

    m_useForNew = new QCheckBox(QStringLiteral("Also use these margins for new &documents"), this);
    m_useForNew->setObjectName(QStringLiteral("newDocumentMarginsCheck"));
    grid->addWidget(m_useForNew, 3, 0, 1, 4);

    m_warning = new QLabel(this);
    m_warning->setObjectName(QStringLiteral("marginWarning"));
    m_warning->setWordWrap(true);
    grid->addWidget(m_warning, 4, 0, 1, 4);

    auto *note = new QLabel(QStringLiteral("The page size and margins are saved in each .odt file. A file that does "
                                           "not store a size (older files, Markdown, text) opens on A4. A file that "
                                           "stores a size but no margins keeps that size and takes the margins new "
                                           "documents start with. Orientation stays in File > Page Setup…"),
                            this);
    note->setWordWrap(true);
    note->setEnabled(false);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *v = new QVBoxLayout(this);
    v->addLayout(form);
    v->addWidget(group);
    v->addWidget(note);
    v->addWidget(buttons);
    setMinimumWidth(460);

    m_marginsMm = PageSetup::clampMarginsMm(marginsMm, sheetMm());
    showMargins();

    connect(m_unit, &QComboBox::currentIndexChanged, this, [this]() { showMargins(); });
    // A new sheet may not leave room for the margins: pull them in.
    connect(m_doc, &QComboBox::currentIndexChanged, this, [this]() { setMargins(m_marginsMm); });
    connect(m_preset, &QComboBox::activated, this, [this]() {
        const int i = m_preset->currentData().toInt();
        if (i >= 0) {
            setMargins(presets().at(i).marginsMm);
        }
    });
    connect(m_reset, &QPushButton::clicked, this, [this]() { setMargins(m_defaultMarginsMm); });
}

QSizeF PageSettingsDialog::sheetMm() const
{
    QSizeF mm = documentSize().size(QPageSize::Millimeter); // portrait
    if (m_landscape) {
        mm.transpose();
    }
    return mm;
}

void PageSettingsDialog::setMargins(const QMarginsF &marginsMm)
{
    m_marginsMm = PageSetup::clampMarginsMm(marginsMm, sheetMm());
    showMargins();
}

void PageSettingsDialog::showMargins()
{
    // Programmatic changes must not come back through marginEdited(), which
    // would round the exact millimeter values to what the boxes display.
    const QScopedValueRollback guard(m_showing, true);
    const PageSetup::Unit u = unit();
    const QSizeF sheet = sheetMm();
    const bool inch = u == PageSetup::Unit::Inch;
    const QString suffix = QLatin1Char(' ') + PageSetup::unitSuffix(u);
    struct Row {
        QDoubleSpinBox *box;
        qreal mm;
        qreal oppositeMm;
        qreal extentMm;
    };
    const Row rows[] = {
        {m_top, m_marginsMm.top(), m_marginsMm.bottom(), sheet.height()},
        {m_bottom, m_marginsMm.bottom(), m_marginsMm.top(), sheet.height()},
        {m_left, m_marginsMm.left(), m_marginsMm.right(), sheet.width()},
        {m_right, m_marginsMm.right(), m_marginsMm.left(), sheet.width()},
    };
    for (const Row &r : rows) {
        const QSignalBlocker block(r.box);
        r.box->setDecimals(2);
        r.box->setSingleStep(inch ? 0.05 : 0.1);
        r.box->setSuffix(suffix);
        r.box->setRange(0.0, PageSetup::mmToUnit(PageSetup::maxMarginMm(r.oppositeMm, r.extentMm), u));
        r.box->setValue(PageSetup::mmToUnit(r.mm, u));
    }

    int preset = 0;
    for (int i = 0; i < presets().size(); ++i) {
        if (PageSetup::sameMarginsMm(m_marginsMm, presets().at(i).marginsMm)) {
            preset = i + 1;
        }
    }
    m_preset->setCurrentIndex(preset);

    const qreal low = qMin(qMin(m_marginsMm.left(), m_marginsMm.right()),
                           qMin(m_marginsMm.top(), m_marginsMm.bottom()));
    if (low < PageSetup::kPrinterMarginMm - 0.005) {
        m_warning->setText(QStringLiteral("Some printers cannot print closer than 0.25 in (6 mm) to the "
                                          "edge and may clip text in a margin this small."));
        m_warning->show();
    } else {
        m_warning->clear();
        m_warning->hide();
    }
}

void PageSettingsDialog::marginEdited()
{
    if (m_showing) {
        return;
    }
    const PageSetup::Unit u = unit();
    // Only the sides the user touched change; the others keep their exact
    // millimeter value (the boxes show them rounded).
    auto changed = [u](QDoubleSpinBox *b, qreal oldMm) {
        return qAbs(b->value() - PageSetup::mmToUnit(oldMm, u)) > 0.0051;
    };
    QMarginsF next = m_marginsMm;
    if (changed(m_left, m_marginsMm.left())) next.setLeft(PageSetup::unitToMm(m_left->value(), u));
    if (changed(m_top, m_marginsMm.top())) next.setTop(PageSetup::unitToMm(m_top->value(), u));
    if (changed(m_right, m_marginsMm.right())) next.setRight(PageSetup::unitToMm(m_right->value(), u));
    if (changed(m_bottom, m_marginsMm.bottom())) next.setBottom(PageSetup::unitToMm(m_bottom->value(), u));
    setMargins(next);
}

PageSetup::Unit PageSettingsDialog::unit() const
{
    return static_cast<PageSetup::Unit>(m_unit->currentData().toInt());
}

QPageSize PageSettingsDialog::documentSize() const
{
    const int id = m_doc->currentData().toInt();
    return id < 0 ? m_current : QPageSize(static_cast<QPageSize::PageSizeId>(id));
}

QPageSize::PageSizeId PageSettingsDialog::newDocumentSize() const
{
    return static_cast<QPageSize::PageSizeId>(m_newDoc->currentData().toInt());
}

QMarginsF PageSettingsDialog::marginsMm() const
{
    return PageSetup::clampMarginsMm(m_marginsMm, sheetMm());
}

bool PageSettingsDialog::useMarginsForNewDocuments() const
{
    return m_useForNew->isChecked();
}
