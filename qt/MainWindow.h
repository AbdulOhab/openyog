/* OpenYog — main window.
 * The menus are transcribed from the upstream resource script
 * (include/SQLyog.rc, IDR_MAINMENU): labels, nesting and shortcuts are
 * verbatim. Items whose functionality hasn't been ported yet are visible but
 * disabled — they mark the roadmap (FEATURES.md), they are not dead weight. */
#pragma once

#include <QMainWindow>
#include <QPointer>

#include "ConnectionParams.h"

class QComboBox;
class QToolBar;
class QLabel;
class QTabWidget;
class ConnectionTab;
class ExecuteScriptDialog;
class ExternalDataDialog;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void newConnection();
    void closeTab(int index);
    void syncToolbarToCurrentTab();
    void useDatabaseFromCombo(const QString &db);
    void executeCurrentTab();
    void refreshBrowser();
    void createDatabase();
    void createTable(const QString &database = {});
    void alterTable();
    /* the F4 / F6 keys (upstream's ProcessF4 / ProcessF6): by the tree's
     * node — on an index or the Indexes folder Create Index (F4) and on an
     * index Edit Index (F6), else Create / Alter Table as the Table menu */
    void processF4();
    void processF6();
    void dumpDatabase(const QString &database = {});
    void editClipboard(const QString &what);
    void switchTab(int delta);

