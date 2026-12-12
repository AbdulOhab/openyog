/* OpenYog — the left-side Object Browser: filter box + tree
 * (connection → databases → Tables/Views/Stored Procs/Functions/Triggers/Events),
 * mirroring upstream ObjectBrowser.cpp's structure. Lazy-loads children on
 * expand; folders other than Tables arrive in later phases. */
#pragma once

#include <QColor>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QWidget>

#include <functional>

class QTimer;

class IDbConnection;
class QMenu;

/* Edit > Change Object Browser Color: persisted in OpenYog.ini
 * [UserInterface] browsercolor=#RRGGBB, same file Theme uses. An invalid
 * (default-constructed) QColor means "use the theme's own color" — no
 * override applied. */
namespace ObjectBrowserColor {
QColor load();
void save(const QColor &c);
} // namespace ObjectBrowserColor

/* Double-click behaviour on a tree node, backed by OpenYog.ini
 * [UserInterface] GetTextOnDBClick — upstream's own key (SQLyog's
 * Preferences checkbox "Paste object name in editor on double-click").
 * true  (default, upstream's 1): double-click drops the object's name
 *       into the active editor at the caret;
 * false (upstream's 0):        double-click opens a table's Table Data
 *       directly (other node kinds keep their gestures either way).
 * One shared read/write so the Edit-menu toggle and the Preferences
 * checkbox always agree with what the tree actually does. */
namespace ObjectBrowserDoubleClick {
bool pasteNameInEditor();
void setPasteNameInEditor(bool paste);
} // namespace ObjectBrowserDoubleClick

class ObjectBrowser : public QWidget
{
    Q_OBJECT
public:
    explicit ObjectBrowser(QWidget *parent = nullptr);

    void setConnectionLabel(const QString &label);
    /* PostgreSQL only: how the browser reaches a database other than the
     * one it's already connected to, for the multi-database tree below —
     * a Postgres connection can't query a sibling database at all, so
     * showing "every database" means lazily opening a side connection to
     * whichever one the user actually expands. The callback signature
     * mirrors ConnectionTab::connectionFor(): empty/primary database in,
     * m_conn back; anything else, an existing or freshly-opened side
     * connection, or nullptr with *error set. Never called for MySQL/
     * SQLite (loadDatabases() doesn't build the extra tree level there). */
    void setConnectionResolver(
        std::function<IDbConnection *(const QString &database, QString *error)> resolver);
    /* currentDb: the schema to auto-select/expand (matches defaultDb()) —
     * for MySQL/SQLite this is also the database itself. primaryDb: the
     * tab's actual connected *database* (PostgreSQL only; ignored/unused
     * for MySQL/SQLite, where there's no separate database-vs-schema
     * split) — needed so the multi-database tree knows which top-level
     * database node is "already connected" (via `conn` directly) versus
     * one that needs a side connection resolved on expand. autoDrill:
     * when currentDb matches, also select/expand it and jump straight
     * into its Tables folder (SQLyog's "show me my tables" reflex on a
     * fresh connect; a refresh of a tree already loaded keeps its own open
     * and closed nodes and drills into nothing) — pass false when the tree is already being
     * browsed and this call is just a database switch, so the top-level
     * node only reveals its own schema list instead of also diving two
     * levels deeper than an ordinary expand-arrow click would. */
    void loadDatabases(IDbConnection *conn, const QString &currentDb, const QString &primaryDb = {},
                       bool autoDrill = true);

    /* [db, table] of the currently selected table item — or of the table
     * a Columns / Indexes folder, column or index under it belongs to, as
     * upstream's GetSelectedTable() — else empty */
    QStringList currentTableInfo() const;

    /* a table's Columns / Indexes node: the folder, or one column or index
     * in it. The tree's keys and the Others menu act on the one picked,
     * as upstream routes F4 / F6 / Del by the selected node's kind. */
    struct SchemaNode
    {
        enum Kind { None, ColumnsFolder, Column, IndexesFolder, Index };
        Kind kind = None;
        QString db, table;
        QString name; /* the column's or index's own name */
    };
    SchemaNode currentSchemaNode() const;
    /* the database the selected item sits in (the database node, or a
     * folder, table or object under it), else empty: upstream's
     * GetCurrentSelDB(), what Execute SQL Script falls back to when the
     * connection itself names no database */
    QString currentDatabase() const;

