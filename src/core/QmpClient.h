#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTcpSocket>
#include <QTimer>

namespace qemubox {

class QmpClient : public QObject {
    Q_OBJECT

public:
    explicit QmpClient(QObject* parent = nullptr);
    ~QmpClient() override;

    void connectToHost(const QString& host, quint16 port, int maxRetries = 40);
    void disconnectFromHost();

    bool isConnected() const;
    bool isReady() const { return m_handshakeComplete; }
    QString qemuVersion() const { return m_qemuVersion; }

    // High-level QMP commands
    int queryStatus();
    int queryCpus();
    int queryBlock();
    int pauseVm();          // "stop"
    int resumeVm();         // "cont"
    int resetVm();          // "system_reset"
    int acpiShutdown();     // "system_powerdown"
    int quitVm();           // "quit"
    int screendump(const QString& filePath, const QString& format = QStringLiteral("png"), bool silent = true);

    // Live Network Management via QMP
    int setLink(const QString& deviceId, bool up);
    int netdevAddUser(const QString& netdevId);
    int netdevAddTap(const QString& netdevId, const QString& ifname);
    int netdevAddSocketMcast(const QString& netdevId, int port);
    int netdevDel(const QString& netdevId);
    int deviceAddNic(const QString& deviceId, const QString& driver, const QString& netdevId, const QString& macAddress);
    int deviceDel(const QString& deviceId);

    // Generic QMP command sender
    int sendCommand(const QString& execute, const QJsonObject& arguments = {}, bool silent = false);
    bool sendRawJson(const QJsonObject& payload, bool silent = false);

signals:
    void connected();
    void ready(const QString& qemuVersion);
    void disconnected();
    void errorOccurred(const QString& message);
    void eventReceived(const QString& eventName, const QJsonObject& data);
    void responseReceived(int id, bool success, const QJsonObject& payload);
    void vmStatusUpdated(bool running, const QString& status);
    void rawTraffic(const QString& direction, const QString& jsonLine);

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketReadyRead();
    void onSocketError(QAbstractSocket::SocketError socketError);
    void onRetryTimeout();

private:
    void attemptConnect();
    void processLine(const QByteArray& line);
    void handleGreeting(const QJsonObject& qmpObj);
    void handleReturn(const QJsonObject& obj);
    void handleError(const QJsonObject& obj);
    void handleEvent(const QJsonObject& obj);

    QTcpSocket* m_socket = nullptr;
    QTimer* m_retryTimer = nullptr;

    QString m_host;
    quint16 m_port = 0;
    int m_retriesRemaining = 0;

    QByteArray m_readBuffer;
    bool m_greetingReceived = false;
    bool m_handshakeComplete = false;
    int m_capabilitiesCmdId = -1;
    int m_nextCmdId = 1;
    QSet<int> m_silentCmdIds;
    QString m_qemuVersion;
};

} // namespace qemubox
