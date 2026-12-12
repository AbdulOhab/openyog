/* OpenYog — standalone selftests: result export formats, menu shortcuts, statementAt(), keyword
 * case, the embedded icons, the Custom Filter's WHERE, the OS keychain, autocomplete, and the
 * connection manager's saved list.
 * Declared in Selftest.h; qt/main.cpp runs one per flag. */
#include "Selftest.h"
#include "MainWindow.h"
#include "ConnectionDialog.h"
#include "ConnectionParams.h"
#include "ConnectionStore.h"
#include "ResultExport.h"
#include "SqlSplit.h"
#include "SecretStore.h"
#include "SqlEditor.h"
#include <Qsci/qscilexersql.h>
#include "CustomFilterDialog.h"
#include "Icons.h"
#include "Theme.h"
#include "db/IDbConnection.h"
#include "db/IDbDriver.h"
#include "ObjectBrowser.h"
#include "IndexDialog.h"
#include "ConnectionTab.h"

#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QDir>
#include <QKeyEvent>
#include <QKeySequence>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QStandardPaths>
#include <QTextStream>
#include <functional>
#include <utility>
#include <memory>
#include <QListWidget>
#include <QLineEdit>

namespace Selftest {

/* --exporttest=DIR — write a fixed 3-row grid in every format and
 * check the output has the expected shape/markers */
int exportTest(const QString &dir)
{
    const QStringList headers = {QStringLiteral("id"), QStringLiteral("name"),
                                 QStringLiteral("note")};
    const QStringList vals = {QStringLiteral("1"), QStringLiteral("Ann,B"),  QStringLiteral("ok"),
                              QStringLiteral("2"), QStringLiteral("Q\"x\""), QStringLiteral("NULL"),
                              QStringLiteral("3"), QStringLiteral("<t>"),    QStringLiteral("a'b")};
    const auto cell = [&](int r, int c) { return vals.at(r * 3 + c); };
    struct T
    {
        ResultExport::Format f;
        const char *name, *must;
    };
    const QList<T> ts = {
        {ResultExport::Format::Csv, "csv", "\"Ann,B\""},
        {ResultExport::Format::Tsv, "tsv", "Ann,B\t"},
        {ResultExport::Format::Html, "html", "<td>&lt;t&gt;</td>"},
        {ResultExport::Format::Json, "json", "\"note\": null"},
        {ResultExport::Format::Markdown, "md", "| id | name | note |"},
        {ResultExport::Format::Xml, "xml", "<note xsi:nil=\"true\"/>"},
        {ResultExport::Format::Sql, "sql", "'a\\'b'"},
        {ResultExport::Format::Excel, "xls", "mso-application"},
    };
    bool ok = true;
    ResultExport::Options opt;
    for(const T &t : ts) {
        const QString p = dir + QStringLiteral("/exporttest.") + t.name;
        QString err;
        bool w = ResultExport::write(p, t.f, headers, cell, 3, 3, opt, &err);
        QString body;
        if(w) {
            QFile fh(p);
            if(fh.open(QIODevice::ReadOnly))
                body = QString::fromUtf8(fh.readAll());
        }
        const bool has = body.contains(QString::fromUtf8(t.must));
        ok = ok && w && has;
        QTextStream(stdout) << "exporttest " << t.name << ": wrote=" << w << " marker=" << has
                            << (w && has ? "  PASS\n" : "  FAIL\n");
    }
    /* SQL with structure */
    {
        ResultExport::Options so;
        so.sqlStructure = true;
        so.sqlTable = QStringLiteral("t1");
        so.sqlCreate = QStringLiteral("CREATE TABLE `t1` (`id` INT)");
        const QString p = dir + QStringLiteral("/exporttest_struct.sql");
        QString err;
        bool w = ResultExport::write(p, ResultExport::Format::Sql, headers, cell, 3, 3, so, &err);
        QString body;
        QFile fh(p);
        if(w && fh.open(QIODevice::ReadOnly))
            body = QString::fromUtf8(fh.readAll());
        const bool has = body.contains(QStringLiteral("DROP TABLE IF EXISTS `t1`")) &&
                         body.contains(QStringLiteral("CREATE TABLE `t1`")) &&
                         body.contains(QStringLiteral("INSERT INTO `t1`"));
        ok = ok && w && has;
        QTextStream(stdout) << "exporttest sql+structure: wrote=" << w << " marker=" << has
                            << (w && has ? "  PASS\n" : "  FAIL\n");
    }
    /* SQL, non-MySQL dialect: double-quoted identifiers, and the
     * embedded single quote must be doubled (ANSI) rather than
     * backslash-escaped (MySQL) — backslash isn't an escape
     * character in a Postgres/SQLite string literal by default */
    {
        ResultExport::Options po;
        po.driver = SqlDriverType::Postgres;
        po.sqlStructure = true;
        po.sqlTable = QStringLiteral("t1");
        po.sqlCreate = QStringLiteral("CREATE TABLE \"t1\" (\"id\" integer)");
        const QString p = dir + QStringLiteral("/exporttest_pg.sql");
        QString err;
        bool w = ResultExport::write(p, ResultExport::Format::Sql, headers, cell, 3, 3, po, &err);
        QString body;
        QFile fh(p);
        if(w && fh.open(QIODevice::ReadOnly))
            body = QString::fromUtf8(fh.readAll());
        const bool has =
            body.contains(QStringLiteral("DROP TABLE IF EXISTS \"t1\"")) &&
            body.contains(QStringLiteral("INSERT INTO \"t1\" (\"id\", \"name\", \"note\")")) &&
            body.contains(QStringLiteral("'a''b'")) && !body.contains(QStringLiteral("\\'"));
        ok = ok && w && has;
        QTextStream(stdout) << "exporttest sql pg-dialect: wrote=" << w << " marker=" << has
                            << (w && has ? "  PASS\n" : "  FAIL\n");
    }
    return ok ? 0 : 1;
}

/* --shortcuttest — build the main window and check the menu accelerators
 * that used to be display-only hints now resolve to real key sequences */
int shortcutTest(int &argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    MainWindow w;
    const QList<QAction *> acts = w.findChildren<QAction *>();
    int hinted = 0, wired = 0;
    const QStringList wantKeys = {QStringLiteral("F9"),           QStringLiteral("Ctrl+F9"),
                                  QStringLiteral("Ctrl+T"),       QStringLiteral("Ctrl+F"),
                                  QStringLiteral("Ctrl+Shift+E"), QStringLiteral("Ctrl+D"),
                                  QStringLiteral("F5"),           QStringLiteral("Ctrl+U")};
    QStringList haveKeys;
    for(QAction *ac : acts) {
        if(ac->text().contains(QLatin1Char('\t'))) {
            ++hinted;
            if(!ac->shortcut().isEmpty())
                ++wired;
        }
        if(!ac->shortcut().isEmpty())
            haveKeys << ac->shortcut().toString(QKeySequence::PortableText);
    }
    bool ok = true;
    for(const QString &k : wantKeys) {
        const bool has = haveKeys.contains(k);
        ok = ok && has;
        QTextStream(stdout) << "shortcuttest " << k << ": " << (has ? "PASS\n" : "FAIL\n");
    }
    QTextStream(stdout) << "shortcuttest: " << wired << "/" << hinted
                        << " hinted menu actions now have a real shortcut\n";
    return ok ? 0 : 1;
}

/* --stmtattest — statementAt() picks the right statement for a cursor */
int stmtAtTest()
{
    const QString sql = QStringLiteral("SELECT 1;\nSELECT 2;\nDELIMITER $$\n"
                                       "CREATE PROCEDURE p() BEGIN SELECT 3; END$$\n"
                                       "DELIMITER ;\nSELECT 4;\n");
    struct C
    {
        int pos;
        const char *want;
    };
    const C cs[] = {
        {3, "SELECT 1"},
        {14, "SELECT 2"},
        {55, "CREATE PROCEDURE p() BEGIN SELECT 3; END"},
        {int(sql.size()) - 2, "SELECT 4"},
    };
    bool ok = true;
    for(const C &c : cs) {
        const QString got = statementAt(sql, c.pos);
        const bool pass = got == QString::fromUtf8(c.want);
        ok = ok && pass;
        QTextStream(stdout) << "stmtattest pos " << c.pos << ": "
                            << (pass ? "PASS" : "FAIL got=[" + got + "]") << "\n";
    }
    return ok ? 0 : 1;
}

/* --casetest — keyword display case, upstream EditorFont::SetCase's
 * behavior: lowercase typed text RENDERS uppercase (SCI_STYLESETCASE
 * on the keyword style) while the buffer keeps the typed case */
int caseTest(int &argc, char **argv)
{
    QApplication app(argc, argv);
    const QString sql = QStringLiteral("select id, name from t1 where id = 1;");
    SqlEditor ed;
    ed.resize(560, 140);
    ed.setPlainText(sql);
    const int got = ed.SendScintilla(QsciScintillaBase::SCI_STYLEGETCASE, QsciLexerSQL::Keyword);
    const bool upper = got == QsciScintillaBase::SC_CASE_UPPER;
    const bool kept = ed.text() == sql;
    ed.grab().save(QStringLiteral("/tmp/openyog-casetest.png"));
    QTextStream(stdout) << "casetest: keyword-style-case=" << got << " ("
                        << (upper ? "UPPER" : "NOT-UPPER")
                        << "), buffer-kept=" << (kept ? "yes" : "NO")
                        << ", shot=/tmp/openyog-casetest.png\n";
    return upper && kept ? 0 : 1;
}

/* --icontest — every bitmap the UI draws actually decodes. Catches two
 * failure modes that are both silent at runtime, because a QIcon that
 * cannot load just draws nothing and leaves a text-only toolbar:
 *   1. include/bitmaps not compiled into the binary (the files used to
 *      be read from <exe>/../include/bitmaps, a path that exists only
 *      inside a build tree — never in a deployed Windows folder);
 *   2. .ico decoding unavailable. ICO is an imageformats PLUGIN, not a
 *      built-in QtGui format, so a Windows deploy without
 *      imageformats/qico.dll fails every icon even with the files
 *      embedded. Linux never sees this — the distro Qt has the plugin.
 * Decoding is forced via pixmap(): QIcon::isNull() is false for any
 * icon built from a filename, present or not, so it proves nothing. */
int iconTest(int &argc, char **argv)
{
    QApplication app(argc, argv);
    const QStringList embedded = QDir(QStringLiteral(":/bitmaps")).entryList(QDir::Files);
    QStringList failed;
    for(const QString &f : embedded)
        if(QIcon(Icons::path(f)).pixmap(16, 16).isNull())
            failed << f;
    /* a few names the main toolbar and browser tree ask for by hand,
     * so a glob that silently matched nothing can't pass this */
    const QStringList required = {
        QStringLiteral("execute_16.ico"), QStringLiteral("refresh_16.ico"),
        QStringLiteral("table.ico"),      QStringLiteral("discon.ICO"),
        QStringLiteral("connection.png"),
    };
    QStringList missing;
    for(const QString &f : required)
        if(QIcon(Icons::path(f)).pixmap(16, 16).isNull())
            missing << f;
    /* contact sheet of every embedded bitmap — wine swallows this
     * app's stdout, so under wine the PNG is the only readable proof
     * (same trick --casetest uses). Painted straight onto a QImage:
     * no widgets, so a fontless wine prefix can't tofu it. */
    const int cell = 34, cols = 16;
    QImage sheet(cols * cell, ((embedded.size() + cols - 1) / cols) * cell, QImage::Format_ARGB32);
    sheet.fill(Qt::white);
    {
        QPainter p(&sheet);
        for(int i = 0; i < embedded.size(); ++i)
            p.drawPixmap((i % cols) * cell + 1, (i / cols) * cell + 1,
                         QIcon(Icons::path(embedded[i])).pixmap(32, 32));
    }
    sheet.save(QStringLiteral("/tmp/openyog-icontest.png"));

    const bool ok = !embedded.isEmpty() && failed.isEmpty() && missing.isEmpty();
    QTextStream(stdout) << "icontest: embedded=" << embedded.size()
                        << " decoded=" << (embedded.size() - failed.size())
                        << " required-ok=" << (required.size() - missing.size()) << "/"
                        << required.size() << " sheet=/tmp/openyog-icontest.png\n";
    if(!failed.isEmpty())
        QTextStream(stdout) << "  undecodable: " << failed.mid(0, 8).join(u' ')
                            << (failed.size() > 8 ? " …" : "") << "\n";
    if(!missing.isEmpty())
        QTextStream(stdout) << "  MISSING required: " << missing.join(u' ') << "\n";
    if(embedded.isEmpty())
        QTextStream(stdout) << "  :/bitmaps is empty — the generated "
                               "bitmaps.qrc never made it into the binary\n";
    QTextStream(stdout) << "icontest: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok ? 0 : 1;
}

int filterTest()
{
    /* Custom Filter dialog's WHERE-building — the part faithfully
     * ported from upstream src/SortAndFilter.cpp's SetFilterString()/
     * ProcessFilter(): NULL detection, LIKE's leading/trailing '%'
     * stripping, AND-joining, blank rows skipped */
    const auto qi = [](const QString &c) { return QStringLiteral("`%1`").arg(c); };
    const auto esc = [](const QString &v) { return QString(v).replace("'", "''"); };
    using Row = CustomFilterDialog::Row;
    struct C
    {
        QVector<Row> rows;
        const char *want;
    };
    const C cs[] = {
        {{{"city", "=", "Dhaka"}}, "`city` = 'Dhaka'"},
        {{{"city", "=", "NULL"}}, "`city` IS NULL"},
        {{{"city", "<>", "(null)"}}, "`city` IS NOT NULL"},
        {{{"name", "LIKE", "%foo%"}}, "`name` LIKE '%foo%'"},
        {{{"name", "LIKE", "foo%"}}, "`name` LIKE 'foo%'"},
        {{{"name", "LIKE", "%foo"}}, "`name` LIKE '%foo'"},
        {{{"name", "LIKE", "foo"}}, "`name` LIKE 'foo'"},
        {{{"id", ">", "10"}, {}, {"city", "=", "Dhaka"}}, "`id` > '10' AND `city` = 'Dhaka'"},
        {{}, ""},
    };
    bool ok = true;
    for(const C &c : cs) {
        const QString got = CustomFilterDialog::buildWhere(c.rows, qi, esc);
        const bool pass = got == QString::fromUtf8(c.want);
        ok = ok && pass;
        QTextStream(stdout) << "filtertest [" << c.want
                            << "]: " << (pass ? "PASS" : "FAIL got=[" + got + "]") << "\n";
    }
    return ok ? 0 : 1;
}

/* --keychaintest — saved passwords reach the OS keychain and come back: a
 * secret written, read and deleted through SecretStore, then a saved
 * connection whose password must be in the keychain, not in
 * connections.ini. It uses the keychain and config of whoever runs it (a
 * "selftest/" key and an "openyog-selftest" connection, both removed again
 * at the end), so run it somewhere disposable: a wine prefix of its own, a
 * CI runner. */
int keychainTest(int &argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("OpenYog")); /* as main() names it */
    QApplication::setOrganizationName(QStringLiteral("OpenYog"));
#ifndef OPENYOG_HAVE_KEYCHAIN
    QTextStream(stdout) << "keychaintest: built without QtKeychain\n";
    return 1;
#endif
    bool ok = true;
    const auto check = [&](bool pass, const char *what) {
        ok = ok && pass;
        QTextStream(stdout) << "keychaintest " << what << (pass ? "  PASS\n" : "  FAIL\n");
    };
    const QString secret = QStringLiteral("p@ss wörd ✓");
    QString got;

