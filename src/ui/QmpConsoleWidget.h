#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace qemubox {

class VmInstance;

class QmpConsoleWidget : public QWidget {
    Q_OBJECT

public:
    explicit QmpConsoleWidget(QWidget* parent = nullptr);

    void setVmInstance(VmInstance* instance);
    void refreshStatus();
    void appendTraffic(const QString& direction, const QString& jsonLine);

private slots:
    void onSendRawCommand();
    void sendQuickCommand(const QString& command);

private:
    void updateConnectionBanner();

    VmInstance* m_vm = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPlainTextEdit* m_outputEdit = nullptr;
    QLineEdit* m_inputEdit = nullptr;
    QPushButton* m_sendBtn = nullptr;
};

} // namespace qemubox
