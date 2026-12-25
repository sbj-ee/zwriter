#include "EquationDialog.hpp"

#include "Equation.hpp"
#include "EquationObjects.hpp"
#include "PrintLayout.hpp"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QShortcut>
#include <QStringListModel>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr qreal kPreviewScale = 1.6; // of the size in the document
constexpr int kPreviewMargin = 12;
constexpr qreal kIconPointSize = 11.0;
constexpr qreal kMaxIconWidth = 76.0; // px
constexpr qreal kMaxIconHeight = 40.0;

// "\alpha" (a command with no arguments) needs a space after it, or the next
// letter typed would become part of its name.
QString withSpace(const QString &latex)
{
    static const QRegularExpression bare(QStringLiteral("\\\\[A-Za-z]+$"));
    return bare.match(latex).hasMatch() ? latex + QLatin1Char(' ') : latex;
}

QString leadingCommand(const QString &latex)
{
    static const QRegularExpression re(QStringLiteral("^\\\\([A-Za-z]+)"));
    return re.match(latex).captured(1);
}

// What the application's stylesheet has no rules for.
QString styleSheetFor(const ThemeColors &c)
{
    return QStringLiteral(
               "QTabWidget::pane { background: %1; border: 1px solid %2; }"
               "QTabWidget#equationPalette > QStackedWidget > QWidget { background: %1; }"
               "QTabBar::tab { background: transparent; color: %3; padding: 6px 12px; border: 1px solid transparent; }"
               "QTabBar::tab:selected { background: %1; color: %4; border-color: %2; border-bottom-color: %1; }"
               "QTabBar::tab:hover:!selected { background: %5; }"
               "QTabBar::tab:focus { color: %6; }"
               "QPlainTextEdit { background: %1; color: %4; border: 1px solid %2; selection-background-color: %7;"
               " selection-color: %8; }"
               "QPlainTextEdit:focus { border-color: %6; }"
               "QPushButton:disabled { color: %3; border-color: %2; }")
        .arg(c.inputBg.name(), c.border.name(), c.muted.name(), c.fg.name(), c.hover.name(), c.accent.name(),
             c.selBg.name(), c.selFg.name());
}

QList<EquationPalette::Item> symbols(const char *names)
{
    QList<EquationPalette::Item> out;
    for (const QString &n : QString::fromLatin1(names).split(QLatin1Char(' '))) {
        out << EquationPalette::Item{QString(), QLatin1Char('\\') + n};
    }
    return out;
}

} // namespace

