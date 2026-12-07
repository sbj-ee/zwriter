#include "CommentsPane.hpp"

#include "Annotations.hpp"

#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScopedValueRollback>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#ifdef Q_OS_UNIX
#include <pwd.h>
#include <unistd.h>
#endif

namespace {
constexpr int NameRole = Qt::UserRole + 1;
constexpr int ResolvedRole = Qt::UserRole + 2;
constexpr auto kAuthorKey = "comments/author";

QString shortDate(const QString &odfDate)
{
    QString d = odfDate;
    d.replace(QLatin1Char('T'), QLatin1Char(' '));
    const int dot = d.indexOf(QLatin1Char('.'));
    if (dot > 0) {
        d.truncate(dot);
    }
    if (d.size() > 16) {
        d.truncate(16); // yyyy-MM-dd HH:mm
    }
    return d;
}
QString labelFor(const Annotations::Data &d)
{
    QString head = d.creator.isEmpty() ? QStringLiteral("Unknown author") : d.creator;
    if (!d.date.isEmpty()) {
        head += QStringLiteral(" · ") + shortDate(d.date);
    }
    if (d.resolved) {
        head += QStringLiteral(" · ✓ Resolved");
    }
    return head + QLatin1Char('\n') + (d.text.isEmpty() ? QStringLiteral("(empty)") : d.text);
}
} // namespace

CommentsPane::CommentsPane(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("commentsPane"));
    setAttribute(Qt::WA_StyledBackground, true);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(4);
    m_title = new QLabel(QStringLiteral("COMMENTS"), this);
    m_title->setObjectName(QStringLiteral("commentsTitle"));
    lay->addWidget(m_title);
    m_empty = new QLabel(QStringLiteral("No comments.\n\nSelect some text and choose Insert → Comment (%1).")
                             .arg(insertShortcutText()),
                         this);
    m_empty->setObjectName(QStringLiteral("commentsEmpty"));
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_empty->setContentsMargins(8, 4, 8, 4);
    lay->addWidget(m_empty);
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("commentsTree"));
    m_tree->setHeaderHidden(true);
    m_tree->setColumnCount(1);
    m_tree->setRootIsDecorated(false);
    m_tree->setIndentation(14);
    m_tree->setWordWrap(true);
    m_tree->setUniformRowHeights(false);
    m_tree->setTextElideMode(Qt::ElideNone);
    m_tree->header()->setSectionResizeMode(QHeaderView::Stretch);
    lay->addWidget(m_tree, 1);

    m_text = new QPlainTextEdit(this);
    m_text->setObjectName(QStringLiteral("commentsText"));
    m_text->setPlaceholderText(QStringLiteral("Comment text"));
    m_text->setMaximumHeight(90);
    lay->addWidget(m_text);
    auto *row1 = new QHBoxLayout;
    m_save = new QPushButton(QStringLiteral("Save Text"), this);
    m_save->setObjectName(QStringLiteral("commentsSave"));
    m_resolve = new QPushButton(QStringLiteral("Resolve"), this);
    m_resolve->setObjectName(QStringLiteral("commentsResolve"));
    m_delete = new QPushButton(QStringLiteral("Delete"), this);
    m_delete->setObjectName(QStringLiteral("commentsDelete"));
    row1->addWidget(m_save);
    row1->addWidget(m_resolve);
    row1->addWidget(m_delete);
    lay->addLayout(row1);
    auto *row2 = new QHBoxLayout;
    m_reply = new QLineEdit(this);
    m_reply->setObjectName(QStringLiteral("commentsReply"));
    m_reply->setPlaceholderText(QStringLiteral("Reply…"));
    m_replyButton = new QPushButton(QStringLiteral("Reply"), this);
    m_replyButton->setObjectName(QStringLiteral("commentsReplyButton"));
    row2->addWidget(m_reply, 1);
    row2->addWidget(m_replyButton);
    lay->addLayout(row2);

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(kDebounceMs);
    connect(m_debounce, &QTimer::timeout, this, &CommentsPane::rebuildNow);
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *it) { activate(it); });
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) { activate(it); });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this]() {
        commitPending(); // typed into the box of the comment we are leaving
        loadBox();
        updateButtons();
        emit currentCommentChanged(currentName());
    });
    connect(m_text, &QPlainTextEdit::textChanged, this, [this]() {
        if (!m_loadingBox && !m_boxName.isEmpty()) {
            m_boxDirty = true;
        }
    });
    m_text->installEventFilter(this);
    connect(m_save, &QPushButton::clicked, this, [this]() { editCurrent(m_text->toPlainText()); });
    connect(m_resolve, &QPushButton::clicked, this, [this]() { toggleResolvedCurrent(); });
    connect(m_delete, &QPushButton::clicked, this, [this]() { deleteCurrent(); });
    auto reply = [this]() {
        if (!m_reply->text().trimmed().isEmpty() && !replyToCurrent(m_reply->text()).isEmpty()) {
            m_reply->clear();
        }
    };
    connect(m_replyButton, &QPushButton::clicked, this, reply);
    connect(m_reply, &QLineEdit::returnPressed, this, reply);
    updateButtons();
    fill();
}