    const QString key = QStringLiteral("selftest/keychain");
    check(SecretStore::write(key, secret), "write");
    check(SecretStore::read(key, &got) && got == secret, "read back");
    check(SecretStore::remove(key), "remove");
    check(!SecretStore::read(key, &got), "gone after remove");

    ConnectionParams cp;
    cp.name = QStringLiteral("openyog-selftest");
    cp.user = QStringLiteral("selftest");
    cp.password = secret;
    ConnectionStore::save(cp);
    QByteArray iniText;
    { /* closed again before the remove below: wyIni rewrites the file under an
       * exclusive lock, which an open handle makes fail on Windows */
        QFile ini(QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
                      .filePath(QStringLiteral("connections.ini")));
        if(ini.open(QIODevice::ReadOnly))
            iniText = ini.readAll();
    }
    check(iniText.contains("password_in_keychain=1") &&
              !iniText.contains(secret.toUtf8().toBase64()),
          "connections.ini only flags the password");
    ConnectionParams back;
    check(ConnectionStore::load(cp.name, &back) && back.password == secret,
          "the saved connection's password comes back");
    ConnectionStore::remove(cp.name);
    check(!ConnectionStore::storedNames().contains(cp.name), "the connection is removed");
    check(!SecretStore::read(QStringLiteral("connection/") + cp.name, &got),
          "removing the connection removes its password");
    return ok ? 0 : 1;
}

