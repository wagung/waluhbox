#include "ui/NewVmDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QThread>
#include <QUuid>
#include <QVBoxLayout>

namespace qemubox {

namespace {

struct OsVariantPreset {
    QString name;
    int defaultRamMb;
    int defaultCpus;
    int defaultDiskGb;
};

QList<OsVariantPreset> variantsForFamily(const QString& familyKey) {
    if (familyKey == QStringLiteral("windows")) {
        return {
            {QStringLiteral("Windows 11 (64-bit)"), 4096, 2, 60},
            {QStringLiteral("Windows 10 (64-bit)"), 4096, 2, 50},
            {QStringLiteral("Windows 8 / 8.1 (64-bit)"), 2048, 2, 40},
            {QStringLiteral("Windows 7 (64-bit)"), 2048, 2, 32},
            {QStringLiteral("Windows Server 2022 / 2025 (64-bit)"), 4096, 2, 60},
            {QStringLiteral("Windows XP / Other Windows"), 1024, 1, 20}
        };
    }
    if (familyKey == QStringLiteral("linux")) {
        return {
            {QStringLiteral("Ubuntu (64-bit)"), 2048, 2, 25},
            {QStringLiteral("Debian (64-bit)"), 2048, 2, 20},
            {QStringLiteral("Linux Mint (64-bit)"), 2048, 2, 25},
            {QStringLiteral("Fedora / RHEL / Rocky / AlmaLinux (64-bit)"), 2048, 2, 25},
            {QStringLiteral("Arch Linux / Manjaro (64-bit)"), 2048, 2, 25},
            {QStringLiteral("Kali Linux (64-bit)"), 2048, 2, 30},
            {QStringLiteral("openSUSE (64-bit)"), 2048, 2, 25},
            {QStringLiteral("Alpine Linux (64-bit)"), 512, 1, 8},
            {QStringLiteral("Other Linux (64-bit)"), 2048, 2, 20}
        };
    }
    if (familyKey == QStringLiteral("bsd")) {
        return {
            {QStringLiteral("FreeBSD (64-bit)"), 2048, 2, 20},
            {QStringLiteral("OpenBSD (64-bit)"), 1024, 2, 16},
            {QStringLiteral("pfSense / OPNsense (64-bit)"), 2048, 2, 16}
        };
    }
    return {
        {QStringLiteral("Other / Unknown (64-bit)"), 2048, 2, 20},
        {QStringLiteral("DOS / FreeDOS"), 256, 1, 2}
    };
}

} // namespace

NewVmDialog::NewVmDialog(VmManager* manager, QWidget* parent)
    : QDialog(parent)
    , m_manager(manager) {
    setWindowTitle(tr("WaluhBox — Create Virtual Machine (QEMU / WHPX)"));
    setMinimumWidth(580);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(12);

    // 1. Name & Operating System (Family + Distribution/Version)
    auto* generalGroup = new QGroupBox(tr("Name and Operating System"), this);
    auto* generalForm = new QFormLayout(generalGroup);

    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setPlaceholderText(tr("Contoh: Ubuntu 24.04 Desktop atau Windows 11"));
    generalForm->addRow(tr("Name:"), m_nameEdit);

    m_osFamilyCombo = new QComboBox(this);
    m_osFamilyCombo->addItem(tr("Microsoft Windows"), QStringLiteral("windows"));
    m_osFamilyCombo->addItem(tr("Linux"), QStringLiteral("linux"));
    m_osFamilyCombo->addItem(tr("BSD"), QStringLiteral("bsd"));
    m_osFamilyCombo->addItem(tr("Other"), QStringLiteral("other"));
    m_osFamilyCombo->setCurrentIndex(1); // Default: Linux
    generalForm->addRow(tr("Type (OS):"), m_osFamilyCombo);

    m_osVariantCombo = new QComboBox(this);
    generalForm->addRow(tr("Version / Distro:"), m_osVariantCombo);

    auto* isoRow = new QHBoxLayout();
    m_isoEdit = new QLineEdit(this);
    m_isoEdit->setPlaceholderText(tr("Opsional: Pilih file installer .iso"));
    auto* browseIsoBtn = new QPushButton(tr("Browse..."), this);
    isoRow->addWidget(m_isoEdit, 1);
    isoRow->addWidget(browseIsoBtn);
    generalForm->addRow(tr("ISO Image:"), isoRow);
    mainLayout->addWidget(generalGroup);

    // 2. Hardware (RAM, CPU, WHPX)
    auto* hwGroup = new QGroupBox(tr("Hardware && WHPX Acceleration"), this);
    auto* hwForm = new QFormLayout(hwGroup);

    m_ramSpin = new QSpinBox(this);
    m_ramSpin->setRange(256, 65536);
    m_ramSpin->setSingleStep(256);
    m_ramSpin->setSuffix(QStringLiteral(" MB"));
    m_ramSpin->setValue(2048);
    hwForm->addRow(tr("Base Memory:"), m_ramSpin);

    const int maxCpus = qMax(2, QThread::idealThreadCount());
    m_cpuSpin = new QSpinBox(this);
    m_cpuSpin->setRange(1, maxCpus);
    m_cpuSpin->setValue(qMin(2, maxCpus));
    m_cpuSpin->setSuffix(tr(" vCPU"));
    hwForm->addRow(tr("Processors:"), m_cpuSpin);

    m_irqchipOffCheck = new QCheckBox(tr("Gunakan WHPX kernel-irqchip=off (Direkomendasikan)"), this);
    m_irqchipOffCheck->setChecked(true);
    hwForm->addRow(tr("Acceleration:"), m_irqchipOffCheck);
    mainLayout->addWidget(hwGroup);

    // 3. Hard Disk
    auto* diskGroup = new QGroupBox(tr("Virtual Hard Disk (QCOW2)"), this);
    auto* diskLayout = new QVBoxLayout(diskGroup);

    m_createNewDiskRadio = new QRadioButton(tr("Create a new virtual hard disk (QCOW2)"), this);
    m_createNewDiskRadio->setChecked(true);
    diskLayout->addWidget(m_createNewDiskRadio);

    auto* newDiskRow = new QHBoxLayout();
    newDiskRow->setContentsMargins(24, 0, 0, 0);
    m_diskSizeSpin = new QSpinBox(this);
    m_diskSizeSpin->setRange(1, 2048);
    m_diskSizeSpin->setValue(25);
    m_diskSizeSpin->setSuffix(QStringLiteral(" GB"));
    newDiskRow->addWidget(m_diskSizeSpin);
    newDiskRow->addStretch();
    diskLayout->addLayout(newDiskRow);

    m_useExistingDiskRadio = new QRadioButton(tr("Use an existing virtual hard disk file"), this);
    diskLayout->addWidget(m_useExistingDiskRadio);

    auto* existingRow = new QHBoxLayout();
    existingRow->setContentsMargins(24, 0, 0, 0);
    m_existingDiskEdit = new QLineEdit(this);
    m_existingDiskEdit->setPlaceholderText(tr("Pilih file .qcow2 yang sudah ada"));
    auto* browseDiskBtn = new QPushButton(tr("Browse..."), this);
    existingRow->addWidget(m_existingDiskEdit, 1);
    existingRow->addWidget(browseDiskBtn);
    diskLayout->addLayout(existingRow);
    mainLayout->addWidget(diskGroup);

    // Dialog buttons
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto* createBtn = buttons->addButton(tr("Create VM"), QDialogButtonBox::AcceptRole);
    createBtn->setObjectName(QStringLiteral("primaryBtn"));
    mainLayout->addWidget(buttons);

    connect(browseIsoBtn, &QPushButton::clicked, this, &NewVmDialog::onBrowseIso);
    connect(browseDiskBtn, &QPushButton::clicked, this, &NewVmDialog::onBrowseExistingDisk);
    connect(m_createNewDiskRadio, &QRadioButton::toggled, this, &NewVmDialog::onDiskModeToggled);
    connect(m_osFamilyCombo, qOverload<int>(&QComboBox::activated), this, [this](int idx) {
        m_userTouchedOs = true;
        onOsFamilyChanged(idx);
    });
    connect(m_osVariantCombo, qOverload<int>(&QComboBox::activated), this, [this](int idx) {
        m_userTouchedOs = true;
        onOsVariantChanged(idx);
    });
    connect(m_nameEdit, &QLineEdit::textChanged, this, &NewVmDialog::onNameOrIsoChanged);
    connect(m_isoEdit, &QLineEdit::textChanged, this, &NewVmDialog::onNameOrIsoChanged);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(createBtn, &QPushButton::clicked, this, &NewVmDialog::onCreateClicked);

    onOsFamilyChanged(m_osFamilyCombo->currentIndex());
    onDiskModeToggled();
}

void NewVmDialog::onOsFamilyChanged(int /*index*/) {
    const QString familyKey = m_osFamilyCombo->currentData().toString();
    const auto presets = variantsForFamily(familyKey);

    m_osVariantCombo->blockSignals(true);
    m_osVariantCombo->clear();
    for (const auto& p : presets) {
        m_osVariantCombo->addItem(p.name);
    }
    m_osVariantCombo->setCurrentIndex(0);
    m_osVariantCombo->blockSignals(false);

    onOsVariantChanged(0);
}

void NewVmDialog::onOsVariantChanged(int index) {
    const QString familyKey = m_osFamilyCombo->currentData().toString();
    const auto presets = variantsForFamily(familyKey);
    if (index < 0 || index >= presets.size()) return;

    const auto& p = presets.at(index);
    m_ramSpin->setValue(p.defaultRamMb);
    m_cpuSpin->setValue(qMin(p.defaultCpus, m_cpuSpin->maximum()));
    m_diskSizeSpin->setValue(p.defaultDiskGb);
}

void NewVmDialog::onNameOrIsoChanged() {
    if (m_userTouchedOs) return;
    const QString combined = m_nameEdit->text() + QLatin1Char(' ') + m_isoEdit->text();
    autoDetectOsFromText(combined);
}

void NewVmDialog::autoDetectOsFromText(const QString& text) {
    const QString t = text.toLower();
    auto selectOs = [this](const QString& familyKey, const QString& matchSubstr) {
        const int famIdx = m_osFamilyCombo->findData(familyKey);
        if (famIdx < 0) return;
        if (m_osFamilyCombo->currentIndex() != famIdx) {
            m_osFamilyCombo->blockSignals(true);
            m_osFamilyCombo->setCurrentIndex(famIdx);
            m_osFamilyCombo->blockSignals(false);
            onOsFamilyChanged(famIdx);
        }
        if (!matchSubstr.isEmpty()) {
            for (int i = 0; i < m_osVariantCombo->count(); ++i) {
                if (m_osVariantCombo->itemText(i).contains(matchSubstr, Qt::CaseInsensitive)) {
                    if (m_osVariantCombo->currentIndex() != i) {
                        m_osVariantCombo->setCurrentIndex(i);
                        onOsVariantChanged(i);
                    }
                    break;
                }
            }
        }
    };

    if (t.contains(QStringLiteral("win11")) || t.contains(QStringLiteral("windows 11"))) {
        selectOs(QStringLiteral("windows"), QStringLiteral("Windows 11"));
    } else if (t.contains(QStringLiteral("win10")) || t.contains(QStringLiteral("windows 10"))) {
        selectOs(QStringLiteral("windows"), QStringLiteral("Windows 10"));
    } else if (t.contains(QStringLiteral("win8")) || t.contains(QStringLiteral("windows 8"))) {
        selectOs(QStringLiteral("windows"), QStringLiteral("Windows 8"));
    } else if (t.contains(QStringLiteral("win7")) || t.contains(QStringLiteral("windows 7"))) {
        selectOs(QStringLiteral("windows"), QStringLiteral("Windows 7"));
    } else if (t.contains(QStringLiteral("server"))) {
        selectOs(QStringLiteral("windows"), QStringLiteral("Server"));
    } else if (t.contains(QStringLiteral("win"))) {
        selectOs(QStringLiteral("windows"), QStringLiteral("Windows 10"));
    } else if (t.contains(QStringLiteral("ubuntu"))) {
        selectOs(QStringLiteral("linux"), QStringLiteral("Ubuntu"));
    } else if (t.contains(QStringLiteral("debian"))) {
        selectOs(QStringLiteral("linux"), QStringLiteral("Debian"));
    } else if (t.contains(QStringLiteral("mint"))) {
        selectOs(QStringLiteral("linux"), QStringLiteral("Mint"));
    } else if (t.contains(QStringLiteral("fedora")) || t.contains(QStringLiteral("rhel")) ||
               t.contains(QStringLiteral("rocky")) || t.contains(QStringLiteral("alma"))) {
        selectOs(QStringLiteral("linux"), QStringLiteral("Fedora"));
    } else if (t.contains(QStringLiteral("arch")) || t.contains(QStringLiteral("manjaro"))) {
        selectOs(QStringLiteral("linux"), QStringLiteral("Arch"));
    } else if (t.contains(QStringLiteral("kali"))) {
        selectOs(QStringLiteral("linux"), QStringLiteral("Kali"));
    } else if (t.contains(QStringLiteral("suse"))) {
        selectOs(QStringLiteral("linux"), QStringLiteral("openSUSE"));
    } else if (t.contains(QStringLiteral("alpine"))) {
        selectOs(QStringLiteral("linux"), QStringLiteral("Alpine"));
    } else if (t.contains(QStringLiteral("freebsd"))) {
        selectOs(QStringLiteral("bsd"), QStringLiteral("FreeBSD"));
    } else if (t.contains(QStringLiteral("openbsd"))) {
        selectOs(QStringLiteral("bsd"), QStringLiteral("OpenBSD"));
    } else if (t.contains(QStringLiteral("pfsense")) || t.contains(QStringLiteral("opnsense"))) {
        selectOs(QStringLiteral("bsd"), QStringLiteral("pfSense"));
    }
}

void NewVmDialog::onBrowseIso() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Pilih ISO Image"), QString(), tr("ISO Images (*.iso);;All Files (*.*)"));
    if (!file.isEmpty()) {
        m_isoEdit->setText(QDir::toNativeSeparators(file));
    }
}

