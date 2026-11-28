/* OpenYog — connection dialog, laid out after SQLyog's "Connect to MySQL Host"
 * (include/SQLyog.rc IDD_CONNECT):
 *   left image strip | New/Clone/Save/Rename/Delete row | Saved Connections
 *   combo | MySQL/HTTP/SSH/SSL/Advanced tabs | Connect / Cancel / Test.
 * HTTP/SSH/SSL/Advanced are placeholders until Phase 6. Persistence is via
 * ConnectionStore (wyIni, SQLyog-style INI). */
#pragma once

#include "ConnectionParams.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTabWidget;

class ConnectionDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ConnectionDialog(QWidget *parent = nullptr);

    ConnectionParams params() const;

    /* trust-on-first-use for the SSH host behind `p`, the way OpenSSH asks:
     * an unknown host key is shown (fingerprint) and added to known_hosts
     * on Yes; a changed one is refused outright. True when connecting may
     * go ahead — also when the SSH host can't be reached at all, which the
     * connect itself then reports. */
    static bool confirmSshHostKey(QWidget *parent, const ConnectionParams &p);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    /* arrow keys while the dialog is up and focus is not in a text field:
     * Left/Right switch the driver, Up/Down step through the saved
     * connections */
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void reloadSavedList();
    void loadSelected();
    void newConnection();
    void saveConnection();
    void cloneConnection();
    void renameConnection();
    void deleteConnection();
    void testConnection();
    void driverChanged(int index);
    void browseSqliteFile();
    void browseSslFile(QLineEdit *target, const QString &title);

private:
    void updateButtonState();
    /* the form emptied for a new connection, Save Password ticked */
    void clearForm();
    /* takes a New… name that was never saved out of the list again once
     * another entry is picked */
    void dropPendingName();
    /* warns and returns true when `name` is already in the list: Save,
     * Clone and Rename would otherwise write over that connection */
    bool refuseTakenName(const QString &title, const QString &name);
    /* whether the current driver tab's "Save Password" box is checked
     * (SQLite has no password field, so it's always "yes, nothing to
     * hide") — read at Save/Clone time, not persisted itself: an unticked
     * box means the *next* save writes an empty password, not that the
     * connection remembers ever having been unticked */
    bool savePasswordChecked() const;

private:
    void setParams(const ConnectionParams &p);

    QComboBox *m_saved = nullptr;
    /* the name New… put in the list, until it is saved or left */
    QString m_pendingName;
    QPushButton *m_clone = nullptr;
    QPushButton *m_save = nullptr;
    QPushButton *m_rename = nullptr;
    QPushButton *m_delete = nullptr;

    QComboBox *m_driverCombo = nullptr;
    QTabWidget *m_tabs = nullptr;
    QWidget *m_mysqlTab = nullptr;
    QWidget *m_sqliteTab = nullptr;
    QWidget *m_postgresTab = nullptr;
    QWidget *m_mongoTab = nullptr;
    QLineEdit *m_mongoUri = nullptr, *m_mongoHost = nullptr, *m_mongoUser = nullptr,
              *m_mongoPassword = nullptr, *m_mongoAuthDb = nullptr, *m_mongoDatabase = nullptr;
    QSpinBox *m_mongoPort = nullptr;
    QCheckBox *m_mongoSavePw = nullptr;
    QLineEdit *m_sqlitePath = nullptr;

    QLineEdit *m_pgHost = nullptr;
    QLineEdit *m_pgUser = nullptr;
    QLineEdit *m_pgPassword = nullptr;
    QCheckBox *m_pgSavePw = nullptr;
    QSpinBox *m_pgPort = nullptr;
    QLineEdit *m_pgDatabase = nullptr;
    QRadioButton *m_pgIdleDefault = nullptr;
    QRadioButton *m_pgIdleCustom = nullptr;
    QSpinBox *m_pgIdleSecs = nullptr;
    QSpinBox *m_pgKeepAlive = nullptr;

    QLabel *m_brandImage = nullptr; /* left strip, swaps with the driver */

    QLineEdit *m_host = nullptr;
    QLineEdit *m_user = nullptr;
    QLineEdit *m_password = nullptr;
    QCheckBox *m_savePw = nullptr;
    QSpinBox *m_port = nullptr;
    QLineEdit *m_database = nullptr;
    QCheckBox *m_compress = nullptr;
    QRadioButton *m_idleDefault = nullptr;
    QRadioButton *m_idleCustom = nullptr;
    QSpinBox *m_idleSecs = nullptr;
    QSpinBox *m_keepAlive = nullptr;

    QCheckBox *m_useSsl = nullptr;
    QLineEdit *m_sslCa = nullptr;
    QLineEdit *m_sslCert = nullptr;
    QLineEdit *m_sslKey = nullptr;

    QCheckBox *m_useSsh = nullptr;
    QLineEdit *m_sshHost = nullptr;
    QSpinBox *m_sshPort = nullptr;
    QLineEdit *m_sshUser = nullptr;
    QLineEdit *m_sshPassword = nullptr;
    QLineEdit *m_sshKeyFile = nullptr;
};
