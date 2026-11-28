/* OpenYog — unit tests for qt/ScriptRun (Execute SQL Script) on real SQLite
 * databases: every statement of a file run in order, a failed one logged
 * with its line and passed over or stopped on, a cancel, a file that isn't
 * UTF-8, and a statement longer than one read of the file. */
#include "ScriptRun.h"
#include "db/SqliteConnection.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <sqlite3.h>

namespace {

std::unique_ptr<SqliteConnection> open(const QString &file)
{
    sqlite3 *db = nullptr;
    sqlite3_open(file.toUtf8().constData(), &db);
    return std::make_unique<SqliteConnection>(db);
}

QString write(const QTemporaryDir &dir, const QString &name, const QByteArray &bytes)
{
    const QString path = dir.filePath(name);
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(bytes);
    return path;
}

/* one column of every row, in order */
QStringList column(SqliteConnection *c, const QString &sql)
{
    DbResultSet rs;
    c->query(sql, &rs, nullptr);
    QStringList out;
    for(const QStringList &row : rs.rows)
        out << row.value(0);
    return out;
}

/* a script whose 5th line fails (no such table) */
const QByteArray kScript = "-- made by tst_scriptrun\n"
                           "CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT);\n"
                           "INSERT INTO t VALUES (1, 'এক');\n"
                           "INSERT INTO t VALUES (2, 'a;b');\n"
                           "INSERT INTO missing VALUES (3);\n"
                           "INSERT INTO t VALUES (4,\n'four');\n"
                           "SELECT * FROM t;\n";

} // namespace

class TestScriptRun : public QObject
{
    Q_OBJECT

private slots:
    void runsEveryStatement();
    void logsAndPassesOverAnError();
    void stopsOnTheFirstError();
    void cancels();
    void aStoppedStatementIsNotAnError();
    void aStatementThatIsNotUtf8FailsAlone();
    void runsAStatementLongerThanOneRead();
};

void TestScriptRun::runsEveryStatement()
{
    QTemporaryDir dir;
    const QString script = write(dir, "ok.sql",
                                 "\xEF\xBB\xBF"
                                 "CREATE TABLE t (n INTEGER);\nINSERT INTO t VALUES (1);\n"
                                 "INSERT INTO t VALUES (2)");
    auto c = open(dir.filePath("db.sqlite"));
    ScriptRun::Options options;
    options.file = script;
    const ScriptRun::Result r = ScriptRun::run(c.get(), options);
    QCOMPARE(r.outcome, ScriptRun::Outcome::Success);
    QCOMPARE(r.progress.statements, 3);
    QCOMPARE(r.progress.errors, 0);
    QCOMPARE(r.progress.bytesRead, r.progress.fileSize);
    QCOMPARE(column(c.get(), "SELECT n FROM t ORDER BY n"), (QStringList{"1", "2"}));
}

