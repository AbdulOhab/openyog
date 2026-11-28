/* OpenYog — SQL dump writer (Database > Backup/Export > Backup As SQL Dump).
 * Mirrors the essentials of upstream ExportData/ExportBatch: per table an
 * optional DROP, the SHOW CREATE TABLE statement, then batched INSERTs.
 * Runs on the calling thread against the live browsing connection — fine for
 * the sizes a desktop client dumps interactively; a threaded path can come
 * later if it matters. */
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

class IDbConnection;
class QIODevice;

namespace SqlDump {

struct Options
{
    bool addDropTable = true;
    bool structure = true;
    bool data = true;
    /* also views/procs/funcs/triggers/events (DEFINER stripped): a backup
     * holds the whole database by default, as upstream's object tree starts
     * with every kind ticked */
    bool routines = true;
    int rowsPerInsert = 100;
    /* session 113 — upstream's SQL-dump dialog options (SQLyog.rc
     * IDC_CHK_*): all default to upstream's own defaults */
    bool fkChecksOff = true;        /* SET FOREIGN_KEY_CHECKS=0 / equivalents */
    bool singleTransaction = false; /* one consistent read view for the dump */
    bool lockTablesForRead = false; /* MySQL: LOCK TABLES … READ LOCAL around it */
    bool flushLogs = false;         /* MySQL: FLUSH LOGS before dumping */
    bool lockAroundInsert = false;  /* MySQL: LOCK TABLES t WRITE around INSERTs */
    bool includeUseDb = false;      /* "USE `db`" (PG: SET search_path) header */
    bool includeCreateDb = false;   /* CREATE DATABASE/SCHEMA IF NOT EXISTS */
    bool blobToHex = false;         /* binary columns dumped as hex literals */
};

/* Dump `tables` (or every base table in `db` when empty) into `out`.
 * Returns true on success; on failure returns false and sets *error. */
bool write(IDbConnection *conn, const QString &db, const QStringList &tables, const Options &opt,
           QIODevice *out, QString *error);

/* Only the database's procedures/functions, views, triggers and events, in
 * that order (a view can call a function), each with its DROP … IF EXISTS
 * when opt.addDropTable: what write() appends with opt.routines, and the
 * dump dialog's own file in file-per-object mode. MySQL bodies go between
 * DELIMITER $$ lines, as upstream's dump writes them; PostgreSQL's are
 * dollar-quoted already and SQLite's sqlite3 reads a trigger whole. */
bool writeObjects(IDbConnection *conn, const QString &db, const Options &opt, QIODevice *out,
                  QString *error);

/* The database as one statement at a time (no trailing ';', no comments):
 * base tables (CREATE from SHOW CREATE TABLE, so constraints/FKs survive) +
 * batched INSERTs, and — with opt.routines — views / procedures / functions /
 * triggers / events (DEFINER stripped, source-db qualifier removed; the caller
 * must have USE'd the target). Handed to `exec` to replay onto another conn.
 * Stops and returns false if `exec` returns false (then *error is whatever
 * exec left, or unset). */
bool forEachStatement(IDbConnection *conn, const QString &db, const QStringList &tables,
                      const Options &opt, const std::function<bool(const QString &stmt)> &exec,
                      QString *error);

/* one value as an SQL literal for `c`'s dialect: NULL, a quoted escaped
 * string, or with `hex` (a binary column) a hex literal */
QByteArray literal(IDbConnection *c, const QByteArray &value, bool isNull, bool hex);

/* which of `table`'s columns hold binary data (blob, binary, bytea), in
 * listColumns() order */
QVector<bool> binaryColumns(IDbConnection *c, const QString &db, const QString &table);

} // namespace SqlDump