void NewVmDialog::onBrowseExistingDisk() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Pilih Virtual Disk"), m_manager->settings().defaultVmFolder,
        tr("QEMU Disk Images (*.qcow2 *.img *.raw);;All Files (*.*)"));
    if (!file.isEmpty()) {
        m_existingDiskEdit->setText(QDir::toNativeSeparators(file));
    }
}

void NewVmDialog::onDiskModeToggled() {
    const bool createNew = m_createNewDiskRadio->isChecked();
    m_diskSizeSpin->setEnabled(createNew);
    m_existingDiskEdit->setEnabled(!createNew);
}

void NewVmDialog::onCreateClicked() {
    const QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, tr("Validasi"), tr("Nama Virtual Machine tidak boleh kosong."));
        m_nameEdit->setFocus();
        return;
    }

    VmConfig cfg;
    cfg.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    cfg.name = name;
    cfg.osType = QStringLiteral("%1 — %2").arg(m_osFamilyCombo->currentText(), m_osVariantCombo->currentText());
    cfg.memoryMb = m_ramSpin->value();
    cfg.cpuCores = m_cpuSpin->value();
    cfg.isoPath = m_isoEdit->text().trimmed();
    cfg.bootOrder = cfg.isoPath.isEmpty() ? QStringLiteral("c") : QStringLiteral("d");
    cfg.whpxKernelIrqchipOff = m_irqchipOffCheck->isChecked();
    cfg.diskSizeGb = m_diskSizeSpin->value();

    if (m_createNewDiskRadio->isChecked()) {
        QString safeName = name;
        safeName.replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9_-]")), QStringLiteral("_"));
        const QString vmDir = QDir(m_manager->settings().defaultVmFolder).filePath(safeName);
        const QString diskPath = QDir::toNativeSeparators(QDir(vmDir).filePath(safeName + QStringLiteral(".qcow2")));

        QString err;
        if (!m_manager->createQcow2Disk(diskPath, cfg.diskSizeGb, &err)) {
            const auto reply = QMessageBox::question(
                this,
                tr("Gagal Membuat Disk QCOW2"),
                tr("%1\n\nTetap simpan konfigurasi VM tanpa membuat file disk sekarang?").arg(err),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No);
            if (reply != QMessageBox::Yes) {
                return;
            }
        }
        cfg.diskPath = diskPath;
    } else {
        cfg.diskPath = m_existingDiskEdit->text().trimmed();
    }

    m_result = cfg;
    accept();
}

} // namespace qemubox
