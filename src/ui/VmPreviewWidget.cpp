#include "ui/VmPreviewWidget.h"

#include "core/VmInstance.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QVBoxLayout>

namespace qemubox {

VmPreviewWidget::VmPreviewWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumWidth(260);
    setMaximumWidth(340);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(8);

    // Card container (VirtualBox-style Preview box)
    auto* card = new QFrame(this);
    card->setStyleSheet(QStringLiteral(
        "QFrame#previewCard { background: #ffffff; border: 1px solid #d5dde7; border-radius: 8px; }"));
    card->setObjectName(QStringLiteral("previewCard"));

    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(12, 10, 12, 12);
    cardLayout->setSpacing(8);

    // Header row: "Preview" + Live badge
    auto* headerRow = new QHBoxLayout();
    m_headerLabel = new QLabel(tr("Preview"), card);
    m_headerLabel->setStyleSheet(QStringLiteral("font-weight: 700; font-size: 10pt; color: #0b5cab;"));

    m_liveBadge = new QLabel(tr("Offline"), card);
    m_liveBadge->setStyleSheet(QStringLiteral(
        "font-size: 8.5pt; font-weight: 700; color: #64748b; background: #f1f5f9; "
        "border-radius: 9px; padding: 2px 8px;"));

    headerRow->addWidget(m_headerLabel);
    headerRow->addStretch();
    headerRow->addWidget(m_liveBadge);
    cardLayout->addLayout(headerRow);

    // Monitor bezel frame (VirtualBox-style white/silver border around dark glossy screen)
    auto* bezel = new QFrame(card);
    bezel->setStyleSheet(QStringLiteral(
        "QFrame { background: #e2e8f0; border: 2px solid #cbd5e1; border-radius: 10px; padding: 6px; }"));
    auto* bezelLayout = new QVBoxLayout(bezel);
    bezelLayout->setContentsMargins(6, 6, 6, 6);

    m_screenLabel = new QLabel(bezel);
    m_screenLabel->setAlignment(Qt::AlignCenter);
    m_screenLabel->setMinimumSize(224, 150);
    m_screenLabel->setWordWrap(true);
    m_screenLabel->setCursor(Qt::PointingHandCursor);
    m_screenLabel->setToolTip(tr("Klik ganda untuk membuka layar VM Console"));
    m_screenLabel->setStyleSheet(QStringLiteral(
        "QLabel { "
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #1e293b, stop:0.45 #020617, stop:1 #0f172a); "
        "  color: #f8fafc; "
        "  border-radius: 5px; "
        "  font-weight: 700; "
        "  font-size: 12pt; "
        "  padding: 8px; "
        "}"));

    bezelLayout->addWidget(m_screenLabel);
    cardLayout->addWidget(bezel);

    // Controls row: Update interval + Refresh button
    auto* ctrlRow = new QHBoxLayout();
    auto* rateLabel = new QLabel(tr("Update:"), card);
    rateLabel->setStyleSheet(QStringLiteral("color: #475569; font-size: 8.5pt;"));

    m_rateCombo = new QComboBox(card);
    m_rateCombo->addItem(tr("Live (1.5s)"), 1500);
    m_rateCombo->addItem(tr("Normal (3s)"), 3000);
    m_rateCombo->addItem(tr("Slow (5s)"), 5000);
    m_rateCombo->addItem(tr("Disabled"), 0);
    m_rateCombo->setCurrentIndex(0);

    m_refreshBtn = new QPushButton(tr("Refresh"), card);
    m_refreshBtn->setToolTip(tr("Ambil tangkapan layar terbaru melalui QMP screendump"));

    ctrlRow->addWidget(rateLabel);
    ctrlRow->addWidget(m_rateCombo, 1);
    ctrlRow->addWidget(m_refreshBtn);
    cardLayout->addLayout(ctrlRow);

    outerLayout->addWidget(card);
    outerLayout->addStretch();

    connect(m_rateCombo, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &VmPreviewWidget::onRateChanged);
    connect(m_refreshBtn, &QPushButton::clicked,
            this, &VmPreviewWidget::onRefreshClicked);

    renderScreen();
}

void VmPreviewWidget::setVmInstance(VmInstance* instance) {
    m_vm = instance;
    m_currentPixmap = m_vm ? m_vm->latestPreview() : QPixmap();
    refreshState();
}

void VmPreviewWidget::updatePreview(const QPixmap& pixmap) {
    m_currentPixmap = pixmap;
    renderScreen();
}