int compTest(int &argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    SqlEditor ed;
    ed.setCompletions(
        {QStringLiteral("employees"), QStringLiteral("emp_dept"), QStringLiteral("orders")});
    const auto countFor = [&ed](const QString &sql) {
        ed.setPlainText(sql);
        ed.moveCursorToEnd();
        ed.triggerCompletion();
        return ed.completionCountForTest();
    };
    /* 1. generic fallback (no schema split) */
    const int n = countFor(QStringLiteral("SELECT emp"));
    bool ok = n >= 2;
    QTextStream(stdout) << "comptest: 'SELECT emp' = " << n << (ok ? "  PASS\n" : "  FAIL\n");
    /* 2. clause-aware routing */
    ed.setCompletions({});
    ed.setSchema({QStringLiteral("employees"), QStringLiteral("emp_dept")},
                 {QStringLiteral("emp_id"), QStringLiteral("emp_name"), QStringLiteral("hire_dt")});
    const int t = countFor(QStringLiteral("SELECT * FROM emp"));
    const int col = countFor(QStringLiteral("SELECT emp"));
    const int colW = countFor(QStringLiteral("SELECT * FROM x WHERE emp"));
    const bool okT = t == 2, okC = col == 2 && colW == 2;
    QTextStream(stdout) << "comptest: FROM->tables 'emp' = " << t << (okT ? "  PASS" : "  FAIL")
                        << " | SELECT/WHERE->columns 'emp' = " << col << "/" << colW
                        << (okC ? "  PASS\n" : "  FAIL\n");
    /* 3. columns of the statement's own tables lead, "alias." narrows */
    ed.setSchema({QStringLiteral("employees"), QStringLiteral("orders")},
                 {QStringLiteral("emp_id"), QStringLiteral("emp_name"), QStringLiteral("o_id"),
                  QStringLiteral("o_total"), QStringLiteral("aaa_unrelated")});
    ed.setColumnLookup([](const QString &t) {
        return t == QStringLiteral("employees")
                   ? QStringList{QStringLiteral("emp_id"), QStringLiteral("emp_name")}
                   : QStringList{QStringLiteral("o_id"), QStringLiteral("o_total")};
    });
    const auto hitsFor = [&ed](const QString &sql) {
        ed.setPlainText(sql);
        ed.moveCursorToEnd();
        ed.triggerCompletion();
        return ed.completionHitsForTest();
    };
    const QStringList w1 = hitsFor(QStringLiteral("SELECT * FROM orders WHERE "));
    const bool ok1 =
        w1.mid(0, 2) == QStringList{QStringLiteral("o_id"), QStringLiteral("o_total")} &&
        w1.contains(QStringLiteral("aaa_unrelated"));
    ed.setPlainText(QStringLiteral("SELECT e. FROM employees e JOIN orders o ON 1=1"));
    ed.setCursorPosition(0, 9);
    ed.triggerCompletion();
    const QStringList w3 = ed.completionHitsForTest();
    const bool ok3 = w3 == QStringList{QStringLiteral("emp_id"), QStringLiteral("emp_name")};
    QTextStream(stdout) << "comptest: WHERE leads with own-table columns = "
                        << w1.mid(0, 3).join(',') << (ok1 ? "  PASS" : "  FAIL")
                        << " | 'e.' narrows to employees = " << w3.join(',')
                        << (ok3 ? "  PASS\n" : "  FAIL\n");
    /* 4. typing, through keyPressEvent: "." opens the qualifier's
     * columns by itself; nothing pops up inside a string literal */
    const auto typeKey = [&ed](const QString &sql, int key, const QString &text) {
        ed.setPlainText(sql);
        ed.moveCursorToEnd();
        QKeyEvent k(QEvent::KeyPress, key, Qt::NoModifier, text);
        QCoreApplication::sendEvent(&ed, &k);
        return ed.completionHitsForTest();
    };
    const QStringList dot = typeKey(QStringLiteral("SELECT * FROM orders o WHERE o"),
                                    Qt::Key_Period, QStringLiteral("."));
    const bool okDot = dot == QStringList{QStringLiteral("o_id"), QStringLiteral("o_total")};
    const bool okStr =
        typeKey(QStringLiteral("SELECT * FROM orders WHERE x = 'o_"), Qt::Key_T,
                QStringLiteral("t"))
            .isEmpty() &&
        !typeKey(QStringLiteral("SELECT * FROM orders WHERE o_"), Qt::Key_T, QStringLiteral("t"))
             .isEmpty();
    /* 5. a caret several lines down: the offset has to count the
     * newlines before it, or the context comes from the wrong spot */
    const QStringList down =
        hitsFor(QStringLiteral("SELECT 1;\n\n\n\nSELECT * FROM employees e WHERE e."));
    const bool okDown = down == QStringList{QStringLiteral("emp_id"), QStringLiteral("emp_name")};
    QTextStream(stdout) << "comptest: 'e.' four lines down = " << down.join(',')
                        << (okDown ? "  PASS\n" : "  FAIL\n");
    QTextStream(stdout) << "comptest: typing 'o.' pops orders columns = " << dot.join(',')
                        << (okDot ? "  PASS" : "  FAIL") << " | no popup inside a string"
                        << (okStr ? "  PASS\n" : "  FAIL\n");
    /* 6. the list's pick lands in the text on Enter and Tab; Space only ends
     * the name, as upstream's stop characters. The Windows build lost the
     * pick: its connect to QScintilla's userListActivated failed without
     * QSCINTILLA_DLL (CMakeLists.txt) */
    ed.resize(600, 300);
    ed.show();
    const auto pickWith = [&ed](int key, const QString &text) {
        ed.setPlainText(QStringLiteral("SELECT * FROM em"));
        ed.moveCursorToEnd();
        QKeyEvent typed(QEvent::KeyPress, Qt::Key_P, Qt::NoModifier, QStringLiteral("p"));
        QCoreApplication::sendEvent(&ed, &typed);
        QCoreApplication::processEvents();
        QKeyEvent pick(QEvent::KeyPress, key, Qt::NoModifier, text);
        QCoreApplication::sendEvent(&ed, &pick);
        QCoreApplication::processEvents();
        return ed.text();
    };
    const QString byEnter = pickWith(Qt::Key_Return, QStringLiteral("\r"));
    const QString byTab = pickWith(Qt::Key_Tab, QStringLiteral("\t"));
    const QString bySpace = pickWith(Qt::Key_Space, QStringLiteral(" "));
    const bool okPick = byEnter == QStringLiteral("SELECT * FROM employees") &&
                        byTab == QStringLiteral("SELECT * FROM employees") &&
                        bySpace == QStringLiteral("SELECT * FROM emp ");
    QTextStream(stdout) << "comptest: Enter/Tab put the pick in, Space doesn't = [" << byEnter
                        << "] [" << byTab << "] [" << bySpace << "]"
                        << (okPick ? "  PASS\n" : "  FAIL\n");
    return (ok && okT && okC && ok1 && ok3 && okDot && okStr && okDown && okPick) ? 0 : 1;
}

