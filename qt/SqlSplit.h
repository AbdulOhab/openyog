/* OpenYog — split a script into individual statements on the current
 * terminator, honouring `DELIMITER xxx` lines (so a CREATE PROCEDURE …
 * BEGIN … END stays one statement). DELIMITER lines are consumed, not
 * emitted.
 *
 * A terminator only counts outside quoted text and comments, read the way
 * the target server reads them:
 *   - '…' strings, "…" strings/identifiers and `…` identifiers, with a
 *     doubled quote staying inside; backslash escapes too on MySQL, and in
 *     PostgreSQL E'…' strings
 *   - -- line comments (MySQL: only when followed by whitespace, so 1--1 is
 *     still arithmetic), # line comments on MySQL, block comments everywhere
 *   - PostgreSQL $$ … $$ / $tag$ … $tag$ dollar-quoted bodies
 * Comments stay attached to the statement they sit in; a stretch holding
 * nothing but whitespace and comments isn't emitted as a statement. A MySQL
 * version comment (a block comment opened with "!", as mysqldump writes
 * SET NAMES and its triggers) is run by the server, so there it counts as
 * code. */
#pragma once
#include "ConnectionParams.h"

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

QStringList splitStatements(const QString &sql, SqlDriverType driver = SqlDriverType::Mysql);

/* the single statement whose text range covers character offset `pos`
 * (same rules as splitStatements). A caret on blank or comment-only text
 * picks the nearest statement before it. Empty if none. */
QString statementAt(const QString &sql, int pos, SqlDriverType driver = SqlDriverType::Mysql);

/* [start, end) of the raw statement text the caret at `pos` sits in, up to
 * (not including) its terminator: unlike statementAt(), no trimming and no
 * falling back to an earlier statement — what the editor's autocomplete
 * needs to read the clause around the caret. A caret on a DELIMITER line
 * gets the empty span {pos, pos}. */
struct StatementSpan
{
    int start = 0;
    int end = 0;
};
StatementSpan statementSpanAt(const QString &sql, int pos,
                              SqlDriverType driver = SqlDriverType::Mysql);

/* splitStatements() for a script read a piece at a time (Execute SQL
 * Script on a dump too big to hold whole): the same statements, in the same
 * order, whatever the pieces. Only the start of a statement still open is
 * kept between feeds. */
class StatementStream
{
public:
    explicit StatementStream(SqlDriverType driver = SqlDriverType::Mysql);

    /* the next part of the script: whole lines (ending in a line break)
     * while more follows, so a DELIMITER line always arrives whole; with
     * `atEnd` the rest of the script, whatever it ends in */
    void feed(const QString &text, bool atEnd = false);
    /* the next complete statement and the 1-based line it starts on;
     * false when none is ready yet */
    bool next(QString *statement, int *line = nullptr);
    /* characters held back as the start of a statement not yet ended */
    qsizetype pending() const
    {
        return m_text.size();
    }

private:
    SqlDriverType m_driver;
    QString m_text;                     /* the open statement's text so far */
    QString m_delim;                    /* the terminator in effect where m_text starts */
    bool m_atLineStart = true;          /* m_text starts a line */
    int m_line = 1;                     /* the line m_text starts on */
    QList<QPair<QString, int>> m_ready; /* statements found, with their lines */
    qsizetype m_taken = 0;              /* how many of m_ready next() handed out */
};