bool CommentsPane::eventFilter(QObject *watched, QEvent *event)
{
    // Leaving the text box keeps what was typed (as Save Text would), but only
    // if the user typed, and only into the comment the box was loaded from.
    if (watched == m_text && event->type() == QEvent::FocusOut) {
        commitPending();
    }
    return QWidget::eventFilter(watched, event);
}

void CommentsPane::resetBox()
{
    m_loadingBox = true;
    m_text->clear();
    m_loadingBox = false;
    m_boxDoc = nullptr;
    m_boxName.clear();
    m_boxBaseline.clear();
    m_boxDirty = false;
}

// Fill the text box from the current item, and remember what it belongs to.
void CommentsPane::loadBox()
{
    const QString name = currentName();
    m_loadingBox = true;
    m_boxDirty = false;
    m_boxName.clear();
    m_boxDoc = nullptr;
    m_boxBaseline.clear();
    QString text;
    if (!name.isEmpty() && m_editor) {
        for (const Annotations::Data &d : Annotations::all(m_editor->document())) {
            if (d.name == name) {
                text = d.text;
                m_boxName = name;
                m_boxDoc = m_editor->document();
                m_boxBaseline = d.text;
                m_boxGeneration = Annotations::generation(m_editor->document());
                break;
            }
        }
    }
    if (m_text->toPlainText() != text) {
        m_text->setPlainText(text);
    }
    m_loadingBox = false;
}

bool CommentsPane::commitPending()
{
    if (!m_boxDirty) {
        return false;
    }
    m_boxDirty = false;
    QTextDocument *doc = m_boxDoc;
    if (!doc || !m_editor || m_editor->document() != doc || m_boxName.isEmpty()
        || Annotations::generation(doc) != m_boxGeneration) {
        return false; // another document now: never write into it
    }
    const QString text = m_text->toPlainText();
    for (const Annotations::Data &d : Annotations::all(doc)) {
        if (d.name != m_boxName) {
            continue;
        }
        if (d.text != m_boxBaseline || d.text == text) {
            return false; // changed elsewhere meanwhile, or nothing new
        }
        if (!Annotations::setCommentText(doc, m_boxName, text)) {
            return false;
        }
        m_boxBaseline = text;
        // Refresh that entry's label in place (the list is not rebuilt here).
        QTreeWidgetItemIterator it(m_tree);
        while (*it) {
            if ((*it)->data(0, NameRole).toString() == m_boxName) {
                Annotations::Data nd = d;
                nd.text = text;
                (*it)->setText(0, labelFor(nd));
                (*it)->setToolTip(0, labelFor(nd));
                break;
            }
            ++it;
        }
        emit commentsChanged();
        return true;
    }
    return false;
}

void CommentsPane::focusText()
{
    m_text->setFocus();
}

QSize CommentsPane::sizeHint() const
{
    return QSize(260, 400);
}

void CommentsPane::attachEditor(QTextEdit *editor)
{
    if (m_editor == editor) {
        return;
    }
    if (m_editor) {
        disconnect(m_editor, nullptr, this, nullptr);
    }
    m_editor = editor;
    if (m_editor) {
        connect(m_editor, &QTextEdit::textChanged, this, &CommentsPane::scheduleRebuild);
    }
    rebuildNow();
}

