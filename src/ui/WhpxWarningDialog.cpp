#include "ui/WhpxWarningDialog.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace qemubox {

WhpxWarningDialog::WhpxWarningDialog(const WhpxStatus& initialStatus, Mode mode, QWidget* parent)
    : QDialog(parent)
    , m_status(initialStatus)
    , m_mode(mode) {
    setWindowTitle(tr("Peringatan Wajib: Windows Hypervisor Platform (WHPX)"));
    setMinimumSize(620, 440);
    setModal(true);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(12);
    mainLayout->setContentsMargins(18, 18, 18, 18);

    // Header banner
    auto* headerLayout = new QHBoxLayout();
    auto* iconLabel = new QLabel(this);
    const QIcon warnIcon = style()->standardIcon(QStyle::SP_MessageBoxWarning);
    iconLabel->setPixmap(warnIcon.pixmap(48, 48));
    iconLabel->setFixedSize(52, 52);

    auto* headerTextLayout = new QVBoxLayout();
    m_titleLabel = new QLabel(this);
    m_titleLabel->setStyleSheet(QStringLiteral("font-size: 13pt; font-weight: 700; color: #b91c1c;"));
    m_titleLabel->setWordWrap(true);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setStyleSheet(QStringLiteral("font-size: 10pt; font-weight: 600; color: #334155;"));
    m_summaryLabel->setWordWrap(true);

    headerTextLayout->addWidget(m_titleLabel);
    headerTextLayout->addWidget(m_summaryLabel);
    headerLayout->addWidget(iconLabel);
    headerLayout->addLayout(headerTextLayout, 1);
    mainLayout->addLayout(headerLayout);

    // Diagnostic details view
    m_detailsView = new QTextBrowser(this);
    m_detailsView->setOpenExternalLinks(false);
    m_detailsView->setStyleSheet(
        QStringLiteral("QTextBrowser { background: #fffbeb; border: 1px solid #f59e0b; border-radius: 6px; padding: 10px; }"));
    mainLayout->addWidget(m_detailsView, 1);

    // Action buttons
    auto* actionRow = new QHBoxLayout();
    m_enableBtn = new QPushButton(tr("Aktifkan Windows Hypervisor (Admin)"), this);
    m_enableBtn->setObjectName(QStringLiteral("primaryBtn"));
    m_enableBtn->setMinimumHeight(34);

    m_featuresBtn = new QPushButton(tr("Buka Windows Features"), this);
    m_featuresBtn->setMinimumHeight(34);

    m_recheckBtn = new QPushButton(tr("Cek Ulang WHPX"), this);
    m_recheckBtn->setMinimumHeight(34);

    actionRow->addWidget(m_enableBtn);
    actionRow->addWidget(m_featuresBtn);
    actionRow->addWidget(m_recheckBtn);
    mainLayout->addLayout(actionRow);

    // Bottom close / exit row
    auto* bottomRow = new QHBoxLayout();
    bottomRow->addStretch();
    m_closeBtn = new QPushButton(this);
    m_closeBtn->setMinimumHeight(32);
    bottomRow->addWidget(m_closeBtn);
    mainLayout->addLayout(bottomRow);

    connect(m_enableBtn, &QPushButton::clicked, this, &WhpxWarningDialog::onEnableWhpxClicked);
    connect(m_featuresBtn, &QPushButton::clicked, this, &WhpxWarningDialog::onOpenFeaturesClicked);
    connect(m_recheckBtn, &QPushButton::clicked, this, &WhpxWarningDialog::onRecheckClicked);
    connect(m_closeBtn, &QPushButton::clicked, this, [this]() {
        if (m_status.ready) {
            accept();
        } else {
            reject();
        }
    });

    refreshUi();
}

