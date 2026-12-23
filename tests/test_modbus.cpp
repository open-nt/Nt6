// MIT License - see LICENSE
//
// Nt SerialBus Modbus: PDUs and their sizes, the functions of QModbusServer, a QModbusTcpClient and QModbusTcpServer
// on the loopback, and a QModbusRtuSerialClient and QModbusRtuSerialServer on two pseudo-terminals joined by the test,
// which can damage the frames between them.
#include <QtCore>
#include <QtNetwork>
#include <QtSerialBus>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

void spinEvents(int msecs) {
    QEventLoop loop;
    QTimer::singleShot(msecs, [&] { loop.quit(); });
    loop.exec();
}

template <typename F> bool waitFor(F cond, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!cond() && timer.elapsed() < timeoutMs)
        spinEvents(2);
    return cond();
}

bool finish(QModbusReply *reply) {
    if (!reply)
        return false;
    return waitFor([reply] { return reply->isFinished(); });
}

// A server without transport whose processRequest() the tests call directly.
class TestServer : public QModbusServer {
public:
    using QModbusServer::processRequest;
    bool open() override {
        setState(ConnectedState);
        return true;
    }
    void close() override { setState(UnconnectedState); }
};

QModbusDataUnitMap standardMap() {
    QModbusDataUnitMap map;
    map.insert(QModbusDataUnit::Coils, {QModbusDataUnit::Coils, 0, 32});
    map.insert(QModbusDataUnit::DiscreteInputs, {QModbusDataUnit::DiscreteInputs, 0, 16});
    map.insert(QModbusDataUnit::InputRegisters, {QModbusDataUnit::InputRegisters, 100, 10});
    map.insert(QModbusDataUnit::HoldingRegisters, {QModbusDataUnit::HoldingRegisters, 0, 64});
    return map;
}

void testPdu() {
    QModbusRequest request(QModbusPdu::ReadHoldingRegisters, quint16(0x0102), quint16(3));
    CHECK(request.isValid() && request.data() == QByteArray::fromHex("01020003"));
    CHECK(request.size() == 5 && request.dataSize() == 4);
    quint16 start = 0;
    quint16 count = 0;
    request.decodeData(&start, &count);
    CHECK(start == 0x0102 && count == 3);
    CHECK(QModbusRequest::calculateDataSize(request) == 4);

    QModbusRequest multi(QModbusPdu::WriteMultipleRegisters, quint16(1), quint16(2), quint8(4),
                         QList<quint16>{0xaabb, 0xccdd});
    CHECK(multi.data() == QByteArray::fromHex("0001000204aabbccdd"));
    CHECK(QModbusRequest::calculateDataSize(multi) == 9);
    CHECK(QModbusRequest::calculateDataSize(
              QModbusRequest(QModbusPdu::WriteMultipleRegisters, QByteArray::fromHex("0001"))) == -1);

    QModbusResponse read(QModbusPdu::ReadCoils, QByteArray::fromHex("02ff01"));
    CHECK(QModbusResponse::calculateDataSize(read) == 3);
    CHECK(QModbusResponse::calculateDataSize(QModbusResponse(QModbusPdu::ReadFifoQueue, QByteArray::fromHex("0006"))) ==
          8);

    QModbusExceptionResponse ex(QModbusPdu::ReadCoils, QModbusPdu::IllegalDataAddress);
    CHECK(ex.isException() && ex.functionCode() == QModbusPdu::ReadCoils);
    CHECK(ex.exceptionCode() == QModbusPdu::IllegalDataAddress && ex.isValid());
    CHECK(QModbusResponse::calculateDataSize(ex) == 1);
    CHECK(!read.isException() && read.exceptionCode() == QModbusPdu::ExtendedException);
    CHECK(!QModbusPdu().isValid());

    // A private function with a size of its own.
    QModbusRequest::registerDataSizeCalculator(static_cast<QModbusPdu::FunctionCode>(0x41),
                                               [](const QModbusRequest &) { return 3; });
    CHECK(QModbusRequest::calculateDataSize(QModbusRequest(static_cast<QModbusPdu::FunctionCode>(0x41))) == 3);
    QModbusRequest::registerDataSizeCalculator(static_cast<QModbusPdu::FunctionCode>(0x41), nullptr);
    CHECK(QModbusRequest::calculateDataSize(QModbusRequest(static_cast<QModbusPdu::FunctionCode>(0x41))) == -1);

    QByteArray stream;
    QDataStream out(&stream, QIODevice::WriteOnly);
    out << ex;
    CHECK(stream == QByteArray::fromHex("8102"));

    QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, 10, 3);
    CHECK(unit.isValid() && unit.valueCount() == 3 && unit.values() == QList<quint16>({0, 0, 0}));
    unit.setValue(1, 7);
    CHECK(unit.value(1) == 7 && unit.value(9) == 0);
    CHECK(!QModbusDataUnit().isValid());
}

