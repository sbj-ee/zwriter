#pragma once

// "zwriter didn't close properly": the copies Recovery::claimOrphans() found,
// each with a check box, and Restore / Discard / Decide Later (1.24.0).

#include "Recovery.hpp"

#include <QDialog>
#include <QList>

class QListWidget;
class QPushButton;

class RecoveryDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Choice { Later, Restore, Discard };

    RecoveryDialog(const std::vector<Recovery::Orphan> &orphans, QWidget *parent = nullptr);

    Choice choice() const { return m_choice; }
    // Indexes (into the orphans given) of the checked rows.
    QList<int> checkedRows() const;
    // Tests: tick or untick a row.
    void setRowChecked(int row, bool checked);
    // Tests: press a button without a mouse.
    void choose(Choice choice);

    // "4,123 words, kept 14:22 today"
    static QString describe(const Recovery::Manifest &m);

private:
    void updateButtons();

    QListWidget *m_list = nullptr;
    QList<QPushButton *> m_actionButtons;
    Choice m_choice = Choice::Later;
};
