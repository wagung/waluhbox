#include "ui/ImportVmDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QThread>
#include <QUuid>
#include <QVBoxLayout>

namespace qemubox {

ImportVmDialog::ImportVmDialog(VmManager* manager, QWidget* parent)
    : QDialog(parent)
    , m_manager(manager)
    , m_importer(new VmImporter(this)) {
    setWindowTitle(tr("WaluhBox — Import .OVA & Migrasi VirtualBox / VMware"));
    setMinimumWidth(600);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(12);

    // 1. Source File Selection
    auto* srcGroup = new QGroupBox(tr("Sumber Virtual Machine (.ova / VirtualBox / VMware)"), this);
    auto* srcLayout = new QVBoxLayout(srcGroup);

    auto* srcRow = new QHBoxLayout();
    m_sourceEdit = new QLineEdit(this);
    m_sourceEdit->setReadOnly(true);
    m_sourceEdit->setPlaceholderText(tr("Pilih file .ova, .vbox, .vdi, .vmx, .vmdk, atau .vhd/.vhdx..."));
    m_browseBtn = new QPushButton(tr("Pilih File..."), this);
    srcRow->addWidget(m_sourceEdit, 1);
    srcRow->addWidget(m_browseBtn);
    srcLayout->addLayout(srcRow);

    m_detectedLabel = new QLabel(
        tr("Mendukung: Open Virtualization Appliance (.ova), VirtualBox (.vbox / .vdi), VMware Workstation (.vmx / .vmdk), dan Hyper-V (.vhd / .vhdx)."),
        this);
    m_detectedLabel->setWordWrap(true);
    m_detectedLabel->setStyleSheet(QStringLiteral("color: #475569; font-size: 8.5pt;"));
    srcLayout->addWidget(m_detectedLabel);
    mainLayout->addWidget(srcGroup);

    // 2. Imported VM Configuration
    auto* cfgGroup = new QGroupBox(tr("Konfigurasi VM Hasil Migrasi (QEMU / WHPX)"), this);
    auto* form = new QFormLayout(cfgGroup);

    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setPlaceholderText(tr("Nama VM di WaluhBox"));
    form->addRow(tr("VM Name:"), m_nameEdit);

    m_osCombo = new QComboBox(this);
    m_osCombo->setEditable(true);
    m_osCombo->addItems({
        QStringLiteral("Linux (64-bit)"),
        QStringLiteral("Ubuntu (64-bit)"),
        QStringLiteral("Debian (64-bit)"),
        QStringLiteral("Windows 10/11 (64-bit)"),
        QStringLiteral("BSD / Other (64-bit)")
    });
    form->addRow(tr("OS Type:"), m_osCombo);

    m_ramSpin = new QSpinBox(this);
    m_ramSpin->setRange(256, 65536);
    m_ramSpin->setSingleStep(256);
    m_ramSpin->setSuffix(QStringLiteral(" MB"));
    m_ramSpin->setValue(2048);
    form->addRow(tr("Base Memory:"), m_ramSpin);

    m_cpuSpin = new QSpinBox(this);
    m_cpuSpin->setRange(1, qMax(2, QThread::idealThreadCount()));
    m_cpuSpin->setSuffix(tr(" vCPU"));
    m_cpuSpin->setValue(2);
    form->addRow(tr("Processors:"), m_cpuSpin);

    m_displayCombo = new QComboBox(this);
    m_displayCombo->addItem(tr("vnc (WaluhBox Built-in Console + Record Video)"), QStringLiteral("vnc"));
    m_displayCombo->addItem(tr("gtk (Native QEMU Window)"), QStringLiteral("gtk"));
    m_displayCombo->addItem(tr("sdl (Native SDL Window)"), QStringLiteral("sdl"));
    form->addRow(tr("Display Backend:"), m_displayCombo);

    m_targetDiskEdit = new QLineEdit(this);
    m_targetDiskEdit->setReadOnly(true);
    m_targetDiskEdit->setPlaceholderText(tr("Disk QCOW2 tujuan akan dibuat otomatis di folder WaluhBox VMs"));
    form->addRow(tr("Target QCOW2:"), m_targetDiskEdit);

    m_irqchipOffCheck = new QCheckBox(tr("Gunakan WHPX kernel-irqchip=off (Direkomendasikan)"), this);
    m_irqchipOffCheck->setChecked(true);
    form->addRow(tr("WHPX Option:"), m_irqchipOffCheck);
    mainLayout->addWidget(cfgGroup);

    // 3. Progress section
    m_progressLabel = new QLabel(tr("Siap untuk import/migrasi."), this);
    m_progressLabel->setStyleSheet(QStringLiteral("color: #334155; font-weight: 600;"));
    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setVisible(false);

    mainLayout->addWidget(m_progressLabel);
    mainLayout->addWidget(m_progressBar);

    // 4. Buttons
    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    m_importBtn = new QPushButton(tr("Mulai Import && Migrasi"), this);
    m_importBtn->setObjectName(QStringLiteral("primaryBtn"));
    m_importBtn->setEnabled(false);
    m_cancelBtn = new QPushButton(tr("Batal"), this);
    btnRow->addWidget(m_importBtn);
    btnRow->addWidget(m_cancelBtn);
    mainLayout->addLayout(btnRow);

    connect(m_browseBtn, &QPushButton::clicked, this, &ImportVmDialog::onBrowseSource);
    connect(m_nameEdit, &QLineEdit::textChanged, this, &ImportVmDialog::updateTargetDiskPreview);
    connect(m_importBtn, &QPushButton::clicked, this, &ImportVmDialog::onStartImport);
    connect(m_cancelBtn, &QPushButton::clicked, this, &ImportVmDialog::reject);

    connect(m_importer, &VmImporter::statusMessage, this, &ImportVmDialog::onImportStatus);
    connect(m_importer, &VmImporter::progressChanged, this, &ImportVmDialog::onImportProgress);
    connect(m_importer, &VmImporter::finished, this, &ImportVmDialog::onImportFinished);
}

void ImportVmDialog::onBrowseSource() {
    const QString file = QFileDialog::getOpenFileName(
        this,
        tr("Pilih File VM (.ova / VirtualBox / VMware)"),
        QString(),
        tr("All Supported VM Files (*.ova *.vbox *.vdi *.vmx *.vmdk *.vhd *.vhdx);;"
           "OVA Appliance (*.ova);;"
           "VirtualBox VM / Disk (*.vbox *.vdi);;"
           "VMware Workstation VM / Disk (*.vmx *.vmdk);;"
           "Hyper-V / Raw Disk (*.vhd *.vhdx *.img *.raw);;All Files (*.*)"));
    if (file.isEmpty()) return;

    m_sourceEdit->setText(QDir::toNativeSeparators(file));
    m_progressLabel->setText(tr("Membaca metadata VM..."));

    m_inspection = VmImporter::inspectSource(file);
    if (!m_inspection.valid) {
        m_detectedLabel->setText(tr("Error: %1").arg(m_inspection.errorMessage));
        m_detectedLabel->setStyleSheet(QStringLiteral("color: #dc2626; font-weight: 600;"));
        m_importBtn->setEnabled(false);
        m_progressLabel->setText(tr("File tidak valid untuk dimigrasi."));
        return;
    }

    m_detectedLabel->setText(
        tr("Terdeteksi: <b>%1</b> — %2").arg(m_inspection.kindLabel.toHtmlEscaped(), m_inspection.notes.toHtmlEscaped()));
    m_detectedLabel->setStyleSheet(QStringLiteral("color: #15803d; font-size: 9pt;"));

    m_nameEdit->setText(m_inspection.vmName);
    m_osCombo->setCurrentText(m_inspection.osType);
    m_ramSpin->setValue(qBound(256, m_inspection.memoryMb, 65536));
    m_cpuSpin->setValue(qBound(1, m_inspection.cpuCores, m_cpuSpin->maximum()));
    updateTargetDiskPreview();

    m_importBtn->setEnabled(true);
    m_progressLabel->setText(tr("Siap mengonversi disk ke QCOW2 dan membuat VM di WaluhBox."));
}

void ImportVmDialog::updateTargetDiskPreview() {
    QString safeName = m_nameEdit->text().trimmed();
    if (safeName.isEmpty()) {
        m_targetDiskEdit->clear();
        return;
    }
    safeName.replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9_-]")), QStringLiteral("_"));
    const QString vmDir = QDir(m_manager->settings().defaultVmFolder).filePath(safeName);
    const QString diskPath = QDir::toNativeSeparators(QDir(vmDir).filePath(safeName + QStringLiteral(".qcow2")));
    m_targetDiskEdit->setText(diskPath);
}