    void collapseTree(); /* Edit ▸ Collapse All in Object Browser */
    /* PostgreSQL multi-database tree, headless-test hook: expand the
     * top-level database node named `name` exactly as a real click on its
     * arrow would (QTreeWidget::expandItem() triggers the same
     * itemExpanded signal onItemExpanded() is already connected to) —
     * lets a screenshot selftest exercise the lazy side-connection load
     * without simulating mouse input. */
    void expandTopLevelDatabase(const QString &name);
    /* headless-test hook: select (but don't expand) the tree item found by
     * following `path` — a '/'-separated chain of item texts from the top
     * level down (e.g. "postgres/public/Tables") — for reproducing/
     * verifying selection-styling issues without simulating mouse input */
    void selectTreeItem(const QString &path);
    /* headless-test hook: same path walk as selectTreeItem(), but then
     * synthesizes a real mouse press+release on the item — exercises the
     * itemClicked handlers (e.g. single-click-activates-a-schema) exactly
     * as a user click would, which a programmatic setCurrentItem() does
     * not (no itemClicked signal fires for it). */
    void clickTreeItem(const QString &path);
    /* same path walk, synthesizing a real double-click (press+release+
     * doubleclick+release) — the only way this app currently opens a
     * table's data from the tree, so a single-click test hook alone can't
     * exercise it */
    void doubleClickTreeItem(const QString &path);
    /* headless-test hook: same path walk, but collapses the found item
     * (QTreeWidgetItem::setExpanded(false)) — for reproducing collapse/
     * re-click interaction bugs without simulating mouse input on the
     * (possibly invisible, see the Theme.cpp ::branch comment) arrow */
    void collapseTreeItem(const QString &path);
    /* same path walk, expanding instead (QTreeWidgetItem::setExpanded(true),
     * which — unlike a real arrow click — does trigger itemExpanded, so
     * lazy children populate exactly as they would for a user) */
    void expandTreeItem(const QString &path);
    /* same path walk, returns the found item's subtree as indented text
     * (empty when the path doesn't resolve) — lets a selftest assert on
     * what actually got listed under a folder, not just screenshot it */
    QStringList dumpSubtree(const QString &path) const;
    /* headless-test hook: same path walk, then builds the exact right-click
     * context menu that item would show — without opening it (QMenu::exec()
     * blocks in a nested event loop, same problem the modal guard dialogs
     * had) — and returns the item texts in order (each with its key as
     * "  (F4)" and "  [off]" when disabled; "---" for a separator,
     * "› " prefix for a submenu's own items, flattened one level deep,
     * enough for "Create Object"). Lets a selftest compare what menu a
     * given tree node offers across drivers side by side, not just
     * eyeball a screenshot. */
    QStringList contextMenuItemsForTest(const QString &path);

signals:
    /* single-click on a real schema object (table/view/procedure/function/
     * trigger/event) — the Info tab's cue to show that object's metadata.
     * objType is the literal SQL keyword showCreate() expects: "TABLE" /
     * "VIEW" / "PROCEDURE" / "FUNCTION" / "TRIGGER" / "EVENT". physDb: which
     * side connection owns it (empty on MySQL/SQLite or the tab's own
     * primary Postgres database). */
    void objectSelected(const QString &db, const QString &objType, const QString &name,
                        const QString &physDb = {});
    /* double-click on a database/table/column/… node — upstream
     * CQueryObject::InsertNodeText(): the node's name, already quoted for
     * the connection's dialect, dropped at the active editor's caret */
    void insertNameRequested(const QString &text);
    void databaseActivated(const QString &db); /* double click → USE */
    /* the connection's root node clicked: upstream's NSERVER selection,
     * which shows the server's information in the Info tab */
    void serverSelected();
    /* the root node's menu (upstream's IDR_OTHEROPTION: Refresh, Collapse
     * All, Create Database, …), asked for by a left click on the root as
     * well as a right click, to open at `globalPos` */
    void serverMenuRequested(const QPoint &globalPos);
    void tableActivated(const QString &db, const QString &table,
                        const QString &physDb = {}); /* → SELECT; physDb routes
                      the data grid at the right connection (PostgreSQL's
                      multi-database tree: a table under a non-primary
                      database must load via that database's side
                      connection, not m_conn) */
    void dropTableRequested(const QString &db, const QString &table);
    void truncateTableRequested(const QString &db, const QString &table);
    void createTableRequested(const QString &db);
    void alterTableRequested(const QString &db, const QString &table);
    void renameTableRequested(const QString &db, const QString &table);
    void copyTableRequested(const QString &db, const QString &table);
    void copyTableToHostRequested(const QString &db, const QString &table);
    void manageIndexesRequested(const QString &db, const QString &table);
    /* the Columns / Indexes nodes' menus (upstream's Others ▸ Columns and
     * ▸ Indexes): on the column or index the menu was opened on */
    void dropColumnRequested(const QString &db, const QString &table, const QString &column);
    void createIndexRequested(const QString &db, const QString &table);
    void editIndexRequested(const QString &db, const QString &table, const QString &index);
    void dropIndexRequested(const QString &db, const QString &table, const QString &index);
    void manageForeignKeysRequested(const QString &db, const QString &table);
    void copyDatabaseRequested(const QString &db);
    void importCsvRequested(const QString &db, const QString &table);
    void importXmlRequested(const QString &db, const QString &table);
    void exportTableRequested(const QString &db, const QString &table);
    void dumpDatabaseRequested(const QString &db);
    void schemaDesignerRequested(const QString &db);
    void queryBuilderRequested(const QString &db);
    /* schema objects — objType is the SQL keyword: VIEW / PROCEDURE / FUNCTION
     * / TRIGGER / EVENT */
    void createObjectRequested(const QString &db, const QString &objType);
    void alterObjectRequested(const QString &db, const QString &objType, const QString &name);
    void dropObjectRequested(const QString &db, const QString &objType, const QString &name);
    void dropDatabaseRequested(const QString &db);
    void truncateDatabaseRequested(const QString &db);
    void emptyDatabaseRequested(const QString &db);
    void alterDatabaseRequested(const QString &db);
    void statusMessage(const QString &text);
    /* PostgreSQL multi-database tree only: user asked to make a *different*
     * physical database this tab's own primary connection — this tab's
     * whole tree, toolbar and every action then work on `database` exactly
     * as if it had been the one connected to from the start (a Postgres
     * connection can't switch databases in place at the protocol level,
     * so ConnectionTab::switchDatabase() actually opens a fresh connection
     * underneath and swaps it in, keeping the *previous* one cached as a
     * side connection so switching back doesn't reconnect). Emitted by
     * double-click and by this same node's own "Switch to `db`" menu
     * entry; it's the default because staying in one tab is what's
     * normally wanted, not a second tab to compare two databases side by
     * side. The toolbar combo plays no part in switching databases — it
     * only ever lists the current one's schemas. */
    void switchDatabaseRequested(const QString &database);
    /* explicit alternative to the above, still offered from the right-click
     * menu: open `database` as a genuinely separate tab instead of taking
     * over this one — for actually comparing two databases side by side. */
    void openDatabaseInNewTabRequested(const QString &database);

private slots:
    void onItemExpanded(QTreeWidgetItem *item);
    void applyFilter(const QString &text);

private:
    void reapplyFilter();
    void copyCreateTable(const QString &db, const QString &table, const QString &physDb);
    void copyColumnNames(QTreeWidgetItem *tableItem);
    /* builds the right-click context menu for one tree item — factored out
     * of the customContextMenuRequested handler so contextMenuItemsForTest()
     * can build the same menu without executing it */
    void populateContextMenu(QMenu &menu, QTreeWidgetItem *item);
    /* the "Create Table…"/"Create Object"/"Copy|Alter|Backup|Empty|
     * Truncate|Drop Database…" block — shared by a KDatabase node (every
     * driver) and, for PostgreSQL, a KPgDatabase node that IS the tab's
     * own primary database (safe: same m_conn, no cross-connection
     * routing needed) */
    void populateDatabaseMenu(QMenu &menu, const QString &db);
    SchemaNode schemaNodeOf(QTreeWidgetItem *item) const;
    /* upstream's Others ▸ Columns / ▸ Indexes items for that node, the ones
     * needing a column or index off on a folder */
    void populateSchemaNodeMenu(QMenu &menu, const SchemaNode &node);

    enum ItemRole { RoleKind = Qt::UserRole + 1, RoleName };
    enum Kind { KindConnection, KindDatabase, KindFolder, KindTable };

    /* PostgreSQL only: resolves a physical-database tree node to the
     * connection it should use (see setConnectionResolver()'s doc comment) */
    IDbConnection *connFor(const QString &physDb, QString *error = nullptr) const;

    QLabel *m_filterLabel = nullptr;
    QLineEdit *m_filter = nullptr;
    QTreeWidget *m_tree = nullptr;
    /* a left click on a Columns / Indexes node opens its menu too (owner),
     * after the double-click interval so a double-click still pastes the
     * name instead */
    QTimer *m_nodeMenuTimer = nullptr;
    IDbConnection *m_conn = nullptr;
    QString m_primaryDatabase; /* PostgreSQL: this tab's own connected db */
    std::function<IDbConnection *(const QString &, QString *)> m_resolveConn;
};
