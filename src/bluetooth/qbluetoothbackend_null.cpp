// MIT License - see LICENSE
#include "qbluetoothbackend_p.h"

// Platforms without Bluetooth in Nt: the public classes report that the platform is not supported.
namespace QtBluetoothPrivate {

std::unique_ptr<ScanBackend> createScanBackend(ScanBackend::Listener *) { return nullptr; }

std::unique_ptr<CentralBackend> createCentralBackend(const QBluetoothDeviceInfo &, CentralBackend::Listener *) {
    return nullptr;
}

std::unique_ptr<SocketBackend> createSocketBackend(SocketBackend::Listener *) { return nullptr; }

QBluetoothDeviceDiscoveryAgent::DiscoveryMethods supportedDiscoveryMethods() {
    return QBluetoothDeviceDiscoveryAgent::NoMethod;
}

} // namespace QtBluetoothPrivate
