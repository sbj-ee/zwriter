#pragma once

#include <QDialog>
#include <QString>

class QAction;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Edit > Preferences… (zwriter > Preferences… on macOS).
//
// Holds the settings that used to be toggles in the View menu: Symbol
// Autocomplete, Math Auto-Replace, Spell Check, Smart Quotes & Dashes
// ("Typing & Proofing"), and Restore Cursor Position, Typewriter Key Sounds,
// Choose Library Folder… ("App Behavior"), plus the comment author (1.29.0).
//
// The six toggles are the same QActions that were in the View menu. They are
// no longer shown there, but they stay on the window, so their shortcuts
// (Ctrl+Shift+K for key sounds) keep working and their handlers, settings keys
// and enabled state are unchanged. A checkbox triggers its action, exactly as
// clicking the old menu item did, so a change applies at once; the checkboxes
// follow the actions, so a shortcut pressed while the dialog is open keeps
// them in step. The comment author saves on editing finished or when the dialog closes.
class PreferencesDialog : public QDialog
{
    Q_OBJECT

public:
    struct Actions {
        QAction *symbolAutocomplete = nullptr;
        QAction *mathReplace = nullptr;
        QAction *spellCheck = nullptr;
        QAction *smartQuotes = nullptr;
        QAction *restoreCursor = nullptr;
        QAction *keySounds = nullptr;
        QAction *chooseLibraryFolder = nullptr;
    };

    PreferencesDialog(const Actions &actions, const QString &libraryPath, QWidget *parent = nullptr);

    void setLibraryPath(const QString &path);
    // Re-reads every checkbox from its action (checked, enabled, tooltip).
    void syncFromActions();

private:
    static QCheckBox *bind(QAction *action, const QString &fallbackText, QWidget *parent);

    Actions m_actions;
    QCheckBox *m_symbolAutocomplete = nullptr;
    QCheckBox *m_mathReplace = nullptr;
    QCheckBox *m_spellCheck = nullptr;
    QCheckBox *m_smartQuotes = nullptr;
    QCheckBox *m_restoreCursor = nullptr;
    QCheckBox *m_keySounds = nullptr;
    QLabel *m_libraryPath = nullptr;
    QPushButton *m_chooseLibrary = nullptr;
    QLineEdit *m_author = nullptr;
};