namespace EquationPalette {

const QList<Group> &groups()
{
    static const QList<Group> list{
        {QStringLiteral("Structures"),
         {{QStringLiteral("Fraction"), QStringLiteral("\\frac{□}{□}")},
          {QStringLiteral("Superscript"), QStringLiteral("{□}^{□}")},
          {QStringLiteral("Subscript"), QStringLiteral("{□}_{□}")},
          {QStringLiteral("Subscript and superscript"), QStringLiteral("{□}_{□}^{□}")},
          {QStringLiteral("Square root"), QStringLiteral("\\sqrt{□}")},
          {QStringLiteral("nth root"), QStringLiteral("\\sqrt[□]{□}")},
          {QStringLiteral("Round brackets that grow"), QStringLiteral("\\left( □ \\right)")},
          {QStringLiteral("Square brackets that grow"), QStringLiteral("\\left[ □ \\right]")},
          {QStringLiteral("Absolute value"), QStringLiteral("\\left| □ \\right|")},
          {QStringLiteral("Evaluated at"), QStringLiteral("\\left. □ \\right|_{□}")},
          {QStringLiteral("Binomial"), QStringLiteral("\\binom{□}{□}")},
          {QStringLiteral("Text"), QStringLiteral("\\text{□}"), QStringLiteral("\\text{Text}")},
          {QStringLiteral("Brace below"), QStringLiteral("\\underbrace{□}_{□}")},
          {QStringLiteral("Brace above"), QStringLiteral("\\overbrace{□}^{□}")}}},
        {QStringLiteral("Calculus"),
         {{QStringLiteral("Sum"), QStringLiteral("\\sum_{□}^{□} □")},
          {QStringLiteral("Product"), QStringLiteral("\\prod_{□}^{□} □")},
          {QStringLiteral("Integral"), QStringLiteral("\\int □ \\, d□")},
          {QStringLiteral("Definite integral"), QStringLiteral("\\int_{□}^{□} □ \\, d□")},
          {QStringLiteral("Closed integral"), QStringLiteral("\\oint_{□} □ \\, d□")},
          {QStringLiteral("Double integral"), QStringLiteral("\\iint_{□} □ \\, d□")},
          {QStringLiteral("Limit"), QStringLiteral("\\lim_{□ \\to □} □")},
          {QStringLiteral("Derivative"), QStringLiteral("\\frac{d □}{d □}")},
          {QStringLiteral("Partial derivative"), QStringLiteral("\\frac{\\partial □}{\\partial □}")},
          {QStringLiteral("Gradient"), QStringLiteral("\\nabla □")},
          {QStringLiteral("Divergence"), QStringLiteral("\\nabla \\cdot □")},
          {QStringLiteral("Curl"), QStringLiteral("\\nabla \\times □")}}},
        {QStringLiteral("Matrices"),
         {{QStringLiteral("2 × 2 matrix, square brackets"),
           QStringLiteral("\\begin{bmatrix}\n□ & □ \\\\\n□ & □\n\\end{bmatrix}")},
          {QStringLiteral("3 × 3 matrix, square brackets"),
           QStringLiteral("\\begin{bmatrix}\n□ & □ & □ \\\\\n□ & □ & □ \\\\\n□ & □ & □\n\\end{bmatrix}")},
          {QStringLiteral("2 × 2 matrix, round brackets"),
           QStringLiteral("\\begin{pmatrix}\n□ & □ \\\\\n□ & □\n\\end{pmatrix}")},
          {QStringLiteral("Determinant"), QStringLiteral("\\begin{vmatrix}\n□ & □ \\\\\n□ & □\n\\end{vmatrix}")},
          {QStringLiteral("Column vector"), QStringLiteral("\\begin{bmatrix}\n□ \\\\\n□\n\\end{bmatrix}")},
          {QStringLiteral("Cases"),
           QStringLiteral("\\begin{cases}\n□ & \\text{if } □ \\\\\n□ & \\text{otherwise}\n\\end{cases}")},
          {QStringLiteral("Lines aligned at ="), QStringLiteral("\\begin{aligned}\n□ &= □ \\\\\n&= □\n\\end{aligned}")}}},
        {QStringLiteral("Accents"),
         {{QStringLiteral("Vector"), QStringLiteral("\\vec{□}")},
          {QStringLiteral("Hat"), QStringLiteral("\\hat{□}")},
          {QStringLiteral("Bar"), QStringLiteral("\\bar{□}")},
          {QStringLiteral("Line above"), QStringLiteral("\\overline{□}")},
          {QStringLiteral("Tilde"), QStringLiteral("\\tilde{□}")},
          {QStringLiteral("First time derivative"), QStringLiteral("\\dot{□}")},
          {QStringLiteral("Second time derivative"), QStringLiteral("\\ddot{□}")},
          {QStringLiteral("Upright"), QStringLiteral("\\mathrm{□}"), QStringLiteral("\\mathrm{A}")},
          {QStringLiteral("Bold"), QStringLiteral("\\mathbf{□}"), QStringLiteral("\\mathbf{A}")},
          {QStringLiteral("Number sets"), QStringLiteral("\\mathbb{□}"), QStringLiteral("\\mathbb{R}")},
          {QStringLiteral("Script"), QStringLiteral("\\mathcal{□}"), QStringLiteral("\\mathcal{L}")}}},
        {QStringLiteral("Greek"),
         symbols("alpha beta gamma delta epsilon varepsilon zeta eta theta vartheta iota kappa lambda mu nu xi pi rho "
                 "sigma tau upsilon phi varphi chi psi omega Gamma Delta Theta Lambda Xi Pi Sigma Upsilon Phi Psi Omega")},
        {QStringLiteral("Symbols"),
         symbols("pm mp times cdot div le ge ne approx equiv sim propto ll gg infty partial nabla angle parallel perp "
                 "degree in notin subset subseteq cup cap emptyset forall exists to leftarrow Rightarrow "
                 "Leftrightarrow leftrightarrow mapsto cdots ldots vdots ddots ell hbar Re Im")},
        {QStringLiteral("Functions"),
         symbols("sin cos tan arcsin arccos arctan sinh cosh tanh log ln exp min max det gcd arg")},
    };
    return list;
}

static const QMap<QString, QString> &templates()
{
    static const QMap<QString, QString> map = [] {
        QMap<QString, QString> m;
        for (const Group &g : groups()) {
            for (const Item &i : g.items) {
                const QString name = leadingCommand(i.latex);
                // The plain form of a command wins: \frac{□}{□}, not \frac{d □}{d □}.
                if (!name.isEmpty() && name != QLatin1String("left") && name != QLatin1String("begin") && !m.contains(name)) {
                    m.insert(name, withSpace(i.latex));
                }
            }
        }
        for (const Item &i : symbols("sec csc cot sup inf lim sum prod int iiint oint star ast circ bullet oplus otimes "
                                     "leq geq neq cong simeq supset supseteq setminus land lor neg implies iff gets "
                                     "uparrow downarrow Leftarrow quad qquad langle rangle lfloor rfloor lceil rceil "
                                     "limits nolimits aleph prime therefore because")) {
            const QString name = i.latex.mid(1);
            if (!m.contains(name)) {
                m.insert(name, withSpace(i.latex));
            }
        }
        m.insert(QStringLiteral("dfrac"), QStringLiteral("\\dfrac{□}{□}"));
        m.insert(QStringLiteral("tfrac"), QStringLiteral("\\tfrac{□}{□}"));
        m.insert(QStringLiteral("boxed"), QStringLiteral("\\boxed{□}"));
        m.insert(QStringLiteral("widehat"), QStringLiteral("\\widehat{□}"));
        m.insert(QStringLiteral("widetilde"), QStringLiteral("\\widetilde{□}"));
        m.insert(QStringLiteral("underline"), QStringLiteral("\\underline{□}"));
        m.insert(QStringLiteral("overset"), QStringLiteral("\\overset{□}{□}"));
        m.insert(QStringLiteral("underset"), QStringLiteral("\\underset{□}{□}"));
        m.insert(QStringLiteral("boldsymbol"), QStringLiteral("\\boldsymbol{□}"));
        m.insert(QStringLiteral("operatorname"), QStringLiteral("\\operatorname{□}"));
        m.insert(QStringLiteral("left"), QStringLiteral("\\left( □ \\right)"));
        for (const char *env : {"matrix", "bmatrix", "pmatrix", "vmatrix"}) {
            m.insert(QStringLiteral("begin{%1}").arg(QLatin1String(env)),
                     QStringLiteral("\\begin{%1}\n□ & □ \\\\\n□ & □\n\\end{%1}").arg(QLatin1String(env)));
        }
        m.insert(QStringLiteral("begin{cases}"), QStringLiteral("\\begin{cases}\n□ & □ \\\\\n□ & □\n\\end{cases}"));
        m.insert(QStringLiteral("begin{aligned}"), QStringLiteral("\\begin{aligned}\n□ &= □ \\\\\n&= □\n\\end{aligned}"));
        return m;
    }();
    return map;
}

const QStringList &commands()
{
    static const QStringList list = templates().keys();
    return list;
}

QString templateFor(const QString &command)
{
    return templates().value(command, QLatin1Char('\\') + command + QLatin1Char(' '));
}

} // namespace EquationPalette

