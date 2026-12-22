#include "ui/QmpConsoleWidget.h"

#include "core/VmInstance.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace qemubox {

QmpConsoleWidget::QmpConsoleWidget(QWidget* parent)
    : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    m_statusLabel = new QLabel(tr("QMP: Tidak ada VM yang dipilih."), this);
    m_statusLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #334155;"));
    layout->addWidget(m_statusLabel);

    // Quick QMP command bar
    auto* quickRow = new QHBoxLayout();
    const QList<QPair<QString, QString>> quickCmds = {
        {tr("query-status"), QStringLiteral("query-status")},
        {tr("query-cpus-fast"), QStringLiteral("query-cpus-fast")},
        {tr("query-block"), QStringLiteral("query-block")},
        {tr("stop (Pause)"), QStringLiteral("stop")},
        {tr("cont (Resume)"), QStringLiteral("cont")},
        {tr("system_reset"), QStringLiteral("system_reset")},
        {tr("system_powerdown"), QStringLiteral("system_powerdown")}
    };

    for (const auto& pair : quickCmds) {
        auto* btn = new QPushButton(pair.first, this);
        connect(btn, &QPushButton::clicked, this, [this, cmd = pair.second]() {
            sendQuickCommand(cmd);
        });
        quickRow->addWidget(btn);
    }
    quickRow->addStretch();
    layout->addLayout(quickRow);

    // Output traffic log
    m_outputEdit = new QPlainTextEdit(this);
    m_outputEdit->setObjectName(QStringLiteral("consoleLog"));
    m_outputEdit->setReadOnly(true);
    layout->addWidget(m_outputEdit, 1);

    // Raw JSON input row
    auto* inputRow = new QHBoxLayout();
    m_inputEdit = new QLineEdit(this);
    m_inputEdit->setPlaceholderText(QStringLiteral(R"({"execute": "query-status"})"));
    m_sendBtn = new QPushButton(tr("Kirim QMP JSON"), this);
    m_sendBtn->setObjectName(QStringLiteral("primaryBtn"));
    auto* clearBtn = new QPushButton(tr("Clear"), this);

    inputRow->addWidget(m_inputEdit, 1);
    inputRow->addWidget(m_sendBtn);
    inputRow->addWidget(clearBtn);
    layout->addLayout(inputRow);

    connect(m_sendBtn, &QPushButton::clicked, this, &QmpConsoleWidget::onSendRawCommand);
    connect(m_inputEdit, &QLineEdit::returnPressed, this, &QmpConsoleWidget::onSendRawCommand);
    connect(clearBtn, &QPushButton::clicked, m_outputEdit, &QPlainTextEdit::clear);
}

void QmpConsoleWidget::setVmInstance(VmInstance* instance) {
    m_vm = instance;
    m_outputEdit->clear();
    if (m_vm && !m_vm->qmpHistory().isEmpty()) {
        m_outputEdit->setPlainText(m_vm->qmpHistory().join(QLatin1Char('\n')));
        auto cursor = m_outputEdit->textCursor();
        cursor.movePosition(QTextCursor::End);
        m_outputEdit->setTextCursor(cursor);
    }
    updateConnectionBanner();
}

void QmpConsoleWidget::refreshStatus() {
    updateConnectionBanner();
}

void QmpConsoleWidget::appendTraffic(const QString& direction, const QString& jsonLine) {
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
    m_outputEdit->appendPlainText(QStringLiteral("[%1] %2 -> %3").arg(ts, direction, jsonLine));
    updateConnectionBanner();
}

void QmpConsoleWidget::updateConnectionBanner() {
    if (!m_vm) {
        m_statusLabel->setText(tr("QMP: Tidak ada VM yang dipilih."));
        return;
    }

    if (m_vm->isQmpReady()) {
        m_statusLabel->setText(
            tr("QMP Terhubung (127.0.0.1:%1) — %2 — RunState: %3")
                .arg(m_vm->activeQmpPort())
                .arg(m_vm->qemuVersion())
                .arg(m_vm->lastQmpRunState().isEmpty() ? QStringLiteral("unknown") : m_vm->lastQmpRunState()));
        m_statusLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #15803d;"));
    } else if (m_vm->state() == VmState::Starting) {
        m_statusLabel->setText(tr("QMP: Menunggu handshake dengan QEMU (127.0.0.1:%1)...").arg(m_vm->activeQmpPort()));
        m_statusLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #b45309;"));
    } else {
        m_statusLabel->setText(tr("QMP: VM sedang mati (Powered Off). Jalankan VM untuk mengaktifkan komunikasi QMP."));
        m_statusLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #64748b;"));
    }
}

void QmpConsoleWidget::sendQuickCommand(const QString& command) {
    if (!m_vm || !m_vm->isQmpReady()) {
        QMessageBox::information(this, tr("QMP Belum Terhubung"), tr("Jalankan VM terlebih dahulu agar saluran QMP aktif."));
        return;
    }
    m_vm->qmpClient()->sendCommand(command);
}

void QmpConsoleWidget::onSendRawCommand() {
    if (!m_vm || !m_vm->isQmpReady()) {
        QMessageBox::information(this, tr("QMP Belum Terhubung"), tr("Jalankan VM terlebih dahulu agar saluran QMP aktif."));
        return;
    }

    const QString text = m_inputEdit->text().trimmed();
    if (text.isEmpty()) return;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        QMessageBox::warning(this, tr("JSON Tidak Valid"),
                             tr("Perintah QMP harus berupa JSON object valid.\nError: %1").arg(err.errorString()));
        return;
    }

    m_vm->qmpClient()->sendRawJson(doc.object());
    m_inputEdit->clear();
}

} // namespace qemubox
