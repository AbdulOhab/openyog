#include "SqlDump.h"
#include "ConnectionParams.h" /* SqlDriverType */
#include "db/IDbConnection.h"

#include <QDateTime>
#include <QIODevice>
#include <QRegularExpression>

namespace {

QStringList baseTables(IDbConnection *c, const QString &db, QString *error)
{
    const QStringList out = c->listTables(db, QStringLiteral("BASE TABLE"));
    /* an empty table list is normal for an empty db — but a db we cannot see
     * at all is a hard error (upstream BUG-1: never report success and leave
     * a bogus empty target behind). Only meaningful when a specific db name
     * was actually requested: an empty `db` is SQLite's normal "no database
     * concept, the file is main" convention, not "no db selected" — and
     * listDatabases() for SQLite returns "main", never "", so this check
     * would otherwise misfire "does not exist" on every empty-but-valid
     * SQLite file. */
    if(out.isEmpty() && !db.isEmpty() && !c->listDatabases().contains(db) && error)
        *error = QStringLiteral("database '%1' does not exist on this connection").arg(db);
    return out;
}

/* one INSERT tuple, each value a SqlDump::literal() */
QByteArray tuple(IDbConnection *c, const QVector<QByteArray> &fields, const QVector<bool> &isNull,
                 const QVector<bool> &hexCols = {})
{
    QByteArray s("(");
    for(int i = 0; i < fields.size(); ++i) {
        if(i)
            s += ',';
        s += SqlDump::literal(c, fields[i], isNull[i], hexCols.value(i));
    }
    s += ')';
    return s;
}

/* dump-time consistency: one transaction holding a stable read view —
 * MySQL's WITH CONSISTENT SNAPSHOT, Postgres' REPEATABLE READ, SQLite's
 * plain BEGIN (single writer, already serial) */
QString consistentBegin(IDbConnection *c)
{
    switch(c->driverType()) {
        case SqlDriverType::Mysql:
            return QStringLiteral("START TRANSACTION WITH CONSISTENT SNAPSHOT");
        case SqlDriverType::Postgres:
            return QStringLiteral("BEGIN ISOLATION LEVEL REPEATABLE READ");
        case SqlDriverType::Sqlite:
            return QStringLiteral("BEGIN");
        case SqlDriverType::Mongo:
            break; /* not SQL: never gets here */
    }
    return QString();
}

} // namespace

/* NULL stays NULL, everything else single-quoted + escaped; a `hex` value
 * becomes a driver hex literal instead (x'…' / decode('…','hex')) — the same
 * shape TableDataView's hexLiteral builds for staged grid edits. Bytes, not a
 * QString: a binary value is not UTF-8, and a round trip through QString
 * turns every invalid byte into U+FFFD. */
QByteArray SqlDump::literal(IDbConnection *c, const QByteArray &value, bool isNull, bool hex)
{
    if(isNull)
        return "NULL";
    if(hex) {
        if(c->driverType() != SqlDriverType::Postgres)
            return "x'" + value.toHex() + "'";
        /* PostgreSQL hands bytea over as text already: "\x89504e…" in the
         * default hex output format, whose digits are the literal; the old
         * escape format falls through to a plain quoted literal, which
         * PostgreSQL reads back the same way */
        if(value.startsWith("\\x"))
            return "decode('" + value.mid(2) + "','hex')";
    }
    return '\'' + c->escape(value) + '\'';
}

/* binary-ness of every column in SHOW COLUMNS' Type (1) field — blob/
 * binary/varbinary (MySQL), bytea (PG), BLOB (SQLite) */
QVector<bool> SqlDump::binaryColumns(IDbConnection *c, const QString &db, const QString &table)
{
    QVector<bool> out;
    for(const QStringList &row : c->listColumns(db, table).rows) {
        const QString t = row.value(1).toLower();
        out << (t.contains(QLatin1String("blob")) || t.contains(QLatin1String("binary")) ||
                t.contains(QLatin1String("bytea")));
    }
    return out;
}