void testServerFunctions() {
    TestServer server;
    CHECK(server.setMap(standardMap()));
    QList<int> written;
    QObject::connect(&server, &QModbusServer::dataWritten,
                     [&](QModbusDataUnit::RegisterType, int address, int size) { written << address << size; });

    // Write and read registers.
    QModbusResponse r = server.processRequest(
        QModbusRequest(QModbusPdu::WriteMultipleRegisters, quint16(4), quint16(2), quint8(4), QList<quint16>{11, 22}));
    CHECK(!r.isException() && r.data() == QByteArray::fromHex("00040002"));
    CHECK(written == QList<int>({4, 2}));
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadHoldingRegisters, quint16(3), quint16(3)));
    CHECK(r.data() == QByteArray::fromHex("060000000b0016"));
    quint16 value = 0;
    CHECK(server.data(QModbusDataUnit::HoldingRegisters, 5, &value) && value == 22);

    // Coils, single and multiple.
    r = server.processRequest(QModbusRequest(QModbusPdu::WriteSingleCoil, quint16(2), quint16(0xff00)));
    CHECK(r.data() == QByteArray::fromHex("0002ff00"));
    r = server.processRequest(
        QModbusRequest(QModbusPdu::WriteMultipleCoils, quint16(8), quint16(10), quint8(2), QList<quint8>{0xcd, 0x01}));
    CHECK(r.data() == QByteArray::fromHex("0008000a"));
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadCoils, quint16(0), quint16(18)));
    CHECK(r.data() == QByteArray::fromHex("0304cd01"));
    r = server.processRequest(QModbusRequest(QModbusPdu::WriteSingleCoil, quint16(2), quint16(0x1234)));
    CHECK(r.isException() && r.exceptionCode() == QModbusPdu::IllegalDataValue);

    // Mask write and read/write.
    server.setData(QModbusDataUnit::HoldingRegisters, 7, 0x0012);
    r = server.processRequest(
        QModbusRequest(QModbusPdu::MaskWriteRegister, quint16(7), quint16(0x00f2), quint16(0x0025)));
    CHECK(!r.isException());
    CHECK(server.data(QModbusDataUnit::HoldingRegisters, 7, &value) && value == 0x0017);
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadWriteMultipleRegisters, quint16(20), quint16(2),
                                             quint16(20), quint16(1), quint8(2), quint16(0x0909)));
    CHECK(r.data() == QByteArray::fromHex("0409090000"));

    // Input registers start at 100; FIFO queue.
    server.setData(QModbusDataUnit(QModbusDataUnit::InputRegisters, 101, QList<quint16>{5}));
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadInputRegisters, quint16(100), quint16(2)));
    CHECK(r.data() == QByteArray::fromHex("0400000005"));
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadInputRegisters, quint16(0), quint16(1)));
    CHECK(r.exceptionCode() == QModbusPdu::IllegalDataAddress);
    server.setData(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 30, QList<quint16>{2, 0x1111, 0x2222}));
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadFifoQueue, quint16(30)));
    CHECK(r.data() == QByteArray::fromHex("0006000211112222"));

    // Serial line functions.
    r = server.processRequest(QModbusRequest(QModbusPdu::ReportServerId));
    CHECK(!r.isException() && static_cast<quint8>(r.data().at(1)) == 0x0a);
    CHECK(server.setValue(QModbusServer::ServerIdentifier, 0x33));
    CHECK(!server.setValue(QModbusServer::RunIndicatorStatus, 0x12));
    CHECK(server.value(QModbusServer::ServerIdentifier).toUInt() == 0x33);
    r = server.processRequest(QModbusRequest(QModbusPdu::Diagnostics, quint16(0), quint16(0xa537)));
    CHECK(r.data() == QByteArray::fromHex("0000a537"));
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadExceptionStatus));
    CHECK(r.data() == QByteArray::fromHex("04")); // coil 2 is on

    // Busy, illegal and private functions.
    CHECK(server.setValue(QModbusServer::DeviceBusy, 0xffff));
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadCoils, quint16(0), quint16(1)));
    CHECK(r.exceptionCode() == QModbusPdu::ServerDeviceBusy);
    CHECK(server.setValue(QModbusServer::DeviceBusy, 0));
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadFileRecord, QByteArray::fromHex("0706000100000001")));
    CHECK(r.exceptionCode() == QModbusPdu::IllegalFunction);
    r = server.processRequest(QModbusRequest(static_cast<QModbusPdu::FunctionCode>(0x41)));
    CHECK(r.exceptionCode() == QModbusPdu::IllegalFunction);
    r = server.processRequest(QModbusRequest(QModbusPdu::ReadHoldingRegisters, quint16(0), quint16(200)));
    CHECK(r.exceptionCode() == QModbusPdu::IllegalDataValue);
    CHECK(!server.setData(QModbusDataUnit::HoldingRegisters, 64, 1));
}

