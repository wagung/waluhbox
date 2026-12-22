#include "ui/MainWindow.h"

#include "ui/ImportVmDialog.h"
#include "ui/NewVmDialog.h"
#include "ui/PreferencesDialog.h"
#include "ui/QmpConsoleWidget.h"
#include "ui/VmConsoleWindow.h"
#include "ui/VmPreviewWidget.h"
#include "ui/VmSettingsDialog.h"
#include "ui/WhpxWarningDialog.h"

#include <QAction>
#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTextBrowser>
#include <QToolBar>
#include <QVBoxLayout>

namespace qemubox {

MainWindow::MainWindow(const WhpxStatus& initialWhpxStatus, QWidget* parent)
    : QMainWindow(parent)
    , m_manager(new VmManager(this))
    , m_whpxStatus(initialWhpxStatus) {
    setWindowTitle(tr("WaluhBox Manager — QEMU/WHPX Desktop Virtualization (QMP)"));
    resize(1120, 700);

    setupMenusAndToolbar();
    setupCentralUi();

    connect(m_manager, &VmManager::vmListChanged, this, &MainWindow::onVmListChanged);
    connect(m_manager, &VmManager::vmStateChanged, this, &MainWindow::onVmStateChanged);
    connect(m_manager, &VmManager::vmLogAppended, this, &MainWindow::onVmLogAppended);
    connect(m_manager, &VmManager::vmQmpReady, this, &MainWindow::onVmQmpReady);
    connect(m_manager, &VmManager::vmQmpTraffic, this, &MainWindow::onVmQmpTraffic);
    connect(m_manager, &VmManager::vmPreviewUpdated, this, &MainWindow::onVmPreviewUpdated);

    m_manager->load();
    updateWhpxBanner();
    updateToolbarState();
}

void MainWindow::setupMenusAndToolbar() {
    // Actions with built-in Qt standard icons
    m_actNew = new QAction(style()->standardIcon(QStyle::SP_FileDialogNewFolder), tr("New"), this);
    m_actImport = new QAction(style()->standardIcon(QStyle::SP_ArrowDown), tr("Import"), this);
    m_actImport->setToolTip(tr("Import .OVA atau Migrasi VirtualBox (.vbox/.vdi) & VMware (.vmx/.vmdk)"));
    m_actSettings = new QAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView), tr("Settings"), this);
    m_actDelete = new QAction(style()->standardIcon(QStyle::SP_TrashIcon), tr("Remove"), this);
    m_actStart = new QAction(style()->standardIcon(QStyle::SP_MediaPlay), tr("Start"), this);
    m_actShow = new QAction(style()->standardIcon(QStyle::SP_DesktopIcon), tr("Show"), this);
    m_actPauseResume = new QAction(style()->standardIcon(QStyle::SP_MediaPause), tr("Pause"), this);
    m_actReset = new QAction(style()->standardIcon(QStyle::SP_BrowserReload), tr("Reset"), this);
    m_actShutdown = new QAction(style()->standardIcon(QStyle::SP_DialogCloseButton), tr("ACPI Shutdown"), this);
    m_actPowerOff = new QAction(style()->standardIcon(QStyle::SP_MediaStop), tr("Power Off"), this);
    m_actQmpConsole = new QAction(style()->standardIcon(QStyle::SP_CommandLink), tr("QMP Console"), this);
    m_actCheckWhpx = new QAction(style()->standardIcon(QStyle::SP_MessageBoxInformation), tr("WHPX Status"), this);

    connect(m_actNew, &QAction::triggered, this, &MainWindow::onNewVm);
    connect(m_actImport, &QAction::triggered, this, &MainWindow::onImportVm);
    connect(m_actSettings, &QAction::triggered, this, &MainWindow::onEditSettings);
    connect(m_actDelete, &QAction::triggered, this, &MainWindow::onDeleteVm);
    connect(m_actStart, &QAction::triggered, this, &MainWindow::onStartVm);
    connect(m_actShow, &QAction::triggered, this, &MainWindow::onShowVmConsole);
    connect(m_actPauseResume, &QAction::triggered, this, &MainWindow::onPauseResumeVm);
    connect(m_actReset, &QAction::triggered, this, &MainWindow::onResetVm);
    connect(m_actShutdown, &QAction::triggered, this, &MainWindow::onAcpiShutdownVm);
    connect(m_actPowerOff, &QAction::triggered, this, &MainWindow::onPowerOffVm);
    connect(m_actQmpConsole, &QAction::triggered, this, &MainWindow::onOpenQmpConsole);
    connect(m_actCheckWhpx, &QAction::triggered, this, &MainWindow::onCheckWhpxStatus);

    // Menus (VirtualBox style)
    auto* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(tr("Import / Migrate VM (.ova / VirtualBox / VMware)..."), this, &MainWindow::onImportVm);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("Preferences..."), this, &MainWindow::onOpenPreferences);
    fileMenu->addAction(m_actCheckWhpx);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("Exit"), this, &QWidget::close);

    auto* machineMenu = menuBar()->addMenu(tr("&Machine"));
    machineMenu->addAction(m_actNew);
    machineMenu->addAction(m_actSettings);
    machineMenu->addAction(m_actDelete);
    machineMenu->addSeparator();
    machineMenu->addAction(m_actStart);
    machineMenu->addAction(m_actShow);
    machineMenu->addAction(m_actPauseResume);
    machineMenu->addAction(m_actReset);
    machineMenu->addAction(m_actShutdown);
    machineMenu->addAction(m_actPowerOff);

    auto* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(tr("Details && Preview"), this, [this]() { m_rightTabs->setCurrentIndex(0); });
    viewMenu->addAction(m_actQmpConsole);
    viewMenu->addAction(tr("QEMU Runtime Log"), this, [this]() { m_rightTabs->setCurrentIndex(2); });

    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(tr("About WaluhBox"), this, &MainWindow::onAbout);

    // VirtualBox-style large toolbar with text under icon
    auto* toolbar = addToolBar(tr("Main Toolbar"));
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    toolbar->setIconSize(QSize(24, 24));

    toolbar->addAction(m_actNew);
    toolbar->addAction(m_actImport);
    toolbar->addAction(m_actSettings);
    toolbar->addAction(m_actDelete);
    toolbar->addSeparator();
    toolbar->addAction(m_actStart);
    toolbar->addAction(m_actShow);
    toolbar->addAction(m_actPauseResume);
    toolbar->addAction(m_actReset);
    toolbar->addAction(m_actShutdown);
    toolbar->addAction(m_actPowerOff);
    toolbar->addSeparator();
    toolbar->addAction(m_actQmpConsole);
    toolbar->addAction(m_actCheckWhpx);
}

