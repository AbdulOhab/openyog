#include "IndexDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
QString qi(SqlDriverType driver, const QString &ident)
{
    if(driver == SqlDriverType::Postgres)
        return QLatin1Char('"') + QString(ident).replace(QLatin1Char('"'), QStringLiteral("\"\"")) +
               QLatin1Char('"');
    return QLatin1Char('`') + QString(ident).replace(QLatin1Char('`'), QStringLiteral("``")) +
           QLatin1Char('`');
}

/* DROP INDEX's index-name argument is schema-qualified with a dot on both
 * Postgres and SQLite — but a SQLite connection's `database` is routinely
 * empty (see IDbConnection::qualify()'s own doc comment on this exact
 * pattern), and an empty-then-dot prefix would be invalid syntax there */
QString qualifyIndexName(SqlDriverType driver, const QString &db, const QString &name)
{
    return db.isEmpty() ? qi(driver, name) : qi(driver, db) + QLatin1Char('.') + qi(driver, name);
}

/* the name cell's data: what the row holds, beside the text it shows */
constexpr int RoleLocked = Qt::UserRole;      /* PRIMARY or a fixed index: not changed here */
constexpr int RolePending = Qt::UserRole + 1; /* added or changed: buildSql() creates it */
constexpr int RoleColumns = Qt::UserRole + 2; /* QStringList, the index's order */
constexpr int RoleUnique = Qt::UserRole + 3;
constexpr int RolePrimary = Qt::UserRole + 4;
constexpr int RoleFixed = Qt::UserRole + 5;
} // namespace