// ---- EquationEdit ----

EquationEdit::EquationEdit(QWidget *parent)
    : QPlainTextEdit(parent)
{
    setObjectName(QStringLiteral("equationSource"));
    setAccessibleName(QStringLiteral("LaTeX"));
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setPointSizeF(qMax(12.0, f.pointSizeF()));
    setFont(f);
    m_completer = new QCompleter(EquationPalette::commands(), this);
    m_completer->setWidget(this);
    m_completer->setCaseSensitivity(Qt::CaseSensitive); // \omega and \Omega differ
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    connect(m_completer, qOverload<const QString &>(&QCompleter::activated), this, &EquationEdit::complete);
}

void EquationEdit::insertTemplate(const QString &latex)
{
    QTextCursor c = textCursor();
    QString text = withSpace(latex);
    QString selected = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    if (selected == QString(kSlot)) {
        selected.clear();
    }
    const qsizetype slot = text.indexOf(kSlot);
    if (!selected.isEmpty()) {
        if (slot >= 0) {
            text.replace(slot, 1, selected);
        } else {
            c.setPosition(c.selectionEnd()); // a symbol never deletes selected text
        }
    }
    const int start = c.selectionStart();
    c.insertText(text);
    const int end = c.position();
    const QString inserted = toPlainText().mid(start, end - start);
    const qsizetype next = inserted.indexOf(kSlot);
    if (next >= 0) {
        c.setPosition(start + int(next));
        c.setPosition(start + int(next) + 1, QTextCursor::KeepAnchor);
    }
    setTextCursor(c);
    setFocus();
}