quint16 freePort() {
    for (int attempt = 0; attempt < 50; ++attempt) {
        const auto port =
            static_cast<quint16>(20000 + (QCoreApplication::applicationPid() * 7 + attempt * 131) % 30000);
        QTcpServer probe;
        if (probe.listen(QHostAddress(QStringLiteral("127.0.0.1")), port))
            return port;
    }
    return 0;
}

class RejectAll : public QModbusTcpConnectionObserver {
public:
    bool acceptNewConnection(QTcpSocket *) override { return false; }
};

void testTcp() {
    const quint16 port = freePort();
    CHECK(port != 0);
    QModbusTcpServer server;
    server.setMap(standardMap());
    server.setConnectionParameter(QModbusDevice::NetworkAddressParameter, QStringLiteral("127.0.0.1"));
    server.setConnectionParameter(QModbusDevice::NetworkPortParameter, port);
    CHECK(server.connectDevice());
    CHECK(server.state() == QModbusDevice::ConnectedState);

    QModbusTcpClient client;
    CHECK(client.timeout() == 1000 && client.numberOfRetries() == 3);
    CHECK(client.connectionParameter(QModbusDevice::NetworkPortParameter).toInt() == 502);
    CHECK(client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::Coils, 0, 1), 1) == nullptr);
    CHECK(client.error() == QModbusDevice::ConnectionError);
    client.setConnectionParameter(QModbusDevice::NetworkPortParameter, port);
    client.setTimeout(300);
    CHECK(client.connectDevice());
    CHECK(waitFor([&] { return client.state() == QModbusDevice::ConnectedState; }));
    CHECK(client.device() != nullptr);

    QModbusReply *reply = client.sendWriteRequest(
        QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 10, QList<quint16>{100, 200, 300}), 1);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError);
    CHECK(!reply->result().isValid()); // writes have no result
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 9, 5), 1);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError);
    CHECK(reply->result().values() == QList<quint16>({0, 100, 200, 300, 0}));
    CHECK(reply->result().startAddress() == 9 && reply->type() == QModbusReply::Common);

    reply = client.sendWriteRequest(QModbusDataUnit(QModbusDataUnit::Coils, 3, QList<quint16>{1, 0, 1, 1}), 1);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError);
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::Coils, 0, 9), 1);
    CHECK(finish(reply) && reply->result().values() == QList<quint16>({0, 0, 0, 1, 0, 1, 1, 0, 0}));
    reply = client.sendWriteRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 50, QList<quint16>{7}), 1);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError);

    reply = client.sendReadWriteRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 50, 2),
                                        QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 51, QList<quint16>{9}), 1);
    CHECK(finish(reply) && reply->result().values() == QList<quint16>({7, 9}));

    // Several requests at once, each with its transaction.
    QList<QModbusReply *> replies;
    for (int i = 0; i < 5; ++i)
        replies << client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 10 + i, 1), 1);
    for (int i = 0; i < 5; ++i)
        CHECK(finish(replies[i]) && replies[i]->result().value(0) == (i < 3 ? (i + 1) * 100 : 0));

    // An exception.
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::InputRegisters, 0, 2), 1);
    CHECK(finish(reply) && reply->error() == QModbusDevice::ProtocolError);
    CHECK(reply->rawResult().exceptionCode() == QModbusPdu::IllegalDataAddress);
    CHECK(!reply->errorString().isEmpty());

    // A raw request, and a serial line function that TCP refuses.
    reply = client.sendRawRequest(QModbusRequest(QModbusPdu::ReadHoldingRegisters, quint16(10), quint16(1)), 1);
    CHECK(finish(reply) && reply->type() == QModbusReply::Raw &&
          reply->rawResult().data() == QByteArray::fromHex("020064"));
    CHECK(reply->result().values() == QList<quint16>({100}));
    reply = client.sendRawRequest(QModbusRequest(QModbusPdu::ReportServerId), 1);
    CHECK(finish(reply) && reply->rawResult().exceptionCode() == QModbusPdu::IllegalFunction);

    // Invalid requests are refused at once.
    CHECK(client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 0, 200), 1) == nullptr);
    CHECK(client.error() == QModbusDevice::ProtocolError);
    CHECK(client.sendWriteRequest(QModbusDataUnit(QModbusDataUnit::InputRegisters, 0, QList<quint16>{1}), 1) ==
          nullptr);

    // A server that only listens answers nothing: the request times out after its retries.
    server.setValue(QModbusServer::ListenOnlyMode, true);
    client.setNumberOfRetries(1);
    QElapsedTimer elapsed;
    elapsed.start();
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::Coils, 0, 1), 1);
    CHECK(finish(reply) && reply->error() == QModbusDevice::TimeoutError);
    CHECK(elapsed.elapsed() >= 550);
    server.setValue(QModbusServer::ListenOnlyMode, false);

    // Disconnecting aborts what waits.
    server.setValue(QModbusServer::ListenOnlyMode, true);
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::Coils, 0, 1), 1);
    QPointer<QModbusReply> aborted(reply);
    client.disconnectDevice();
    CHECK(aborted && aborted->isFinished() && aborted->error() == QModbusDevice::ReplyAbortedError);
    CHECK(client.state() == QModbusDevice::UnconnectedState);
    server.setValue(QModbusServer::ListenOnlyMode, false);

    // The server reports clients that leave.
    int disconnected = 0;
    QObject::connect(&server, &QModbusTcpServer::modbusClientDisconnected, [&](QTcpSocket *) { ++disconnected; });
    CHECK(waitFor([&] { return disconnected == 1; }));

    // A connection observer can refuse clients.
    RejectAll reject;
    server.installConnectionObserver(&reject);
    QModbusTcpClient refused;
    refused.setConnectionParameter(QModbusDevice::NetworkPortParameter, port);
    refused.setTimeout(100);
    refused.setNumberOfRetries(0);
    refused.connectDevice();
    CHECK(waitFor([&] { return refused.state() != QModbusDevice::ConnectingState; }));
    if (refused.state() == QModbusDevice::ConnectedState) {
        reply = refused.sendReadRequest(QModbusDataUnit(QModbusDataUnit::Coils, 0, 1), 1);
        CHECK(finish(reply) && reply->error() != QModbusDevice::NoError);
    }
    CHECK(waitFor([&] { return refused.state() == QModbusDevice::UnconnectedState; }));
    server.installConnectionObserver(nullptr);

    // A port in use cannot be listened on twice.
    QModbusTcpServer second;
    second.setConnectionParameter(QModbusDevice::NetworkPortParameter, port);
    CHECK(!second.connectDevice() && second.error() == QModbusDevice::ConnectionError);

    server.disconnectDevice();
    CHECK(server.state() == QModbusDevice::UnconnectedState);
}

