#include "FontSettings.h"

#include "CommonHelper.h" /* port shim: wyString */
#include "wyIni.h"

#include <QApplication>
#include <QDir>
#include <QFontDatabase>
#include <QEvent>
#include <QStandardPaths>
#include <QTableView>

namespace {

QByteArray iniPath()
{
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    dir.mkpath(".");
    return dir.filePath("OpenYog.ini").toUtf8();
}

const char *section(FontSettings::Target target)
{
    switch(target) {
        case FontSettings::App:
            return "AppFont";
        case FontSettings::Editor:
            return "EditFont";
        case FontSettings::Browser:
            return "OBFont";
        case FontSettings::Grid:
            return "DataFont";
    }
    return "AppFont";
}

/* the application's font before applyAppFont() first changed it */
QFont &startFont()
{
    static QFont f = QApplication::font();
    return f;
}

QString rule(const QString &selector, const QFont &f)
{
    QString family = f.family();
    family.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QStringLiteral("%1 { font-family: \"%2\"; font-size: %3pt; font-weight: %4; "
                          "font-style: %5; }\n")
        .arg(selector, family, QString::number(f.pointSizeF()), QString::number(f.weight()),
             f.italic() ? QStringLiteral("italic") : QStringLiteral("normal"));
}

class FitColumnsOnFontChange : public QObject
{
public:
    explicit FitColumnsOnFontChange(QTableView *grid) : QObject(grid), m_grid(grid)
    {
        grid->installEventFilter(this);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if(watched == m_grid && event->type() == QEvent::FontChange)
            m_grid->resizeColumnsToContents();
        return false;
    }

private:
    QTableView *m_grid;
};

} // namespace

bool FontSettings::isSet(Target target)
{
    wyString name;
    wyIni::IniGetString(section(target), "FontName", "", &name, iniPath());
    return name.GetLength() > 0;
}

QFont FontSettings::font(Target target)
{
    if(!isSet(target)) {
        QFont f = target == Editor ? QFontDatabase::systemFont(QFontDatabase::FixedFont)
                                   : (target == App ? startFont() : QApplication::font());
        f.setPointSizeF(QApplication::font().pointSizeF());
        return f;
    }
    const QByteArray path = iniPath();
    wyString name;
    wyIni::IniGetString(section(target), "FontName", "", &name, path);
    QFont f(QString::fromUtf8(name.GetString()));
    f.setPointSize(qMax(1, wyIni::IniGetInt(section(target), "FontSize", 9, path)));
    f.setItalic(wyIni::IniGetInt(section(target), "FontItalic", 0, path) != 0);
    f.setWeight(QFont::Weight(
        qBound(1, wyIni::IniGetInt(section(target), "FontStyle", QFont::Normal, path), 1000)));
    return f;
}

void FontSettings::save(Target target, const QFont &font)
{
    const QByteArray path = iniPath();
    wyIni::IniWriteString(section(target), "FontName", font.family().toUtf8(), path);
    wyIni::IniWriteInt(section(target), "FontSize", qRound(font.pointSizeF()), path);
    wyIni::IniWriteInt(section(target), "FontItalic", font.italic() ? 1 : 0, path);
    wyIni::IniWriteInt(section(target), "FontStyle", font.weight(), path);
}

void FontSettings::reset(Target target)
{
    wyIni::IniDeleteSection(section(target), iniPath());
}

QString FontSettings::describe(const QFont &font)
{
    QString text = QStringLiteral("%1, %2 pt").arg(font.family()).arg(font.pointSizeF());
    if(font.bold())
        text += QStringLiteral(", bold");
    if(font.italic())
        text += QStringLiteral(", italic");
    return text;
}

QString FontSettings::styleSheet()
{
    QString sheet;
    /* the size only: a family on `*` would also take the History and the
     * text views off their monospace font; applyAppFont() gives the family */
    if(isSet(App))
        sheet += QStringLiteral("* { font-size: %1pt; }\n").arg(font(App).pointSizeF());
    if(isSet(Editor))
        sheet += rule(QStringLiteral("SqlEditor"), font(Editor));
    if(isSet(Browser))
        sheet += rule(QStringLiteral("QTreeWidget#%1").arg(QLatin1String(kBrowserTreeName)),
                      font(Browser));
    if(isSet(Grid)) {
        const QString grid = QStringLiteral("QTableView#%1").arg(QLatin1String(kDataGridName));
        sheet +=
            rule(grid + QStringLiteral(", ") + grid + QStringLiteral(" QHeaderView"), font(Grid));
    }
    return sheet;
}

void FontSettings::adoptDataGrid(QTableView *grid)
{
    grid->setObjectName(QLatin1String(kDataGridName));
    new FitColumnsOnFontChange(grid);
}

void FontSettings::applyAppFont(QApplication &app)
{
    startFont(); /* captured before the first change */
    app.setFont(isSet(App) ? font(App) : startFont());
}