void WhpxWarningDialog::refreshUi() {
    if (m_status.ready) {
        m_titleLabel->setText(tr("Windows Hypervisor Platform (WHPX) Aktif!"));
        m_titleLabel->setStyleSheet(QStringLiteral("font-size: 13pt; font-weight: 700; color: #15803d;"));
        m_summaryLabel->setText(m_status.summary);
        m_detailsView->setStyleSheet(
            QStringLiteral("QTextBrowser { background: #f0fdf4; border: 1px solid #22c55e; border-radius: 6px; padding: 10px; }"));
        m_enableBtn->setEnabled(false);
        m_closeBtn->setText(tr("Lanjutkan"));
    } else {
        if (m_mode == Mode::LaunchBlocker) {
            m_titleLabel->setText(tr("Eksekusi VM Diblokir: Windows Hypervisor (WHPX) Tidak Terdeteksi"));
        } else {
            m_titleLabel->setText(tr("Windows Hypervisor Platform (WHPX) Wajib Diaktifkan"));
        }
        m_titleLabel->setStyleSheet(QStringLiteral("font-size: 13pt; font-weight: 700; color: #b91c1c;"));
        m_summaryLabel->setText(m_status.summary);
        m_detailsView->setStyleSheet(
            QStringLiteral("QTextBrowser { background: #fffbeb; border: 1px solid #f59e0b; border-radius: 6px; padding: 10px; }"));
        m_enableBtn->setEnabled(m_status.isSupportedOs);
        m_closeBtn->setText(m_mode == Mode::StartupEnforcement
                                ? tr("Masuk Mode Terbatas (Tidak Bisa Menjalankan VM)")
                                : tr("Tutup"));
    }

    auto badge = [](bool ok) -> QString {
        return ok
            ? QStringLiteral("<span style='color:#15803d;font-weight:700;'>[AKTIF / TERDETEKSI]</span>")
            : QStringLiteral("<span style='color:#dc2626;font-weight:700;'>[TIDAK TERDETEKSI]</span>");
    };

    QString html;
    html += QStringLiteral("<p><b>Status Diagnostik WHPX:</b></p><ul>");
    html += QStringLiteral("<li>WinHvPlatform.dll: %1</li>").arg(badge(m_status.dllLoaded));
    html += QStringLiteral("<li>Hypervisor Present (WHvGetCapability): %1</li>").arg(badge(m_status.hypervisorPresent));
    html += QStringLiteral("<li>Hardware Virtualization (VT-x / AMD-V): %1</li>").arg(badge(m_status.virtFirmwareEnabled));
    html += QStringLiteral("</ul>");

    html += QStringLiteral("<p><b>Detail:</b><br/>%1</p>").arg(m_status.details.toHtmlEscaped());

    if (!m_status.remediationSteps.isEmpty()) {
        html += QStringLiteral("<p><b>Langkah Perbaikan Wajib:</b></p><ol>");
        for (const QString& step : m_status.remediationSteps) {
            html += QStringLiteral("<li>%1</li>").arg(step.toHtmlEscaped());
        }
        html += QStringLiteral("</ol>");
    }

    m_detailsView->setHtml(html);
}

void WhpxWarningDialog::onEnableWhpxClicked() {
    QString err;
    if (!WhpxChecker::requestEnableWhpxElevated(&err)) {
        QMessageBox::critical(this, tr("Gagal Mengaktifkan WHPX"), err);
        return;
    }

    QMessageBox::information(
        this,
        tr("Proses Aktivasi Dimulai"),
        tr("Jendela PowerShell Administrator telah dibuka untuk mengaktifkan Windows Hypervisor Platform "
           "dan mengatur hypervisorlaunchtype=auto.\n\n"
           "Setelah selesai, RESTART Windows Anda lalu buka kembali WaluhBox."));
}

void WhpxWarningDialog::onOpenFeaturesClicked() {
    if (!WhpxChecker::openWindowsFeaturesDialog()) {
        QMessageBox::warning(
            this,
            tr("Gagal Membuka Windows Features"),
            tr("Tidak dapat membuka optionalfeatures.exe. Silakan cari \"Turn Windows features on or off\" di Start Menu."));
    }
}

void WhpxWarningDialog::onRecheckClicked() {
    m_status = WhpxChecker::check();
    refreshUi();
    if (m_status.ready) {
        QMessageBox::information(
            this,
            tr("WHPX Siap"),
            tr("Windows Hypervisor Platform berhasil terdeteksi dan siap digunakan!"));
    }
}

} // namespace qemubox