void CommentsPane::applyTheme(const ThemeColors &c)
{
    setStyleSheet(QStringLiteral(
        "#commentsPane { background-color: %1; }"
        "#commentsTitle { background-color: %1; color: %2; font-size: 9pt; font-weight: 600; padding: 8px 7px 6px 7px; }"
        "#commentsEmpty { background-color: %1; color: %3; font-size: 9pt; }"
        "QTreeWidget#commentsTree { background-color: %1; color: %2; border: none; outline: 0; font-size: 10pt;"
        " selection-background-color: %5; selection-color: %6; }"
        "QTreeWidget#commentsTree::item { padding: 4px 2px; }"
        "QTreeWidget#commentsTree::item:hover { background-color: %4; }"
        "QTreeWidget#commentsTree::item:selected { background-color: %5; color: %6; }")
                      .arg(c.barBg.name(), c.fg.name(), c.muted.name(), c.hover.name(), c.accentSoft.name(),
                           c.accentFg.name()));
    m_theme = c;
    styleInputs();
}

// The comment text box and the Reply field (1.29.1). Left alone they take the
// colours of the platform style, which on macOS can be the system's dark
// appearance while zwriter shows its light theme (black fields, a placeholder
// that is hard to read). Give them the app theme's input colours, from the
// theme palette: Base = input background, Text = ink, PlaceholderText = the
// muted ink (readable on both). Also set as a stylesheet scoped to the two
// fields, because a stylesheet wins over a palette on platforms whose style
// paints the field itself.
void CommentsPane::styleInputs()
{
    ++m_styleInputsCalls;
    if (!m_theme || m_stylingInputs) {
        return;
    }
    const QScopedValueRollback<bool> guard(m_stylingInputs, true);
    const ThemeColors &c = *m_theme;
    for (QWidget *w : {static_cast<QWidget *>(m_text), static_cast<QWidget *>(m_reply)}) {
        QPalette pal = w->palette();
        for (const QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            pal.setColor(g, QPalette::Base, c.inputBg);
            pal.setColor(g, QPalette::Text, g == QPalette::Disabled ? c.muted : c.fg);
            pal.setColor(g, QPalette::PlaceholderText, c.muted);
        }
        // Only when different, so restyling cannot cause another palette change.
        if (w->palette() != pal) {
            w->setPalette(pal);
        }
        if (auto *plain = qobject_cast<QPlainTextEdit *>(w)) {
            if (plain->viewport()->palette() != pal) {
                plain->viewport()->setPalette(pal);
            }
        }
    }
    const QString css = QStringLiteral(
        "QPlainTextEdit#commentsText, QLineEdit#commentsReply {"
        " background-color: %1; color: %2; border: 1px solid %3; border-radius: 4px; padding: 3px 6px;"
        " placeholder-text-color: %4; selection-background-color: %5; selection-color: %6; }"
        "QPlainTextEdit#commentsText:disabled, QLineEdit#commentsReply:disabled {"
        " background-color: %1; color: %4; placeholder-text-color: %4; }"
        "QPushButton#commentsSave, QPushButton#commentsResolve, QPushButton#commentsDelete,"
        " QPushButton#commentsReplyButton {"
        " background-color: %1; color: %2; border: 1px solid %3; border-radius: 4px; padding: 3px 8px; }"
        "QPushButton#commentsSave:hover, QPushButton#commentsResolve:hover, QPushButton#commentsDelete:hover,"
        " QPushButton#commentsReplyButton:hover { background-color: %7; }"
        "QPushButton#commentsSave:disabled, QPushButton#commentsResolve:disabled, QPushButton#commentsDelete:disabled,"
        " QPushButton#commentsReplyButton:disabled { color: %4; }")
                            .arg(c.inputBg.name(), c.fg.name(), c.border.name(), c.muted.name(), c.accentSoft.name(),
                                 c.accentFg.name(), c.hover.name());
    for (QWidget *w : {static_cast<QWidget *>(m_text), static_cast<QWidget *>(m_reply), static_cast<QWidget *>(m_save),
                       static_cast<QWidget *>(m_resolve), static_cast<QWidget *>(m_delete),
                       static_cast<QWidget *>(m_replyButton)}) {
        if (w->styleSheet() != css) {
            w->setStyleSheet(css);
        }
    }
}

QColor CommentsPane::inputBackground() const
{
    return m_text->palette().color(QPalette::Base);
}

QColor CommentsPane::inputTextColor() const
{
    return m_text->palette().color(QPalette::Active, QPalette::Text);
}