void MainWindow::setupCentralUi() {
    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(10, 8, 10, 8);
    rootLayout->setSpacing(8);

    // Top WHPX enforcement warning banner (hidden when WHPX is active)
    m_whpxBanner = new QFrame(central);
    m_whpxBanner->setStyleSheet(
        QStringLiteral("QFrame { background-color: #fef2f2; border: 1px solid #ef4444; border-radius: 6px; padding: 6px 10px; }"));
    auto* bannerLayout = new QHBoxLayout(m_whpxBanner);
    bannerLayout->setContentsMargins(8, 4, 8, 4);

    m_whpxBannerLabel = new QLabel(m_whpxBanner);
    m_whpxBannerLabel->setStyleSheet(QStringLiteral("color: #991b1b; font-weight: 600;"));
    m_whpxBannerLabel->setWordWrap(true);

    auto* fixWhpxBtn = new QPushButton(tr("Aktifkan / Periksa WHPX"), m_whpxBanner);
    fixWhpxBtn->setObjectName(QStringLiteral("dangerBtn"));
    connect(fixWhpxBtn, &QPushButton::clicked, this, &MainWindow::onCheckWhpxStatus);

    bannerLayout->addWidget(m_whpxBannerLabel, 1);
    bannerLayout->addWidget(fixWhpxBtn);
    rootLayout->addWidget(m_whpxBanner);

    // Main Splitter (Left: VM List, Right: Details / QMP Console / Logs)
    auto* splitter = new QSplitter(Qt::Horizontal, central);

    // Left pane
    auto* leftContainer = new QWidget(splitter);
    auto* leftLayout = new QVBoxLayout(leftContainer);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    auto* listHeader = new QLabel(tr("Virtual Machines"), leftContainer);
    listHeader->setStyleSheet(QStringLiteral("font-weight: 700; font-size: 10.5pt; color: #1e3a5f; padding: 2px 4px;"));

    m_vmList = new QListWidget(leftContainer);
    m_vmList->setObjectName(QStringLiteral("vmList"));
    connect(m_vmList, &QListWidget::currentRowChanged, this, &MainWindow::onVmSelectionChanged);
    connect(m_vmList, &QListWidget::itemDoubleClicked, this, [this]() { onStartVm(); });

    leftLayout->addWidget(listHeader);
    leftLayout->addWidget(m_vmList, 1);

    // Right pane
    m_rightTabs = new QTabWidget(splitter);

    // Tab 0: Details + VirtualBox-style Live Preview panel on the right
    auto* detailsPage = new QWidget(m_rightTabs);
    auto* detailsLayout = new QHBoxLayout(detailsPage);
    detailsLayout->setContentsMargins(10, 10, 10, 10);
    detailsLayout->setSpacing(12);

    m_detailsBrowser = new QTextBrowser(detailsPage);
    m_detailsBrowser->setOpenExternalLinks(false);
    m_detailsBrowser->setStyleSheet(QStringLiteral("QTextBrowser { border: none; padding: 6px; background: #ffffff; }"));

    m_previewWidget = new VmPreviewWidget(detailsPage);
    connect(m_previewWidget, &VmPreviewWidget::openConsoleRequested,
            this, &MainWindow::onShowVmConsole);

    detailsLayout->addWidget(m_detailsBrowser, 1);
    detailsLayout->addWidget(m_previewWidget, 0);

    m_qmpConsole = new QmpConsoleWidget(m_rightTabs);

    m_qemuLogEdit = new QPlainTextEdit(m_rightTabs);
    m_qemuLogEdit->setObjectName(QStringLiteral("consoleLog"));
    m_qemuLogEdit->setReadOnly(true);

    m_rightTabs->addTab(detailsPage, tr("Details"));
    m_rightTabs->addTab(m_qmpConsole, tr("QMP Console"));
    m_rightTabs->addTab(m_qemuLogEdit, tr("QEMU Runtime Log"));

    splitter->addWidget(leftContainer);
    splitter->addWidget(m_rightTabs);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    splitter->setSizes({280, 820});

    rootLayout->addWidget(splitter, 1);
    setCentralWidget(central);

    // Status bar
    m_statusWhpxLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_statusWhpxLabel);
    statusBar()->showMessage(tr("Siap."));
}