void TestScriptRun::logsAndPassesOverAnError()
{
    QTemporaryDir dir;
    auto c = open(dir.filePath("db.sqlite"));
    ScriptRun::Options options;
    options.file = write(dir, "s.sql", kScript);
    options.errorFile = dir.filePath("errors.log");
    qint64 calls = 0;
    const ScriptRun::Result r = ScriptRun::run(c.get(), options, [&](const ScriptRun::Progress &) {
        ++calls;
        return true;
    });
    QCOMPARE(r.outcome, ScriptRun::Outcome::SuccessWithErrors);
    QCOMPARE(r.progress.statements, 6);
    QCOMPARE(r.progress.errors, 1);
    QCOMPARE(calls, 6);
    QCOMPARE(column(c.get(), "SELECT name FROM t ORDER BY id"),
             (QStringList{QStringLiteral("এক"), "a;b", "four"}));
    QFile log(options.errorFile);
    QVERIFY(log.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(log.readAll());
    QVERIFY2(text.contains("Query:\nINSERT INTO missing VALUES (3)"), qPrintable(text));
    QVERIFY2(text.contains("Line no.: 5"), qPrintable(text));
    QVERIFY2(text.contains("missing"), qPrintable(text));
}

void TestScriptRun::stopsOnTheFirstError()
{
    QTemporaryDir dir;
    auto c = open(dir.filePath("db.sqlite"));
    ScriptRun::Options options;
    options.file = write(dir, "s.sql", kScript);
    options.abortOnError = true;
    const ScriptRun::Result r = ScriptRun::run(c.get(), options);
    QCOMPARE(r.outcome, ScriptRun::Outcome::StoppedOnError);
    QCOMPARE(r.progress.statements, 4);
    QVERIFY2(r.message.startsWith("Line 5: "), qPrintable(r.message));
    QCOMPARE(column(c.get(), "SELECT id FROM t ORDER BY id"), (QStringList{"1", "2"}));
}

void TestScriptRun::cancels()
{
    QTemporaryDir dir;
    auto c = open(dir.filePath("db.sqlite"));
    ScriptRun::Options options;
    options.file = write(dir, "s.sql", kScript);
    const ScriptRun::Result r = ScriptRun::run(
        c.get(), options, [](const ScriptRun::Progress &p) { return p.statements < 2; });
    QCOMPARE(r.outcome, ScriptRun::Outcome::Cancelled);
    QCOMPARE(r.progress.statements, 2);
    QCOMPARE(column(c.get(), "SELECT count(*) FROM t"), QStringList{"1"});
}

void TestScriptRun::aStoppedStatementIsNotAnError()
{
    /* Stop cancels the running statement on the server, which then fails:
     * the 4th statement here stands for it */
    QTemporaryDir dir;
    auto c = open(dir.filePath("db.sqlite"));
    ScriptRun::Options options;
    options.file = write(dir, "s.sql", kScript);
    options.errorFile = dir.filePath("errors.log");
    options.stopRequested = [] { return true; };
    const ScriptRun::Result r = ScriptRun::run(c.get(), options);
    QCOMPARE(r.outcome, ScriptRun::Outcome::Cancelled);
    QCOMPARE(r.progress.statements, 3);
    QCOMPARE(r.progress.errors, 0);
    QVERIFY(!QFile::exists(options.errorFile));
}

void TestScriptRun::aStatementThatIsNotUtf8FailsAlone()
{
    /* SQLite takes text only: the statement with raw bytes fails, saying
     * why, and the file goes on (MySQL sends such bytes as they are) */
    QTemporaryDir dir;
    auto c = open(dir.filePath("db.sqlite"));
    ScriptRun::Options options;
    options.file = write(dir, "bad.sql",
                         "CREATE TABLE t (b BLOB);\nINSERT INTO t VALUES ('\xFF\xFE');\n"
                         "INSERT INTO t VALUES ('ok');\n");
    const ScriptRun::Result r = ScriptRun::run(c.get(), options);
    QCOMPARE(r.outcome, ScriptRun::Outcome::SuccessWithErrors);
    QCOMPARE(r.progress.statements, 3);
    QCOMPARE(r.progress.errors, 1);
    QCOMPARE(column(c.get(), "SELECT b FROM t"), QStringList{"ok"});

    options.file = dir.filePath("none.sql");
    QCOMPARE(ScriptRun::run(c.get(), options).outcome, ScriptRun::Outcome::FileError);
}

void TestScriptRun::runsAStatementLongerThanOneRead()
{
    /* 3 MB in one line and one statement, then Bengali text: the reads grow
     * past the statement, and no character is cut in two */
    QTemporaryDir dir;
    QByteArray script = "CREATE TABLE t (id INTEGER, v TEXT);\nINSERT INTO t VALUES (1, '";
    script += QByteArray(3 * 1024 * 1024, 'x');
    script += "');\n";
    for(int i = 2; i < 20000; ++i)
        script += "INSERT INTO t VALUES (" + QByteArray::number(i) + ", 'বাংলা লেখা " +
                  QByteArray::number(i) + "');\n";
    auto c = open(dir.filePath("db.sqlite"));
    ScriptRun::Options options;
    options.file = write(dir, "big.sql", script);
    const ScriptRun::Result r = ScriptRun::run(c.get(), options);
    QCOMPARE(r.outcome, ScriptRun::Outcome::Success);
    QCOMPARE(r.progress.statements, 20000);
    QCOMPARE(column(c.get(), "SELECT length(v) FROM t WHERE id = 1"),
             QStringList{QString::number(3 * 1024 * 1024)});
    QCOMPARE(column(c.get(), "SELECT v FROM t WHERE id = 19999"),
             QStringList{QStringLiteral("বাংলা লেখা 19999")});
}

QTEST_GUILESS_MAIN(TestScriptRun)
#include "tst_scriptrun.moc"