/* --connmanagertest — the connection manager's saved list, as GitHub issues
 * #2 and #3 found it: picking a saved connection enables Rename, New… asks
 * a name and selects it, so Save adds a connection and leaves the one picked
 * before as it was, and a name in use is refused. Uses (and removes) saved
 * connections of its own. */
int connManagerTest(int &argc, char **argv)
{
    QApplication app(argc, argv);
    const QString kept = QStringLiteral("connmanagertest kept");
    const QString added = QStringLiteral("connmanagertest added");
    const QString renamed = QStringLiteral("connmanagertest renamed");
    for(const QString &n : {kept, added, renamed})
        ConnectionStore::remove(n);
    ConnectionParams p;
    p.name = kept;
    p.host = QStringLiteral("kept.example");
    p.user = QStringLiteral("keptuser");
    p.port = 3307;
    ConnectionStore::save(p);

    /* answers each dialog that comes up while the test runs: an input box
     * with `reply`, a message box (the name-in-use warning) with OK */
    QString reply, warned;
    QTimer answerer;
    QObject::connect(&answerer, &QTimer::timeout, [&reply, &warned] {
        for(QWidget *w : QApplication::topLevelWidgets()) {
            if(!w->isVisible())
                continue;
            if(auto *in = qobject_cast<QInputDialog *>(w)) {
                in->setTextValue(reply);
                in->accept();
            } else if(auto *box = qobject_cast<QMessageBox *>(w)) {
                warned = box->text();
                box->accept();
            }
        }
    });
    answerer.start(10);

    ConnectionDialog dlg;
    dlg.show();
    QComboBox *saved = nullptr;
    QPushButton *newBtn = nullptr, *saveBtn = nullptr, *renameBtn = nullptr;
    for(QPushButton *b : dlg.findChildren<QPushButton *>()) {
        const QString t = b->text().remove(QLatin1Char('&'));
        if(t == QStringLiteral("New…"))
            newBtn = b;
        else if(t == QStringLiteral("Save"))
            saveBtn = b;
        else if(t == QStringLiteral("Rename…"))
            renameBtn = b;
    }
    /* the Saved Connections combo is the one listing `kept` */
    for(QComboBox *c : dlg.findChildren<QComboBox *>())
        if(c->findText(kept) >= 0)
            saved = c;
    if(!saved || !newBtn || !saveBtn || !renameBtn) {
        QTextStream(stdout) << "connmanagertest: dialog widgets not found  FAIL\n";
        return 1;
    }

    QList<QPair<QString, bool>> checks;
    checks << qMakePair(QStringLiteral("Rename off with nothing picked"), !renameBtn->isEnabled());
    saved->setCurrentIndex(saved->findText(kept));
    emit saved->activated(saved->currentIndex());
    checks << qMakePair(QStringLiteral("picking a saved connection enables Rename"),
                        renameBtn->isEnabled());

    reply = kept;
    newBtn->click();
    checks << qMakePair(QStringLiteral("New… refuses a name in use"),
                        warned.contains(kept) && saved->currentText() == kept);

    reply = added;
    newBtn->click();
    checks << qMakePair(QStringLiteral("New… selects its name"), saved->currentText() == added);
    checks << qMakePair(QStringLiteral("a new name can be renamed before Save"),
                        renameBtn->isEnabled());
    reply = renamed;
    renameBtn->click();
    checks << qMakePair(QStringLiteral("Rename changes the unsaved name"),
                        saved->currentText() == renamed && saved->findText(added) < 0);

    saveBtn->click();
    ConnectionParams k;
    const bool keptOk =
        ConnectionStore::load(kept, &k) && k.host == p.host && k.user == p.user && k.port == p.port;
    checks << qMakePair(QStringLiteral("Save leaves the connection picked before as it was"),
                        keptOk);
    checks << qMakePair(QStringLiteral("Save adds the new connection"),
                        ConnectionStore::storedNames().contains(renamed));

    bool all = true;
    for(const auto &c : std::as_const(checks)) {
        QTextStream(stdout) << "connmanagertest: " << c.first
                            << (c.second ? "  PASS\n" : "  FAIL\n");
        all = all && c.second;
    }
    for(const QString &n : {kept, added, renamed})
        ConnectionStore::remove(n);
    return all ? 0 : 1;
}