void MainWindow::updateWhpxBanner() {
    if (m_whpxStatus.ready) {
        m_whpxBanner->setVisible(false);
        m_statusWhpxLabel->setText(tr("  WHPX: AKTIF (Hardware Acceleration Ready)  "));
        m_statusWhpxLabel->setStyleSheet(QStringLiteral("color: #15803d; font-weight: 700;"));
    } else {
        m_whpxBanner->setVisible(true);
        m_whpxBannerLabel->setText(
            tr("PERINGATAN: Windows Hypervisor Platform (WHPX) TIDAK TERDETEKSI — %1. "
               "Menjalankan VM diblokir hingga WHPX diaktifkan.")
                .arg(m_whpxStatus.summary));
        m_statusWhpxLabel->setText(tr("  WHPX: NONAKTIF (VM Start Diblokir)  "));
        m_statusWhpxLabel->setStyleSheet(QStringLiteral("color: #dc2626; font-weight: 700;"));
    }
}

VmInstance* MainWindow::selectedVm() const {
    const auto* item = m_vmList->currentItem();
    if (!item) return nullptr;
    return m_manager->findById(item->data(Qt::UserRole).toString());
}

void MainWindow::refreshVmList() {
    QString selectedId;
    if (const auto* cur = m_vmList->currentItem()) {
        selectedId = cur->data(Qt::UserRole).toString();
    }

    m_vmList->blockSignals(true);
    m_vmList->clear();

    int restoreRow = -1;
    const auto& instances = m_manager->instances();
    for (int i = 0; i < instances.size(); ++i) {
        VmInstance* inst = instances.at(i);
        const auto& cfg = inst->config();

        auto* item = new QListWidgetItem(
            QStringLiteral("%1\n%2  •  %3").arg(cfg.name, cfg.osType, vmStateToString(inst->state())),
            m_vmList);
        item->setData(Qt::UserRole, cfg.id);

        switch (inst->state()) {
        case VmState::Running:
            item->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
            break;
        case VmState::Paused:
            item->setIcon(style()->standardIcon(QStyle::SP_MediaPause));
            break;
        case VmState::Error:
            item->setIcon(style()->standardIcon(QStyle::SP_MessageBoxCritical));
            break;
        default:
            item->setIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
            break;
        }

        if (cfg.id == selectedId) {
            restoreRow = i;
        }
    }

    m_vmList->blockSignals(false);
    if (restoreRow >= 0) {
        m_vmList->setCurrentRow(restoreRow);
    } else if (m_vmList->count() > 0) {
        m_vmList->setCurrentRow(0);
    } else {
        onVmSelectionChanged();
    }
}

