#include "core/QmpClient.h"

#include <QJsonDocument>
#include <QJsonParseError>

namespace qemubox {

QmpClient::QmpClient(QObject* parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
    , m_retryTimer(new QTimer(this)) {
    m_retryTimer->setSingleShot(true);
    m_retryTimer->setInterval(250);

    connect(m_socket, &QTcpSocket::connected, this, &QmpClient::onSocketConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &QmpClient::onSocketDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &QmpClient::onSocketReadyRead);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &QmpClient::onSocketError);
    connect(m_retryTimer, &QTimer::timeout, this, &QmpClient::onRetryTimeout);
}

QmpClient::~QmpClient() {
    disconnectFromHost();
}

void QmpClient::connectToHost(const QString& host, quint16 port, int maxRetries) {
    disconnectFromHost();
    m_host = host;
    m_port = port;
    m_retriesRemaining = maxRetries;
    attemptConnect();
}

void QmpClient::disconnectFromHost() {
    m_retryTimer->stop();
    m_retriesRemaining = 0;
    m_greetingReceived = false;
    m_handshakeComplete = false;
    m_capabilitiesCmdId = -1;
    m_silentCmdIds.clear();
    m_readBuffer.clear();

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
}

bool QmpClient::isConnected() const {
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void QmpClient::attemptConnect() {
    m_socket->abort();
    m_socket->connectToHost(m_host, m_port);
}

void QmpClient::onRetryTimeout() {
    if (m_retriesRemaining > 0) {
        --m_retriesRemaining;
        attemptConnect();
    }
}

void QmpClient::onSocketConnected() {
    m_retryTimer->stop();
    m_retriesRemaining = 0;
    m_greetingReceived = false;
    m_handshakeComplete = false;
    m_readBuffer.clear();
    emit connected();
}

void QmpClient::onSocketDisconnected() {
    const bool wasReady = m_handshakeComplete;
    m_greetingReceived = false;
    m_handshakeComplete = false;
    m_capabilitiesCmdId = -1;
    if (wasReady) {
        emit disconnected();
    }
}

void QmpClient::onSocketError(QAbstractSocket::SocketError socketError) {
    if (!m_handshakeComplete && m_retriesRemaining > 0 &&
        (socketError == QAbstractSocket::ConnectionRefusedError ||
         socketError == QAbstractSocket::RemoteHostClosedError ||
         socketError == QAbstractSocket::SocketTimeoutError)) {
        m_retryTimer->start();
        return;
    }
    emit errorOccurred(m_socket->errorString());
}

void QmpClient::onSocketReadyRead() {
    m_readBuffer.append(m_socket->readAll());

    int newlineIdx = -1;
    while ((newlineIdx = m_readBuffer.indexOf('\n')) != -1) {
        QByteArray line = m_readBuffer.left(newlineIdx).trimmed();
        m_readBuffer.remove(0, newlineIdx + 1);
        if (!line.isEmpty()) {
            processLine(line);
        }
    }
}

void QmpClient::processLine(const QByteArray& line) {
    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        emit rawTraffic(QStringLiteral("RX"), QString::fromUtf8(line));
        emit errorOccurred(QStringLiteral("QMP JSON parse error: %1").arg(parseErr.errorString()));
        return;
    }

    const QJsonObject obj = doc.object();
    const int id = obj.value(QStringLiteral("id")).toInt(-1);
    const bool isSilent = (id >= 0 && m_silentCmdIds.remove(id));
    if (!isSilent) {
        emit rawTraffic(QStringLiteral("RX"), QString::fromUtf8(line));
    }

    if (obj.contains(QStringLiteral("QMP"))) {
        handleGreeting(obj.value(QStringLiteral("QMP")).toObject());
    } else if (obj.contains(QStringLiteral("return"))) {
        handleReturn(obj);
    } else if (obj.contains(QStringLiteral("error"))) {
        handleError(obj);
    } else if (obj.contains(QStringLiteral("event"))) {
        handleEvent(obj);
    }
}

void QmpClient::handleGreeting(const QJsonObject& qmpObj) {
    m_greetingReceived = true;

    const QJsonObject versionObj = qmpObj.value(QStringLiteral("version")).toObject();
    const QJsonObject qemuObj = versionObj.value(QStringLiteral("qemu")).toObject();
    if (!qemuObj.isEmpty()) {
        m_qemuVersion = QStringLiteral("QEMU %1.%2.%3")
                            .arg(qemuObj.value(QStringLiteral("major")).toInt())
                            .arg(qemuObj.value(QStringLiteral("minor")).toInt())
                            .arg(qemuObj.value(QStringLiteral("micro")).toInt());
        const QString pkg = versionObj.value(QStringLiteral("package")).toString().trimmed();
        if (!pkg.isEmpty()) {
            m_qemuVersion += QStringLiteral(" (%1)").arg(pkg);
        }
    } else {
        m_qemuVersion = QStringLiteral("QEMU (Unknown Version)");
    }

    // Complete QMP capability negotiation immediately
    m_capabilitiesCmdId = sendCommand(QStringLiteral("qmp_capabilities"));
}

void QmpClient::handleReturn(const QJsonObject& obj) {
    const int id = obj.value(QStringLiteral("id")).toInt(-1);

    if (!m_handshakeComplete && id == m_capabilitiesCmdId) {
        m_handshakeComplete = true;
        emit ready(m_qemuVersion);
        queryStatus();
        return;
    }

    // Detect query-status response shape: {"return": {"running": true, "status": "running"}}
    if (obj.value(QStringLiteral("return")).isObject()) {
        const QJsonObject retObj = obj.value(QStringLiteral("return")).toObject();
        if (retObj.contains(QStringLiteral("running")) && retObj.contains(QStringLiteral("status"))) {
            emit vmStatusUpdated(
                retObj.value(QStringLiteral("running")).toBool(),
                retObj.value(QStringLiteral("status")).toString());
        }
    }

    emit responseReceived(id, true, obj);
}

void QmpClient::handleError(const QJsonObject& obj) {
    const int id = obj.value(QStringLiteral("id")).toInt(-1);
    emit responseReceived(id, false, obj);

    const QJsonObject errObj = obj.value(QStringLiteral("error")).toObject();
    const QString desc = errObj.value(QStringLiteral("desc")).toString(QStringLiteral("Unknown QMP error"));
    emit errorOccurred(QStringLiteral("QMP Error: %1").arg(desc));
}

void QmpClient::handleEvent(const QJsonObject& obj) {
    const QString eventName = obj.value(QStringLiteral("event")).toString();
    const QJsonObject data = obj.value(QStringLiteral("data")).toObject();
    emit eventReceived(eventName, data);
}

int QmpClient::sendCommand(const QString& execute, const QJsonObject& arguments, bool silent) {
    if (!isConnected()) {
        if (!silent) {
            emit errorOccurred(QStringLiteral("Tidak dapat mengirim perintah QMP '%1': socket belum terhubung.").arg(execute));
        }
        return -1;
    }

    const int id = m_nextCmdId++;
    if (silent) {
        m_silentCmdIds.insert(id);
    }
    QJsonObject payload;
    payload.insert(QStringLiteral("execute"), execute);
    payload.insert(QStringLiteral("id"), id);
    if (!arguments.isEmpty()) {
        payload.insert(QStringLiteral("arguments"), arguments);
    }

    if (!sendRawJson(payload, silent)) {
        m_silentCmdIds.remove(id);
        return -1;
    }
    return id;
}

bool QmpClient::sendRawJson(const QJsonObject& payload, bool silent) {
    if (!isConnected()) {
        return false;
    }

    QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    if (!silent) {
        emit rawTraffic(QStringLiteral("TX"), QString::fromUtf8(bytes));
    }
    bytes.append("\r\n");

    const qint64 written = m_socket->write(bytes);
    m_socket->flush();
    return written == bytes.size();
}

int QmpClient::screendump(const QString& filePath, const QString& format, bool silent) {
    QJsonObject args;
    args.insert(QStringLiteral("filename"), filePath);
    if (!format.isEmpty()) {
        args.insert(QStringLiteral("format"), format);
    }
    return sendCommand(QStringLiteral("screendump"), args, silent);
}

int QmpClient::setLink(const QString& deviceId, bool up) {
    QJsonObject args;
    args.insert(QStringLiteral("name"), deviceId);
    args.insert(QStringLiteral("up"), up);
    return sendCommand(QStringLiteral("set_link"), args);
}

int QmpClient::netdevAddUser(const QString& netdevId) {
    QJsonObject args;
    args.insert(QStringLiteral("type"), QStringLiteral("user"));
    args.insert(QStringLiteral("id"), netdevId);
    return sendCommand(QStringLiteral("netdev_add"), args);
}

int QmpClient::netdevAddTap(const QString& netdevId, const QString& ifname) {
    QJsonObject args;
    args.insert(QStringLiteral("type"), QStringLiteral("tap"));
    args.insert(QStringLiteral("id"), netdevId);
    args.insert(QStringLiteral("ifname"), ifname);
    return sendCommand(QStringLiteral("netdev_add"), args);
}

int QmpClient::netdevAddSocketMcast(const QString& netdevId, int port) {
    QJsonObject args;
    args.insert(QStringLiteral("type"), QStringLiteral("socket"));
    args.insert(QStringLiteral("id"), netdevId);
    args.insert(QStringLiteral("mcast"), QStringLiteral("230.0.0.1:%1").arg(port));
    return sendCommand(QStringLiteral("netdev_add"), args);
}

int QmpClient::netdevDel(const QString& netdevId) {
    QJsonObject args;
    args.insert(QStringLiteral("id"), netdevId);
    return sendCommand(QStringLiteral("netdev_del"), args);
}

int QmpClient::deviceAddNic(const QString& deviceId,
                            const QString& driver,
                            const QString& netdevId,
                            const QString& macAddress) {
    QJsonObject args;
    args.insert(QStringLiteral("driver"), driver);
    args.insert(QStringLiteral("id"), deviceId);
    args.insert(QStringLiteral("netdev"), netdevId);
    if (!macAddress.isEmpty()) {
        args.insert(QStringLiteral("mac"), macAddress);
    }
    return sendCommand(QStringLiteral("device_add"), args);
}

int QmpClient::deviceDel(const QString& deviceId) {
    QJsonObject args;
    args.insert(QStringLiteral("id"), deviceId);
    return sendCommand(QStringLiteral("device_del"), args);
}

int QmpClient::queryStatus()   { return sendCommand(QStringLiteral("query-status")); }
int QmpClient::queryCpus()     { return sendCommand(QStringLiteral("query-cpus-fast")); }
int QmpClient::queryBlock()    { return sendCommand(QStringLiteral("query-block")); }
int QmpClient::pauseVm()       { return sendCommand(QStringLiteral("stop")); }
int QmpClient::resumeVm()      { return sendCommand(QStringLiteral("cont")); }
int QmpClient::resetVm()       { return sendCommand(QStringLiteral("system_reset")); }
int QmpClient::acpiShutdown()  { return sendCommand(QStringLiteral("system_powerdown")); }
int QmpClient::quitVm()        { return sendCommand(QStringLiteral("quit")); }

} // namespace qemubox