void ImportVmDialog::setControlsEnabled(bool enabled) {
    m_browseBtn->setEnabled(enabled);
    m_nameEdit->setEnabled(enabled);
    m_osCombo->setEnabled(enabled);
    m_ramSpin->setEnabled(enabled);
    m_cpuSpin->setEnabled(enabled);
    m_displayCombo->setEnabled(enabled);
    m_irqchipOffCheck->setEnabled(enabled);
    m_importBtn->setEnabled(enabled && m_inspection.valid);
}

void ImportVmDialog::onStartImport() {
    const QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, tr("Validasi"), tr("Nama VM tidak boleh kosong."));
        m_nameEdit->setFocus();
        return;
    }

    updateTargetDiskPreview();
    const QString targetDisk = m_targetDiskEdit->text().trimmed();
    if (QFileInfo::exists(targetDisk)) {
        const auto ans = QMessageBox::question(
            this,
            tr("Timpa Disk QCOW2?"),
            tr("File disk tujuan sudah ada:\n%1\n\nTimpa file tersebut?").arg(targetDisk),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (ans != QMessageBox::Yes) return;
    }

    VmConfig cfg;
    cfg.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    cfg.name = name;
    cfg.osType = m_osCombo->currentText().trimmed();
    cfg.memoryMb = m_ramSpin->value();
    cfg.cpuCores = m_cpuSpin->value();
    cfg.displayBackend = m_displayCombo->currentData().toString();
    cfg.whpxKernelIrqchipOff = m_irqchipOffCheck->isChecked();
    cfg.diskPath = targetDisk;
    cfg.bootOrder = QStringLiteral("c");

    setControlsEnabled(false);
    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 0);

    QString err;
    if (!m_importer->startImport(m_inspection, cfg, m_manager->settings().qemuImgBinaryPath, &err)) {
        setControlsEnabled(true);
        m_progressBar->setVisible(false);
        QMessageBox::critical(this, tr("Gagal Memulai Import"), err);
    }
}

