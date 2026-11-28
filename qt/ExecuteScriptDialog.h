/* OpenYog — Database ▸ Import ▸ Execute SQL Script (Ctrl+Shift+Q), also
 * under Tools and on the toolbar.
 *
 * Upstream's IDD_IMPORTBATCH ("Execute Query(s) From A File", ImportBatch.cpp):
 * the current database, the file, a progress bar with the share of the file
 * read, the number of queries run, "Abort on error", and Execute turning
 * into Stop while it runs. The file is run by ScriptRun on a connection of
 * the dialog's own, on a worker thread, so the window stays usable and a
 * dump of any size runs without being loaded into the editor. Errors go to
 * openyog.err, which the dialog offers to open when there were any. */
#pragma once

#include "ConnectionParams.h"
#include "ScriptRun.h"

#include <QDialog>

#include <atomic>
#include <memory>
#include <mutex>

class IDbConnection;
class QCheckBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;

class ExecuteScriptDialog : public QDialog
{
    Q_OBJECT
public:
    /* the run opens its own connection from `params`; `database` is the
     * current database it runs in, shown and confirmed before a run (empty:
     * none chosen); `setupSql`, when set, runs on that connection first
     * (PostgreSQL's search_path for the schema being browsed) */
    ExecuteScriptDialog(const ConnectionParams &params, const QString &database,
                        const QString &setupSql, QWidget *parent = nullptr);
    ~ExecuteScriptDialog() override;

    /* selftest hooks: pick the file and the option, run without the
     * confirmation, wait for the end, and return what the dialog shows */
    void setFileForTest(const QString &file);
    void setAbortOnErrorForTest(bool abort);
    void stopAfterForTest(int ms); /* Stop pressed `ms` after the run starts */
    QStringList runForTest();

signals:
    /* a run ended, however it ended: the database may have new objects to
     * show */
    void runFinished();

protected:
    void reject() override;

private:
    /* the state one run shares with its worker thread */
    struct Run
    {
        std::atomic_bool stop{false};
        std::mutex mutex; /* guards `conn`, which the worker deletes */
        IDbConnection *conn = nullptr;
    };

    void browse();
    void executeOrStop(bool confirm);
    void start();
    void showProgress(const ScriptRun::Progress &progress);
    void finish(const ScriptRun::Result &result, const QString &connectError);
    void offerErrorFile();
    void growToFit();

    ConnectionParams m_params;
    QString m_database;
    QString m_setupSql;
    QString m_errorFile;
    std::shared_ptr<Run> m_run; /* set while a run is going */
    int m_stopAfterMs = -1;     /* stopAfterForTest() */
    bool m_forTest = false;     /* runForTest(): no modal box at the end */

    QLineEdit *m_file = nullptr;
    QPushButton *m_browse = nullptr;
    QLabel *m_message = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_size = nullptr;
    QCheckBox *m_abort = nullptr;
    QPushButton *m_execute = nullptr;
    QPushButton *m_close = nullptr;
};
