#include "ExecuteScriptDialog.h"

#include "Icons.h"
#include "db/DbDriverRegistry.h"
#include "db/IDbConnection.h"

#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {
/* upstream's "Data size: N KB", in the unit that reads best */
QString sizeText(qint64 bytes)
{
    if(bytes >= 10LL * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(bytes / (1024 * 1024));
    return QStringLiteral("%1 KB").arg(qMax<qint64>(bytes / 1024, 1));
}
} // namespace

ExecuteScriptDialog::ExecuteScriptDialog(const ConnectionParams &params, const QString &database,
                                         const QString &setupSql, QWidget *parent)
    : QDialog(parent), m_params(params), m_database(database), m_setupSql(setupSql),
      m_errorFile(ScriptRun::defaultErrorFile())
{
    setWindowTitle(QStringLiteral("Execute Query(s) From A File"));
    setWindowIcon(Icons::get(QStringLiteral("execbatch_16.ico")));

    auto *icon = new QLabel(this);
    icon->setPixmap(Icons::get(QStringLiteral("execbatch_16.ico")).pixmap(32, 32));
    icon->setAlignment(Qt::AlignTop);
    auto *about = new QLabel(QStringLiteral("Execute query(s) stored in a SQL batch file.\n"
                                            "This option is useful when you want to execute batch "
                                            "scripts without loading it into the SQL editor."),
                             this);
    about->setWordWrap(true);
    auto *current = new QLabel(
        QStringLiteral("Current database : <b>%1</b>")
            .arg(database.isEmpty() ? QStringLiteral("(none)") : database.toHtmlEscaped()),
        this);
    auto *aboutLay = new QVBoxLayout;
    aboutLay->addWidget(about);
    aboutLay->addWidget(current);
    auto *top = new QHBoxLayout;
    top->addWidget(icon);
    top->addLayout(aboutLay, 1);

    auto *fileLabel = new QLabel(QStringLiteral("&File to execute"), this);
    m_file = new QLineEdit(this);
    m_file->setMinimumWidth(420);
    fileLabel->setBuddy(m_file);
    m_browse = new QPushButton(QStringLiteral("..."), this);
    m_browse->setFixedWidth(32);
    connect(m_browse, &QPushButton::clicked, this, &ExecuteScriptDialog::browse);
    auto *fileLay = new QHBoxLayout;
    fileLay->addWidget(m_file, 1);
    fileLay->addWidget(m_browse);

    m_message = new QLabel(this);
    m_message->setWordWrap(true);
    m_message->setTextInteractionFlags(Qt::TextSelectableByMouse);
    /* two lines, as upstream's: the count and the outcome */
    m_message->setMinimumHeight(2 * m_message->fontMetrics().lineSpacing());
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 1000);
    m_progress->setValue(0);
    m_progress->setTextVisible(false);
    m_size = new QLabel(this);
    m_size->setAlignment(Qt::AlignRight);

    auto *line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);

    m_abort = new QCheckBox(QStringLiteral("Abort on error"), this);
    m_execute = new QPushButton(QStringLiteral("&Execute"), this);
    m_execute->setDefault(true);
    connect(m_execute, &QPushButton::clicked, this, [this] { executeOrStop(true); });
    m_close = new QPushButton(QStringLiteral("C&lose"), this);
    connect(m_close, &QPushButton::clicked, this, &ExecuteScriptDialog::reject);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_abort);
    buttons->addStretch(1);
    buttons->addWidget(m_execute);
    buttons->addWidget(m_close);

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(top);
    lay->addWidget(fileLabel);
    lay->addLayout(fileLay);
    lay->addWidget(m_message);
    lay->addWidget(m_progress);
    lay->addWidget(m_size);
    lay->addWidget(line);
    lay->addLayout(buttons);
}

ExecuteScriptDialog::~ExecuteScriptDialog()
{
    /* the worker only reaches the dialog through a QPointer, but it would
     * go on running the file: stop it */
    if(m_run) {
        m_run->stop = true;
        const std::lock_guard<std::mutex> lock(m_run->mutex);
        if(m_run->conn)
            m_run->conn->cancel();
    }
}

void ExecuteScriptDialog::setFileForTest(const QString &file)
{
    m_file->setText(file);
}