void ImportVmDialog::onImportStatus(const QString& text) {
    m_progressLabel->setText(text);
}

void ImportVmDialog::onImportProgress(int percent) {
    if (percent < 0) {
        m_progressBar->setRange(0, 0);
    } else {
        m_progressBar->setRange(0, 100);
        m_progressBar->setValue(percent);
    }
}

void ImportVmDialog::onImportFinished(bool success, const VmConfig& finalConfig, const QString& errorMessage) {
    setControlsEnabled(true);
    if (!success) {
        m_progressBar->setVisible(false);
        m_progressLabel->setText(tr("Import/migrasi gagal."));
        QMessageBox::critical(this, tr("Import Gagal"), errorMessage);
        return;
    }

    m_importedConfig = finalConfig;
    QMessageBox::information(
        this,
        tr("Import && Migrasi Berhasil"),
        tr("VM \"%1\" berhasil diimpor dan dikonversi ke QCOW2:\n%2")
            .arg(finalConfig.name, finalConfig.diskPath));
    accept();
}

void ImportVmDialog::reject() {
    if (m_importer->isRunning()) {
        const auto ans = QMessageBox::question(
            this,
            tr("Batalkan Migrasi?"),
            tr("Proses konversi disk sedang berlangsung. Yakin ingin membatalkan?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (ans != QMessageBox::Yes) return;
        m_importer->cancel();
        return;
    }
    QDialog::reject();
}

} // namespace qemubox
