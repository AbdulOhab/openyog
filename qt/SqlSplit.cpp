#include "SqlSplit.h"

#include <QList>
#include <QRegularExpression>

namespace {
/* one statement's span in the script: [start, end) is its text, its
 * terminator (if it has one) runs on to delimEnd */
struct Segment
{
    int start = 0;
    int end = 0;
    int delimEnd = 0;
    bool hasCode = false; /* anything besides whitespace and comments */
};

bool isIdentChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$');
}

/* index just past the quoted text opened by sql[i]: a doubled quote stays
 * inside, and so does a backslash-escaped character where the dialect has
 * those; an unterminated one runs to the end */
int skipQuoted(const QString &sql, int i, bool backslashEscapes)
{
    const QChar q = sql[i];
    const int n = sql.size();
    for(++i; i < n; ++i) {
        if(backslashEscapes && sql[i] == QLatin1Char('\\')) {
            ++i;
            continue;
        }
        if(sql[i] == q) {
            if(i + 1 < n && sql[i + 1] == q) {
                ++i;
                continue;
            }
            return i + 1;
        }
    }
    return n;
}

/* the `$tag$` opening a PostgreSQL dollar-quoted string at i, or empty —
 * not when the '$' continues an identifier (a$b$) and not for a $1
 * parameter (a tag can't start with a digit) */
QString dollarTagAt(const QString &sql, int i)
{
    if(i > 0 && isIdentChar(sql[i - 1]))
        return QString();
    static const QRegularExpression re(QStringLiteral("\\$(?:[A-Za-z_][A-Za-z0-9_]*)?\\$"));
    const auto m = re.match(sql, i, QRegularExpression::NormalMatch,
                            QRegularExpression::AnchorAtOffsetMatchOption);
    return m.hasMatch() ? m.captured(0) : QString();
}

/* where a scan starts: the terminator in effect and whether the text opens a
 * line (StatementStream resumes mid-script; a whole script starts fresh) */
struct ScanStart
{
    QString delim = QStringLiteral(";");
    bool atLineStart = true;
};

/* the script's segments, the last one unterminated (possibly empty);
 * `endDelim` gets the terminator in effect at the end, which is also the
 * one the last segment started under (a DELIMITER line ends a segment) */
QList<Segment> scan(const QString &sql, SqlDriverType driver, const ScanStart &start = {},
                    QString *endDelim = nullptr)
{
    const bool mysql = driver == SqlDriverType::Mysql;
    const bool pg = driver == SqlDriverType::Postgres;
    /* AnchorAtOffsetMatchOption anchors the match at i, so no leading ^ */
    static const QRegularExpression delimiterLine(
        QStringLiteral("[ \\t]*DELIMITER[ \\t]+(\\S+)[ \\t]*(\\r?\\n|$)"),
        QRegularExpression::CaseInsensitiveOption);

    QList<Segment> out;
    QString delim = start.delim;
    Segment cur;
    bool atLineStart = start.atLineStart;
    const int n = sql.size();

    const auto close = [&](int end, int delimEnd) {
        cur.end = end;
        cur.delimEnd = delimEnd;
        out << cur;
        cur = Segment();
        cur.start = delimEnd;
    };

    int i = 0;
    while(i < n) {
        /* a "DELIMITER xxx" line (only meaningful at the start of a line,
         * and this loop is never inside a string or comment here) */
        if(atLineStart) {
            const auto m = delimiterLine.match(sql, i, QRegularExpression::NormalMatch,
                                               QRegularExpression::AnchorAtOffsetMatchOption);
            if(m.hasMatch()) {
                close(i, i);
                delim = m.captured(1);
                i = m.capturedEnd(0);
                cur.start = i;
                continue; /* still at a line start */
            }
        }
        atLineStart = false;

        /* the terminator first: with DELIMITER $$ on PostgreSQL, "$$" ends
         * the statement rather than opening a dollar quote */
        if(QStringView(sql).mid(i, delim.size()) == delim) {
            close(i, i + int(delim.size()));
            i += delim.size();
            continue;
        }

        const QChar ch = sql[i];
        const QChar next = i + 1 < n ? sql[i + 1] : QChar();

        /* line comments stop AT the newline, so it still marks a line start */
        const bool dashDash = ch == QLatin1Char('-') && next == QLatin1Char('-') &&
                              (!mysql || i + 2 >= n || sql[i + 2].isSpace());
        if(dashDash || (mysql && ch == QLatin1Char('#'))) {
            const int e = sql.indexOf(QLatin1Char('\n'), i);
            i = e < 0 ? n : e;
            continue;
        }
        if(ch == QLatin1Char('/') && next == QLatin1Char('*')) {
            /* the server runs a version comment's text (opened with "!") */
            if(mysql && i + 2 < n && sql[i + 2] == QLatin1Char('!'))
                cur.hasCode = true;
            const int e = sql.indexOf(QStringLiteral("*/"), i + 2);
            i = e < 0 ? n : e + 2;
            continue;
        }

        if(ch == QLatin1Char('\'') || ch == QLatin1Char('"') || ch == QLatin1Char('`')) {
            /* PostgreSQL: backslash escapes only inside E'…' */
            const bool eString = pg && ch == QLatin1Char('\'') && i > 0 &&
                                 sql[i - 1].toUpper() == QLatin1Char('E') &&
                                 (i < 2 || !isIdentChar(sql[i - 2]));
            const bool backslash = ch != QLatin1Char('`') && (mysql || eString);
            i = skipQuoted(sql, i, backslash);
            cur.hasCode = true;
            continue;
        }

        if(pg && ch == QLatin1Char('$')) {
            const QString tag = dollarTagAt(sql, i);
            if(!tag.isEmpty()) {
                const int e = sql.indexOf(tag, i + tag.size());
                i = e < 0 ? n : e + int(tag.size());
                cur.hasCode = true;
                continue;
            }
        }

        if(!ch.isSpace())
            cur.hasCode = true;
        atLineStart = ch == QLatin1Char('\n');
        ++i;
    }
    close(n, n);
    if(endDelim)
        *endDelim = delim;
    return out;
}

