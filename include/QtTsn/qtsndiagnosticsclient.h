// MIT License - see LICENSE
#pragma once

#include <QtCore/qjsonobject.h>
#include <QtNetwork/qhostaddress.h>
#include <QtTsn/qtsndiagnostics.h>
#include <QtTsn/qtsndiagnosticsserver.h>

class QTsnDiagnosticsClient {
public:
    QTsnDiagnosticsClient();

    void setServer(const QHostAddress &address, quint16 port = QTsnDiagnosticsServer::DefaultPort);
    QHostAddress serverAddress() const;
    quint16 serverPort() const;
    void setTimeout(int msecs);
    int timeout() const;

    QJsonObject request(const QJsonObject &request, int extraMsecs = 0);
    bool hello(QJsonObject *info);
    bool inspectInterface(const QString &interfaceName, QTsnDiagnostics::InterfaceReport *report,
                          int clockCheckMsecs = 1000);
    bool inspectTimeSync(QTsnDiagnostics::TimeSyncReport *report);
    bool runCycleTest(qint64 cycleTime, int cycles, QTsnDiagnostics::CycleReport *report, qint64 lateThreshold = 50000);
    bool runTalkerTest(qint64 cycleTime, int cycles, quint16 listenPort, QTsnDiagnostics::CycleReport *report,
                       QTsnDiagnostics::ArrivalReport *arrivals, int priority = -1, int payloadSize = 32);

    QString errorString() const;

private:
    QHostAddress m_address = QHostAddress(QHostAddress::LocalHost);
    quint16 m_port = QTsnDiagnosticsServer::DefaultPort;
    int m_timeout = 3000;
    int m_nextId = 1;
    QString m_errorString;
};