bool EquationEdit::selectSlot(bool forward)
{
    const QString text = toPlainText();
    QTextCursor c = textCursor();
    qsizetype at = -1;
    if (forward) {
        at = text.indexOf(kSlot, c.selectionEnd());
        if (at < 0) {
            at = text.indexOf(kSlot);
        }
    } else {
        at = c.selectionStart() > 0 ? text.lastIndexOf(kSlot, c.selectionStart() - 1) : -1;
        if (at < 0) {
            at = text.lastIndexOf(kSlot);
        }
    }
    if (at < 0) {
        return false;
    }
    c.setPosition(int(at));
    c.setPosition(int(at) + 1, QTextCursor::KeepAnchor);
    setTextCursor(c);
    return true;
}

QString EquationEdit::commandBeforeCaret() const
{
    const QTextCursor c = textCursor();
    if (c.hasSelection()) {
        return QString();
    }
    const QString left = c.block().text().left(c.positionInBlock());
    static const QRegularExpression re(QStringLiteral("(\\\\+)([A-Za-z]+(?:\\{[a-z]*)?)$"));
    const QRegularExpressionMatch m = re.match(left);
    // An even number of backslashes is a line break followed by plain letters.
    return m.capturedLength(1) % 2 == 1 ? m.captured(2) : QString();
}

void EquationEdit::updateCompleter()
{
    const QString typed = commandBeforeCaret();
    m_completer->setCompletionPrefix(typed);
    const int n = typed.isEmpty() ? 0 : m_completer->completionCount();
    // Nothing to offer, or typed in full with no longer command left.
    if (n == 0 || (n == 1 && m_completer->currentCompletion() == typed && !EquationPalette::templateFor(typed).contains(kSlot))) {
        m_completer->popup()->hide();
        return;
    }
    QAbstractItemView *popup = m_completer->popup();
    popup->setCurrentIndex(m_completer->completionModel()->index(0, 0));
    QRect r = cursorRect();
    r.setWidth(popup->sizeHintForColumn(0) + popup->verticalScrollBar()->sizeHint().width() + 12);
    m_completer->complete(r);
}

