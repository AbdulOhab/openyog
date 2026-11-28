#include "ScriptRun.h"

#include "PrivateFiles.h"
#include "SqlSplit.h"
#include "db/IDbConnection.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QStringDecoder>

namespace {
/* how much of the file one read takes; a statement longer than this makes
 * the reads grow with it, so it is never scanned again and again */
constexpr qint64 kChunk = 1 << 20;
/* how much of a failed statement goes to the error file: a dump's INSERTs
 * run to a megabyte each */
constexpr qsizetype kLoggedChars = 4096;

/* a byte that isn't part of valid UTF-8 travels as a lone low surrogate,
 * U+DC80 plus the byte (Python's surrogateescape): no decoded text has one,
 * the splitter passes it like any other character, and escapedBytes() gives
 * the byte back */
constexpr char16_t kEscape = 0xDC00;

bool isEscape(const QString &s, qsizetype i)
{
    const char16_t c = s[i].unicode();
    return c >= 0xDC80 && c <= 0xDCFF && (i == 0 || !QChar::isHighSurrogate(s[i - 1].unicode()));
}

/* `bytes` as text, every byte of invalid UTF-8 kept as its escape */
QString decodeEscaped(QByteArrayView bytes)
{
    QString out;
    out.reserve(bytes.size());
    const auto *p = reinterpret_cast<const uchar *>(bytes.data());
    const qsizetype n = bytes.size();
    for(qsizetype i = 0; i < n;) {
        const uchar b = p[i];
        if(b < 0x80) {
            out += QChar(b);
            ++i;
            continue;
        }
        int len = 0;
        char32_t cp = 0, min = 0;
        if((b & 0xE0) == 0xC0)
            len = 2, cp = b & 0x1F, min = 0x80;
        else if((b & 0xF0) == 0xE0)
            len = 3, cp = b & 0x0F, min = 0x800;
        else if((b & 0xF8) == 0xF0)
            len = 4, cp = b & 0x07, min = 0x10000;
        bool ok = len > 0 && i + len <= n;
        for(int k = 1; ok && k < len; ++k) {
            ok = (p[i + k] & 0xC0) == 0x80;
            cp = (cp << 6) | (p[i + k] & 0x3F);
        }
        if(ok && (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)))
            ok = false; /* overlong, past Unicode, or a surrogate */
        if(!ok) {
            out += QChar(char16_t(kEscape | b));
            ++i;
            continue;
        }
        if(cp >= 0x10000) {
            out += QChar(QChar::highSurrogate(cp));
            out += QChar(QChar::lowSurrogate(cp));
        } else {
            out += QChar(char16_t(cp));
        }
        i += len;
    }
    return out;
}

bool hasEscapes(const QString &s)
{
    for(qsizetype i = 0; i < s.size(); ++i)
        if(isEscape(s, i))
            return true;
    return false;
}

/* the statement's bytes as the file had them */
QByteArray escapedBytes(const QString &s)
{
    QByteArray out;
    qsizetype run = 0; /* start of the text not yet written */
    for(qsizetype i = 0; i < s.size(); ++i) {
        if(!isEscape(s, i))
            continue;
        out += QStringView(s).mid(run, i - run).toUtf8();
        out += char(s[i].unicode() & 0xFF);
        run = i + 1;
    }
    return out + QStringView(s).mid(run).toUtf8();
}

/* one failed statement in upstream's error-file layout */
void logError(const QString &errorFile, const QString &statement, int line, const QString &error)
{
    if(errorFile.isEmpty())
        return;
    QFile f(errorFile);
    const bool created = !f.exists();
    if(!f.open(QIODevice::Append | QIODevice::Text))
        return;
    QString shown = statement.left(kLoggedChars);
    if(statement.size() > kLoggedChars)
        shown += QStringLiteral("\n… (%1 more characters)").arg(statement.size() - kLoggedChars);
    const QString entry =
        QStringLiteral("Query:\n%1\n\nError occurred at: %2\nLine no.: %3\nError: %4\n\n")
            .arg(shown,
                 QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")))
            .arg(line)
            .arg(error);
    f.write(entry.toUtf8());
    f.close();
    if(created) /* the statements are the user's data */
        PrivateFiles::restrict(errorFile);
}
} // namespace

namespace ScriptRun {

Result run(IDbConnection *conn, const Options &options,
           const std::function<bool(const Progress &)> &onProgress)
{
    Result result;
    Progress &progress = result.progress;
    QFile file(options.file);
    if(!file.open(QIODevice::ReadOnly)) {
        result.outcome = Outcome::FileError;
        result.message =
            QStringLiteral("Could not open %1: %2").arg(options.file, file.errorString());
        return result;
    }
    progress.fileSize = file.size();

    StatementStream stream(conn->driverType());
    QByteArray carry; /* read bytes after the last line break, not yet fed */
    bool first = true;
    bool atEnd = false;

    while(!atEnd) {
        const QByteArray chunk = file.read(qMax(kChunk, qint64(stream.pending()) * 2));
        if(chunk.isEmpty() && !file.atEnd()) {
            result.outcome = Outcome::FileError;
            result.message =
                QStringLiteral("Could not read %1: %2").arg(options.file, file.errorString());
            return result;
        }
        progress.bytesRead += chunk.size();
        carry += chunk;
        atEnd = file.atEnd();
        /* whole lines only while more follows: a DELIMITER line, and a
         * character's UTF-8 bytes, never come in two pieces */
        const qsizetype cut = atEnd ? carry.size() : carry.lastIndexOf('\n') + 1;
        if(cut == 0)
            continue; /* one line longer than the read so far */
        /* a dump's binary values needn't be UTF-8: kept byte for byte */
        QStringDecoder utf8(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
        QString text = utf8(QByteArrayView(carry).first(cut));
        if(utf8.hasError())
            text = decodeEscaped(QByteArrayView(carry).first(cut));
        carry.remove(0, cut);
        if(first && text.startsWith(QChar(0xFEFF)))
            text.remove(0, 1); /* a byte-order mark is not part of the first statement */
        first = false;
        stream.feed(text, atEnd);

        QString statement;
        int line = 0;
        while(stream.next(&statement, &line)) {
            QString message;
            /* a result set is read through and dropped, never kept whole;
             * a statement with raw bytes goes as the file's own bytes */
            const bool ok = hasEscapes(statement)
                                ? conn->queryBytes(escapedBytes(statement), &message)
                                : conn->queryLimited(statement, 1, nullptr, &message);
            conn->takeNotices(); /* a migration's "… does not exist, skipping": noise here */
            if(!ok && options.stopRequested && options.stopRequested()) {
                result.outcome = Outcome::Cancelled;
                return result;
            }
            ++progress.statements;
            if(!ok) {
                ++progress.errors;
                logError(options.errorFile, statement, line, message);
                if(options.abortOnError) {
                    result.outcome = Outcome::StoppedOnError;
                    result.message = QStringLiteral("Line %1: %2").arg(line).arg(message);
                    return result;
                }
            }
            if(onProgress && !onProgress(progress)) {
                result.outcome = Outcome::Cancelled;
                return result;
            }
        }
    }
    result.outcome = progress.errors ? Outcome::SuccessWithErrors : Outcome::Success;
    return result;
}

QString defaultErrorFile()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("openyog.err"));
}

} // namespace ScriptRun