bool SqlDump::write(IDbConnection *conn, const QString &db, const QStringList &tables,
                    const Options &opt, QIODevice *out, QString *error)
{
    if(!conn || !out) {
        if(error)
            *error = QStringLiteral("no connection / output");
        return false;
    }

    QStringList list = tables;
    if(list.isEmpty()) {
        list = baseTables(conn, db, error);
        if(list.isEmpty() && error && !error->isEmpty())
            return false;
    }

    auto put = [&](const QString &line) {
        out->write(line.toUtf8());
        out->write("\n");
    };

    /* dump-time statements run live on the connection (FLUSH/LOCK/
     * transaction) — they belong to the dumping session, not the file; the
     * USE/CREATE/FK lines below ARE the file's, so the dump replays the
     * same environment */
    const bool isMy = conn->driverType() == SqlDriverType::Mysql;
    if(opt.flushLogs && isMy && !conn->query(QStringLiteral("FLUSH LOGS"), nullptr, error))
        return false;
    if(opt.lockTablesForRead && isMy) {
        QStringList quoted;
        for(const QString &t : std::as_const(list))
            quoted << conn->qualify(db, t) + QStringLiteral(" READ LOCAL");
        if(!conn->query(QStringLiteral("LOCK TABLES %1").arg(quoted.join(QStringLiteral(", "))),
                        nullptr, error))
            return false;
    }
    if(opt.singleTransaction && !conn->query(consistentBegin(conn), nullptr, error))
        return false;

    put(QStringLiteral("-- OpenYog SQL dump"));
    put(QStringLiteral("-- Database: %1").arg(db));
    put(QStringLiteral("-- Generated: %1").arg(QDateTime::currentDateTime().toString(Qt::ISODate)));
    if(opt.includeCreateDb) {
        if(isMy)
            put(QStringLiteral("CREATE DATABASE IF NOT EXISTS %1;").arg(conn->quoteIdent(db)));
        else if(conn->driverType() == SqlDriverType::Postgres)
            put(QStringLiteral("CREATE SCHEMA IF NOT EXISTS %1;").arg(conn->quoteIdent(db)));
    }
    if(opt.includeUseDb) {
        if(isMy)
            put(QStringLiteral("USE %1;").arg(conn->quoteIdent(db)));
        else if(conn->driverType() == SqlDriverType::Postgres)
            put(QStringLiteral("SET search_path TO %1;").arg(conn->quoteIdent(db)));
    }
    if(opt.fkChecksOff) {
        const QString fkOff = conn->sqlFkChecks(false);
        if(!fkOff.isEmpty())
            put(fkOff + QLatin1Char(';'));
    }
    const QString names = conn->sqlSetNames(QStringLiteral("utf8mb4"));
    if(!names.isEmpty())
        put(names + QLatin1Char(';'));
    put(QString());

    for(const QString &t : std::as_const(list)) {
        put(QStringLiteral("-- ----------------------------"));
        put(QStringLiteral("-- Table: %1").arg(conn->quoteIdent(t)));
        put(QStringLiteral("-- ----------------------------"));

        if(opt.structure) {
            if(opt.addDropTable)
                put(QStringLiteral("DROP TABLE IF EXISTS %1;").arg(conn->quoteIdent(t)));
            const QString ddl = conn->showCreate(QStringLiteral("TABLE"), db, t, error);
            if(ddl.isEmpty())
                return false;
            put(ddl + QLatin1Char(';'));
            put(QString());
        }

        if(!opt.data)
            continue;

        /* mysqldump/upstream style: the lock pair goes INTO the file, so the
         * restore replays them around its own INSERTs */
        if(opt.lockAroundInsert && isMy)
            put(QStringLiteral("LOCK TABLES %1 WRITE;").arg(conn->qualify(db, t)));

        /* "BLOB to HEX" is a choice on MySQL (raw bytes in a quoted literal
         * read back fine, as mysqldump writes them) and PostgreSQL (bytea
         * arrives as "\x…" text either way). SQLite would store raw bytes
         * back as TEXT, so its binary columns always go out as x'…'. */
        const QVector<bool> hexCols = opt.blobToHex || conn->driverType() == SqlDriverType::Sqlite
                                          ? binaryColumns(conn, db, t)
                                          : QVector<bool>();
        const QString select = QStringLiteral("SELECT * FROM %1").arg(conn->qualify(db, t));
        int inBatch = 0;
        bool streamOk =
            conn->streamQuery(select, error, nullptr,
                              [&](const QVector<QByteArray> &fields, const QVector<bool> &isNull) {
                                  if(inBatch == 0)
                                      out->write(QStringLiteral("INSERT INTO %1 VALUES\n")
                                                     .arg(conn->quoteIdent(t))
                                                     .toUtf8());
                                  else
                                      out->write(",\n");
                                  out->write(tuple(conn, fields, isNull, hexCols));
                                  if(++inBatch >= qMax(1, opt.rowsPerInsert)) {
                                      out->write(";\n");
                                      inBatch = 0;
                                  }
                                  return true;
                              });
        if(!streamOk)
            return false;
        if(inBatch > 0)
            out->write(";\n");
        /* PostgreSQL: the INSERTs above carry explicit ids, which a serial
         * column's sequence doesn't see — without this the restored table's
         * next INSERT collides with row 1 */
        if(conn->driverType() == SqlDriverType::Postgres)
            for(const QStringList &col : conn->listColumns(db, t).rows)
                if(col.value(4).startsWith(QLatin1String("nextval(")))
                    put(QStringLiteral("SELECT setval(pg_get_serial_sequence('%1', '%2'), "
                                       "COALESCE(MAX(%3), 1), MAX(%3) IS NOT NULL) FROM %4;")
                            .arg(QString(conn->quoteIdent(t)).replace('\'', QStringLiteral("''")),
                                 QString(col.value(0)).replace('\'', QStringLiteral("''")),
                                 conn->quoteIdent(col.value(0)), conn->quoteIdent(t)));
        put(QString());

        if(opt.lockAroundInsert && isMy)
            put(QStringLiteral("UNLOCK TABLES;"));
    }

    /* PostgreSQL: foreign keys last, once every table exists (MySQL's SHOW
     * CREATE TABLE carries them inline, created regardless of order with
     * FOREIGN_KEY_CHECKS=0; SQLite doesn't check the target at CREATE) */
    if(opt.structure && conn->driverType() == SqlDriverType::Postgres) {
        bool header = false;
        for(const QString &t : std::as_const(list)) {
            QString fkError;
            const QString fks = conn->showCreate(QStringLiteral("FOREIGN KEYS"), db, t, &fkError);
            if(!fkError.isEmpty()) {
                if(error)
                    *error = fkError;
                return false;
            }
            if(fks.isEmpty())
                continue;
            if(!header) {
                put(QStringLiteral("-- ----------------------------"));
                put(QStringLiteral("-- Foreign keys"));
                put(QStringLiteral("-- ----------------------------"));
                header = true;
            }
            put(fks + QLatin1Char(';'));
        }
        if(header)
            put(QString());
    }

    if(opt.routines && !writeObjects(conn, db, opt, out, error))
        return false;

    if(opt.fkChecksOff) {
        const QString fkOn = conn->sqlFkChecks(true);
        if(!fkOn.isEmpty())
            put(fkOn + QLatin1Char(';'));
    }
    if(opt.singleTransaction && !conn->query(QStringLiteral("COMMIT"), nullptr, error))
        return false;
    if(opt.lockTablesForRead && isMy &&
       !conn->query(QStringLiteral("UNLOCK TABLES"), nullptr, error))
        return false;
    return true;
}

