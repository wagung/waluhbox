#include "core/WhpxChecker.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/WhpxWarningDialog.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("WaluhBox"));
    app.setOrganizationName(QStringLiteral("WaluhBox"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/waluhbox.png")));
    qemubox::theme::applyWaluhBoxTheme(app);

    // Mandatory Windows Hypervisor Platform (WHPX) check on startup
    qemubox::WhpxStatus whpxStatus = qemubox::WhpxChecker::check();
    if (!whpxStatus.ready) {
        qemubox::WhpxWarningDialog warningDlg(
            whpxStatus,
            qemubox::WhpxWarningDialog::Mode::StartupEnforcement);
        warningDlg.exec();
        whpxStatus = warningDlg.latestStatus();
    }

    qemubox::MainWindow mainWindow(whpxStatus);
    mainWindow.show();

    return app.exec();
}
