#include "PreferencesDialog.hpp"

#include "CommentsPane.hpp"

#include <QAction>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {

QString libraryPathText(const QString &path)
{
    if (path.isEmpty()) {
        return QStringLiteral("No library folder chosen");
    }
    return QDir::toNativeSeparators(path);
}

} // namespace

QCheckBox *PreferencesDialog::bind(QAction *action, const QString &fallbackText, QWidget *parent)
{
    auto *box = new QCheckBox(parent);
    if (!action) {
        box->setText(fallbackText);
        box->setEnabled(false);
        return box;
    }
    // The action's own label, without its mnemonic marker ("&&" is a real &).
    QString text = action->text();
    const int tab = text.indexOf(QLatin1Char('\t'));
    if (tab >= 0) {
        text.truncate(tab);
    }
    QString label;
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('&')) {
            if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('&')) {
                label += QLatin1Char('&');
                ++i;
            }
            continue;
        }
        label += text.at(i);
    }
    box->setText(label);
    // Same as clicking the old View menu item: the action toggles and its
    // handler runs (live state + the existing QSettings key).
    QObject::connect(box, &QCheckBox::clicked, action, [action](bool on) {
        if (action->isEnabled() && action->isChecked() != on) {
            action->trigger();
        }
    });
    QObject::connect(action, &QAction::changed, box, [action, box]() {
        const QSignalBlocker b(box);
        box->setChecked(action->isChecked());
        box->setEnabled(action->isEnabled());
        box->setToolTip(action->toolTip());
    });
    return box;
}

PreferencesDialog::PreferencesDialog(const Actions &actions, const QString &libraryPath, QWidget *parent)
    : QDialog(parent)
    , m_actions(actions)
{
    setObjectName(QStringLiteral("preferencesDialog"));
    setWindowTitle(QStringLiteral("Preferences"));

    auto *outer = new QVBoxLayout(this);

    auto *typing = new QGroupBox(QStringLiteral("Typing && Proofing"), this);
    typing->setObjectName(QStringLiteral("prefTypingGroup"));
    auto *typingLayout = new QVBoxLayout(typing);
    m_symbolAutocomplete = bind(m_actions.symbolAutocomplete, QStringLiteral("Symbol Autocomplete"), typing);
    m_symbolAutocomplete->setObjectName(QStringLiteral("prefSymbolAutocomplete"));
    m_mathReplace = bind(m_actions.mathReplace, QStringLiteral("Math Auto-Replace"), typing);
    m_mathReplace->setObjectName(QStringLiteral("prefMathReplace"));
    m_spellCheck = bind(m_actions.spellCheck, QStringLiteral("Spell Check"), typing);
    m_spellCheck->setObjectName(QStringLiteral("prefSpellCheck"));
    m_smartQuotes = bind(m_actions.smartQuotes, QStringLiteral("Smart Quotes & Dashes"), typing);
    m_smartQuotes->setObjectName(QStringLiteral("prefSmartQuotes"));
    for (QCheckBox *b : {m_symbolAutocomplete, m_mathReplace, m_spellCheck, m_smartQuotes}) {
        typingLayout->addWidget(b);
    }
    outer->addWidget(typing);

    auto *behavior = new QGroupBox(QStringLiteral("App Behavior"), this);
    behavior->setObjectName(QStringLiteral("prefBehaviorGroup"));
    auto *behaviorLayout = new QVBoxLayout(behavior);
    m_restoreCursor = bind(m_actions.restoreCursor, QStringLiteral("Restore Cursor Position"), behavior);
    m_restoreCursor->setObjectName(QStringLiteral("prefRestoreCursor"));
    m_keySounds = bind(m_actions.keySounds, QStringLiteral("Typewriter Key Sounds"), behavior);
    m_keySounds->setObjectName(QStringLiteral("prefKeySounds"));
    behaviorLayout->addWidget(m_restoreCursor);
    behaviorLayout->addWidget(m_keySounds);
    auto *folderRow = new QHBoxLayout;
    auto *folderLabel = new QLabel(QStringLiteral("Library folder:"), behavior);
    m_libraryPath = new QLabel(behavior);
    m_libraryPath->setObjectName(QStringLiteral("prefLibraryPath"));
    m_libraryPath->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_chooseLibrary = new QPushButton(behavior);
    m_chooseLibrary->setObjectName(QStringLiteral("prefChooseLibraryFolder"));
    if (m_actions.chooseLibraryFolder) {
        QString t = m_actions.chooseLibraryFolder->text();
        t.remove(QLatin1Char('&'));
        m_chooseLibrary->setText(t);
        connect(m_chooseLibrary, &QPushButton::clicked, m_actions.chooseLibraryFolder, &QAction::trigger);
    } else {
        m_chooseLibrary->setText(QStringLiteral("Choose Library Folder…"));
        m_chooseLibrary->setEnabled(false);
    }
    folderRow->addWidget(folderLabel);
    folderRow->addWidget(m_libraryPath, 1);
    folderRow->addWidget(m_chooseLibrary);
    behaviorLayout->addLayout(folderRow);
    outer->addWidget(behavior);

    auto *comments = new QGroupBox(QStringLiteral("Comments"), this);
    comments->setObjectName(QStringLiteral("prefCommentsGroup"));
    auto *form = new QFormLayout(comments);
    m_author = new QLineEdit(comments);
    m_author->setObjectName(QStringLiteral("prefCommentAuthor"));
    m_author->setPlaceholderText(CommentsPane::defaultAuthor());
    m_author->setText(QSettings().value(CommentsPane::authorSettingsKey()).toString());
    form->addRow(QStringLiteral("Comment author:"), m_author);
    auto *hint = new QLabel(QStringLiteral("Written into new comments and replies. Leave empty to use your account name (%1).")
                                .arg(CommentsPane::defaultAuthor()),
                            comments);
    hint->setWordWrap(true);
    form->addRow(hint);
    outer->addWidget(comments);

    // Every setting here applies immediately (matching the old View menu
    // toggles and non-modal dialogs like Help / Symbol), so a single Close
    // button avoids a Cancel button that would not revert checkbox changes.
    connect(m_author, &QLineEdit::editingFinished, this, [this]() {
        CommentsPane::setAuthor(m_author->text());
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    outer->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    connect(this, &QDialog::finished, this, [this]() {
        CommentsPane::setAuthor(m_author->text());
    });

    setLibraryPath(libraryPath);
    syncFromActions();
    setMinimumWidth(420);
}

void PreferencesDialog::setLibraryPath(const QString &path)
{
    m_libraryPath->setText(libraryPathText(path));
    m_libraryPath->setToolTip(QDir::toNativeSeparators(path));
}

void PreferencesDialog::syncFromActions()
{
    const auto sync = [](QCheckBox *box, QAction *action) {
        if (!box || !action) {
            return;
        }
        const QSignalBlocker b(box);
        box->setChecked(action->isChecked());
        box->setEnabled(action->isEnabled());
        box->setToolTip(action->toolTip());
    };
    sync(m_symbolAutocomplete, m_actions.symbolAutocomplete);
    sync(m_mathReplace, m_actions.mathReplace);
    sync(m_spellCheck, m_actions.spellCheck);
    sync(m_smartQuotes, m_actions.smartQuotes);
    sync(m_restoreCursor, m_actions.restoreCursor);
    sync(m_keySounds, m_actions.keySounds);
}
