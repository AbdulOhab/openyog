#include "Theme.h"
#include "FontSettings.h"

#include "CommonHelper.h" /* port shim: wyString */
#include "wyIni.h"

#include <QApplication>
#include <QDir>
#include <QPalette>
#include <QProxyStyle>
#include <QStandardPaths>
#include <QStyle>

/* Palette + metrics come from the upstream "Flat" theme and the frame code.
 *   SQLyog blue   #3B7DBB   strips, splitters, result/table tab bars
 *   selection     #89BCED / wash #E8F2FA
 *   toolbar bg    #F5F5F5   menu/conn-tab bg #FFFFFF
 *   menu text     #424242 active / #A2A2A2 disabled
 * Object names set by the widgets so one sheet can style each strip:
 *   QTabWidget#connTabs          connection tabs  — white strip, blue underline
 *   QTabWidget#editorTabs        Query/History    — white strip
 *   QTabWidget#resultTabs        Messages/Data/…  — solid blue strip
 *   QTabWidget#connectDialogTabs ConnectionDialog's driver tabs — same as #connTabs
 *   QTabWidget#preferencesTabs   Preferences' General/Fonts — as #connectDialogTabs
 *   QFrame#limitStrip     bottom LIMIT combo row — solid blue          */

namespace {
QString themePath()
{
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    dir.mkpath(".");
    return dir.filePath("OpenYog.ini");
}

const char *kLightSheet = R"QSS(
* { font-size: 9pt; }

QMainWindow, QMenuBar, QStatusBar, QToolBar { background: #FFFFFF; }

QMenuBar { border-bottom: 1px solid #D9D9D9; }
QMenuBar::item { padding: 3px 8px; background: transparent; color: #424242; }
QMenuBar::item:selected { background: #E8F2FA; }
QMenu { background: #FFFFFF; border: 1px solid #B9B9B9; }
QMenu::separator { height: 1px; background: #E0E0E0; margin: 3px 0; }

QToolBar { border: 0; border-bottom: 1px solid #D9D9D9; padding: 3px 2px 3px 8px; spacing: 3px; }
QToolBar::separator { width: 1px; background: #D0D0D0; margin: 2px 4px; }
QToolButton { border: 1px solid transparent; border-radius: 2px; padding: 2px; }
QToolButton:hover { background: #E8F2FA; border-color: #89BCED; }
QToolButton:pressed, QToolButton:checked { background: #89BCED; }

QTabWidget::pane { border: 0; }
QTabBar::tab { padding: 3px 12px; margin: 0; border: 0; }
QTabBar::tab:!selected { margin-top: 0; }

/* connection tabs — white strip with the SQLyog blue underline */
QTabWidget#connTabs > QTabBar { background: #FFFFFF; qproperty-drawBase: 0;
    border-bottom: 2px solid #3B7DBB; }
QTabWidget#connTabs > QTabBar::tab { background: #F0F0F0; color: #1E1E1E;
    border: 1px solid #C8C8C8; border-bottom: 0; margin-right: 0;
    padding: 3px 6px; }
/* owner taste (2026-10-02): the ACTIVE tab carries the SQLyog blue, the
 * inactive ones go dark — the previous black-active/blue-rest made the
 * front tab read as the quiet one */
QTabWidget#connTabs > QTabBar::tab:selected { background: #FFFFFF;
    color: #3B7DBB; }

/* ConnectionDialog's own driver tabs (MySQL/SQLite/PostgreSQL/HTTP/SSH/
 * SSL/Advanced) — same treatment as #connTabs above; without a name of
 * its own this QTabWidget fell through to the bare border:0 rule a few
 * lines up with no selected-state color at all, so which tab was active
 * (or that these were clickable tabs rather than plain text) wasn't
 * visible on the light theme */
QTabWidget#connectDialogTabs > QTabBar,
QTabWidget#preferencesTabs > QTabBar { background: #FFFFFF; qproperty-drawBase: 0;
    border-bottom: 2px solid #3B7DBB; }
/* no margin-right between tabs: with one, the 2px gap next to a *selected*
 * tab (fill #FFFFFF, same as the tab bar's own background) had no color
 * contrast against that background, so the thin border line marking the
 * gap's edges was easy to miss — the whole gap+tab-interior read as one
 * oversized blank patch next to whichever tab was selected, even though
 * every gap was the same 2px. Butting the 1px borders together instead
 * always leaves a visible seam, selected or not. */
QTabWidget#connectDialogTabs > QTabBar::tab,
QTabWidget#preferencesTabs > QTabBar::tab { background: #F0F0F0; color: #3B7DBB;
    border: 1px solid #C8C8C8; border-bottom: 0; border-right: 0;
    padding: 3px 10px; }
QTabWidget#connectDialogTabs > QTabBar::tab:last,
QTabWidget#preferencesTabs > QTabBar::tab:last { border-right: 1px solid #C8C8C8; }
QTabWidget#connectDialogTabs > QTabBar::tab:selected,
QTabWidget#preferencesTabs > QTabBar::tab:selected { background: #FFFFFF;
    color: #1E1E1E; font-weight: bold; }

/* editor tabs (Query N / History) — white strip */
QTabWidget#editorTabs > QTabBar { background: #FFFFFF; qproperty-drawBase: 0;
    border-bottom: 1px solid #C8D6E5; }
QTabWidget#editorTabs > QTabBar::tab { background: #FFFFFF; color: #1E1E1E;
    border-right: 1px solid #E0E0E0; padding: 3px 14px; }
QTabWidget#editorTabs > QTabBar::tab:selected { background: #FFFFFF;
    color: #3B7DBB; border-bottom: 2px solid #3B7DBB; }

/* result tabs (Messages / Table Data / Info + result grids) — solid blue */
QTabWidget#resultTabs > QTabBar { background: #3B7DBB; qproperty-drawBase: 0; }
QTabWidget#resultTabs > QTabBar::tab { background: #3B7DBB; color: #FFFFFF;
    border-right: 1px solid #5A93C8; padding: 3px 14px; }
QTabWidget#resultTabs > QTabBar::tab:selected { background: #FFFFFF;
    color: #000000; }

QFrame#limitStrip { background: #3B7DBB; }
QFrame#limitStrip QComboBox { min-width: 90px; }

QSplitter::handle { background: #3B7DBB; }
QSplitter::handle:horizontal { width: 4px; }
QSplitter::handle:vertical { height: 4px; }

QTreeView { background: #FFFFFF; border: 0; outline: 0; }
QTreeView::item { height: 18px; }
QTreeView::item:selected { background: #89BCED; color: #1E1E1E; }
/* deliberately NOT styling QTreeView::branch:selected — as soon as any
 * rule targets ::branch, Qt switches that whole sub-control to CSS-driven
 * painting, and since no explicit closed/open images were ever defined,
 * the expand/collapse arrow simply stopped being drawn for a selected,
 * collapsed row (open rows still had a visible arrow, which is what made
 * this easy to miss — https://.../ the classic Qt::branch pitfall).
 * Leaving ::branch unstyled restores the native arrow in every state and
 * still looks right: this style's branch area already renders transparent
 * over the tree's own white background, so it reads as a clean edge next
 * to the blue ::item:selected fill rather than a mismatched seam. */

QLabel#obFilterLabel { color: #606060; padding: 2px 2px 0 2px; }

QTableView { background: #FFFFFF; gridline-color: #E2E2E2;
    selection-background-color: #89BCED; selection-color: #1E1E1E; }
QHeaderView::section { background: #F0F0F0; color: #424242;
    border: 0; border-right: 1px solid #D6D6D6; border-bottom: 1px solid #D6D6D6;
    padding: 3px 6px; }

QStatusBar { border-top: 1px solid #D9D9D9; }
QStatusBar QLabel { color: #424242; }
QStatusBar::item { border: 0; }
)QSS";

const char *kDarkTabSheet = R"QSS(
QTabWidget::pane { border: none; }
QTabBar { background: #3C3F41; }
/* the panel color the base style gave menus before menuSheet's ::item rules */
QMenu { background: #3C3F41; border: 1px solid #3C3F41; }
QTabBar::tab { background: #3C3F41; color: #C8C8C8; padding: 3px 12px;
    margin-right: 1px; font-size: 9pt; }
QTabBar::tab:selected { background: #2A5D9F; color: white; }
QFrame#limitStrip { background: #2A5D9F; }
QSplitter::handle { background: #2A5D9F; }
QSplitter::handle:horizontal { width: 4px; }
QSplitter::handle:vertical { height: 4px; }
QTreeView::item { height: 18px; }
)QSS";

/* Palette from the upstream include/twilight_theme.xml (Dark.xml is an
 * empty stub upstream — our "dark" theme above is this project's own
 * design — but Twilight actually ships real colors, so this one is a
 * faithful port): a dusky navy base with a warm gold accent, in place of
 * the dark theme's neutral grey + blue. Its decimal color attributes are
 * Windows COLORREF (BGR) — converted to RGB hex here; its 0x-prefixed
 * attributes are already plain RGB (cross-checked against Flat.xml, whose
 * hsplitter/selected values match this project's known-correct SQLyog
 * blue #3B7DBB / #89BCED verbatim as plain hex, not BGR-swapped). */
const char *kTwilightTabSheet = R"QSS(
QTabWidget::pane { border: none; }
QTabBar { background: #293955; }
QMenu { background: #3A5278; border: 1px solid #3A5278; }
QTabBar::tab { background: #293955; color: #A5B1C9; padding: 3px 12px;
    margin-right: 1px; font-size: 9pt; }
QTabBar::tab:selected { background: #FCE198; color: #293955; }
QFrame#limitStrip { background: #3A5278; }
QSplitter::handle { background: #3A5278; }
QSplitter::handle:horizontal { width: 4px; }
QSplitter::handle:vertical { height: 4px; }
QTreeView::item { height: 18px; }
)QSS";

/* Menu rows, the same geometry in every theme. Icon column, measured against
 * a real render: QStyleSheetStyle draws a menu item's icon column at the
 * very start of the item's content box — ::item's own padding-left is
 * applied AFTER the column, so it moves only the text. With no ::icon rule
 * the 16px glyphs sat flush against the menu's 1px border (zero margin on the
 * left) while a big fixed gap sat between column and text — every icon read
 * "stuck to the wall" with a double margin on its right. ::icon{left} is the
 * one knob that moves the column itself: 3px left + 2px item padding + Qt's
 * fixed ~5px column-text spacing gives ~3px breathing room on each side of a
 * full-bleed glyph. (This is also why the old getInset icon-shrinking in
 * Icons.h was retired: shrinking the glyph couldn't fix the asymmetry, moving
 * the column can.) Checkable rows draw their indicator in this same column
 * (checkBoxSheet's QMenu::indicator).
 * The dark themes had no ::item rule, so their menus took QStyleSheetStyle's
 * other path, which squeezes the 16px indicator into a 12px column with a
 * dotted frame wherever a menu has no icons (Theme, Isolation Level). */
QString menuSheet(const char *text, const char *disabled, const char *selectedBg,
                  const char *selectedText)
{
    return QStringLiteral("QMenu::icon { left: 3px; }"
                          "QMenu::item { padding: 3px 24px 3px 2px; color: %1; }"
                          "QMenu::item:disabled { color: %2; }"
                          "QMenu::item:selected { background: %3; color: %4; }")
        .arg(QLatin1String(text), QLatin1String(disabled), QLatin1String(selectedBg),
             QLatin1String(selectedText));
}

/* Checkbox indicators drawn explicitly. With a stylesheet active (every theme
 * has one) the platform style — notably the GTK platform theme on XFCE —
 * drew unchecked/disabled boxes with no visible frame at all, so "Use
 * Compressed Protocol" looked like bare text. A bordered box in each state,
 * checked = filled accent + white tick, works under any style/palette.
 * QMenu::indicator covers the checkable rows of menus (Edit's double-click
 * toggle, Set Autocommit): without a rule there, the unchecked state drew
 * NOTHING next to the label on the styled menu, so a checkable row was
 * indistinguishable from a plain command. */
QString checkBoxSheet(const char *border, const char *bg, const char *accent,
                      const char *disabledBorder, const char *disabledBg)
{
    /* QCheckBox widgets, and the checkable rows of item views (the column
     * checklists in the Foreign Keys / Index dialogs) */
    QString out;
    for(const char *sel : {"QCheckBox", "QAbstractItemView"})
        out +=
            QStringLiteral("%6::indicator { width: 13px; height: 13px; border: 1px solid %1;"
                           " border-radius: 2px; background: %2; }"
                           "%6::indicator:hover { border-color: %3; }"
                           "%6::indicator:checked { background: %3; border-color: %3;"
                           " image: url(:/resources/check-white.png); }"
                           /* partly checked (a tristate parent, e.g. Schema Sync's tables):
                            * without this it drew as unchecked */
                           "%6::indicator:indeterminate { background: %3; border-color: %3;"
                           " image: url(:/resources/dash-white.png); }"
                           "%6::indicator:disabled { border-color: %4; background: %5; }"
                           "%6::indicator:checked:disabled { background: %4; border-color: %4; }")
                .arg(QLatin1String(border), QLatin1String(bg), QLatin1String(accent),
                     QLatin1String(disabledBorder), QLatin1String(disabledBg), QLatin1String(sel));
    /* checkable MENU rows: same box/tick styling, but 16px overall (14px +
     * border) and shifted by the same left:3px the icon column uses
     * (menuSheet's QMenu::icon rule) — the default indicator sat ~3px
     * further left and 1px narrower, visibly breaking the column of icons
     * above/below a checkable row (owner report: "edit এর icon alignment
     * এর সাথে মিলে নাই"). In a menu with no icons Qt starts the text right
     * where the indicator's box ends, so the box (3..19px) touched the first
     * letter (owner report: "check box tile এক সাথে লেগে গেছে"); margin-right
     * widens that box to the icon column's 20px without drawing anything, and
     * the text starts at 22px in every menu. */
    out += QStringLiteral("QMenu::indicator { width: 14px; height: 14px; left: 3px;"
                          " margin-right: 4px;"
                          " border: 1px solid %1; border-radius: 2px; background: %2; }"
                          "QMenu::indicator:hover { border-color: %3; }"
                          "QMenu::indicator:checked { background: %3; border-color: %3;"
                          " image: url(:/resources/check-white.png); }"
                          "QMenu::indicator:disabled { border-color: %4; background: %5; }"
                          "QMenu::indicator:checked:disabled { background: %4; border-color: %4; }")
               .arg(QLatin1String(border), QLatin1String(bg), QLatin1String(accent),
                    QLatin1String(disabledBorder), QLatin1String(disabledBg));
    return out;
}

/* the platform theme may ask for icons on OK/Cancel/… (GTK's button-images);
 * this app's dialogs read cleaner as plain text buttons */
class PlainButtonsStyle : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;
    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override
    {
        if(hint == SH_DialogButtonBox_ButtonsHaveIcons)
            return 0;
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
};
} // namespace

QString Theme::load()
{
    wyString value;
    wyIni::IniGetString("UserInterface", "theme", "light", &value, themePath().toUtf8());
    const QString v = QString::fromUtf8(value.GetString());
    if(v == QStringLiteral("dark") || v == QStringLiteral("twilight"))
        return v;
    return QStringLiteral("light");
}

void Theme::save(const QString &theme)
{
    wyIni::IniWriteString("UserInterface", "theme", theme.toUtf8(), themePath().toUtf8());
}

void Theme::apply(QApplication &app, const QString &theme)
{
    /* once: keep the current base style, just answer the icon hint differently */
    if(!dynamic_cast<PlainButtonsStyle *>(app.style()))
        app.setStyle(new PlainButtonsStyle(app.style()->name()));
    if(theme == QStringLiteral("twilight")) {
        QPalette p;
        const QColor window(0x29, 0x39, 0x55), base(0x21, 0x2E, 0x44), text(0xE9, 0xEC, 0xEE),
            button(0x3A, 0x52, 0x78), disabled(0x7A, 0x86, 0x9C), highlight(0xE5, 0xC3, 0x65);
        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, window);
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, button);
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::ToolTipBase, button);
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::PlaceholderText, disabled);
        p.setColor(QPalette::Highlight, highlight);
        p.setColor(QPalette::HighlightedText, QColor(0x29, 0x39, 0x55));
        p.setColor(QPalette::Disabled, QPalette::Text, disabled);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
        p.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
        app.setPalette(p);
        app.setStyleSheet(QString::fromUtf8(kTwilightTabSheet) +
                          menuSheet("#E9ECEE", "#7A869C", "#E5C365", "#293955") +
                          checkBoxSheet("#7A869C", "#212E44", "#3A5278", "#4A5A78", "#293955") +
                          FontSettings::styleSheet());
    } else if(theme == QStringLiteral("dark")) {
        QPalette p;
        const QColor window(0x2B, 0x2B, 0x2B), base(0x1E, 0x1E, 0x1E), text(0xD4, 0xD4, 0xD4),
            button(0x3C, 0x3F, 0x41), disabled(0x80, 0x80, 0x80), highlight(0x2A, 0x5D, 0x9F);
        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, window);
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, button);
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::ToolTipBase, button);
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::PlaceholderText, disabled);
        p.setColor(QPalette::Highlight, highlight);
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::Disabled, QPalette::Text, disabled);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
        p.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
        app.setPalette(p);
        app.setStyleSheet(QString::fromUtf8(kDarkTabSheet) +
                          menuSheet("#D4D4D4", "#808080", "#2A5D9F", "#FFFFFF") +
                          checkBoxSheet("#8A8A8A", "#1E1E1E", "#2A5D9F", "#505050", "#2B2B2B") +
                          FontSettings::styleSheet());
    } else {
        /* explicit light palette — never derive from the system style, which
         * may itself be dark (that's the "toggle stays dark" bug) */
        QPalette p;
        const QColor window(0xFF, 0xFF, 0xFF), base(Qt::white), text(0x1E, 0x1E, 0x1E),
            button(0xFF, 0xFF, 0xFF), disabled(0xA2, 0xA2, 0xA2), highlight(0x89, 0xBC, 0xED);
        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, QColor(0xF5, 0xF9, 0xFD));
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, button);
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::ToolTipBase, QColor(0xFF, 0xFF, 0xDC));
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::PlaceholderText, disabled);
        p.setColor(QPalette::Highlight, highlight);
        p.setColor(QPalette::HighlightedText, QColor(0x1E, 0x1E, 0x1E));
        p.setColor(QPalette::Disabled, QPalette::Text, disabled);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
        p.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
        app.setPalette(p);
        app.setStyleSheet(QString::fromUtf8(kLightSheet) +
                          menuSheet("#424242", "#A2A2A2", "#89BCED", "#1E1E1E") +
                          checkBoxSheet("#7F7F7F", "#FFFFFF", "#3B7DBB", "#BDBDBD", "#F0F0F0") +
                          FontSettings::styleSheet());
    }
    FontSettings::applyAppFont(app);
}
