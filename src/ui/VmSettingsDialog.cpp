#include "ui/VmSettingsDialog.h"
#include "core/NetworkHelper.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QThread>
#include <QVBoxLayout>

namespace qemubox {

VmSettingsDialog::VmSettingsDialog(const VmConfig& config, bool isVmRunning, QWidget* parent)
    : QDialog(parent)
    , m_original(config)
    , m_isVmRunning(isVmRunning)
    , m_adapters(config.networkAdapters) {
    setWindowTitle(isVmRunning
                       ? tr("%1 - Settings (Live Network Mode)").arg(config.name)
                       : tr("%1 - Settings").arg(config.name));
    setMinimumSize(740, 480);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setSpacing(10);

    if (m_isVmRunning) {
        auto* liveBanner = new QLabel(
            tr("VM sedang berjalan — Pengaturan Jaringan (Network) tetap aktif dan akan diterapkan secara LIVE melalui QMP "
               "(hot-plug adapter & kabel jaringan). Pengaturan hardware lainnya terkunci hingga VM dimatikan."),
            this);
        liveBanner->setWordWrap(true);
        liveBanner->setStyleSheet(QStringLiteral(
            "background: #eff6ff; color: #1e40af; border: 1px solid #93c5fd; "
            "border-radius: 6px; padding: 8px 10px; font-weight: 600;"));
        rootLayout->addWidget(liveBanner);
    }

    auto* bodyLayout = new QHBoxLayout();

    // Left category sidebar (VirtualBox style)
    m_categoryList = new QListWidget(this);
    m_categoryList->setFixedWidth(180);
    m_categoryList->addItems({
        tr("General"),
        tr("System & WHPX"),
        tr("Display"),
        tr("Storage"),
        tr("Network (Multi-NIC)"),
        tr("QMP & Advanced")
    });
    bodyLayout->addWidget(m_categoryList);

    // Right stacked pages
    m_pages = new QStackedWidget(this);

    // Page 0: General
    {
        auto* page = new QWidget(this);
        auto* form = new QFormLayout(page);
        m_nameEdit = new QLineEdit(config.name, page);
        m_osCombo = new QComboBox(page);
        m_osCombo->setEditable(true);
        m_osCombo->addItems({
            QStringLiteral("Linux (64-bit)"),
            QStringLiteral("Ubuntu (64-bit)"),
            QStringLiteral("Debian (64-bit)"),
            QStringLiteral("Windows 10/11 (64-bit)"),
            QStringLiteral("BSD / Other (64-bit)")
        });
        m_osCombo->setCurrentText(config.osType);
        form->addRow(tr("VM Name:"), m_nameEdit);
        form->addRow(tr("Operating System:"), m_osCombo);
        page->setEnabled(!m_isVmRunning);
        m_pages->addWidget(page);
    }

    // Page 1: System & WHPX
    {
        auto* page = new QWidget(this);
        auto* form = new QFormLayout(page);

        m_ramSpin = new QSpinBox(page);
        m_ramSpin->setRange(256, 65536);
        m_ramSpin->setSingleStep(256);
        m_ramSpin->setSuffix(QStringLiteral(" MB"));
        m_ramSpin->setValue(config.memoryMb);

        m_cpuSpin = new QSpinBox(page);
        m_cpuSpin->setRange(1, qMax(2, QThread::idealThreadCount()));
        m_cpuSpin->setSuffix(tr(" vCPU"));
        m_cpuSpin->setValue(config.cpuCores);

        m_machineCombo = new QComboBox(page);
        m_machineCombo->addItems({QStringLiteral("q35"), QStringLiteral("pc")});
        m_machineCombo->setCurrentText(config.machineType);

        m_cpuModelCombo = new QComboBox(page);
        m_cpuModelCombo->setEditable(true);
        m_cpuModelCombo->addItems({QStringLiteral("max"), QStringLiteral("qemu64"), QStringLiteral("host")});
        m_cpuModelCombo->setCurrentText(config.cpuModel);

        m_irqchipOffCheck = new QCheckBox(tr("Aktifkan kernel-irqchip=off (Direkomendasikan pada WHPX)"), page);
        m_irqchipOffCheck->setChecked(config.whpxKernelIrqchipOff);

        m_bootOrderCombo = new QComboBox(page);
        m_bootOrderCombo->addItem(tr("Hard Disk first (c)"), QStringLiteral("c"));
        m_bootOrderCombo->addItem(tr("Optical ISO first (d)"), QStringLiteral("d"));
        const int bootIdx = m_bootOrderCombo->findData(config.bootOrder);
        if (bootIdx >= 0) m_bootOrderCombo->setCurrentIndex(bootIdx);

        auto* whpxNote = new QLabel(tr("Accelerator: Windows Hypervisor Platform (-accel whpx) [Wajib Aktif]"), page);
        whpxNote->setStyleSheet(QStringLiteral("color: #0b5cab; font-weight: 600;"));

        form->addRow(tr("Base Memory:"), m_ramSpin);
        form->addRow(tr("Processors:"), m_cpuSpin);
        form->addRow(tr("Chipset / Machine:"), m_machineCombo);
        form->addRow(tr("CPU Model:"), m_cpuModelCombo);
        form->addRow(tr("Boot Order:"), m_bootOrderCombo);
        form->addRow(tr("Hypervisor:"), whpxNote);
        form->addRow(QString(), m_irqchipOffCheck);
        page->setEnabled(!m_isVmRunning);
        m_pages->addWidget(page);
    }

    // Page 2: Display
    {
        auto* page = new QWidget(this);
        auto* form = new QFormLayout(page);

        m_vgaCombo = new QComboBox(page);
        m_vgaCombo->addItems({QStringLiteral("std"), QStringLiteral("virtio"), QStringLiteral("qxl"), QStringLiteral("cirrus")});
        m_vgaCombo->setCurrentText(config.vgaModel);

        m_displayBackendCombo = new QComboBox(page);
        m_displayBackendCombo->addItems({QStringLiteral("vnc"), QStringLiteral("gtk"), QStringLiteral("sdl")});
        m_displayBackendCombo->setCurrentText(config.displayBackend);

        form->addRow(tr("Graphics Controller:"), m_vgaCombo);
        form->addRow(tr("Display Backend:"), m_displayBackendCombo);
        page->setEnabled(!m_isVmRunning);
        m_pages->addWidget(page);
    }

    // Page 3: Storage
    {
        auto* page = new QWidget(this);
        auto* form = new QFormLayout(page);

        auto* diskRow = new QHBoxLayout();
        m_diskPathEdit = new QLineEdit(config.diskPath, page);
        auto* diskBtn = new QPushButton(tr("Browse..."), page);
        diskRow->addWidget(m_diskPathEdit, 1);
        diskRow->addWidget(diskBtn);
        connect(diskBtn, &QPushButton::clicked, this, [this]() {
            const QString f = QFileDialog::getOpenFileName(
                this, tr("Pilih Disk QCOW2"), m_diskPathEdit->text(), tr("Disk Images (*.qcow2 *.img *.raw);;All Files (*.*)"));
            if (!f.isEmpty()) m_diskPathEdit->setText(QDir::toNativeSeparators(f));
        });

        auto* isoRow = new QHBoxLayout();
        m_isoPathEdit = new QLineEdit(config.isoPath, page);
        auto* isoBtn = new QPushButton(tr("Browse..."), page);
        auto* ejectBtn = new QPushButton(tr("Eject"), page);
        isoRow->addWidget(m_isoPathEdit, 1);
        isoRow->addWidget(isoBtn);
        isoRow->addWidget(ejectBtn);
        connect(isoBtn, &QPushButton::clicked, this, [this]() {
            const QString f = QFileDialog::getOpenFileName(
                this, tr("Pilih ISO"), m_isoPathEdit->text(), tr("ISO Images (*.iso);;All Files (*.*)"));
            if (!f.isEmpty()) m_isoPathEdit->setText(QDir::toNativeSeparators(f));
        });
        connect(ejectBtn, &QPushButton::clicked, m_isoPathEdit, &QLineEdit::clear);

        form->addRow(tr("Primary Disk (QCOW2):"), diskRow);
        form->addRow(tr("Optical Drive (ISO):"), isoRow);
        page->setEnabled(!m_isVmRunning);
        m_pages->addWidget(page);
    }

    // Page 4: Network (Multi-NIC — ALWAYS editable, even while VM is running!)
    {
        auto* page = new QWidget(this);
        auto* netLayout = new QVBoxLayout(page);
        netLayout->setSpacing(8);

        auto* topRow = new QHBoxLayout();
        auto* listLabel = new QLabel(tr("Network Adapters (Mendukung lebih dari 1 jaringan & perubahan LIVE):"), page);
        listLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #0b5cab;"));
        m_addNicBtn = new QPushButton(tr("+ Tambah Adapter"), page);
        m_addNicBtn->setObjectName(QStringLiteral("primaryBtn"));
        m_removeNicBtn = new QPushButton(tr("Hapus Adapter"), page);
        topRow->addWidget(listLabel, 1);
        topRow->addWidget(m_addNicBtn);
        topRow->addWidget(m_removeNicBtn);
        netLayout->addLayout(topRow);

        m_nicList = new QListWidget(page);
        m_nicList->setMaximumHeight(115);
        netLayout->addWidget(m_nicList);

        auto* editorGroup = new QGroupBox(tr("Detail Adapter Terpilih"), page);
        auto* form = new QFormLayout(editorGroup);

        m_nicEnabledCheck = new QCheckBox(tr("Enable Network Adapter"), editorGroup);
        form->addRow(QString(), m_nicEnabledCheck);

        m_networkModeCombo = new QComboBox(editorGroup);
        m_networkModeCombo->addItem(tr("NAT (QEMU User Networking)"), QStringLiteral("user"));
        m_networkModeCombo->addItem(tr("Bridged Adapter (Direct LAN / DHCP via TAP-Windows)"), QStringLiteral("bridged"));
        m_networkModeCombo->addItem(tr("Internal Network (LAN Multicast)"), QStringLiteral("internal"));
        m_networkModeCombo->addItem(tr("Not Attached (Disabled)"), QStringLiteral("none"));
        form->addRow(tr("Attached To:"), m_networkModeCombo);

        auto* bridgeRow = new QHBoxLayout();
        m_bridgeAdapterCombo = new QComboBox(editorGroup);
        m_bridgeAdapterCombo->setEditable(true);
        m_bridgeAdapterCombo->setPlaceholderText(tr("Nama TAP-Windows Adapter (misal: WaluhBox-TAP)"));
        m_refreshBridgeBtn = new QPushButton(tr("Refresh"), editorGroup);
        m_openNcpaBtn = new QPushButton(tr("Bridge Setup (ncpa.cpl)"), editorGroup);
        m_openNcpaBtn->setToolTip(tr("Buka Network Connections Windows untuk membuat Bridge antara Wi-Fi/Ethernet dengan TAP-Windows"));
        bridgeRow->addWidget(m_bridgeAdapterCombo, 1);
        bridgeRow->addWidget(m_refreshBridgeBtn);
        bridgeRow->addWidget(m_openNcpaBtn);
        form->addRow(tr("Bridge / TAP Name:"), bridgeRow);

        m_bridgeHintLabel = new QLabel(
            tr("Mode Bridged menghubungkan VM langsung ke router/DHCP LAN melalui TAP-Windows (-netdev tap,ifname=...). "
               "Pastikan TAP-Windows6 terpasang dan sudah di-Bridge dengan Wi-Fi/Ethernet di Network Connections (ncpa.cpl)."),
            editorGroup);
        m_bridgeHintLabel->setWordWrap(true);
        m_bridgeHintLabel->setStyleSheet(QStringLiteral("color: #475569; font-size: 8.5pt;"));
        form->addRow(QString(), m_bridgeHintLabel);

        m_nicModelCombo = new QComboBox(editorGroup);
        m_nicModelCombo->addItems({
            QStringLiteral("e1000"),
            QStringLiteral("virtio-net-pci"),
            QStringLiteral("rtl8139"),
            QStringLiteral("e1000e")
        });
        form->addRow(tr("Adapter Type:"), m_nicModelCombo);

        auto* macRow = new QHBoxLayout();
        m_macEdit = new QLineEdit(editorGroup);
        m_genMacBtn = new QPushButton(tr("Generate MAC"), editorGroup);
        macRow->addWidget(m_macEdit, 1);
        macRow->addWidget(m_genMacBtn);
        form->addRow(tr("MAC Address:"), macRow);

        m_internalPortSpin = new QSpinBox(editorGroup);
        m_internalPortSpin->setRange(1024, 65535);
        m_internalPortSpin->setValue(12345);
        form->addRow(tr("Internal LAN Port:"), m_internalPortSpin);

        m_cableConnectedCheck = new QCheckBox(tr("Cable Connected (Link UP / DOWN via QMP)"), editorGroup);
        form->addRow(QString(), m_cableConnectedCheck);

        netLayout->addWidget(editorGroup, 1);

        connect(m_addNicBtn, &QPushButton::clicked, this, &VmSettingsDialog::onAddNetworkAdapter);
        connect(m_removeNicBtn, &QPushButton::clicked, this, &VmSettingsDialog::onRemoveNetworkAdapter);
        connect(m_nicList, &QListWidget::currentRowChanged, this, &VmSettingsDialog::onSelectedAdapterChanged);
        connect(m_nicEnabledCheck, &QCheckBox::toggled, this, &VmSettingsDialog::onAdapterFieldChanged);
        connect(m_networkModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &VmSettingsDialog::onAdapterFieldChanged);
        connect(m_nicModelCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &VmSettingsDialog::onAdapterFieldChanged);
        connect(m_macEdit, &QLineEdit::textEdited, this, &VmSettingsDialog::onAdapterFieldChanged);
        connect(m_bridgeAdapterCombo, &QComboBox::currentTextChanged, this, &VmSettingsDialog::onAdapterFieldChanged);
        connect(m_refreshBridgeBtn, &QPushButton::clicked, this, &VmSettingsDialog::populateBridgeAdapters);
        connect(m_openNcpaBtn, &QPushButton::clicked, this, []() { NetworkHelper::openNetworkConnections(); });
        connect(m_internalPortSpin, qOverload<int>(&QSpinBox::valueChanged), this, &VmSettingsDialog::onAdapterFieldChanged);
        connect(m_cableConnectedCheck, &QCheckBox::toggled, this, &VmSettingsDialog::onAdapterFieldChanged);
        connect(m_genMacBtn, &QPushButton::clicked, this, [this]() {
            m_macEdit->setText(NetworkAdapterConfig::generateRandomMac());
            onAdapterFieldChanged();
        });

        m_pages->addWidget(page);
    }

    // Page 5: QMP & Advanced
    {
        auto* page = new QWidget(this);
        auto* form = new QFormLayout(page);

        m_qmpPortSpin = new QSpinBox(page);
        m_qmpPortSpin->setRange(0, 65535);
        m_qmpPortSpin->setSpecialValueText(tr("Auto (Ephemeral Localhost Port)"));
        m_qmpPortSpin->setValue(config.qmpPort);

        m_extraArgsEdit = new QLineEdit(config.extraArgs, page);
        m_extraArgsEdit->setPlaceholderText(tr("Argumen tambahan QEMU (opsional)"));

        form->addRow(tr("QMP TCP Port:"), m_qmpPortSpin);
        form->addRow(tr("Extra QEMU Args:"), m_extraArgsEdit);
        page->setEnabled(!m_isVmRunning);
        m_pages->addWidget(page);
    }

    bodyLayout->addWidget(m_pages, 1);
    rootLayout->addLayout(bodyLayout, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (m_isVmRunning) {
        if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
            okBtn->setText(tr("Terapkan Live (QMP)"));
            okBtn->setObjectName(QStringLiteral("primaryBtn"));
        }
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    rootLayout->addWidget(buttons);

    connect(m_categoryList, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);

    populateBridgeAdapters();
    refreshAdapterList(m_adapters.isEmpty() ? -1 : 0);
    // Open directly on Network page if VM is running
    m_categoryList->setCurrentRow(m_isVmRunning ? 4 : 0);
}

void VmSettingsDialog::populateBridgeAdapters() {
    const QString prevText = m_bridgeAdapterCombo->currentText();
    m_bridgeAdapterCombo->blockSignals(true);
    m_bridgeAdapterCombo->clear();

    const auto hostAdapters = NetworkHelper::listHostAdapters();
    for (const auto& a : hostAdapters) {
        const QString label = a.isTap
            ? QStringLiteral("%1").arg(a.name)
            : QStringLiteral("%1").arg(a.name);
        m_bridgeAdapterCombo->addItem(
            a.isTap ? QStringLiteral("[TAP] %1 — %2").arg(a.name, a.description)
                    : QStringLiteral("%1 — %2").arg(a.name, a.description),
            label);
    }

    if (!prevText.isEmpty()) {
        m_bridgeAdapterCombo->setCurrentText(prevText);
    }
    m_bridgeAdapterCombo->blockSignals(false);
}

QString VmSettingsDialog::nextAdapterId() const {
    int idx = 0;
    while (true) {
        const QString candidate = QStringLiteral("net%1").arg(idx);
        bool used = false;
        for (const auto& n : m_adapters) {
            if (n.id == candidate) {
                used = true;
                break;
            }
        }
        if (!used) return candidate;
        ++idx;
    }
}

void VmSettingsDialog::refreshAdapterList(int selectRow) {
    m_nicList->blockSignals(true);
    m_nicList->clear();

    for (int i = 0; i < m_adapters.size(); ++i) {
        const auto& n = m_adapters.at(i);
        const QString modeStr = (n.mode == QStringLiteral("user")) ? tr("NAT")
                              : (n.mode == QStringLiteral("bridged"))
                                    ? tr("Bridged (%1)").arg(n.bridgeInterface.isEmpty() ? tr("unset") : n.bridgeInterface)
                              : (n.mode == QStringLiteral("internal")) ? tr("Internal LAN:%1").arg(n.internalPort)
                                                                       : tr("Not Attached");
        const QString linkStr = !n.enabled ? tr("Disabled")
                              : (n.cableConnected ? tr("Connected") : tr("Disconnected"));
        m_nicList->addItem(
            QStringLiteral("Adapter %1 (%2) — %3 | %4 | %5 [%6]")
                .arg(i + 1)
                .arg(n.id, modeStr, n.nicModel, n.macAddress, linkStr));
    }

    m_nicList->blockSignals(false);

    if (m_adapters.isEmpty()) {
        loadAdapterToEditor(-1);
    } else {
        const int row = qBound(0, selectRow < 0 ? 0 : selectRow, m_adapters.size() - 1);
        m_nicList->setCurrentRow(row);
        loadAdapterToEditor(row);
    }
    m_removeNicBtn->setEnabled(!m_adapters.isEmpty());
}

void VmSettingsDialog::loadAdapterToEditor(int row) {
    m_updatingAdapterUi = true;
    const bool valid = (row >= 0 && row < m_adapters.size());

    m_nicEnabledCheck->setEnabled(valid);
    m_networkModeCombo->setEnabled(valid);
    m_nicModelCombo->setEnabled(valid);
    m_macEdit->setEnabled(valid);
    m_genMacBtn->setEnabled(valid);
    m_bridgeAdapterCombo->setEnabled(valid);
    m_refreshBridgeBtn->setEnabled(valid);
    m_openNcpaBtn->setEnabled(valid);
    m_internalPortSpin->setEnabled(valid);
    m_cableConnectedCheck->setEnabled(valid);

    if (valid) {
        const auto& n = m_adapters.at(row);
        m_nicEnabledCheck->setChecked(n.enabled);
        const int modeIdx = m_networkModeCombo->findData(n.mode);
        if (modeIdx >= 0) m_networkModeCombo->setCurrentIndex(modeIdx);
        m_nicModelCombo->setCurrentText(n.nicModel);
        m_macEdit->setText(n.macAddress);

        const int brIdx = m_bridgeAdapterCombo->findData(n.bridgeInterface);
        if (brIdx >= 0) {
            m_bridgeAdapterCombo->setCurrentIndex(brIdx);
        } else {
            m_bridgeAdapterCombo->setCurrentText(n.bridgeInterface);
        }

        const bool isBridged = (n.mode == QStringLiteral("bridged"));
        m_bridgeAdapterCombo->setEnabled(isBridged);
        m_refreshBridgeBtn->setEnabled(isBridged);
        m_openNcpaBtn->setEnabled(isBridged);
        m_bridgeHintLabel->setVisible(isBridged);

        m_internalPortSpin->setValue(n.internalPort);
        m_internalPortSpin->setEnabled(n.mode == QStringLiteral("internal"));
        m_cableConnectedCheck->setChecked(n.cableConnected);
    } else {
        m_nicEnabledCheck->setChecked(false);
        m_macEdit->clear();
        m_bridgeHintLabel->setVisible(false);
        m_cableConnectedCheck->setChecked(false);
    }
    m_updatingAdapterUi = false;
}

void VmSettingsDialog::onAddNetworkAdapter() {
    NetworkAdapterConfig nic;
    nic.id = nextAdapterId();
    nic.enabled = true;
    nic.mode = QStringLiteral("user");
    nic.nicModel = QStringLiteral("e1000");
    nic.macAddress = NetworkAdapterConfig::generateRandomMac();
    nic.cableConnected = true;
    nic.internalPort = 12345;

    m_adapters.append(nic);
    refreshAdapterList(m_adapters.size() - 1);
}

void VmSettingsDialog::onRemoveNetworkAdapter() {
    const int row = m_nicList->currentRow();
    if (row < 0 || row >= m_adapters.size()) return;
    m_adapters.removeAt(row);
    refreshAdapterList(qMin(row, m_adapters.size() - 1));
}

void VmSettingsDialog::onSelectedAdapterChanged(int row) {
    loadAdapterToEditor(row);
}

void VmSettingsDialog::onAdapterFieldChanged() {
    if (m_updatingAdapterUi) return;
    const int row = m_nicList->currentRow();
    if (row < 0 || row >= m_adapters.size()) return;

    auto& n = m_adapters[row];
    n.enabled = m_nicEnabledCheck->isChecked();
    n.mode = m_networkModeCombo->currentData().toString();
    n.nicModel = m_nicModelCombo->currentText();
    n.macAddress = m_macEdit->text().trimmed();

    // Extract clean adapter name if user selected an entry with description from dropdown
    const int brIdx = m_bridgeAdapterCombo->currentIndex();
    if (brIdx >= 0 && m_bridgeAdapterCombo->itemText(brIdx) == m_bridgeAdapterCombo->currentText()) {
        n.bridgeInterface = m_bridgeAdapterCombo->itemData(brIdx).toString().trimmed();
    } else {
        n.bridgeInterface = m_bridgeAdapterCombo->currentText().trimmed();
    }

    const bool isBridged = (n.mode == QStringLiteral("bridged"));
    m_bridgeAdapterCombo->setEnabled(isBridged);
    m_refreshBridgeBtn->setEnabled(isBridged);
    m_openNcpaBtn->setEnabled(isBridged);
    m_bridgeHintLabel->setVisible(isBridged);

    n.internalPort = m_internalPortSpin->value();
    n.cableConnected = m_cableConnectedCheck->isChecked();
    m_internalPortSpin->setEnabled(n.mode == QStringLiteral("internal"));

    const QString modeStr = (n.mode == QStringLiteral("user")) ? tr("NAT")
                          : (n.mode == QStringLiteral("bridged"))
                                ? tr("Bridged (%1)").arg(n.bridgeInterface.isEmpty() ? tr("unset") : n.bridgeInterface)
                          : (n.mode == QStringLiteral("internal")) ? tr("Internal LAN:%1").arg(n.internalPort)
                                                                   : tr("Not Attached");
    const QString linkStr = !n.enabled ? tr("Disabled")
                          : (n.cableConnected ? tr("Connected") : tr("Disconnected"));
    if (auto* item = m_nicList->item(row)) {
        item->setText(QStringLiteral("Adapter %1 (%2) — %3 | %4 | %5 [%6]")
                          .arg(row + 1)
                          .arg(n.id, modeStr, n.nicModel, n.macAddress, linkStr));
    }
}

VmConfig VmSettingsDialog::resultConfig() const {
    VmConfig cfg = m_original;
    if (!m_isVmRunning) {
        cfg.name = m_nameEdit->text().trimmed().isEmpty() ? m_original.name : m_nameEdit->text().trimmed();
        cfg.osType = m_osCombo->currentText().trimmed();
        cfg.memoryMb = m_ramSpin->value();
        cfg.cpuCores = m_cpuSpin->value();
        cfg.machineType = m_machineCombo->currentText();
        cfg.cpuModel = m_cpuModelCombo->currentText().trimmed();
        cfg.whpxKernelIrqchipOff = m_irqchipOffCheck->isChecked();
        cfg.bootOrder = m_bootOrderCombo->currentData().toString();
        cfg.vgaModel = m_vgaCombo->currentText();
        cfg.displayBackend = m_displayBackendCombo->currentText();
        cfg.diskPath = m_diskPathEdit->text().trimmed();
        cfg.isoPath = m_isoPathEdit->text().trimmed();
        cfg.qmpPort = m_qmpPortSpin->value();
        cfg.extraArgs = m_extraArgsEdit->text().trimmed();
    }
    cfg.networkAdapters = m_adapters;
    return cfg;
}

} // namespace qemubox
