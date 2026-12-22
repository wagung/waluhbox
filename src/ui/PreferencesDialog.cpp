#include "ui/PreferencesDialog.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace qemubox {

PreferencesDialog::PreferencesDialog(const AppSettings& current, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(tr("Preferences - QEMU & Storage Paths"));
    setMinimumWidth(560);

    auto* mainLayout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    auto makeBrowseRow = [this](QLineEdit*& edit, const QString& initial, auto slot) {
        auto* row = new QHBoxLayout();
        edit = new QLineEdit(initial, this);
        auto* btn = new QPushButton(tr("Browse..."), this);
        row->addWidget(edit, 1);
        row->addWidget(btn);
        connect(btn, &QPushButton::clicked, this, slot);
        return row;
    };

    form->addRow(tr("qemu-system-x86_64.exe:"),
                 makeBrowseRow(m_qemuPathEdit, current.qemuBinaryPath, &PreferencesDialog::onBrowseQemu));
    form->addRow(tr("qemu-img.exe:"),
                 makeBrowseRow(m_qemuImgPathEdit, current.qemuImgBinaryPath, &PreferencesDialog::onBrowseQemuImg));
    form->addRow(tr("Default VM Folder:"),
                 makeBrowseRow(m_vmFolderEdit, current.defaultVmFolder, &PreferencesDialog::onBrowseVmFolder));

    mainLayout->addLayout(form);

    auto* bottomRow = new QHBoxLayout();
    auto* detectBtn = new QPushButton(tr("Auto-Detect QEMU"), this);
    connect(detectBtn, &QPushButton::clicked, this, &PreferencesDialog::onAutoDetect);
    bottomRow->addWidget(detectBtn);
    bottomRow->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    bottomRow->addWidget(buttons);

    mainLayout->addLayout(bottomRow);
}

AppSettings PreferencesDialog::resultSettings() const {
    AppSettings s;
    s.qemuBinaryPath = m_qemuPathEdit->text().trimmed();
    s.qemuImgBinaryPath = m_qemuImgPathEdit->text().trimmed();
    s.defaultVmFolder = m_vmFolderEdit->text().trimmed();
    return s;
}

void PreferencesDialog::onBrowseQemu() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Pilih qemu-system-x86_64.exe"), m_qemuPathEdit->text(), tr("Executable (*.exe);;All Files (*.*)"));
    if (!path.isEmpty()) m_qemuPathEdit->setText(QDir::toNativeSeparators(path));
}

void PreferencesDialog::onBrowseQemuImg() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Pilih qemu-img.exe"), m_qemuImgPathEdit->text(), tr("Executable (*.exe);;All Files (*.*)"));
    if (!path.isEmpty()) m_qemuImgPathEdit->setText(QDir::toNativeSeparators(path));
}

void PreferencesDialog::onBrowseVmFolder() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Pilih Folder Penyimpanan VM"), m_vmFolderEdit->text());
    if (!dir.isEmpty()) m_vmFolderEdit->setText(QDir::toNativeSeparators(dir));
}

void PreferencesDialog::onAutoDetect() {
    const AppSettings detected = AppSettings::detectDefaults();
    m_qemuPathEdit->setText(detected.qemuBinaryPath);
    m_qemuImgPathEdit->setText(detected.qemuImgBinaryPath);
    m_vmFolderEdit->setText(detected.defaultVmFolder);
}

} // namespace qemubox
