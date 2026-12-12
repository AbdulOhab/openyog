/* OpenYog — Tools > Preferences > Fonts (GitHub #7): the font of the whole
 * application, the SQL editor, the Object Browser and the data grids (Table
 * Data and the query results). Kept in OpenYog.ini under upstream's own
 * sections (EditFont, OBFont, DataFont; AppFont is this port's own) with
 * upstream's keys: FontName, FontSize (points), FontItalic, FontStyle (the
 * weight). One not set keeps what OpenYog always had.
 *
 * They reach the widgets through the application stylesheet, which
 * Theme::apply() ends with styleSheet(): the light theme's own
 * `* { font-size: 9pt; }` would beat a widget's setFont(). So the editor
 * is matched by its class, the tree and the grids by their object names. */
#pragma once

#include <QFont>
#include <QString>

class QApplication;
class QTableView;

namespace FontSettings {

enum Target { App, Editor, Browser, Grid };

/* the object names styleSheet() matches */
inline constexpr char kBrowserTreeName[] = "ObjectBrowserTree";
inline constexpr char kDataGridName[] = "DataGrid";

bool isSet(Target target);
/* the saved font, or what the target shows while none is */
QFont font(Target target);
void save(Target target, const QFont &font);
void reset(Target target);
/* "Family, 10 pt", bold/italic added */
QString describe(const QFont &font);

/* the rules Theme::apply() appends to its stylesheet */
QString styleSheet();
/* the saved application font, or the one the application started with */
void applyAppFont(QApplication &app);
/* names a data grid for the Grid font, and fits its columns to their text
 * again whenever its font changes (the widths were measured with the old) */
void adoptDataGrid(QTableView *grid);

} // namespace FontSettings