bool SqlDump::writeObjects(IDbConnection *conn, const QString &db, const Options &opt,
                           QIODevice *out, QString *)
{
    const bool isMy = conn->driverType() == SqlDriverType::Mysql;
    const auto put = [&](const QString &line) {
        out->write(line.toUtf8());
        out->write("\n");
    };
    /* DEFINER and the source database's qualifier stripped, as for a copy:
     * the restore lands wherever it is run */
    static const QRegularExpression kDefiner(QStringLiteral("DEFINER=`[^`]*`@`[^`]*` "));
    /* one object; an empty DDL (a kind the server lacks) is left out */
    const auto object = [&](const QString &label, const QString &kind, const QString &name,
                            const QString &drop, bool compound) {
        QString err;
        QString ddl = conn->showCreate(kind, db, name, &err);
        if(ddl.isEmpty())
            return;
        ddl.remove(kDefiner).replace(QStringLiteral("`%1`.").arg(db), QString());
        put(QStringLiteral("/* %1 structure for %2 */").arg(label, conn->quoteIdent(name)));
        const QString end = isMy && compound ? QStringLiteral("$$") : QStringLiteral(";");
        if(isMy && compound)
            put(QStringLiteral("DELIMITER $$"));
        if(opt.addDropTable && !drop.isEmpty())
            put(drop + end);
        put(ddl + end);
        if(isMy && compound)
            put(QStringLiteral("DELIMITER ;"));
        put(QString());
    };

    for(const QStringList &row : conn->listRoutines(db).rows) {
        const QString kw = row.value(1) == QStringLiteral("PROCEDURE") ? QStringLiteral("PROCEDURE")
                                                                       : QStringLiteral("FUNCTION");
        object(kw.left(1) + kw.mid(1).toLower(), kw, row.value(0),
               isMy ? QStringLiteral("DROP %1 IF EXISTS %2").arg(kw, conn->quoteIdent(row.value(0)))
                    : QString(),
               true);
    }
    for(const QString &v : conn->listTables(db, QStringLiteral("VIEW")))
        object(QStringLiteral("View"), QStringLiteral("VIEW"), v,
               QStringLiteral("DROP VIEW IF EXISTS %1").arg(conn->quoteIdent(v)), false);
    /* a PostgreSQL trigger's DROP needs its table: a restore goes into an
     * empty database anyway */
    for(const QString &t : conn->listTriggers(db))
        object(QStringLiteral("Trigger"), QStringLiteral("TRIGGER"), t,
               conn->driverType() == SqlDriverType::Postgres
                   ? QString()
                   : QStringLiteral("DROP TRIGGER IF EXISTS %1").arg(conn->quoteIdent(t)),
               true);
    for(const QString &e : conn->listEvents(db))
        object(QStringLiteral("Event"), QStringLiteral("EVENT"), e,
               QStringLiteral("DROP EVENT IF EXISTS %1").arg(conn->quoteIdent(e)), true);
    return true;
}