void MainWindow::refreshDetailsPanel() {
    VmInstance* vm = selectedVm();
    if (!vm) {
        m_detailsBrowser->setHtml(
            QStringLiteral("<div style='color:#64748b; padding:24px;'>"
                           "<h2>Selamat Datang di WaluhBox</h2>"
                           "<p>Manajer Virtual Machine desktop bergaya VirtualBox untuk <b>QEMU + Windows Hypervisor Platform (WHPX)</b> "
                           "dengan kontrol protokol <b>QMP (QEMU Machine Protocol)</b>.</p>"
                           "<p>Klik <b>New</b> di toolbar untuk membuat Virtual Machine baru.</p></div>"));
        return;
    }

    const VmConfig& c = vm->config();
    const QString stateColor = (vm->state() == VmState::Running) ? QStringLiteral("#15803d")
                             : (vm->state() == VmState::Paused)  ? QStringLiteral("#b45309")
                             : (vm->state() == VmState::Error)   ? QStringLiteral("#dc2626")
                                                                 : QStringLiteral("#475569");

    const QString qmpText = vm->isQmpReady()
        ? QStringLiteral("<span style='color:#15803d;font-weight:700;'>Connected</span> (127.0.0.1:%1 — %2)")
              .arg(vm->activeQmpPort())
              .arg(vm->qemuVersion().toHtmlEscaped())
        : QStringLiteral("<span style='color:#64748b;'>Disconnected</span>");

    QString netRowsHtml;
    if (c.networkAdapters.isEmpty()) {
        netRowsHtml = QStringLiteral("<tr><td class='k'>Network Adapters:</td><td class='v'><i>[None]</i></td></tr>");
    } else {
        for (int i = 0; i < c.networkAdapters.size(); ++i) {
            const auto& n = c.networkAdapters.at(i);
            const QString modeText = (n.mode == QStringLiteral("user")) ? QStringLiteral("NAT")
                                   : (n.mode == QStringLiteral("bridged"))
                                         ? QStringLiteral("Bridged Adapter (%1)").arg(n.bridgeInterface.isEmpty() ? QStringLiteral("unset") : n.bridgeInterface)
                                   : (n.mode == QStringLiteral("internal")) ? QStringLiteral("Internal LAN (Port %1)").arg(n.internalPort)
                                                                            : QStringLiteral("Not Attached");
            const QString linkBadge = !n.enabled ? QStringLiteral("<span style='color:#94a3b8;'>Disabled</span>")
                                    : (n.cableConnected ? QStringLiteral("<span style='color:#15803d;font-weight:700;'>Connected</span>")
                                                        : QStringLiteral("<span style='color:#dc2626;font-weight:700;'>Disconnected</span>"));
            netRowsHtml += QStringLiteral("<tr><td class='k'>Adapter %1 (%2):</td><td class='v'>%3 — %4 (%5) [%6]</td></tr>")
                               .arg(i + 1)
                               .arg(n.id.toHtmlEscaped(),
                                    modeText.toHtmlEscaped(),
                                    n.nicModel.toHtmlEscaped(),
                                    n.macAddress.toHtmlEscaped(),
                                    linkBadge);
        }
    }

    QString html = QStringLiteral(R"(
        <style>
            h2 { margin: 0 0 6px 0; color: #0f172a; }
            .badge { display: inline-block; padding: 2px 8px; border-radius: 4px; font-weight: 700; color: %1; }
            .card { border: 1px solid #d5dde7; border-radius: 6px; margin: 10px 0; padding: 10px 14px; background: #f8fafc; }
            .card-title { font-weight: 700; color: #0b5cab; margin-bottom: 6px; font-size: 10pt; border-bottom: 1px solid #e2e8f0; padding-bottom: 4px; }
            table { width: 100%; border-collapse: collapse; }
            td.k { width: 190px; color: #475569; font-weight: 600; padding: 3px 0; }
            td.v { color: #0f172a; padding: 3px 0; }
        </style>
        <h2>%2</h2>
        <div>Status: <span class='badge'>%3</span></div>

        <div class='card'>
            <div class='card-title'>General</div>
            <table>
                <tr><td class='k'>Name:</td><td class='v'>%2</td></tr>
                <tr><td class='k'>Operating System:</td><td class='v'>%4</td></tr>
            </table>
        </div>

        <div class='card'>
            <div class='card-title'>System &amp; Acceleration (WHPX)</div>
            <table>
                <tr><td class='k'>Base Memory:</td><td class='v'>%5 MB</td></tr>
                <tr><td class='k'>Processors:</td><td class='v'>%6 vCPU</td></tr>
                <tr><td class='k'>Machine / CPU:</td><td class='v'>%7 / %8</td></tr>
                <tr><td class='k'>Hypervisor Accelerator:</td><td class='v'><b>WHPX</b> (%9)</td></tr>
                <tr><td class='k'>Boot Order:</td><td class='v'>%10</td></tr>
            </table>
        </div>

        <div class='card'>
            <div class='card-title'>Display &amp; Storage</div>
            <table>
                <tr><td class='k'>Graphics / Backend:</td><td class='v'>%11 / %12</td></tr>
                <tr><td class='k'>Primary Disk (QCOW2):</td><td class='v'>%13</td></tr>
                <tr><td class='k'>Optical Drive (ISO):</td><td class='v'>%14</td></tr>
            </table>
        </div>

        <div class='card'>
            <div class='card-title'>Network (Multi-NIC) &amp; QMP Control Channel</div>
            <table>
                %15
                <tr><td class='k'>QMP Protocol Status:</td><td class='v'>%16</td></tr>
            </table>
        </div>
    )")
        .arg(stateColor,
             c.name.toHtmlEscaped(),
             vmStateToString(vm->state()).toHtmlEscaped(),
             c.osType.toHtmlEscaped(),
             QString::number(c.memoryMb),
             QString::number(c.cpuCores),
             c.machineType.toHtmlEscaped(),
             c.cpuModel.toHtmlEscaped(),
             c.whpxKernelIrqchipOff ? QStringLiteral("whpx,kernel-irqchip=off") : QStringLiteral("whpx"),
             c.bootOrder == QStringLiteral("d") ? QStringLiteral("Optical ISO first") : QStringLiteral("Hard Disk first"),
             c.vgaModel.toHtmlEscaped(),
             c.displayBackend.toHtmlEscaped(),
             c.diskPath.isEmpty() ? QStringLiteral("<i>[Not Attached]</i>") : c.diskPath.toHtmlEscaped(),
             c.isoPath.isEmpty() ? QStringLiteral("<i>[Empty]</i>") : c.isoPath.toHtmlEscaped(),
             netRowsHtml,
             qmpText);

    m_detailsBrowser->setHtml(html);
}

void MainWindow::updateToolbarState() {
    VmInstance* vm = selectedVm();
    const bool hasVm = (vm != nullptr);
    const bool isOff = hasVm && (vm->state() == VmState::PoweredOff || vm->state() == VmState::Error);
    const bool isRunning = hasVm && (vm->state() == VmState::Running);
    const bool isPaused = hasVm && (vm->state() == VmState::Paused);
    const bool isActive = hasVm && !isOff;

    // Settings remains enabled while running so Network adapters can be edited live via QMP!
    m_actSettings->setEnabled(hasVm);
    m_actDelete->setEnabled(isOff);
    m_actStart->setEnabled(isOff);
    m_actShow->setEnabled(isRunning || isPaused);
    m_actPauseResume->setEnabled(isRunning || isPaused);
    m_actPauseResume->setText(isPaused ? tr("Resume") : tr("Pause"));
    m_actPauseResume->setIcon(style()->standardIcon(isPaused ? QStyle::SP_MediaPlay : QStyle::SP_MediaPause));
    m_actReset->setEnabled(isRunning || isPaused);
    m_actShutdown->setEnabled(isRunning || isPaused);
    m_actPowerOff->setEnabled(isActive);
}

void MainWindow::onNewVm() {
    NewVmDialog dlg(m_manager, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_manager->createVm(dlg.resultConfig());
        statusBar()->showMessage(tr("VM baru berhasil dibuat."), 4000);
    }
}

void MainWindow::onImportVm() {
    ImportVmDialog dlg(m_manager, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_manager->createVm(dlg.importedConfig());
        statusBar()->showMessage(tr("VM berhasil diimpor dan dimigrasi ke QCOW2."), 5000);
    }
}

void MainWindow::onEditSettings() {
    VmInstance* vm = selectedVm();
    if (!vm) return;

    const bool isRunning = (vm->state() != VmState::PoweredOff && vm->state() != VmState::Error);
    VmSettingsDialog dlg(vm->config(), isRunning, this);
    if (dlg.exec() == QDialog::Accepted) {
        QString err;
        if (!m_manager->updateVm(dlg.resultConfig(), &err)) {
            QMessageBox::warning(this, tr("Gagal Menyimpan Pengaturan"), err);
        } else {
            refreshDetailsPanel();
            statusBar()->showMessage(
                isRunning ? tr("Pengaturan jaringan diterapkan secara LIVE melalui QMP.")
                          : tr("Konfigurasi VM diperbarui."),
                4000);
        }
    }
}

void MainWindow::onDeleteVm() {
    VmInstance* vm = selectedVm();
    if (!vm) return;

    QMessageBox box(this);
    box.setWindowTitle(tr("Hapus Virtual Machine"));
    box.setText(tr("Apakah Anda yakin ingin menghapus VM \"%1\"?").arg(vm->config().name));
    box.setInformativeText(tr("Anda dapat menghapus hanya dari daftar atau sekaligus menghapus file disk QCOW2."));
    auto* deleteAllBtn = box.addButton(tr("Hapus Semua File"), QMessageBox::DestructiveRole);
    auto* removeOnlyBtn = box.addButton(tr("Hapus dari Daftar Saja"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();

    if (box.clickedButton() == deleteAllBtn || box.clickedButton() == removeOnlyBtn) {
        QString err;
        const bool deleteDisk = (box.clickedButton() == deleteAllBtn);
        if (!m_manager->removeVm(vm->config().id, deleteDisk, &err)) {
            QMessageBox::warning(this, tr("Gagal Menghapus VM"), err);
        }
    }
}

void MainWindow::onStartVm() {
    VmInstance* vm = selectedVm();
    if (!vm) return;

    // Mandatory WHPX check right before launching QEMU
    WhpxStatus currentWhpx;
    QString err;
    if (!m_manager->startVm(vm->config().id, &currentWhpx, &err)) {
        m_whpxStatus = currentWhpx;
        updateWhpxBanner();

        if (!currentWhpx.ready) {
            WhpxWarningDialog dlg(currentWhpx, WhpxWarningDialog::Mode::LaunchBlocker, this);
            dlg.exec();
            m_whpxStatus = dlg.latestStatus();
            updateWhpxBanner();
            return;
        }

        QMessageBox::critical(this, tr("Gagal Menjalankan VM"), err);
        return;
    }

    // If VM uses VNC backend, open WaluhBox built-in VM Console automatically
    if (vm->config().displayBackend == QStringLiteral("vnc")) {
        onShowVmConsole();
    }
}

void MainWindow::onPauseResumeVm() {
    VmInstance* vm = selectedVm();
    if (!vm) return;
    if (vm->state() == VmState::Paused) {
        vm->resume();
    } else if (vm->state() == VmState::Running) {
        vm->pause();
    }
}

void MainWindow::onResetVm() {
    VmInstance* vm = selectedVm();
    if (vm) vm->reset();
}

void MainWindow::onAcpiShutdownVm() {
    VmInstance* vm = selectedVm();
    if (vm) vm->acpiShutdown();
}

void MainWindow::onPowerOffVm() {
    VmInstance* vm = selectedVm();
    if (vm) vm->forcePowerOff();
}

void MainWindow::onOpenPreferences() {
    PreferencesDialog dlg(m_manager->settings(), this);
    if (dlg.exec() == QDialog::Accepted) {
        m_manager->setSettings(dlg.resultSettings());
        statusBar()->showMessage(tr("Preferences disimpan."), 3000);
    }
}

void MainWindow::onCheckWhpxStatus() {
    m_whpxStatus = WhpxChecker::check();
    updateWhpxBanner();

    if (m_whpxStatus.ready) {
        QMessageBox::information(
            this,
            tr("Status Windows Hypervisor (WHPX)"),
            tr("%1\n\n%2").arg(m_whpxStatus.summary, m_whpxStatus.details));
    } else {
        WhpxWarningDialog dlg(m_whpxStatus, WhpxWarningDialog::Mode::StartupEnforcement, this);
        dlg.exec();
        m_whpxStatus = dlg.latestStatus();
        updateWhpxBanner();
    }
}

void MainWindow::onAbout() {
    QMessageBox::about(
        this,
        tr("About WaluhBox"),
        tr("<h3>WaluhBox v1.0.0</h3>"
           "<p>Aplikasi Desktop Manager bergaya VirtualBox untuk membungkus <b>QEMU/WHPX</b> di Windows.</p>"
           "<ul>"
           "<li>Dibangun dengan <b>Qt 6 / C++20</b></li>"
           "<li>Komunikasi kontrol VM menggunakan <b>QMP (QEMU Machine Protocol)</b></li>"
           "<li>Deteksi &amp; penegakan wajib <b>Windows Hypervisor Platform (WHPX)</b></li>"
           "<li>Lisensi: <b>GNU General Public License v3.0 (GPLv3)</b></li>"
           "</ul>"
           "<hr/>"
           "<p><b>Planetkode.com</b><br/>"
           "Pengembang: <b>Wahyu Agung S</b> (<a href='mailto:wagungs@gmail.com'>wagungs@gmail.com</a>)</p>"));
}

void MainWindow::onVmSelectionChanged() {
    VmInstance* vm = selectedVm();
    refreshDetailsPanel();
    updateToolbarState();
    m_previewWidget->setVmInstance(vm);
    m_qmpConsole->setVmInstance(vm);

    m_rightTabs->setTabText(
        1, (vm && vm->isQmpReady()) ? tr("QMP Console (Connected)") : tr("QMP Console"));

    m_qemuLogEdit->clear();
    if (vm) {
        m_qemuLogEdit->setPlainText(vm->logLines().join(QLatin1Char('\n')));
    }
}

void MainWindow::onVmListChanged() {
    refreshVmList();
    refreshDetailsPanel();
    updateToolbarState();
}

void MainWindow::onVmStateChanged(const QString& vmId, VmState /*newState*/) {
    refreshVmList();
    if (auto* vm = selectedVm(); vm && vm->config().id == vmId) {
        refreshDetailsPanel();
        updateToolbarState();
        m_previewWidget->refreshState();
        m_qmpConsole->refreshStatus();
        m_rightTabs->setTabText(
            1, vm->isQmpReady() ? tr("QMP Console (Connected)") : tr("QMP Console"));
    }
}

void MainWindow::onVmLogAppended(const QString& vmId, const QString& line) {
    if (auto* vm = selectedVm(); vm && vm->config().id == vmId) {
        m_qemuLogEdit->appendPlainText(line);
    }
}

void MainWindow::onVmQmpReady(const QString& vmId, const QString& /*qemuVersion*/) {
    if (auto* vm = selectedVm(); vm && vm->config().id == vmId) {
        refreshDetailsPanel();
        m_previewWidget->refreshState();
        m_qmpConsole->refreshStatus();
        m_rightTabs->setTabText(1, tr("QMP Console (Connected)"));
    }
}

void MainWindow::onVmQmpTraffic(const QString& vmId, const QString& direction, const QString& jsonLine) {
    if (auto* vm = selectedVm(); vm && vm->config().id == vmId) {
        m_qmpConsole->appendTraffic(direction, jsonLine);
    }
}

void MainWindow::onVmPreviewUpdated(const QString& vmId, const QPixmap& preview) {
    if (auto* vm = selectedVm(); vm && vm->config().id == vmId) {
        m_previewWidget->updatePreview(preview);
    }
}

void MainWindow::onShowVmConsole() {
    VmInstance* vm = selectedVm();
    if (!vm) return;

    if (vm->config().displayBackend != QStringLiteral("vnc")) {
        QMessageBox::information(
            this,
            tr("Tampilan Native QEMU"),
            tr("VM \"%1\" menggunakan Display Backend \"%2\" sehingga layar interaksi tampil langsung "
               "pada jendela QEMU native.\n\n"
               "Untuk menggunakan jendela WaluhBox VM Console bawaan, ubah Display Backend menjadi \"vnc\" "
               "di menu Settings -> Display.")
                .arg(vm->config().name, vm->config().displayBackend));
        return;
    }

    const QString id = vm->config().id;
    auto& win = m_consoleWindows[id];
    if (!win) {
        win = new VmConsoleWindow(vm, this);
        win->setAttribute(Qt::WA_DeleteOnClose);
        connect(win, &VmConsoleWindow::networkSettingsRequested, this, &MainWindow::onEditSettings);
    }
    win->show();
    win->raise();
    win->activateWindow();
}

void MainWindow::onOpenQmpConsole() {
    m_rightTabs->setCurrentWidget(m_qmpConsole);
}

} // namespace qemubox