// Two pseudo-terminals whose master ends the test joins, so that the client and the server each open a slave end as
// their serial port. The bridge can damage a byte of the next frame from the server, or swallow it.
class PtyBridge {
public:
    bool open() { return makePty(&m_clientMaster, &m_clientSlave) && makePty(&m_serverMaster, &m_serverSlave); }
    ~PtyBridge() {
        if (m_clientMaster >= 0)
            ::close(m_clientMaster);
        if (m_serverMaster >= 0)
            ::close(m_serverMaster);
    }
    QString clientPort() const { return m_clientSlave; }
    QString serverPort() const { return m_serverSlave; }
    int corruptNext = 0; // damage the next frames from the server
    int swallowNext = 0; // drop the next frames from the client
    QList<QByteArray> fromClient;

    void pump() {
        QByteArray chunk = readAll(m_clientMaster);
        if (!chunk.isEmpty()) {
            fromClient.append(chunk);
            if (swallowNext > 0)
                --swallowNext;
            else
                writeAll(m_serverMaster, chunk);
        }
        chunk = readAll(m_serverMaster);
        if (!chunk.isEmpty()) {
            if (corruptNext > 0) {
                --corruptNext;
                chunk[chunk.size() - 1] = static_cast<char>(chunk.at(chunk.size() - 1) ^ 0x55);
            }
            writeAll(m_clientMaster, chunk);
        }
    }

private:
    static bool makePty(int *master, QString *slave) {
        *master = posix_openpt(O_RDWR | O_NOCTTY);
        if (*master < 0 || grantpt(*master) != 0 || unlockpt(*master) != 0)
            return false;
        const char *name = ptsname(*master);
        if (!name)
            return false;
        *slave = QString::fromLocal8Bit(name);
        const int flags = fcntl(*master, F_GETFL);
        return fcntl(*master, F_SETFL, flags | O_NONBLOCK) == 0;
    }
    static QByteArray readAll(int fd) {
        QByteArray data;
        char buf[256];
        while (true) {
            const ssize_t n = ::read(fd, buf, sizeof buf);
            if (n <= 0)
                break;
            data.append(buf, static_cast<qsizetype>(n));
        }
        return data;
    }
    static void writeAll(int fd, const QByteArray &data) {
        qsizetype done = 0;
        while (done < data.size()) {
            const ssize_t n = ::write(fd, data.constData() + done, static_cast<size_t>(data.size() - done));
            if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
                return;
            if (n > 0)
                done += n;
        }
    }