IndexDialog::IndexDialog(QString database, QString table, const QList<IndexDef> &indexes,
                         QStringList tableColumns, QWidget *parent, SqlDriverType driver)
    : QDialog(parent), m_driver(driver), m_database(std::move(database)), m_table(std::move(table)),
      m_columns(std::move(tableColumns))
{
    setWindowTitle(QStringLiteral("Manage Indexes — `%1`").arg(m_table));
    resize(600, 560);

    m_grid = new QTableWidget(0, 3, this);
    m_grid->setObjectName(QStringLiteral("indexGrid")); /* test discoverability */
    m_grid->setMinimumHeight(150);
    m_grid->setHorizontalHeaderLabels(
        {QStringLiteral("Name"), QStringLiteral("Columns"), QStringLiteral("Unique")});
    m_grid->horizontalHeader()->setStretchLastSection(true);
    m_grid->horizontalHeader()->resizeSection(0, 160);
    m_grid->horizontalHeader()->resizeSection(1, 260);
    m_grid->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_grid->setSelectionMode(QAbstractItemView::SingleSelection);
    m_grid->setEditTriggers(QAbstractItemView::NoEditTriggers);

    for(const IndexDef &ix : indexes) {
        addRow(ix);
        if(!ix.primary && !ix.fixed) {
            m_originalNames << ix.name;
            if(!ix.constraint.isEmpty())
                m_constraint.insert(ix.name, ix.constraint);
        }
    }
    connect(m_grid, &QTableWidget::currentCellChanged, this, &IndexDialog::loadSelected);

    auto *removeBtn = new QPushButton(QStringLiteral("&Remove Selected"), this);
    removeBtn->setObjectName(QStringLiteral("removeSelectedBtn")); /* test discoverability */
    connect(removeBtn, &QPushButton::clicked, this, &IndexDialog::removeSelected);
    auto *newBtn = new QPushButton(QStringLiteral("&New Index"), this);
    newBtn->setObjectName(QStringLiteral("newIndexBtn")); /* test discoverability */
    connect(newBtn, &QPushButton::clicked, this, &IndexDialog::startNewIndex);
    auto *gridBtns = new QHBoxLayout;
    gridBtns->addWidget(newBtn);
    gridBtns->addWidget(removeBtn);
    gridBtns->addStretch(1);

    /* --- the editor: a new index, or the one picked above --- */
    m_editor = new QGroupBox(this);
    m_editorNote = new QLabel(m_editor);
    m_editorNote->setWordWrap(true);
    m_newName = new QLineEdit(m_editor);
    m_newName->setObjectName(QStringLiteral("newIndexName")); /* test discoverability */
    m_newName->setPlaceholderText(QStringLiteral("index name"));
    m_newUnique = new QCheckBox(QStringLiteral("Unique"), m_editor);
    m_newCols = new QListWidget(m_editor);
    m_newCols->setObjectName(QStringLiteral("newIndexCols")); /* test discoverability */
    m_newCols->setMaximumHeight(130);
    m_upBtn = new QPushButton(QStringLiteral("Move &Up"), m_editor);
    m_downBtn = new QPushButton(QStringLiteral("Move &Down"), m_editor);
    m_upBtn->setObjectName(QStringLiteral("moveUpBtn"));     /* test discoverability */
    m_downBtn->setObjectName(QStringLiteral("moveDownBtn")); /* test discoverability */
    connect(m_upBtn, &QPushButton::clicked, this, [this] { moveColumn(-1); });
    connect(m_downBtn, &QPushButton::clicked, this, [this] { moveColumn(1); });
    m_applyBtn = new QPushButton(m_editor);
    m_applyBtn->setObjectName(QStringLiteral("addIndexBtn")); /* test discoverability */
    connect(m_applyBtn, &QPushButton::clicked, this, &IndexDialog::applyEditor);

    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(new QLabel(QStringLiteral("Name:"), m_editor));
    nameRow->addWidget(m_newName, 1);
    nameRow->addWidget(m_newUnique);
    auto *colsRow = new QHBoxLayout;
    colsRow->addWidget(m_newCols, 1);
    auto *moveBtns = new QVBoxLayout;
    moveBtns->addWidget(m_upBtn);
    moveBtns->addWidget(m_downBtn);
    moveBtns->addStretch(1);
    colsRow->addLayout(moveBtns);
    auto *editorLay = new QVBoxLayout(m_editor);
    editorLay->addWidget(m_editorNote);
    editorLay->addLayout(nameRow);
    editorLay->addWidget(
        new QLabel(QStringLiteral("Columns, ticked ones in the index's order:"), m_editor));
    editorLay->addLayout(colsRow);
    editorLay->addWidget(m_applyBtn, 0, Qt::AlignRight);

    m_preview = new QLineEdit(this);
    m_preview->setReadOnly(true);
    m_preview->setStyleSheet(QStringLiteral("color:#3B7DBB;"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Apply"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *lay = new QVBoxLayout(this);
    lay->addWidget(
        new QLabel(QStringLiteral("Indexes on `%1`.`%2`").arg(m_database, m_table), this));
    lay->addWidget(m_grid, 1);
    lay->addLayout(gridBtns);
    lay->addWidget(m_editor);
    lay->addWidget(m_preview);
    lay->addWidget(buttons);

    fillEditor(-1);
    updatePreview();
}

void IndexDialog::addRow(const IndexDef &ix)
{
    const int r = m_grid->rowCount();
    m_grid->insertRow(r);
    m_grid->setItem(r, 0, new QTableWidgetItem);
    m_grid->setItem(r, 1, new QTableWidgetItem);
    m_grid->setItem(r, 2, new QTableWidgetItem);
    setRow(r, ix);
    m_grid->item(r, 0)->setData(RoleLocked, ix.primary || ix.fixed);
}

void IndexDialog::setRow(int row, const IndexDef &ix)
{
    QTableWidgetItem *n = m_grid->item(row, 0);
    n->setText(ix.primary ? QStringLiteral("PRIMARY") : ix.name);
    n->setData(RoleColumns, ix.columns);
    n->setData(RoleUnique, ix.unique);
    n->setData(RolePrimary, ix.primary);
    n->setData(RoleFixed, ix.fixed);
    m_grid->item(row, 1)->setText(ix.columns.join(QStringLiteral(", ")));
    m_grid->item(row, 2)->setText(ix.primary || ix.unique ? QStringLiteral("yes") : QString());
}

IndexDialog::IndexDef IndexDialog::rowDef(int row) const
{
    const QTableWidgetItem *n = m_grid->item(row, 0);
    IndexDef ix;
    ix.name = n->text();
    ix.columns = n->data(RoleColumns).toStringList();
    ix.unique = n->data(RoleUnique).toBool();
    ix.primary = n->data(RolePrimary).toBool();
    ix.fixed = n->data(RoleFixed).toBool();
    return ix;
}

/* the editor for `row` (its columns first, ticked, in the index's order,
 * then the table's others) or, for -1, a new index (every column, in the
 * table's order) */
void IndexDialog::fillEditor(int row)
{
    m_editRow = row;
    const IndexDef ix = row >= 0 ? rowDef(row) : IndexDef();
    const bool locked = row >= 0 && m_grid->item(row, 0)->data(RoleLocked).toBool();
    m_editor->setTitle(row < 0 ? QStringLiteral("New index")
                               : QStringLiteral("Index `%1`").arg(ix.name));
    m_editorNote->setVisible(locked);
    if(locked)
        m_editorNote->setText(
            ix.primary ? QStringLiteral("The primary key is changed in Alter Table (F6).")
                       : QStringLiteral("This index belongs to a UNIQUE or PRIMARY KEY "
                                        "constraint; change it in Alter Table (F6)."));
    m_newName->setText(row >= 0 ? ix.name : QString());
    m_newUnique->setChecked(ix.unique || ix.primary);
    m_newCols->clear();
    QStringList order = ix.columns;
    for(const QString &c : m_columns)
        if(!order.contains(c))
            order << c;
    for(const QString &c : std::as_const(order)) {
        auto *it = new QListWidgetItem(c, m_newCols);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(ix.columns.contains(c) ? Qt::Checked : Qt::Unchecked);
    }
    for(QWidget *w : std::initializer_list<QWidget *>{m_newName, m_newUnique, m_newCols, m_upBtn,
                                                      m_downBtn, m_applyBtn})
        w->setEnabled(!locked);
    m_applyBtn->setText(row < 0 ? QStringLiteral("&Add Index") : QStringLiteral("&Update Index"));
}

void IndexDialog::moveColumn(int delta)
{
    const int r = m_newCols->currentRow();
    const int to = r + delta;
    if(r < 0 || to < 0 || to >= m_newCols->count())
        return;
    QListWidgetItem *it = m_newCols->takeItem(r);
    m_newCols->insertItem(to, it);
    m_newCols->setCurrentRow(to);
}

void IndexDialog::startNewIndex()
{
    m_grid->clearSelection();
    m_grid->setCurrentCell(-1, -1);
    fillEditor(-1);
    m_newName->setFocus();
}

bool IndexDialog::editIndex(const QString &name)
{
    for(int r = 0; r < m_grid->rowCount(); ++r)
        if(m_grid->item(r, 0)->text() == name) {
            m_grid->setCurrentCell(r, 0); /* loadSelected() fills the editor */
            m_newName->setFocus();
            return true;
        }
    return false;
}

void IndexDialog::loadSelected()
{
    fillEditor(m_grid->currentRow());
}

void IndexDialog::applyEditor()
{
    IndexDef ix;
    for(int i = 0; i < m_newCols->count(); ++i)
        if(m_newCols->item(i)->checkState() == Qt::Checked)
            ix.columns << m_newCols->item(i)->text();
    if(ix.columns.isEmpty())
        return;
    ix.name = m_newName->text().trimmed();
    if(ix.name.isEmpty())
        ix.name = QStringLiteral("idx_%1").arg(ix.columns.join(QStringLiteral("_")));
    ix.unique = m_newUnique->isChecked();
    for(int r = 0; r < m_grid->rowCount(); ++r)
        if(r != m_editRow && m_grid->item(r, 0)->text() == ix.name) {
            QMessageBox::warning(
                this, windowTitle(),
                QStringLiteral("The table already has an index named `%1`.").arg(ix.name));
            return;
        }

    if(m_editRow < 0) {
        addRow(ix);
        m_grid->item(m_grid->rowCount() - 1, 0)->setData(RolePending, true);
        fillEditor(-1); /* ready for the next one */
    } else {
        const IndexDef was = rowDef(m_editRow);
        if(was.name == ix.name && was.columns == ix.columns && was.unique == ix.unique)
            return; /* nothing changed */
        setRow(m_editRow, ix);
        /* an original index changed: buildSql() drops it and creates this */
        m_grid->item(m_editRow, 0)->setData(RolePending, true);
        fillEditor(m_editRow);
    }
    updatePreview();
}

void IndexDialog::removeSelected()
{
    const int r = m_grid->currentRow();
    if(r < 0)
        return;
    if(m_grid->item(r, 0)->data(RoleLocked).toBool())
        return; /* PRIMARY or a constraint's index — not here */
    m_grid->removeRow(r);
    startNewIndex();
    updatePreview();
}

QString IndexDialog::buildSql() const
{
    /* neither Postgres nor SQLite has an ALTER TABLE ADD/DROP INDEX clause
     * at all — both need CREATE INDEX/DROP INDEX as their own top-level
     * statements (MySQL is the odd one out with an ALTER TABLE clause) */
    const bool standalone = m_driver != SqlDriverType::Mysql;
    QStringList kept, adds;
    for(int r = 0; r < m_grid->rowCount(); ++r) {
        const QTableWidgetItem *n = m_grid->item(r, 0);
        if(n->data(RoleLocked).toBool())
            continue; /* PRIMARY, a constraint's index */
        const IndexDef ix = rowDef(r);
        if(!n->data(RolePending).toBool()) {
            kept << ix.name; /* an original, untouched */
            continue;
        }
        QStringList q;
        for(const QString &c : ix.columns)
            q << qi(m_driver, c);
        /* the schema goes on the table on PostgreSQL (the index follows
         * it) but on the index on SQLite, whose ON takes a bare table */
        const bool pg = m_driver == SqlDriverType::Postgres;
        if(standalone)
            adds << QStringLiteral("CREATE %1INDEX %2 ON %3 (%4)")
                        .arg(ix.unique ? QStringLiteral("UNIQUE ") : QString(),
                             pg ? qi(m_driver, ix.name)
                                : qualifyIndexName(m_driver, m_database, ix.name),
                             pg ? qualifyIndexName(m_driver, m_database, m_table)
                                : qi(m_driver, m_table),
                             q.join(QStringLiteral(", ")));
        else
            adds << QStringLiteral("ADD %1INDEX %2 (%3)")
                        .arg(ix.unique ? QStringLiteral("UNIQUE ") : QString(),
                             qi(m_driver, ix.name), q.join(QStringLiteral(", ")));
    }

    if(standalone) {
        /* DROP INDEX takes a (schema-qualified) index name directly — no
         * "ON table" (unlike MySQL's older DROP INDEX … ON table form, or
         * its ALTER TABLE … DROP INDEX clause); a PostgreSQL constraint's
         * index goes with its constraint */
        QStringList statements;
        for(const QString &orig : m_originalNames) {
            if(kept.contains(orig))
                continue;
            if(const QString con = m_constraint.value(orig); !con.isEmpty())
                statements << QStringLiteral("ALTER TABLE %1 DROP CONSTRAINT %2")
                                  .arg(qualifyIndexName(m_driver, m_database, m_table),
                                       qi(m_driver, con));
            else
                statements << QStringLiteral("DROP INDEX %1")
                                  .arg(qualifyIndexName(m_driver, m_database, orig));
        }
        statements += adds;
        return statements.isEmpty() ? QString() : statements.join(QStringLiteral(";\n"));
    }

    QStringList clauses;
    for(const QString &orig : m_originalNames)
        if(!kept.contains(orig))
            clauses << QStringLiteral("DROP INDEX %1").arg(qi(m_driver, orig));
    clauses += adds;

    if(clauses.isEmpty())
        return {};
    return QStringLiteral("ALTER TABLE %1.%2\n  %3")
        .arg(qi(m_driver, m_database), qi(m_driver, m_table),
             clauses.join(QStringLiteral(",\n  ")));
}

void IndexDialog::updatePreview()
{
    const QString sql = buildSql();
    m_preview->setText(sql.isEmpty() ? QStringLiteral("— no changes —")
                                     : QString(sql).replace('\n', ' '));
}