void EquationEdit::complete(const QString &command)
{
    const QString typed = commandBeforeCaret();
    if (typed.isEmpty()) {
        return;
    }
    QTextCursor c = textCursor();
    int end = c.position();
    if (typed.contains(QLatin1Char('{')) && toPlainText().mid(end, 1) == QLatin1String("}")) {
        ++end; // the } that was added when { was typed
    }
    c.setPosition(c.position() - int(typed.size()) - 1);
    c.setPosition(end, QTextCursor::KeepAnchor);
    c.removeSelectedText();
    setTextCursor(c);
    insertTemplate(EquationPalette::templateFor(command));
}

bool EquationEdit::handleBracket(const QString &typed)
{
    static const QString open = QStringLiteral("{([");
    static const QString close = QStringLiteral("})]");
    if (typed.size() != 1) {
        return false;
    }
    QTextCursor c = textCursor();
    const QString text = toPlainText();
    const int at = c.selectionStart();
    const bool escaped = at > 0 && text.at(at - 1) == QLatin1Char('\\');
    const QChar next = c.selectionEnd() < text.size() ? text.at(c.selectionEnd()) : QChar();
    if (close.contains(typed) && !c.hasSelection() && next == typed.at(0) && !escaped) {
        c.movePosition(QTextCursor::Right); // type over the one added below
        setTextCursor(c);
        return true;
    }
    const qsizetype i = open.indexOf(typed);
    if (i < 0 || escaped) {
        return false;
    }
    const QString selected = c.selectedText();
    if (!selected.isEmpty() && selected != QString(kSlot)) {
        c.insertText(typed + selected + close.at(i));
        return true;
    }
    // Only { always comes in pairs: [0, 1) is fine, and so is "(" before a word.
    if (typed != QLatin1String("{") || (!next.isNull() && (next.isLetterOrNumber() || next == QLatin1Char('\\')))) {
        return false;
    }
    c.insertText(QStringLiteral("{}"));
    c.movePosition(QTextCursor::Left);
    setTextCursor(c);
    return true;
}

void EquationEdit::keyPressEvent(QKeyEvent *event)
{
    const bool popup = m_completer->popup()->isVisible();
    const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
    if (popup) {
        switch (event->key()) {
        case Qt::Key_Enter:
        case Qt::Key_Return:
        case Qt::Key_Tab:
        case Qt::Key_Escape:
        case Qt::Key_Backtab:
            event->ignore(); // the completer takes it
            return;
        default:
            break;
        }
    }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && mods == Qt::ControlModifier) {
        emit submitted();
        return;
    }
    if (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab) {
        const bool forward = event->key() == Qt::Key_Tab;
        if (!selectSlot(forward)) {
            focusNextPrevChild(forward);
        }
        return;
    }
    if (event->key() == Qt::Key_Backspace && mods == Qt::NoModifier && !textCursor().hasSelection()) {
        QTextCursor c = textCursor();
        if (toPlainText().mid(c.position() - 1, 2) == QLatin1String("{}") && c.position() > 0) {
            c.setPosition(c.position() - 1);
            c.setPosition(c.position() + 2, QTextCursor::KeepAnchor);
            c.removeSelectedText();
            setTextCursor(c);
            m_completer->popup()->hide();
            return;
        }
    }
    const QString typed = event->text();
    if (!handleBracket(typed)) {
        QPlainTextEdit::keyPressEvent(event);
    }
    const bool printable = !typed.isEmpty() && typed.at(0).isPrint();
    if (printable || (popup && event->key() == Qt::Key_Backspace)) {
        updateCompleter();
    } else if (popup && !typed.isEmpty()) {
        m_completer->popup()->hide();
    }
}

// ---- Preview ----

class EquationDialog::Preview : public QWidget
{
public:
    Preview(const ThemeColors &colors, QWidget *parent)
        : QWidget(parent)
        , m_colors(colors)
    {
        setObjectName(QStringLiteral("equationPreview"));
        setAccessibleName(QStringLiteral("Preview"));
        setMinimumHeight(150);
    }

