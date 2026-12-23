// MIT License - see LICENSE
#include "qbluetoothbackend_p.h"

// Platforms without Bluetooth Low Energy in Nt: the public classes report UnsupportedPlatformError.
namespace QtBluetoothPrivate {

std::unique_ptr<ScanBackend> createScanBackend(ScanBackend::Listener *) { return nullptr; }

std::unique_ptr<CentralBackend> createCentralBackend(const QBluetoothDeviceInfo &, CentralBackend::Listener *) {
    return nullptr;
}

std::unique_ptr<PeripheralBackend> createPeripheralBackend(const QBluetoothAddress &, PeripheralBackend::Listener *) {
    return nullptr;
}

QBluetoothDeviceDiscoveryAgent::DiscoveryMethods supportedDiscoveryMethods() {
    return QBluetoothDeviceDiscoveryAgent::NoMethod;
}

} // namespace QtBluetoothPrivate