/* --sqliteschemanodetest=FILE, --schemanodetest=h:p:u:pw:db (MySQL) and
 * --pgschemanodetest=h:p:u:pw:db — the tree's Columns / Indexes nodes: their
 * menus as upstream's, the node the keys and the Others menu act on, and
 * Edit / Drop / Create Index and Drop Column, driven through a
 * ConnectionTab on a scratch table oy_sn. A timer answers the dialogs they
 * open (Yes, OK, or a scripted Manage Indexes); every step is checked in the
 * database itself, and the table is dropped again. */
int schemaNodeTest(int &argc, char **argv, SqlDriverType driver, const QString &target)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    ConnectionParams cp;
    cp.driverType = driver;
    if(driver == SqlDriverType::Sqlite) {
        cp.filePath = target;
    } else {
        const QStringList p = target.split(QLatin1Char(':'));
        if(p.size() != 5) {
            QTextStream(stdout) << "schemanodetest: need host:port:user:pw:db\n";
            return 2;
        }
        cp.host = p[0];
        cp.port = p[1].toUInt();
        cp.user = p[2];
        cp.password = p[3];
        cp.database = p[4];
    }
    int fails = 0;
    const auto check = [&](bool ok, const QString &what) {
        if(!ok)
            ++fails;
        QTextStream(stdout) << "schemanodetest " << what << (ok ? "  PASS\n" : "  FAIL\n");
    };
    QString err;
    std::unique_ptr<IDbConnection> c(dbDriverFor(driver)->connect(cp, &err));
    if(!c) {
        QTextStream(stdout) << "schemanodetest: connect failed: " << err << '\n';
        return 1;
    }
    const bool sqlite = driver == SqlDriverType::Sqlite;
    /* the table's database node in the tree, and the path down to it */
    const QString db = sqlite                              ? QStringLiteral("main")
                       : driver == SqlDriverType::Postgres ? QStringLiteral("public")
                                                           : cp.database;
    const QString dbPath =
        driver == SqlDriverType::Postgres ? cp.database + QStringLiteral("/public") : db;
    const QString table = QStringLiteral("oy_sn");
    const QString qualified = c->qualify(db, table);
    c->query(QStringLiteral("DROP TABLE IF EXISTS ") + qualified, nullptr, nullptr);
    const bool made =
        c->query(QStringLiteral("CREATE TABLE %1 (id INTEGER PRIMARY KEY, a INTEGER, b INTEGER, "
                                "c INTEGER, CONSTRAINT uq_c UNIQUE (c))")
                     .arg(qualified),
                 nullptr, &err) &&
        c->query(sqlite ? QStringLiteral("CREATE INDEX main.ix_ab ON oy_sn (a, b)")
                        : QStringLiteral("CREATE INDEX ix_ab ON %1 (a, b)").arg(qualified),
                 nullptr, &err);
    check(made, QStringLiteral("setup: oy_sn with ix_ab (a, b) and UNIQUE uq_c") +
                    (made ? QString() : QStringLiteral(" — ") + err));
    const auto indexColumns = [&](const QString &name) {
        QStringList cols;
        for(const QStringList &row : c->listIndexes(db, table).rows)
            if(row.value(2) == name)
                cols << row.value(4);
        return cols;
    };
    QString uq = QStringLiteral("uq_c"); /* SQLite names it sqlite_autoindex_… */
    for(const QStringList &row : c->listIndexes(db, table).rows)
        if(row.value(4) == QStringLiteral("c"))
            uq = row.value(2);

    ConnectionTab tab(cp);
    const QString tPath = dbPath + QStringLiteral("/Tables/") + table;
    QString walked;
    for(const QString &part : dbPath.split(QLatin1Char('/'))) {
        walked += (walked.isEmpty() ? QString() : QStringLiteral("/")) + part;
        tab.expandBrowserItem(walked);
    }
    for(const QString &p : {dbPath + QStringLiteral("/Tables"), tPath,
                            tPath + QStringLiteral("/Columns"), tPath + QStringLiteral("/Indexes")})
        tab.expandBrowserItem(p);
    /* a leaf's path: its text starts with the name, then its type or columns */
    const auto leaf = [&](const QString &folder, const QString &name) {
        const QString at = tPath + QLatin1Char('/') + folder;
        for(const QString &line : tab.dumpBrowserSubtree(at))
            if(line.trimmed().startsWith(name + QStringLiteral("  ")))
                return at + QLatin1Char('/') + line.trimmed();
        return QString();
    };

    /* --- the menus --- */
    check(tab.browserContextMenuItems(tPath + QStringLiteral("/Indexes")) ==
              QStringList{QStringLiteral("Create &Index  (F4)"),
                          QStringLiteral("&Edit Index  (F6)  [off]"),
                          QStringLiteral("&Drop Index…  (Del)  [off]"), QStringLiteral("---"),
                          QStringLiteral("&Manage Indexes  (F7)")},
          "menu: the Indexes folder's is upstream's, Edit and Drop off");
    const QString ixPath = leaf(QStringLiteral("Indexes"), QStringLiteral("ix_ab"));
    check(tab.browserContextMenuItems(ixPath).contains(QStringLiteral("&Drop Index…  (Del)")),
          "menu: an index's Drop Index is on");
    check(tab.browserContextMenuItems(tPath + QStringLiteral("/Columns")).value(0) ==
              QStringLiteral("Drop &Column…  (Del)  [off]"),
          "menu: the Columns folder's Drop Column is off");
    check(tab.browserContextMenuItems(leaf(QStringLiteral("Columns"), QStringLiteral("a")))
                  .value(0) == QStringLiteral("Drop &Column…  (Del)"),
          "menu: a column's Drop Column is on");

    /* --- the picked node --- */
    tab.selectBrowserItem(ixPath);
    const ObjectBrowser::SchemaNode node = tab.selectedSchemaNode();
    check(node.kind == ObjectBrowser::SchemaNode::Index && node.name == QStringLiteral("ix_ab") &&
              node.table == table && tab.selectedTableInfo().value(1) == table,
          "picked: the index, and its table for the table actions");

    /* the dialogs: Yes (else OK) on a message box, the script on Manage
     * Indexes and then Apply */
    std::function<void(IndexDialog *)> script;
    QStringList asked;
    QTimer answer;
    answer.setInterval(30);
    QObject::connect(&answer, &QTimer::timeout, [&] {
        QWidget *m = QApplication::activeModalWidget();
        if(auto *mb = qobject_cast<QMessageBox *>(m)) {
            asked << mb->text();
            if(QAbstractButton *b = mb->button(QMessageBox::Yes))
                b->click();
            else if(QAbstractButton *ok = mb->button(QMessageBox::Ok))
                ok->click();
        } else if(auto *dlg = qobject_cast<IndexDialog *>(m)) {
            if(script)
                std::exchange(script, nullptr)(dlg);
            dlg->accept();
        }
    });
    answer.start();
    const auto checked = [](QListWidget *cols) {
        QStringList out;
        for(int i = 0; i < cols->count(); ++i)
            if(cols->item(i)->checkState() == Qt::Checked)
                out << cols->item(i)->text();
        return out;
    };

    /* --- Edit Index: (a, b) loaded in order, b moved up, updated --- */
    QString loadedName;
    QStringList loadedCols;
    script = [&](IndexDialog *d) {
        loadedName = d->findChild<QLineEdit *>(QStringLiteral("newIndexName"))->text();
        auto *cols = d->findChild<QListWidget *>(QStringLiteral("newIndexCols"));
        loadedCols = checked(cols);
        cols->setCurrentRow(1);
        d->findChild<QPushButton *>(QStringLiteral("moveUpBtn"))->click();
        d->findChild<QPushButton *>(QStringLiteral("addIndexBtn"))->click();
    };
    tab.promptEditIndex(node.db, node.table, node.name);
    check(loadedName == QStringLiteral("ix_ab") &&
              loadedCols == QStringList{QStringLiteral("a"), QStringLiteral("b")},
          "edit: the index loads with its columns in its order");
    check(indexColumns(QStringLiteral("ix_ab")) ==
              QStringList{QStringLiteral("b"), QStringLiteral("a")},
          "edit: Move Up and Update Index make it (b, a)");

    /* --- Drop Index --- */
    asked.clear();
    tab.promptDropIndex(node.db, table, QStringLiteral("ix_ab"));
    check(asked.value(0).contains(QStringLiteral("ix_ab")) &&
              indexColumns(QStringLiteral("ix_ab")).isEmpty(),
          "drop: asks, then ix_ab is gone");
    asked.clear();
    tab.promptDropIndex(node.db, table, uq);
    if(sqlite) {
        check(asked.value(0).contains(QStringLiteral("can't drop")) && !indexColumns(uq).isEmpty(),
              "drop: SQLite keeps a UNIQUE constraint's index, saying why");
    } else {
        DbResultSet con;
        if(driver == SqlDriverType::Postgres)
            c->query(QStringLiteral("SELECT conname FROM pg_constraint WHERE conname = 'uq_c'"),
                     &con, nullptr);
        check(indexColumns(uq).isEmpty() && con.rows.isEmpty(),
              "drop: the UNIQUE constraint's index uq_c is gone (PostgreSQL: its constraint)");
    }

    /* --- Drop Column --- */
    tab.dropColumn(node.db, table, QStringLiteral("b"));
    QStringList cols;
    for(const QStringList &row : c->listColumns(db, table).rows)
        cols << row.value(0);
    check(!cols.contains(QStringLiteral("b")) && cols.contains(QStringLiteral("a")),
          "drop column: b is gone, a stays");

    /* --- Create Index: an empty editor, then ix_new (a) --- */
    bool startedEmpty = false;
    script = [&](IndexDialog *d) {
        auto *name = d->findChild<QLineEdit *>(QStringLiteral("newIndexName"));
        startedEmpty = name->text().isEmpty();
        name->setText(QStringLiteral("ix_new"));
        auto *list = d->findChild<QListWidget *>(QStringLiteral("newIndexCols"));
        for(int i = 0; i < list->count(); ++i)
            if(list->item(i)->text() == QStringLiteral("a"))
                list->item(i)->setCheckState(Qt::Checked);
        d->findChild<QPushButton *>(QStringLiteral("addIndexBtn"))->click();
    };
    tab.promptCreateIndex(node.db, table);
    check(startedEmpty &&
              indexColumns(QStringLiteral("ix_new")) == QStringList{QStringLiteral("a")},
          "create: an empty editor, then ix_new (a)");

    /* --- PRIMARY: MySQL DROP PRIMARY KEY, PostgreSQL its constraint,
     * SQLite refuses, saying why --- */
    asked.clear();
    tab.promptDropIndex(node.db, table, QStringLiteral("PRIMARY"));
    if(sqlite)
        check(asked.value(0).contains(QStringLiteral("can't drop")) &&
                  !indexColumns(QStringLiteral("PRIMARY")).isEmpty(),
              "drop: SQLite keeps the primary key, saying why");
    else
        check(indexColumns(QStringLiteral("PRIMARY")).isEmpty(), "drop: PRIMARY is gone");

    answer.stop();
    c->query(QStringLiteral("DROP TABLE IF EXISTS ") + qualified, nullptr, nullptr);
    return fails == 0 ? 0 : 1;
}

} // namespace Selftest
