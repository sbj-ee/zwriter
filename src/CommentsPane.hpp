#pragma once

#include "Theme.hpp"

#include <QKeySequence>
#include <QPointer>
#include <QString>
#include <optional>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTextDocument;
class QTextEdit;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

// The comments pane (1.29.0): every comment of the document beside the page,
// in document order, each thread's replies under it. Click a comment to select
// its anchor in the page; edit its text, reply, resolve / reopen or delete it
// below the list. ODT documents only. The list is rebuilt about 300 ms after
// the last edit (and right away after a change made here).
class CommentsPane : public QWidget
{
    Q_OBJECT
public:
    static constexpr int kDebounceMs = 300;

    explicit CommentsPane(QWidget *parent = nullptr);
    QSize sizeHint() const override;

    void attachEditor(QTextEdit *editor);
    void applyTheme(const ThemeColors &colors);
    // How many times styleInputs() ran (tests: restyling must stay bounded).
    int styleInputsCalls() const { return m_styleInputsCalls; }
    // The comment text box and the Reply field, styled from the app theme
    // (1.29.1): for tests.
    QColor inputBackground() const;
    QColor inputTextColor() const;
    QColor placeholderColor() const;
    void scheduleRebuild();
    void rebuildNow();

    // What the buttons do, for the window and the tests. Each acts on the
    // selected comment and returns false when there is none.
    bool selectComment(const QString &name);
    QString currentName() const;
    bool editCurrent(const QString &text);
    QString replyToCurrent(const QString &text);
    bool toggleResolvedCurrent();
    bool deleteCurrent();
    int commentCount() const;
    // Puts the keyboard focus in the text box (after Insert > Comment).
    void focusText();
    // Writes the text box into the comment it was loaded from, if the user
    // changed it since. Call before saving, closing, opening and the like.
    // Returns true when a comment was changed.
    bool commitPending();
    // Forgets the text box (a different document was loaded): nothing is written.
    void resetBox();
    bool boxIsDirty() const { return m_boxDirty; }
    QString boxComment() const { return m_boxName; }

    QTreeWidget *tree() const { return m_tree; }
    QPlainTextEdit *textEdit() const { return m_text; }
    QLineEdit *replyEdit() const { return m_reply; }
    QPushButton *resolveButton() const { return m_resolve; }
    QLabel *emptyLabel() const { return m_empty; }

    // The author written into new comments and replies: the Preferences
    // field, else the OS user's full name, else the login name.
    static QString authorSettingsKey(); // "comments/author"
    static QString defaultAuthor();
    static QString author();
    static void setAuthor(const QString &name); // empty: back to the default
    // Insert > Comment: Ctrl+Alt+M (Linux, Windows). On macOS Cmd+Option+M is
    // the system's Minimize All, so the Mac gets Cmd+Option+A, Word's key.
    static QKeySequence insertShortcut(bool mac);
    static QKeySequence insertShortcut();
    static QString insertShortcutText(bool mac); // "Ctrl+Alt+M" / "Cmd+Option+A"
    static QString insertShortcutText();
    // View > Show Comments (default on): the pane and the highlight.
    static QString showSettingsKey();
    static bool loadShowSetting();
    static void saveShowSetting(bool show);

signals:
    // A comment was clicked: its anchor (document positions) was selected.
    void commentActivated(int start, int end);
    // A comment was edited, replied to, resolved or deleted here.
    void commentsChanged();
    // The list was refreshed; count = comments and replies listed.
    void rebuilt(int count);
    // The selected comment changed (empty: none). Its anchor is highlighted
    // more strongly in the page.
    void currentCommentChanged(const QString &name);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void fill();
    void loadBox();
    void styleInputs();
    void updateButtons();
    void activate(QTreeWidgetItem *item);
    void afterChange(const QString &select);

    QTextEdit *m_editor = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_empty = nullptr;
    QTreeWidget *m_tree = nullptr;
    QPlainTextEdit *m_text = nullptr;
    QPushButton *m_save = nullptr;
    QLineEdit *m_reply = nullptr;
    QPushButton *m_replyButton = nullptr;
    QPushButton *m_resolve = nullptr;
    QPushButton *m_delete = nullptr;
    QTimer *m_debounce = nullptr;
    std::optional<ThemeColors> m_theme; // last app theme (the input fields follow it)
    bool m_stylingInputs = false;  // styleInputs() is running (no re-entry)
    bool m_restyleQueued = false;  // a deferred styleInputs() is queued
    int m_styleInputsCalls = 0;    // test counter
    // The text box belongs to one comment of one document, as loaded.
    QPointer<QTextDocument> m_boxDoc;
    QString m_boxName;
    QString m_boxBaseline; // the comment's text when the box was loaded
    int m_boxGeneration = 0;
    bool m_boxDirty = false;   // the user typed since it was loaded
    bool m_loadingBox = false;
};