QColor CommentsPane::placeholderColor() const
{
    return m_text->palette().color(QPalette::PlaceholderText);
}

void CommentsPane::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    // The system switched between light and dark: put the app theme's colours
    // back on the fields (the platform may have replaced the palette).
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange
        || event->type() == QEvent::StyleChange || event->type() == QEvent::ThemeChange) {
        // After Qt has passed the new palette on to the children. One queued
        // call at a time, and never while styleInputs() itself is running, so a
        // change caused by restyling cannot loop.
        if (!m_restyleQueued && !m_stylingInputs) {
            m_restyleQueued = true;
            QTimer::singleShot(0, this, [this]() {
                m_restyleQueued = false;
                styleInputs();
            });
        }
    }
}

void CommentsPane::scheduleRebuild()
{
    m_debounce->start();
}

void CommentsPane::rebuildNow()
{
    m_debounce->stop();
    fill();
}

void CommentsPane::fill()
{
    commitPending(); // typed text is kept before the list is rebuilt
    const QString keep = currentName();
    const int scroll = m_tree->verticalScrollBar()->value();
    m_tree->clear();
    const QList<Annotations::Data> anns =
        m_editor ? Annotations::all(m_editor->document()) : QList<Annotations::Data>();
    QTreeWidgetItem *thread = nullptr;
    QTreeWidgetItem *select = nullptr;
    for (const Annotations::Data &d : anns) {
        const QString label = labelFor(d);
        QTreeWidgetItem *item = (d.isReply && thread) ? new QTreeWidgetItem(thread) : new QTreeWidgetItem(m_tree);
        if (!d.isReply) {
            thread = item;
        }
        item->setText(0, label);
        item->setToolTip(0, label);
        item->setData(0, NameRole, d.name);
        item->setData(0, ResolvedRole, d.resolved);
        if (d.resolved) {
            item->setForeground(0, palette().color(QPalette::Disabled, QPalette::Text));
        }
        if (d.name == keep) {
            select = item;
        }
    }
    m_tree->expandAll();
    const bool any = !anns.isEmpty();
    m_empty->setVisible(!any);
    m_tree->setVisible(any);
    if (select) {
        m_tree->setCurrentItem(select);
    }
    m_tree->verticalScrollBar()->setValue(scroll);
    loadBox(); // the box always matches the selection after a rebuild
    updateButtons();
    emit currentCommentChanged(currentName());
    emit rebuilt(int(anns.size()));
}

int CommentsPane::commentCount() const
{
    int n = 0;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        n += 1 + m_tree->topLevelItem(i)->childCount();
    }
    return n;
}

QString CommentsPane::currentName() const
{
    const QTreeWidgetItem *it = m_tree ? m_tree->currentItem() : nullptr;
    return it ? it->data(0, NameRole).toString() : QString();
}

bool CommentsPane::selectComment(const QString &name)
{
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if ((*it)->data(0, NameRole).toString() == name) {
            m_tree->setCurrentItem(*it);
            activate(*it);
            return true;
        }
        ++it;
    }
    return false;
}

void CommentsPane::activate(QTreeWidgetItem *item)
{
    if (!item || !m_editor) {
        return;
    }
    const QString name = item->data(0, NameRole).toString();
    for (const Annotations::Data &d : Annotations::all(m_editor->document())) {
        if (d.name != name) {
            continue;
        }
        if (d.anchorStart >= 0) {
            QTextCursor c(m_editor->document());
            c.setPosition(d.anchorStart);
            c.setPosition(qMax(d.anchorStart, d.anchorEnd), QTextCursor::KeepAnchor);
            m_editor->setTextCursor(c);
            m_editor->ensureCursorVisible();
            emit commentActivated(d.anchorStart, d.anchorEnd);
        }
        break;
    }
    updateButtons();
}

void CommentsPane::updateButtons()
{
    const QTreeWidgetItem *it = m_tree->currentItem();
    const bool on = it != nullptr;
    for (QWidget *w : {static_cast<QWidget *>(m_save), static_cast<QWidget *>(m_resolve), static_cast<QWidget *>(m_delete),
                       static_cast<QWidget *>(m_reply), static_cast<QWidget *>(m_replyButton),
                       static_cast<QWidget *>(m_text)}) {
        w->setEnabled(on);
    }
    m_resolve->setText(on && it->data(0, ResolvedRole).toBool() ? QStringLiteral("Reopen") : QStringLiteral("Resolve"));
}