void ExecuteScriptDialog::setAbortOnErrorForTest(bool abort)
{
    m_abort->setChecked(abort);
}

void ExecuteScriptDialog::stopAfterForTest(int ms)
{
    m_stopAfterMs = ms;
}

QStringList ExecuteScriptDialog::runForTest()
{
    m_forTest = true;
    QEventLoop loop;
    connect(this, &ExecuteScriptDialog::runFinished, &loop, &QEventLoop::quit);
    executeOrStop(false);
    if(m_run && m_stopAfterMs >= 0)
        QTimer::singleShot(m_stopAfterMs, this, [this] { executeOrStop(false); });
    if(m_run)
        loop.exec();
    return {m_message->text(), m_size->text()};
}

void ExecuteScriptDialog::reject()
{
    if(m_run) /* upstream greys Close out while it runs: Stop first */
        return;
    QDialog::reject();
}

void ExecuteScriptDialog::browse()
{
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open"), QFileInfo(m_file->text()).absolutePath(),
        QStringLiteral("SQL File (*.sql);;Text (*.txt);;All Files (*)"));
    if(!file.isEmpty())
        m_file->setText(file);
}

void ExecuteScriptDialog::executeOrStop(bool confirm)
{
    if(m_run) { /* Stop: the statement running now is cancelled too */
        m_run->stop = true;
        const std::lock_guard<std::mutex> lock(m_run->mutex);
        if(m_run->conn)
            m_run->conn->cancel();
        m_execute->setEnabled(false);
        return;
    }
    if(m_file->text().trimmed().isEmpty()) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Please enter a filename"));
        return;
    }
    if(confirm && m_database.isEmpty() && m_params.driverType == SqlDriverType::Mysql) {
        /* upstream runs anyway; a dump names no database, so every
         * CREATE TABLE and INSERT would fail with "No database selected" */
        const auto answer = QMessageBox::warning(
            this, windowTitle(),
            QStringLiteral(
                "No database is selected. Statements in the file that don't name their "
                "database (a dump's CREATE TABLE and INSERT) will fail with \"No database "
                "selected\".\n\nSelect the database in the Object Browser first, or "
                "continue if the file has its own USE statement. Do you want to continue?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if(answer != QMessageBox::Yes)
            return;
    } else if(confirm && !m_database.isEmpty()) {
        const auto answer = QMessageBox::question(
            this, windowTitle(),
            QStringLiteral(
                "The current database context is `%1`. SQL statements in the file will be "
                "executed here, unless one or more USE statement(s) specifying another "
                "database context is in the file. Do you want to continue?")
                .arg(m_database));
        if(answer != QMessageBox::Yes)
            return;
    }
    start();
}

void ExecuteScriptDialog::start()
{
    ScriptRun::Options options;
    options.file = m_file->text().trimmed();
    options.abortOnError = m_abort->isChecked();
    options.errorFile = m_errorFile;

    m_run = std::make_shared<Run>();
    const auto run = m_run;
    options.stopRequested = [run] { return run->stop.load(); };
    const QPointer<ExecuteScriptDialog> guard(this);
    const ConnectionParams params = m_params;
    const QString setupSql = m_setupSql;

    m_file->setEnabled(false);
    m_browse->setEnabled(false);
    m_abort->setEnabled(false);
    m_close->setEnabled(false);
    m_execute->setText(QStringLiteral("S&top"));
    m_progress->setValue(0);
    m_message->setText(QStringLiteral("Connecting…"));
    m_size->clear();

    QThreadPool::globalInstance()->start([run, guard, params, setupSql, options] {
        QString error;
        IDbConnection *conn = dbDriverFor(params.driverType)->connect(params, &error);
        {
            const std::lock_guard<std::mutex> lock(run->mutex);
            run->conn = conn;
        }
        ScriptRun::Result result;
        /* query() leaves a status line even when it succeeds: kept apart
         * from `error`, which finish() reads as a failed connect */
        QString setupMessage;
        if(conn && !setupSql.isEmpty() && !conn->query(setupSql, nullptr, &setupMessage)) {
            result.outcome = ScriptRun::Outcome::FileError;
            result.message = setupMessage;
        } else if(conn) {
            QElapsedTimer sinceDrawn;
            sinceDrawn.start();
            result = ScriptRun::run(conn, options, [&](const ScriptRun::Progress &progress) {
                if(sinceDrawn.elapsed() >= 100) { /* a dump runs thousands a second */
                    sinceDrawn.restart();
                    QMetaObject::invokeMethod(
                        guard,
                        [guard, progress] {
                            if(guard)
                                guard->showProgress(progress);
                        },
                        Qt::QueuedConnection);
                }
                return !run->stop.load();
            });
            if(run->stop)
                result.outcome = ScriptRun::Outcome::Cancelled;
        }
        {
            const std::lock_guard<std::mutex> lock(run->mutex);
            run->conn = nullptr;
        }
        delete conn;
        QMetaObject::invokeMethod(
            guard,
            [guard, result, error] {
                if(guard)
                    guard->finish(result, error);
            },
            Qt::QueuedConnection);
    });
}

void ExecuteScriptDialog::showProgress(const ScriptRun::Progress &progress)
{
    const qint64 share = progress.fileSize > 0 ? progress.bytesRead * 1000 / progress.fileSize : 0;
    m_progress->setValue(int(share));
    QString text = QStringLiteral("Query(s) executed: %1").arg(progress.statements);
    if(progress.errors)
        text += QStringLiteral(", %1 with an error").arg(progress.errors);
    m_message->setText(text);
    m_size->setText(QStringLiteral("%1%").arg(share / 10));
}

void ExecuteScriptDialog::finish(const ScriptRun::Result &result, const QString &connectError)
{
    m_run.reset();
    m_file->setEnabled(true);
    m_browse->setEnabled(true);
    m_abort->setEnabled(true);
    m_close->setEnabled(true);
    m_execute->setEnabled(true);
    m_execute->setText(QStringLiteral("&Execute"));

    if(!connectError.isEmpty()) {
        m_message->setText(QStringLiteral("Could not connect: %1").arg(connectError));
        emit runFinished();
        return;
    }
    const ScriptRun::Progress &p = result.progress;
    QString msg = QStringLiteral("Query(s) Executed: %1\n").arg(p.statements);
    bool done = false;
    switch(result.outcome) {
        case ScriptRun::Outcome::Success:
            msg += QStringLiteral("Import successful");
            done = true;
            break;
        case ScriptRun::Outcome::SuccessWithErrors:
            msg += QStringLiteral("Import successful with error(s): %1").arg(p.errors);
            done = true;
            break;
        case ScriptRun::Outcome::StoppedOnError:
            msg += QStringLiteral("Import unsuccessful. %1").arg(result.message);
            break;
        case ScriptRun::Outcome::Cancelled:
            msg += QStringLiteral("Aborted by user");
            break;
        case ScriptRun::Outcome::FileError:
            msg += QStringLiteral("Import unsuccessful. %1").arg(result.message);
            break;
    }
    m_message->setText(msg);
    growToFit();
    if(done) {
        m_progress->setValue(m_progress->maximum());
        m_size->setText(QStringLiteral("Data size: %1").arg(sizeText(p.fileSize)));
        m_close->setText(QStringLiteral("&Done"));
    }
    if(window()->isVisible() && !isActiveWindow())
        QApplication::alert(this);
    emit runFinished();
    if(p.errors && isVisible() && !m_forTest)
        offerErrorFile();
}

void ExecuteScriptDialog::growToFit()
{
    /* an error's text can take more lines than the message has: grow the
     * window for it (a wrapped label's height is not in the layout's minimum) */
    QLayout *lay = layout();
    const int needed = lay->hasHeightForWidth() ? lay->totalHeightForWidth(width())
                                                : lay->totalSizeHint().height();
    if(needed > height())
        resize(width(), needed);
}

void ExecuteScriptDialog::offerErrorFile()
{
    QMessageBox box(QMessageBox::Warning, windowTitle(),
                    QStringLiteral("There was error(s) while executing the queries.\n"
                                   "The query and the error message has been logged at:\n%1.\n"
                                   "Please click on \"Open Error File...\" to open the error file.")
                        .arg(QDir::toNativeSeparators(m_errorFile)),
                    QMessageBox::NoButton, this);
    QPushButton *open =
        box.addButton(QStringLiteral("&Open Error File..."), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if(box.clickedButton() == open)
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_errorFile));
}
