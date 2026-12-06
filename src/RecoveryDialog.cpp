#include "RecoveryDialog.hpp"

#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

RecoveryDialog::RecoveryDialog(const std::vector<Recovery::Orphan> &orphans, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Recover Unsaved Changes"));
    setObjectName(QStringLiteral("recoveryDialog"));

    auto *layout = new QVBoxLayout(this);
    auto *title = new QLabel(QStringLiteral("<b>zwriter didn’t close properly</b>"), this);
    layout->addWidget(title);
    auto *text = new QLabel(orphans.size() == 1
                                ? QStringLiteral("Unsaved changes were kept for this document:")
                                : QStringLiteral("Unsaved changes were kept for these documents:"),
                            this);
    layout->addWidget(text);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("recoveryList"));
    for (const Recovery::Orphan &o : orphans) {
        auto *item = new QListWidgetItem(
            QStringLiteral("%1 — %2").arg(o.manifest.displayName(), describe(o.manifest)), m_list);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setToolTip(o.manifest.originalPath.isEmpty()
                             ? QStringLiteral("A document that was never saved")
                             : QDir::toNativeSeparators(o.manifest.originalPath));
    }
    m_list->setMinimumWidth(460);
    m_list->setMaximumHeight(qMin(240, 28 + int(orphans.size()) * m_list->sizeHintForRow(0)));
    layout->addWidget(m_list);

    auto *note = new QLabel(QStringLiteral("Restored documents open with their changes unsaved; your files "
                                           "have not been changed."),
                            this);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto *buttons = new QDialogButtonBox(this);
    QPushButton *restore = buttons->addButton(QStringLiteral("&Restore"), QDialogButtonBox::AcceptRole);
    QPushButton *discard = buttons->addButton(QStringLiteral("&Discard…"), QDialogButtonBox::DestructiveRole);
    QPushButton *later = buttons->addButton(QStringLiteral("Decide &Later"), QDialogButtonBox::RejectRole);
    restore->setObjectName(QStringLiteral("recoveryRestore"));
    discard->setObjectName(QStringLiteral("recoveryDiscard"));
    later->setObjectName(QStringLiteral("recoveryLater"));
    restore->setDefault(true);
    m_actionButtons = {restore, discard};
    layout->addWidget(buttons);

    connect(restore, &QPushButton::clicked, this, [this]() { choose(Choice::Restore); });
    connect(discard, &QPushButton::clicked, this, [this]() {
        const int n = int(checkedRows().size());
        QMessageBox box(QMessageBox::Warning, QStringLiteral("Discard Unsaved Changes"),
                        n == 1 ? QStringLiteral("Discard the unsaved changes to 1 document?")
                               : QStringLiteral("Discard the unsaved changes to %1 documents?").arg(n),
                        QMessageBox::NoButton, this);
        box.setInformativeText(QStringLiteral("This can’t be undone."));
        QPushButton *yes = box.addButton(QStringLiteral("Discard"), QMessageBox::DestructiveRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == yes) {
            choose(Choice::Discard);
        }
    });
    connect(later, &QPushButton::clicked, this, [this]() { choose(Choice::Later); });
    connect(m_list, &QListWidget::itemChanged, this, [this]() { updateButtons(); });
    updateButtons();
}

QList<int> RecoveryDialog::checkedRows() const
{
    QList<int> rows;
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->checkState() == Qt::Checked) {
            rows << i;
        }
    }
    return rows;
}

void RecoveryDialog::setRowChecked(int row, bool checked)
{
    if (QListWidgetItem *item = m_list->item(row)) {
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    }
}

void RecoveryDialog::choose(Choice choice)
{
    m_choice = choice;
    if (choice == Choice::Later) {
        reject();
    } else {
        accept();
    }
}

QString RecoveryDialog::describe(const Recovery::Manifest &m)
{
    const QLocale locale;
    const QDateTime when = m.writtenAt.toLocalTime();
    const QDate today = QDate::currentDate();
    QString day;
    if (when.date() == today) {
        day = QStringLiteral("today");
    } else if (when.date() == today.addDays(-1)) {
        day = QStringLiteral("yesterday");
    } else {
        day = locale.toString(when.date(), QLocale::ShortFormat);
    }
    return QStringLiteral("%1 word%2, kept %3 %4")
        .arg(locale.toString(m.words))
        .arg(m.words == 1 ? QString() : QStringLiteral("s"))
        .arg(locale.toString(when.time(), QStringLiteral("HH:mm")), day);
}

void RecoveryDialog::updateButtons()
{
    const bool any = !checkedRows().isEmpty();
    for (QPushButton *b : m_actionButtons) {
        b->setEnabled(any);
    }
}