void CommentsPane::afterChange(const QString &select)
{
    fill();
    if (!select.isEmpty()) {
        QTreeWidgetItemIterator it(m_tree);
        while (*it) {
            if ((*it)->data(0, NameRole).toString() == select) {
                m_tree->setCurrentItem(*it);
                break;
            }
            ++it;
        }
    }
    loadBox();
    updateButtons();
    if (m_editor) {
        m_editor->viewport()->update();
    }
    emit commentsChanged();
}

bool CommentsPane::editCurrent(const QString &text)
{
    const QString name = currentName();
    if (name.isEmpty() || !m_editor || !Annotations::setCommentText(m_editor->document(), name, text)) {
        return false;
    }
    afterChange(name);
    return true;
}

QString CommentsPane::replyToCurrent(const QString &text)
{
    const QString name = currentName();
    if (name.isEmpty() || !m_editor) {
        return QString();
    }
    const QString reply = Annotations::addReply(m_editor->document(), name, author(), text.trimmed());
    if (!reply.isEmpty()) {
        afterChange(reply);
    }
    return reply;
}

bool CommentsPane::toggleResolvedCurrent()
{
    const QTreeWidgetItem *it = m_tree->currentItem();
    if (!it || !m_editor) {
        return false;
    }
    const QString name = it->data(0, NameRole).toString();
    if (!Annotations::setResolved(m_editor->document(), name, !it->data(0, ResolvedRole).toBool())) {
        return false;
    }
    afterChange(name);
    return true;
}

bool CommentsPane::deleteCurrent()
{
    const QString name = currentName();
    if (name.isEmpty() || !m_editor || !Annotations::removeComment(m_editor->document(), name)) {
        return false;
    }
    afterChange(QString());
    return true;
}

QString CommentsPane::defaultAuthor()
{
#ifdef Q_OS_UNIX
    if (const passwd *pw = ::getpwuid(::getuid())) {
        const QString gecos = QString::fromLocal8Bit(pw->pw_gecos ? pw->pw_gecos : "").section(QLatin1Char(','), 0, 0).trimmed();
        if (!gecos.isEmpty()) {
            return gecos;
        }
        const QString login = QString::fromLocal8Bit(pw->pw_name ? pw->pw_name : "");
        if (!login.isEmpty()) {
            return login;
        }
    }
#endif
    const QString user = qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME"));
    return user.isEmpty() ? QStringLiteral("Unknown author") : user;
}

QString CommentsPane::authorSettingsKey()
{
    return QString::fromLatin1(kAuthorKey);
}

QString CommentsPane::author()
{
    const QString set = QSettings().value(QString::fromLatin1(kAuthorKey)).toString().trimmed();
    return set.isEmpty() ? defaultAuthor() : set;
}

void CommentsPane::setAuthor(const QString &name)
{
    QSettings s;
    if (name.trimmed().isEmpty()) {
        s.remove(QString::fromLatin1(kAuthorKey));
    } else {
        s.setValue(QString::fromLatin1(kAuthorKey), name.trimmed());
    }
}

QKeySequence CommentsPane::insertShortcut(bool mac)
{
    // Qt maps Ctrl to Cmd and Alt to Option on macOS.
    return QKeySequence(Qt::CTRL | Qt::ALT | (mac ? Qt::Key_A : Qt::Key_M));
}

QKeySequence CommentsPane::insertShortcut()
{
#ifdef Q_OS_MACOS
    return insertShortcut(true);
#else
    return insertShortcut(false);
#endif
}

QString CommentsPane::insertShortcutText(bool mac)
{
    return mac ? QStringLiteral("Cmd+Option+A") : QStringLiteral("Ctrl+Alt+M");
}

QString CommentsPane::insertShortcutText()
{
#ifdef Q_OS_MACOS
    return insertShortcutText(true);
#else
    return insertShortcutText(false);
#endif
}

QString CommentsPane::showSettingsKey()
{
    return QStringLiteral("view/showComments");
}

bool CommentsPane::loadShowSetting()
{
    return QSettings().value(showSettingsKey(), true).toBool();
}

void CommentsPane::saveShowSetting(bool show)
{
    QSettings().setValue(showSettingsKey(), show);
}