bool SqlDump::forEachStatement(IDbConnection *conn, const QString &db, const QStringList &tables,
                               const Options &opt, const std::function<bool(const QString &)> &exec,
                               QString *error)
{
    if(!conn) {
        if(error)
            *error = QStringLiteral("no connection");
        return false;
    }
    QStringList list = tables;
    if(list.isEmpty()) {
        list = baseTables(conn, db, error);
        if(list.isEmpty() && error && !error->isEmpty())
            return false;
    }

    if(!exec(conn->sqlFkChecks(false)))
        return false;

    for(const QString &t : std::as_const(list)) {
        if(opt.structure) {
            if(opt.addDropTable &&
               !exec(QStringLiteral("DROP TABLE IF EXISTS %1").arg(conn->quoteIdent(t))))
                return false;
            const QString ddl = conn->showCreate(QStringLiteral("TABLE"), db, t, error);
            if(ddl.isEmpty() || !exec(ddl))
                return false;
        }
        if(!opt.data)
            continue;

        QString batch;
        int inBatch = 0;
        bool execFailed = false;
        const auto flush = [&] {
            if(inBatch == 0)
                return true;
            const bool ok = exec(batch);
            batch.clear();
            inBatch = 0;
            return ok;
        };
        /* the statements travel as QString to exec(): binary columns have
         * to be hex literals to survive that (see tuple()) */
        const QVector<bool> hexCols = binaryColumns(conn, db, t);
        const QString select = QStringLiteral("SELECT * FROM %1").arg(conn->qualify(db, t));
        bool streamOk = conn->streamQuery(
            select, error, nullptr,
            [&](const QVector<QByteArray> &fields, const QVector<bool> &isNull) {
                if(inBatch == 0)
                    batch = QStringLiteral("INSERT INTO %1 VALUES\n").arg(conn->quoteIdent(t));
                else
                    batch += QStringLiteral(",\n");
                batch += QString::fromUtf8(tuple(conn, fields, isNull, hexCols));
                if(++inBatch >= qMax(1, opt.rowsPerInsert) && !flush()) {
                    execFailed = true;
                    return false;
                }
                return true;
            });
        if(!streamOk || execFailed)
            return false;
        if(!flush())
            return false;
    }

    if(opt.routines) {
        /* strip DEFINER=`u`@`h` (MySQL) and the source-db qualifier — the
         * caller has USEd the target db, so unqualified names land there */
        static const QRegularExpression kDefiner(QStringLiteral("DEFINER=`[^`]*`@`[^`]*` "));
        const auto clean = [&](QString s) {
            return s.remove(kDefiner).replace(QStringLiteral("`%1`.").arg(db), QString());
        };
        /* showCreate failure on an unsupported kind yields an empty DDL —
         * skipped (e.g. SQLite: routines/events don't exist, and its
         * triggers already replay as complete CREATE TRIGGER statements) */
        const auto ddlFor = [&](const QString &kind, const QString &name) {
            QString err;
            return clean(conn->showCreate(kind, db, name, &err));
        };

        for(const QString &v : conn->listTables(db, QStringLiteral("VIEW"))) {
            const QString ddl = ddlFor(QStringLiteral("VIEW"), v);
            if(!ddl.isEmpty() && !exec(ddl))
                return false;
        }
        for(const QStringList &row : conn->listRoutines(db).rows) {
            const QString kw = row.value(1) == QStringLiteral("PROCEDURE")
                                   ? QStringLiteral("PROCEDURE")
                                   : QStringLiteral("FUNCTION");
            const QString ddl = ddlFor(kw, row.value(0));
            if(!ddl.isEmpty() && !exec(ddl))
                return false;
        }
        for(const QString &t : conn->listTriggers(db)) {
            const QString ddl = ddlFor(QStringLiteral("TRIGGER"), t);
            if(!ddl.isEmpty() && !exec(ddl))
                return false;
        }
        for(const QString &e : conn->listEvents(db)) {
            const QString ddl = ddlFor(QStringLiteral("EVENT"), e);
            if(!ddl.isEmpty() && !exec(ddl))
                return false;
        }
    }

    const QString fkOn = conn->sqlFkChecks(true);
    return fkOn.isEmpty() || exec(fkOn);
}
