/* OpenYog — Execute SQL Script: a script file run straight from disk, one
 * statement at a time, on a connection of its own, so a dump of any size
 * never has to fit in the editor or in memory.
 *
 * Upstream's ImportBatch / ImportFromSQL: statements read from the file as
 * the run goes (DELIMITER-aware), a failed one either stops the run ("Abort
 * on error") or is logged and passed over, and every error goes to an error
 * file with the statement and the line it starts on. Same here, with the
 * splitting rules of SqlSplit for whichever server the connection is. */
#pragma once

#include <QString>

#include <functional>

class IDbConnection;

namespace ScriptRun {

struct Options
{
    QString file;
    bool abortOnError = false;
    /* where each failed statement and its error are appended (upstream's
     * sqlyog.err); empty: not logged */
    QString errorFile;
    /* true once the user asked to stop: a statement that fails then was
     * cancelled by that stop (IDbConnection::cancel()), not wrong, so the
     * run ends as Cancelled without counting or logging it */
    std::function<bool()> stopRequested;
};

struct Progress
{
    qint64 bytesRead = 0; /* of the file, as far as it has been read */
    qint64 fileSize = 0;
    qint64 statements = 0; /* run so far, the failed ones included */
    qint64 errors = 0;
};

enum class Outcome {
    Success,           /* every statement ran */
    SuccessWithErrors, /* the run went on past failed statements */
    StoppedOnError,    /* abortOnError: stopped at the first failure */
    Cancelled,
    FileError, /* the file could not be opened or read */
};

struct Result
{
    Outcome outcome = Outcome::Success;
    Progress progress;
    /* the file error, or the error and line of the statement the run
     * stopped on; empty otherwise */
    QString message;
};

/* runs every statement of options.file on `conn`, in order. `onProgress`
 * is called after each statement (the caller decides how often to redraw);
 * returning false stops the run before the next one. Results of a SELECT in
 * the script are read and dropped. */
Result run(IDbConnection *conn, const Options &options,
           const std::function<bool(const Progress &)> &onProgress = {});

/* openyog.err in the app's data folder: where the dialog logs errors */
QString defaultErrorFile();

} // namespace ScriptRun
