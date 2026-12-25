#pragma once
// Insert > Equation…: LaTeX on the bottom, the result above it as you type, and
// buttons for people who don't know the LaTeX by heart. A button's template has
// □ where something is to be filled in: the first is selected, Tab goes to the
// next. Typing \al offers \alpha, \aleph …
#include "Equation.hpp"
#include "EquationObjects.hpp"
#include "Theme.hpp"

#include <QDialog>
#include <QList>
#include <QPlainTextEdit>
#include <QString>

class QCheckBox;
class QCompleter;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QToolButton;
class QWidget;

namespace EquationPalette {

struct Item {
    QString name;  // tooltip, "Fraction"
    QString latex; // "\\frac{□}{□}"
    QString icon = QString(); // LaTeX drawn on the button, if not `latex`
};
struct Group {
    QString title;
    QList<Item> items;
};
const QList<Group> &groups();

// Every command offered while typing, sorted: "frac" …
const QStringList &commands();
// What choosing it inserts: "\\frac{□}{□}", "\\alpha ".
QString templateFor(const QString &command);

} // namespace EquationPalette

// The LaTeX field.
class EquationEdit : public QPlainTextEdit
{
    Q_OBJECT
public:
    static constexpr QChar kSlot{0x25A1}; // □

    explicit EquationEdit(QWidget *parent = nullptr);

    // Replaces the selection. Selected text (other than a □) goes into the
    // template's first □. One undo step.
    void insertTemplate(const QString &latex);
    // Selects the next / previous □, wrapping around. False if there is none.
    bool selectSlot(bool forward);
    QCompleter *completer() const { return m_completer; }

signals:
    void submitted(); // Ctrl+Enter

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    QString commandBeforeCaret() const; // "al" for "\al|"
    void updateCompleter();
    void complete(const QString &command);
    bool handleBracket(const QString &typed);

    QCompleter *m_completer = nullptr;
};

class EquationDialog : public QDialog
{
    Q_OBJECT
public:
    explicit EquationDialog(const ThemeColors &colors, QWidget *parent = nullptr);

    void setLatex(const QString &latex);
    QString latex() const; // normalized
    void setPointSize(qreal pt);
    qreal pointSize() const;
    // On a line of its own, or in the text; the preview shows it that way.
    void setStyle(Equation::Style style);
    Equation::Style style() const;
    // Only an equation on a line of its own can have a number.
    void setNumber(const Equations::Number &number);
    Equations::Number number() const;
    // Changing an equation that is in the document, rather than adding one.
    void setEditing();
    // A Markdown document stores only the LaTeX: no size, and the number is a
    // \tag{} in the text.
    void setMarkdown();

    EquationEdit *edit() const { return m_edit; }
    QPushButton *insertButton() const { return m_insert; }
    QString message() const;
    QToolButton *buttonFor(const QString &latex) const; // tests

public slots:
    void accept() override;
    void reject() override; // asks before throwing away what was typed

private:
    class Preview;
    QWidget *buildPalette(const ThemeColors &colors);
    void refresh();

    EquationEdit *m_edit = nullptr;
    Preview *m_preview = nullptr;
    QLabel *m_message = nullptr;
    QLabel *m_sizeLabel = nullptr;
    QDoubleSpinBox *m_size = nullptr;
    QRadioButton *m_ownLine = nullptr;
    QRadioButton *m_inText = nullptr;
    QCheckBox *m_numbered = nullptr;
    QLineEdit *m_number = nullptr;
    QPushButton *m_insert = nullptr;
    QString m_initial;
    bool m_editing = false;
};