    void setEquation(const Equation &equation)
    {
        m_equation = equation;
        m_current = true;
        update();
    }
    // A mistake that leaves nothing to draw: keep what was there, but pale.
    void showPale()
    {
        m_current = false;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(m_colors.border);
        p.setBrush(m_colors.pageBg);
        p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        const QSizeF size = m_equation.size();
        if (m_equation.isNull() || size.isEmpty()) {
            return;
        }
        const QRectF room = QRectF(rect()).adjusted(kPreviewMargin, kPreviewMargin, -kPreviewMargin, -kPreviewMargin);
        const qreal scale = qMin(kPreviewScale * PrintLayout::layoutDpi() / 72.0,
                                 qMin(room.width() / size.width(), room.height() / size.height()));
        p.translate(room.center());
        p.scale(scale, scale);
        if (!m_current) {
            p.setOpacity(0.35);
        }
        m_equation.paint(&p, QPointF(-size.width() / 2.0, -size.height() / 2.0), m_colors.pageFg);
    }

private:
    ThemeColors m_colors;
    Equation m_equation;
    bool m_current = true;
};

// ---- EquationDialog ----

EquationDialog::EquationDialog(const ThemeColors &colors, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Equation"));
    setObjectName(QStringLiteral("equationDialog"));
    setModal(true);
    setStyleSheet(styleSheetFor(colors));

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(buildPalette(colors));
    m_preview = new Preview(colors, this);
    layout->addWidget(m_preview, 3);

    m_edit = new EquationEdit(this);
    m_edit->setPlaceholderText(QStringLiteral("LaTeX, for example  x = \\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}"));
    m_edit->setMinimumHeight(m_edit->fontMetrics().lineSpacing() * 4);
    layout->addWidget(m_edit, 2);

    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("equationMessage"));
    m_message->setTextFormat(Qt::PlainText); // it quotes what was typed
    m_message->setWordWrap(true);
    m_message->setMinimumHeight(m_message->fontMetrics().lineSpacing() * 2);
    m_message->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    layout->addWidget(m_message);

    auto *bottom = new QHBoxLayout;
    m_sizeLabel = new QLabel(QStringLiteral("Si&ze:"), this);
    m_size = new QDoubleSpinBox(this);
    m_size->setRange(6.0, 72.0);
    m_size->setDecimals(1);
    m_size->setSuffix(QStringLiteral(" pt"));
    m_size->setValue(12.0);
    m_sizeLabel->setBuddy(m_size);
    bottom->addWidget(m_sizeLabel);
    bottom->addWidget(m_size);
    bottom->addSpacing(16);
    m_ownLine = new QRadioButton(QStringLiteral("On its own &line"), this);
    m_ownLine->setObjectName(QStringLiteral("equationOwnLine"));
    m_ownLine->setToolTip(QStringLiteral("Centered between paragraphs, in full size"));
    m_ownLine->setChecked(true);
    m_inText = new QRadioButton(QStringLiteral("In the &text"), this);
    m_inText->setObjectName(QStringLiteral("equationInText"));
    m_inText->setToolTip(QStringLiteral("Part of the sentence, in a compact form"));
    bottom->addWidget(m_ownLine);
    bottom->addWidget(m_inText);
    m_numbered = new QCheckBox(QStringLiteral("&Numbered"), this);
    m_numbered->setObjectName(QStringLiteral("equationNumbered"));
    m_numbered->setToolTip(QStringLiteral("A number at the right margin, such as (2.1)"));
    m_number = new QLineEdit(this);
    m_number->setObjectName(QStringLiteral("equationNumber"));
    m_number->setAccessibleName(QStringLiteral("Number"));
    m_number->setPlaceholderText(QStringLiteral("Automatic"));
    m_number->setToolTip(QStringLiteral("Leave empty to have it numbered in order, or type your own, such as 3a"));
    m_number->setMaxLength(20);
    m_number->setFixedWidth(m_number->fontMetrics().horizontalAdvance(QStringLiteral("Automatic")) + 24);
    bottom->insertWidget(bottom->indexOf(m_inText), m_numbered);
    bottom->insertWidget(bottom->indexOf(m_inText), m_number);
    bottom->insertSpacing(bottom->indexOf(m_inText), 12);
    const auto enable = [this] {
        m_numbered->setEnabled(m_ownLine->isChecked());
        m_number->setEnabled(m_ownLine->isChecked() && m_numbered->isChecked());
    };
    connect(m_ownLine, &QRadioButton::toggled, this, enable);
    connect(m_numbered, &QCheckBox::toggled, this, enable);
    enable();
    bottom->addStretch(1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_insert = buttons->addButton(QStringLiteral("&Insert"), QDialogButtonBox::AcceptRole);
    m_insert->setToolTip(QStringLiteral("Put the equation in the document (%1)")
                             .arg(QKeySequence(Qt::CTRL | Qt::Key_Return).toString(QKeySequence::NativeText)));
    m_insert->setDefault(true);
    bottom->addWidget(buttons);
    layout->addLayout(bottom);

    connect(buttons, &QDialogButtonBox::accepted, this, &EquationDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &EquationDialog::reject);
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Enter}) {
        connect(new QShortcut(QKeySequence(Qt::CTRL | key), this), &QShortcut::activated, this, &EquationDialog::accept);
    }
    connect(m_edit, &EquationEdit::submitted, this, &EquationDialog::accept);
    connect(m_edit, &QPlainTextEdit::textChanged, this, &EquationDialog::refresh);
    connect(m_size, &QDoubleSpinBox::valueChanged, this, &EquationDialog::refresh);
    connect(m_inText, &QRadioButton::toggled, this, &EquationDialog::refresh);

    resize(720, 600);
    refresh();
    m_edit->setFocus();
}