void VmPreviewWidget::refreshState() {
    if (!m_vm) {
        m_liveBadge->setText(tr("No VM"));
        m_liveBadge->setStyleSheet(QStringLiteral(
            "font-size: 8.5pt; font-weight: 700; color: #64748b; background: #f1f5f9; "
            "border-radius: 9px; padding: 2px 8px;"));
        m_refreshBtn->setEnabled(false);
        m_currentPixmap = QPixmap();
        renderScreen();
        return;
    }

    const VmState st = m_vm->state();
    if (st == VmState::Running) {
        m_liveBadge->setText(tr("● Live"));
        m_liveBadge->setStyleSheet(QStringLiteral(
            "font-size: 8.5pt; font-weight: 700; color: #15803d; background: #dcfce7; "
            "border-radius: 9px; padding: 2px 8px;"));
        m_refreshBtn->setEnabled(m_vm->isQmpReady());
    } else if (st == VmState::Paused) {
        m_liveBadge->setText(tr("Paused"));
        m_liveBadge->setStyleSheet(QStringLiteral(
            "font-size: 8.5pt; font-weight: 700; color: #b45309; background: #fef3c7; "
            "border-radius: 9px; padding: 2px 8px;"));
        m_refreshBtn->setEnabled(m_vm->isQmpReady());
    } else if (st == VmState::Starting) {
        m_liveBadge->setText(tr("Starting..."));
        m_liveBadge->setStyleSheet(QStringLiteral(
            "font-size: 8.5pt; font-weight: 700; color: #1d4ed8; background: #dbeafe; "
            "border-radius: 9px; padding: 2px 8px;"));
        m_refreshBtn->setEnabled(false);
    } else {
        m_liveBadge->setText(tr("Powered Off"));
        m_liveBadge->setStyleSheet(QStringLiteral(
            "font-size: 8.5pt; font-weight: 700; color: #64748b; background: #f1f5f9; "
            "border-radius: 9px; padding: 2px 8px;"));
        m_refreshBtn->setEnabled(false);
        m_currentPixmap = QPixmap();
    }

    renderScreen();
}

void VmPreviewWidget::renderScreen() {
    if (!m_vm) {
        m_screenLabel->setPixmap(QPixmap());
        m_screenLabel->setText(tr("WaluhBox"));
        return;
    }

    if (!m_currentPixmap.isNull() &&
        (m_vm->state() == VmState::Running || m_vm->state() == VmState::Paused)) {
        const QSize targetSize = m_screenLabel->contentsRect().size();
        if (targetSize.width() > 20 && targetSize.height() > 20) {
            m_screenLabel->setText(QString());
            m_screenLabel->setPixmap(
                m_currentPixmap.scaled(targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            return;
        }
    }

    m_screenLabel->setPixmap(QPixmap());
    const QString vmName = m_vm->config().name.toHtmlEscaped();
    if (m_vm->state() == VmState::Starting) {
        m_screenLabel->setText(
            QStringLiteral("<div style='font-size:12pt;font-weight:700;'>%1</div>"
                           "<div style='font-size:8.5pt;color:#93c5fd;margin-top:6px;'>Booting QEMU/WHPX...</div>")
                .arg(vmName));
    } else if (m_vm->state() == VmState::Running) {
        m_screenLabel->setText(
            QStringLiteral("<div style='font-size:12pt;font-weight:700;'>%1</div>"
                           "<div style='font-size:8.5pt;color:#86efac;margin-top:6px;'>Menunggu frame QMP...</div>")
                .arg(vmName));
    } else {
        m_screenLabel->setText(
            QStringLiteral("<div style='font-size:13pt;font-weight:700;'>%1</div>"
                           "<div style='font-size:8.5pt;color:#94a3b8;margin-top:6px;'>%2</div>")
                .arg(vmName, vmStateToString(m_vm->state()).toHtmlEscaped()));
    }
}

void VmPreviewWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    renderScreen();
}

void VmPreviewWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    QWidget::mouseDoubleClickEvent(event);
    if (m_vm && (m_vm->state() == VmState::Running || m_vm->state() == VmState::Paused)) {
        emit openConsoleRequested();
    }
}

void VmPreviewWidget::onRateChanged(int index) {
    if (!m_vm) return;
    const int ms = m_rateCombo->itemData(index).toInt();
    m_vm->setPreviewIntervalMs(ms);
}

void VmPreviewWidget::onRefreshClicked() {
    if (m_vm) {
        m_vm->requestPreviewNow();
    }
}

} // namespace qemubox
