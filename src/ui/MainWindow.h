#pragma once

#include "core/VmManager.h"
#include "core/WhpxChecker.h"

#include <QHash>
#include <QMainWindow>
#include <QPointer>

class QAction;
class QFrame;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QTabWidget;
class QTextBrowser;

namespace qemubox {

class QmpConsoleWidget;
class VmConsoleWindow;
class VmPreviewWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const WhpxStatus& initialWhpxStatus, QWidget* parent = nullptr);

private slots:
    void onNewVm();
    void onImportVm();
    void onEditSettings();
    void onDeleteVm();
    void onStartVm();
    void onPauseResumeVm();
    void onResetVm();
    void onAcpiShutdownVm();
    void onPowerOffVm();
    void onOpenPreferences();
    void onCheckWhpxStatus();
    void onAbout();

    void onVmSelectionChanged();
    void onVmListChanged();
    void onVmStateChanged(const QString& vmId, VmState newState);
    void onVmLogAppended(const QString& vmId, const QString& line);
    void onVmQmpReady(const QString& vmId, const QString& qemuVersion);
    void onVmQmpTraffic(const QString& vmId, const QString& direction, const QString& jsonLine);
    void onVmPreviewUpdated(const QString& vmId, const QPixmap& preview);
    void onShowVmConsole();
    void onOpenQmpConsole();

private:
    void setupMenusAndToolbar();
    void setupCentralUi();
    void refreshVmList();
    void refreshDetailsPanel();
    void updateToolbarState();
    void updateWhpxBanner();
    VmInstance* selectedVm() const;

    VmManager* m_manager = nullptr;
    WhpxStatus m_whpxStatus;

    // Top WHPX warning banner
    QFrame* m_whpxBanner = nullptr;
    QLabel* m_whpxBannerLabel = nullptr;

    // Main widgets
    QListWidget* m_vmList = nullptr;
    QTabWidget* m_rightTabs = nullptr;
    QTextBrowser* m_detailsBrowser = nullptr;
    VmPreviewWidget* m_previewWidget = nullptr;
    QmpConsoleWidget* m_qmpConsole = nullptr;
    QPlainTextEdit* m_qemuLogEdit = nullptr;
    QLabel* m_statusWhpxLabel = nullptr;

    // Actions
    QAction* m_actNew = nullptr;
    QAction* m_actImport = nullptr;
    QAction* m_actSettings = nullptr;
    QAction* m_actDelete = nullptr;
    QAction* m_actStart = nullptr;
    QAction* m_actShow = nullptr;
    QAction* m_actPauseResume = nullptr;
    QAction* m_actReset = nullptr;
    QAction* m_actShutdown = nullptr;
    QAction* m_actPowerOff = nullptr;
    QAction* m_actQmpConsole = nullptr;
    QAction* m_actCheckWhpx = nullptr;
    QHash<QString, QPointer<VmConsoleWindow>> m_consoleWindows;
};

} // namespace qemubox