QWidget *EquationDialog::buildPalette(const ThemeColors &colors)
{
    auto *tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("equationPalette"));
    const qreal dpr = devicePixelRatioF();
    for (const EquationPalette::Group &group : EquationPalette::groups()) {
        auto *page = new QWidget(tabs);
        auto *grid = new QGridLayout(page);
        grid->setSpacing(2);
        const bool templates = group.items.constFirst().latex.contains(EquationEdit::kSlot);
        const int columns = templates ? 7 : 18;
        for (int i = 0; i < group.items.size(); ++i) {
            const EquationPalette::Item &item = group.items.at(i);
            auto *b = new QToolButton(page);
            b->setProperty("latex", item.latex);
            b->setAutoRaise(true);
            b->setFocusPolicy(Qt::TabFocus); // a click leaves the caret in the LaTeX
            const QString name = item.name.isEmpty() ? item.latex : item.name;
            b->setAccessibleName(name);
            b->setToolTip(item.name.isEmpty() || item.latex.contains(QLatin1Char('\n'))
                              ? name
                              : QStringLiteral("%1: %2").arg(name, item.latex));
            const Equation eq = Equation::parse(item.icon.isEmpty() ? item.latex : item.icon, kIconPointSize);
            QImage img = eq.toImage(qRound(96.0 * dpr), colors.fg);
            const qreal shrink = qMin(1.0, qMin(kMaxIconWidth * dpr / qMax(1, img.width()),
                                                kMaxIconHeight * dpr / qMax(1, img.height())));
            if (shrink < 1.0) {
                img = img.scaled(img.size() * shrink, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            img.setDevicePixelRatio(dpr);
            b->setIcon(QPixmap::fromImage(img));
            b->setIconSize((QSizeF(img.size()) / dpr).toSize());
            b->setFixedSize(templates ? QSize(90, 48) : QSize(36, 32));
            if (group.title == QLatin1String("Functions")) {
                b->setFixedSize(60, 32);
            }
            connect(b, &QToolButton::clicked, this, [this, latex = item.latex] { m_edit->insertTemplate(latex); });
            const int perRow = group.title == QLatin1String("Functions") ? 10 : columns;
            grid->addWidget(b, i / perRow, i % perRow);
        }
        grid->setRowStretch(grid->rowCount(), 1);
        grid->setColumnStretch(grid->columnCount(), 1);
        tabs->addTab(page, group.title);
    }
    tabs->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    return tabs;
}

void EquationDialog::refresh()
{
    const QString source = latex();
    const Equation eq = Equation::parse(source, m_size->value(), style());
    const bool unfilled = source.contains(EquationEdit::kSlot);
    m_insert->setEnabled(eq.isValid() && !unfilled);
    if (source.isEmpty()) {
        m_message->setText(QStringLiteral("Type LaTeX, or pick from the buttons above."));
        m_preview->setEquation(Equation());
        return;
    }
    if (!eq.error().isEmpty() && source.contains(QLatin1String("\\tag")) && !m_numbered->isHidden()) {
        m_message->setText(QStringLiteral("Tick Numbered instead of writing \\tag. The box next to it takes a number of your own."));
    } else if (!eq.error().isEmpty()) {
        m_message->setText(eq.error());
    } else if (unfilled) {
        m_message->setText(QStringLiteral("Fill in or delete each □. Tab goes to the next one."));
    } else {
        m_message->clear();
    }
    if (!eq.isNull()) {
        m_preview->setEquation(eq);
    } else {
        m_preview->showPale();
    }
}

void EquationDialog::setLatex(const QString &latex)
{
    m_edit->setPlainText(latex);
    m_edit->moveCursor(QTextCursor::End);
    m_initial = this->latex();
}

QString EquationDialog::latex() const { return Equations::normalized(m_edit->toPlainText()); }

void EquationDialog::setPointSize(qreal pt) { m_size->setValue(pt); }

qreal EquationDialog::pointSize() const { return m_size->value(); }

void EquationDialog::setStyle(Equation::Style style)
{
    (style == Equation::Style::Inline ? m_inText : m_ownLine)->setChecked(true);
}

Equation::Style EquationDialog::style() const
{
    return m_inText->isChecked() ? Equation::Style::Inline : Equation::Style::Display;
}

void EquationDialog::setNumber(const Equations::Number &number)
{
    m_numbered->setChecked(number.kind != Equations::Number::None);
    m_number->setText(number.text);
}

Equations::Number EquationDialog::number() const
{
    return m_ownLine->isChecked() && m_numbered->isChecked() ? Equations::Number::fromText(m_number->text()) : Equations::Number();
}

void EquationDialog::setEditing()
{
    m_editing = true;
    setWindowTitle(QStringLiteral("Edit Equation"));
    m_insert->setText(QStringLiteral("&Update"));
    m_insert->setToolTip(QStringLiteral("Change the equation in the document (%1)")
                             .arg(QKeySequence(Qt::CTRL | Qt::Key_Return).toString(QKeySequence::NativeText)));
}

void EquationDialog::setMarkdown()
{
    m_sizeLabel->hide();
    m_size->hide();
    m_numbered->hide();
    m_number->hide();
}

QString EquationDialog::message() const { return m_message->text(); }

QToolButton *EquationDialog::buttonFor(const QString &latex) const
{
    for (QToolButton *b : findChildren<QToolButton *>()) {
        if (b->property("latex").toString() == latex) {
            return b;
        }
    }
    return nullptr;
}

void EquationDialog::accept()
{
    if (m_insert->isEnabled()) {
        QDialog::accept();
    }
}

void EquationDialog::reject()
{
    if (latex() != m_initial && (m_editing || !latex().isEmpty())) {
        const auto answer = QMessageBox::question(this, QStringLiteral("Equation"),
                                                  m_editing
                                                      ? QStringLiteral("Discard your changes to this equation?")
                                                      : QStringLiteral("Close without inserting this equation?"),
                                                  QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Discard) {
            return;
        }
    }
    QDialog::reject();
}
