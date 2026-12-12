/* OpenYog — Manage Indexes dialog (Table > Manage Indexes, F7; the tree's
 * Indexes folder and index menus: Create Index F4, Edit Index F6).
 * Lists a table's indexes. Picking one loads it into the editor below, where
 * Update Index changes it (its columns in its own order; Move Up/Down change
 * that); New Index empties the editor and Add Index appends a pending one;
 * Remove marks one for DROP. buildSql() diffs against the set the dialog
 * opened with: a changed index is dropped and created again. PRIMARY (and a
 * fixed index, see IndexDef) is shown but not changed here: Alter Table owns
 * the primary key.
 *
 * MySQL: one ALTER TABLE with DROP INDEX / ADD [UNIQUE] INDEX clauses.
 * Neither PostgreSQL nor SQLite has any such clause at all — CREATE [UNIQUE]
 * INDEX and DROP INDEX are their own top-level statements on both, not
 * something ALTER TABLE does — so buildSql() there returns however many
 * separate statements are needed, ';'-joined; PQexec runs a semicolon-
 * separated multi-statement string as one implicit transaction for Postgres
 * (see CreateTableDialog.h for the same pattern), while for SQLite
 * ConnectionTab::execDdl() splits and runs each one separately (wrapped in
 * an explicit transaction) since SQLite's own prepare call only ever runs
 * the first statement in a string. */
#pragma once

#include "ConnectionParams.h"

#include <QDialog>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QCheckBox;
class QPushButton;
class QTableWidget;

class IndexDialog : public QDialog
{
    Q_OBJECT
public:
    struct IndexDef
    {
        QString name;
        QStringList columns; /* in the index's own order */
        bool unique = false;
        bool primary = false;
        /* PostgreSQL: the UNIQUE or PRIMARY KEY constraint the index belongs
         * to, which DROP INDEX refuses — it goes by ALTER TABLE … DROP
         * CONSTRAINT instead */
        QString constraint;
        /* SQLite's index of a UNIQUE or PRIMARY KEY constraint: no DROP INDEX
         * takes it, only rebuilding the table (Alter Table) */
        bool fixed = false;
    };

    IndexDialog(QString database, QString table, const QList<IndexDef> &indexes,
                QStringList tableColumns, QWidget *parent = nullptr,
                SqlDriverType driver = SqlDriverType::Mysql);

    QString buildSql() const; /* the statement(s) above, or empty when unchanged */

    /* Create Index: the editor empty, its name field focused */
    void startNewIndex();
    /* Edit Index: that index picked and loaded into the editor; false when
     * the table has no index of that name */
    bool editIndex(const QString &name);

private slots:
    void applyEditor(); /* Add Index / Update Index */
    void removeSelected();
    void updatePreview();
    void loadSelected(); /* the picked row into the editor */

private:
    void addRow(const IndexDef &ix);
    void setRow(int row, const IndexDef &ix);
    IndexDef rowDef(int row) const;
    void fillEditor(int row); /* -1: a new index */
    void moveColumn(int delta);

    SqlDriverType m_driver = SqlDriverType::Mysql;
    QString m_database, m_table;
    QStringList m_columns;
    QStringList m_originalNames;          /* droppable index names present at open */
    QHash<QString, QString> m_constraint; /* original name -> its PostgreSQL constraint */

    QTableWidget *m_grid = nullptr;
    QGroupBox *m_editor = nullptr;
    QLabel *m_editorNote = nullptr;
    QLineEdit *m_newName = nullptr;
    QListWidget *m_newCols = nullptr;
    QCheckBox *m_newUnique = nullptr;
    QPushButton *m_applyBtn = nullptr;
    QPushButton *m_upBtn = nullptr;
    QPushButton *m_downBtn = nullptr;
    QLineEdit *m_preview = nullptr;
    int m_editRow = -1; /* the grid row the editor holds, -1 for a new index */
};