public:
    /* programmatic path used by the --autoconnect selftest (main.cpp);
     * interactive=false reports a failed connect in the status bar instead
     * of a message box (the startup reconnect) */
    bool openAndRun(const ConnectionParams &params, bool interactive = true);
    /* openAndRun() for a MongoDB connection: a MongoTab instead */
    bool openMongo(const ConnectionParams &params, bool interactive);
    /* reopen the connections open when the app last quit, each with its
     * query tabs (SessionStore) — unless switched off in Preferences */
    void restoreLastSession();
    /* --sessiontest= selftest: tabs survive closing and reopening `params` */
    bool selftestSessionRoundTrip(const ConnectionParams &params);
    void openTableData(const QString &db, const QString &table);
    void setDataViewMode(const QString &mode);        /* selftest: "text" | "grid" */
    QString selftestCellText(int row, int col) const; /* --celltext= selftest: grid cell's text */
    QString selftestTdMenuDump(int row, int col);     /* --tdmenu= selftest: context-menu dump */
    void openSchemaObjectTab(const QString &objType); /* selftest */
    /* --schemadesigner selftest: open it, describe it, export it when `exportFile` is set */
    QStringList selftestSchemaDesigner(const QString &exportFile);
    /* --drawfk selftest: scratch tables oy_fk_parent / oy_fk_child, the
     * relationship the designer draws between them added, seen, dropped */
    QStringList selftestDrawForeignKey();
    QStringList selftestTabStripDoubleClick(); /* --tabdblclick */
    /* --querybuilder=table:col,col+table:col selftest: build it, print the SQL, run it */
    QStringList selftestQueryBuilder(const QString &spec);
    /* --schemasync=SRC:TGT[:apply][:shot=FILE.png] selftest: compare two
     * databases of the current connection, print the changes and the script;
     * apply: run every change the script can make, then compare again; shot:
     * save the dialog as it shows them */
    QStringList selftestSchemaSync(const QString &spec);
    QStringList selftestResults() const; /* --printresults selftest */
    /* Powertools ▸ Schema Synchronization Tool */
    void openSchemaSync();
    /* Powertools ▸ Database Synchronization Wizard */
    void openDataSync();
    void openImportExternalData();
    /* the wizard into the current tab (nullptr when none is connected) */
    ExternalDataDialog *makeImportDialog();
    /* Database ▸ Import / Tools ▸ Execute SQL Script: a file run on the
     * current tab without loading it into the editor */
    void executeSqlScript();
    /* that dialog for the current tab (nullptr when none is connected) */
    ExecuteScriptDialog *makeExecuteScriptDialog();
    /* --execscript=FILE[:abort] selftest: run FILE through the dialog on the
     * current tab and print what it reports */
    QStringList selftestExecScript(const QString &spec);
    /* --copytables=TARGETDB:t1,t2[:structure][:drop][:cleanup] selftest: Copy
     * Table(s) To Different Host/Database's copy from the current tab's
     * database into TARGETDB on the same server, then each table's row count
     * there; cleanup drops TARGETDB again */
    QStringList selftestCopyTables(const QString &spec);
    /* --datasync=SRC:TGT[:apply][:shot=F] selftest: compare the rows of two databases
     * of the current connection; apply: run the whole script, deletes
     * included, then compare again */
    QStringList selftestDataSync(const QString &spec);
    /* --importexternal=csv:FILE:TABLE | xlsx:FILE:SHEET:TABLE | db:DB.TABLE:TABLE
     * selftest: the wizard driven into a new table of the current tab, its
     * columns and rows printed, the table dropped */
    QStringList selftestImportExternal(const QString &spec);
    /* --mongotab selftest, on a MongoDB tab (--autoconnectmongo=): seeds a
     * scratch database, drives the tab through find, paging, edit, insert,
     * delete, aggregate and a command, and drops the database again */
    QStringList selftestMongoTab();
    /* --mongoopen=DB.COLLECTION: that collection open in the MongoDB tab */
    QStringList selftestMongoOpen(const QString &spec);
    void selftestUseDatabase(const QString &db);           /* --usedb= selftest */
    void selftestExpandDatabase(const QString &name);      /* --expandpgdb= selftest */
    void selftestSelectBrowserItem(const QString &path);   /* --selecttreepath= selftest */
    void selftestClickBrowserItem(const QString &path);    /* --clicktreepath= selftest */
    void selftestCollapseBrowserItem(const QString &path); /* --collapsetreepath= selftest */
    void selftestExpandBrowserItem(const QString &path);
    QStringList selftestDumpTree(const QString &path);
    /* --dumptree= selftest */                                /* --expandtreepath= selftest */
    QStringList selftestTreeMenu(const QString &path);        /* --treemenu= selftest */
    QStringList selftestDumpEditor();                         /* --dumpeditor selftest */
    void selftestSetEditorText(const QString &sql);           /* --sql= selftest */
    QStringList selftestCompletions(const QString &sql);      /* --completeat= selftest */
    void selftestDoubleClickBrowserItem(const QString &path); /* --dblclicktreepath= selftest */
    void selftestRefreshBrowser(); /* --refreshbrowser selftest: the toolbar's Refresh */
    /* --rootmenushot=FILE selftest: left-click the Object Browser's root and
     * save the menu that opens as FILE */
    void selftestRootMenuShot(const QString &file);
    void copySelectedTableToHost();                  /* Table menu + --copytablehost selftest */
    void selftestRunAgain();                         /* --runagain selftest: F9 a second time */
    void selftestExplain(const QString &mode);       /* --explain=json|plain selftest */
    QString selftestShowDataTab();                   /* --showdatatab selftest */
    QString selftestInfoSearch(const QString &text); /* --infosearch= */
    void selftestShowInfoTab();                      /* --showinfotab selftest */
    QStringList selftestComboItems() const;          /* --dumpcombo selftest */
    void selftestSwitchDatabase(const QString &db);  /* --switchdb= selftest */
    int selftestTabCount() const;                    /* --dumpcombo selftest */
    /* --dumpcombo selftest: simulates an actual combo click (not calling
     * useDatabaseFromCombo() directly, which wouldn't first update the
     * widget's own displayed text/selection the way a real click does) */
    void selftestPickDropdownSchema(const QString &schema);
    void editTableCell(int row, int col, const QString &value, bool stageOnly = false);
    /* --dumpdb=FILE selftest: dump the active connection's default db */
    bool selftestDump(const QString &path);
    /* --copydb=src:tgt selftest */
    bool selftestCopyDb(const QString &src, const QString &tgt);
    /* --pgcopydb=src:tgt selftest (schema-to-schema, same connection) */
    bool selftestCopyDbPostgres(const QString &src, const QString &tgt);
    /* --pgmultidbtest=otherDb selftest: exercises ConnectionTab::
     * connectionFor()/paramsFor() — the side-connection plumbing behind
     * the Object Browser's multi-database tree */
    bool selftestMultiDb(const QString &otherDb);
    /* --sqlitecopydb=target[:nodata] selftest */
    bool selftestCopySqliteFile(const QString &target, bool withData);
    /* --sqlitecsvimport=file.csv:table / --pgcsvimport=file.csv:table[:onDup]
     * selftests (db is "" for SQLite, a schema for PostgreSQL) */
    bool selftestCsvImportBatched(const QString &db, const QString &file, const QString &table,
                                  const QString &onDup, const QStringList &onlyCols = {});
    /* --schemahtmltest=out.html selftest */
    bool selftestSchemaHtml(const QString &outFile);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    /* the constructor's parts: one menu each, then toolbars + status bar */
    void buildFileMenu();
    void buildEditMenu();
    void buildFavoritesMenu();
    void buildDatabaseMenu();
    void buildTableMenu();
    void buildOthersMenu();
    void buildToolsMenu();
    void buildPowertoolsMenu();
    void buildTransactionsMenu();
    void buildWindowMenu();
    void buildHelpMenu();
    void buildToolbarAndStatusBar();
    /* the actions one builder makes and a later one (a toolbar) reuses */
    struct SharedActions
    {
        QAction *newConn = nullptr;
        QAction *newEditor = nullptr;
        QAction *openDataOnDbl = nullptr;
        QAction *manageIdx = nullptr;
        QAction *manageFk = nullptr;
        QAction *copyDb = nullptr;
        QAction *exportRows = nullptr;
        QAction *runScript = nullptr;
        QAction *expTblData = nullptr;
        /* the Object Browser root's menu reuses these */
        QAction *refreshBrowser = nullptr;
        QAction *collapseBrowser = nullptr;
        QAction *browserColor = nullptr;
        QAction *createDb = nullptr;
        QAction *dataSearch = nullptr;
    } m_shared;
    /* upstream's IDR_OTHEROPTION, the server node's menu, from the actions
     * the main menus already have (same icons and shortcuts) */
    void fillServerMenu(QMenu &menu);
    void showServerMenu(const QPoint &globalPos);
    void onSelectedTable(void (ConnectionTab::*fn)(const QString &, const QString &));
    void runTx(const QString &sql);

    /* every open connection's query tabs, and which are open, into
     * SessionStore — on quit, on closing a tab, and once a minute */
    void saveSessionState();
    ConnectionTab *currentTab() const;
    /* sum of every tab's live server connections (primary + PostgreSQL
     * side connections) — what the status bar's "Connections: N" shows */
    int totalLiveConnections() const;
    QAction *addDisabled(QMenu *menu, const QString &text);
    /* Import External Data, one action in Powertools, Database ▸ Import and
     * Table ▸ Import (one shortcut, not three clashing ones) */
    QAction *importExternalAction();
    QAction *m_importExternal = nullptr;

    class QStackedWidget *m_stack = nullptr;
    QTabWidget *m_tabs = nullptr;
    QComboBox *m_dbCombo = nullptr;
    /* the main toolbar is SQL's: on a MongoDB tab its actions (but New
     * Connection) are off, and the ones turned off here come back after */
    QToolBar *m_mainToolbar = nullptr;
    QAction *m_newConnAction = nullptr;
    QList<QPointer<QAction>> m_offForMongo;
    QLabel *m_driverLabel = nullptr;     /* MySQL / PostgreSQL / SQLite */
    QLabel *m_connectionLabel = nullptr; /* which connection is in front */
    QLabel *m_execLabel = nullptr;
    QLabel *m_totalLabel = nullptr;
    QLabel *m_cursorLabel = nullptr;
    QLabel *m_connectionsLabel = nullptr;
    QString m_sessionFile; /* File > Save/Open Session */
};