QString textOf(const QString &sql, const Segment &s)
{
    return sql.mid(s.start, s.end - s.start).trimmed();
}
} // namespace

QStringList splitStatements(const QString &sql, SqlDriverType driver)
{
    QStringList out;
    for(const Segment &s : scan(sql, driver))
        if(s.hasCode)
            out << textOf(sql, s);
    return out;
}

QString statementAt(const QString &sql, int pos, SqlDriverType driver)
{
    QString last; /* the nearest statement before pos */
    for(const Segment &s : scan(sql, driver)) {
        if(s.start > pos)
            break; /* pos is on a DELIMITER line, which no segment covers */
        const bool covers = pos >= s.start && pos <= s.delimEnd;
        if(s.hasCode) {
            last = textOf(sql, s);
            if(covers)
                return last;
        } else if(covers) {
            return last; /* caret on blank / comment-only text */
        }
    }
    return last;
}

StatementSpan statementSpanAt(const QString &sql, int pos, SqlDriverType driver)
{
    for(const Segment &s : scan(sql, driver)) {
        if(s.start > pos)
            break;
        if(pos <= s.end)
            return {s.start, s.end};
    }
    return {pos, pos};
}

StatementStream::StatementStream(SqlDriverType driver)
    : m_driver(driver), m_delim(QStringLiteral(";"))
{}

void StatementStream::feed(const QString &text, bool atEnd)
{
    /* drop what next() has already handed out, so m_ready stays small */
    if(m_taken > 0) {
        m_ready.remove(0, m_taken);
        m_taken = 0;
    }
    m_text += text;
    QString endDelim;
    const QList<Segment> segments = scan(m_text, m_driver, {m_delim, m_atLineStart}, &endDelim);
    /* the last segment is still open unless the script ends here; every
     * segment before it ended on a terminator or a DELIMITER line, which
     * later text can't move */
    const qsizetype complete = atEnd ? segments.size() : segments.size() - 1;
    int line = m_line;
    qsizetype counted = 0; /* m_text before this is counted into `line` */
    for(qsizetype k = 0; k < complete; ++k) {
        const Segment &s = segments[k];
        if(!s.hasCode)
            continue;
        int first = s.start; /* the statement's line is its first non-blank one */
        while(first < s.end && m_text[first].isSpace())
            ++first;
        line += int(QStringView(m_text).mid(counted, first - counted).count(QLatin1Char('\n')));
        counted = first;
        m_ready.append({textOf(m_text, s), line});
    }
    const qsizetype consumed = atEnd ? m_text.size() : segments.last().start;
    line += int(QStringView(m_text).mid(counted, consumed - counted).count(QLatin1Char('\n')));
    m_line = line;
    if(consumed > 0)
        m_atLineStart = m_text[consumed - 1] == QLatin1Char('\n');
    m_delim = endDelim;
    m_text.remove(0, consumed);
}

bool StatementStream::next(QString *statement, int *line)
{
    if(m_taken >= m_ready.size())
        return false;
    const QPair<QString, int> &ready = m_ready[m_taken++];
    if(statement)
        *statement = ready.first;
    if(line)
        *line = ready.second;
    return true;
}