    int m_clientMaster = -1;
    int m_serverMaster = -1;
    QString m_clientSlave;
    QString m_serverSlave;
};

void testRtu() {
    PtyBridge bridge;
    if (!bridge.open()) {
        std::printf("skipped the RTU tests: no pseudo-terminals\n");
        return;
    }
    QTimer pump;
    QObject::connect(&pump, &QTimer::timeout, [&bridge] { bridge.pump(); });
    pump.start(1);

    QModbusRtuSerialServer server;
    server.setMap(standardMap());
    server.setServerAddress(17);
    server.setConnectionParameter(QModbusDevice::SerialPortNameParameter, bridge.serverPort());
    server.setConnectionParameter(QModbusDevice::SerialBaudRateParameter, 115200);
    CHECK(server.connectDevice());
    CHECK(server.interFrameDelay() == 1750);

    QModbusRtuSerialClient client;
    CHECK(client.interFrameDelay() == 2005); // 3.5 characters at 19200 baud
    client.setConnectionParameter(QModbusDevice::SerialPortNameParameter, bridge.clientPort());
    client.setConnectionParameter(QModbusDevice::SerialBaudRateParameter, 115200);
    client.setTimeout(250);
    CHECK(client.connectDevice() && client.state() == QModbusDevice::ConnectedState);
    if (client.state() != QModbusDevice::ConnectedState || server.state() != QModbusDevice::ConnectedState) {
        std::printf("RTU: %s / %s\n", qPrintable(client.errorString()), qPrintable(server.errorString()));
        return;
    }

    QModbusReply *reply = client.sendWriteRequest(
        QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 0, QList<quint16>{0x0a0b, 0x0c0d}), 17);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError);
    // The frame on the line: address 17, function 0x10, data, CRC.
    CHECK(!bridge.fromClient.isEmpty() && bridge.fromClient.first().left(2) == QByteArray::fromHex("1110"));

    // Requests queue up and go one at a time.
    QModbusReply *first = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 0, 2), 17);
    QModbusReply *second = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::Coils, 0, 4), 17);
    CHECK(finish(first) && finish(second));
    CHECK(first->result().values() == QList<quint16>({0x0a0b, 0x0c0d}));
    CHECK(second->error() == QModbusDevice::NoError && second->result().valueCount() == 4);

    // A damaged response is a CRC error; the client sends the request again and succeeds.
    bridge.corruptNext = 1;
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 1, 1), 17);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError);
    CHECK(reply->intermediateErrors().contains(QModbusDevice::IntermediateError::ResponseCrcError));
    CHECK(reply->result().value(0) == 0x0c0d);

    // Another server address gets no answer.
    client.setNumberOfRetries(0);
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 0, 1), 18);
    CHECK(finish(reply) && reply->error() == QModbusDevice::TimeoutError);

    // A broadcast is carried out without an answer.
    int writes = 0;
    QObject::connect(&server, &QModbusServer::dataWritten, [&](QModbusDataUnit::RegisterType, int, int) { ++writes; });
    reply = client.sendWriteRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 5, QList<quint16>{55}), 0);
    CHECK(reply && reply->type() == QModbusReply::Broadcast && reply->serverAddress() == 0);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError && !reply->result().isValid());
    CHECK(waitFor([&] { return writes == 1; }));
    quint16 value = 0;
    CHECK(server.data(QModbusDataUnit::HoldingRegisters, 5, &value) && value == 55);

    // An exception, and the serial line functions.
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::InputRegisters, 0, 1), 17);
    CHECK(finish(reply) && reply->error() == QModbusDevice::ProtocolError);
    reply = client.sendRawRequest(QModbusRequest(QModbusPdu::ReportServerId), 17);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError);
    CHECK(reply->rawResult().data().mid(3) == QByteArray("Nt Modbus Server"));

    // A request lost on the way is sent again.
    client.setNumberOfRetries(2);
    bridge.swallowNext = 1;
    reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::Coils, 0, 1), 17);
    CHECK(finish(reply) && reply->error() == QModbusDevice::NoError);

    client.disconnectDevice();
    server.disconnectDevice();
    CHECK(client.state() == QModbusDevice::UnconnectedState && server.state() == QModbusDevice::UnconnectedState);
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testPdu();
    testServerFunctions();
    testTcp();
    testRtu();
    if (g_failures == 0)
        std::printf("All Modbus tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
