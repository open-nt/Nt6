// MIT License - see LICENSE
//
// Zephyr: PTP clock devices (gPTP keeps them in step with the network), the Ethernet management requests that hand
// 802.1Qbv schedules, 802.1Qav shapers and launch-time queues to the driver, and the socket options of the Zephyr
// network stack. Zephyr has no qdiscs: what the driver does not offload cannot be installed.
#include "qtsnplatform_p.h"
#include "qnetworkinterface_zephyr_p.h"

#include <QtTsn/qtsnconfiguration.h>

#include <zephyr/kernel.h>
#include <zephyr/net/ethernet.h>
#include <zephyr/net/ethernet_mgmt.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_l2.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/ptp_time.h>
#include <zephyr/net/socket.h>
#if defined(CONFIG_PTP_CLOCK)
#include <zephyr/drivers/ptp_clock.h>
#endif
#if defined(CONFIG_NET_GPTP)
#include <zephyr/net/gptp.h>
// The data sets of the gPTP domain, as Zephyr's gPTP sample and net shell read them (subsys/net/l2 is on the include
// path whenever gPTP is built).
// gptp_data_set.h uses the message types without including their header.
#include "ethernet/gptp/gptp_messages.h"
#include "ethernet/gptp/gptp_data_set.h"
#endif

#include <cerrno>
#include <cstring>
#include <ctime>
#include <sys/socket.h>

QTsnClockData::~QTsnClockData() = default;

namespace QtTsnPrivate {

namespace {

constexpr int RealTimeClock = 0; // the kernel's real-time clock: no PTP clock on the board
constexpr int PtpClock = 1;      // a PTP clock device

const struct device *deviceOf(const QTsnClockData &clock) { return static_cast<const struct device *>(clock.handle); }

struct net_if *interfaceByName(const QString &name, QtPrivate::ZephyrInterface *found = nullptr) {
    const QByteArray wanted = name.toUtf8();
    for (const QtPrivate::ZephyrInterface &i : QtPrivate::zephyrInterfaces()) {
        if (i.name == wanted.constData()) {
            if (found)
                *found = i;
            return net_if_get_by_index(i.index);
        }
    }
    return nullptr;
}

bool isEthernet(struct net_if *iface) {
#if defined(CONFIG_NET_L2_ETHERNET)
    return net_if_l2(iface) == &NET_L2_GET_NAME(ETHERNET);
#else
    ARG_UNUSED(iface);
    return false;
#endif
}

const struct device *ptpClockOf(struct net_if *iface) {
#if defined(CONFIG_PTP_CLOCK)
    return isEthernet(iface) ? net_eth_get_ptp_clock(iface) : nullptr;
#else
    ARG_UNUSED(iface);
    return nullptr;
#endif
}

void findFirstPtpClock(struct net_if *iface, void *userData) {
    auto **clock = static_cast<const struct device **>(userData);
    if (!*clock)
        *clock = ptpClockOf(iface);
}

enum ethernet_hw_caps capabilitiesOf(struct net_if *iface) {
#if defined(CONFIG_NET_L2_ETHERNET)
    if (isEthernet(iface))
        return net_eth_get_hw_capabilities(iface);
#endif
    ARG_UNUSED(iface);
    return static_cast<enum ethernet_hw_caps>(0);
}

QString errnoText(int code) { return QString::fromLocal8Bit(std::strerror(code)); }

#if defined(CONFIG_NET_L2_ETHERNET_MGMT)
// net_mgmt() pastes the name of the request into the function it calls, so each request has its own wrapper.
int setQbv(struct net_if *iface, struct ethernet_req_params *params) {
    return net_mgmt(NET_REQUEST_ETHERNET_SET_QBV_PARAM, iface, params, sizeof *params);
}

int setQav(struct net_if *iface, struct ethernet_req_params *params) {
    return net_mgmt(NET_REQUEST_ETHERNET_SET_QAV_PARAM, iface, params, sizeof *params);
}

int setTxTime(struct net_if *iface, struct ethernet_req_params *params) {
    return net_mgmt(NET_REQUEST_ETHERNET_SET_TXTIME_PARAM, iface, params, sizeof *params);
}

int setQbu(struct net_if *iface, struct ethernet_req_params *params) {
    return net_mgmt(NET_REQUEST_ETHERNET_SET_QBU_PARAM, iface, params, sizeof *params);
}

int getQbu(struct net_if *iface, struct ethernet_req_params *params) {
    return net_mgmt(NET_REQUEST_ETHERNET_GET_QBU_PARAM, iface, params, sizeof *params);
}
#endif

} // namespace

// --- Clocks ---------------------------------------------------------------------------------------

void initSystemClock(QTsnClockData *data) {
    const struct device *ptp = nullptr;
    net_if_foreach(&findFirstPtpClock, &ptp);
    if (ptp) {
        data->handle = ptp;
        data->clockId = PtpClock;
        data->device = QString::fromUtf8(ptp->name);
    } else {
        data->clockId = RealTimeClock;
    }
}

const QTsnClockData &systemClock() {
    static const QTsnClockData *const system = [] {
        auto *data = new QTsnClockData; // never freed: other static clocks may still read it
        initSystemClock(data);
        return data;
    }();
    return *system;
}

bool openClockDevice(const QString &device, QTsnClockData *data) {
    data->device = device;
#if defined(CONFIG_PTP_CLOCK)
    const struct device *dev = device_get_binding(device.toUtf8().constData());
    if (!dev || !device_is_ready(dev)) {
        data->error = QStringLiteral("%1: no such device, or not ready").arg(device);
        return false;
    }
    net_ptp_time t{};
    const int rc = ptp_clock_get(dev, &t);
    if (rc < 0) {
        data->error = QStringLiteral("%1 is not a PTP clock: %2").arg(device, errnoText(-rc));
        return false;
    }
    data->handle = dev;
    data->clockId = PtpClock;
    data->hardware = true;
    return true;
#else
    data->error = QStringLiteral("%1: PTP clocks need CONFIG_PTP_CLOCK").arg(device);
    return false;
#endif
}

bool openInterfaceClock(const QString &name, QTsnClockData *data) {
    struct net_if *iface = interfaceByName(name);
    if (!iface) {
        data->error = QStringLiteral("%1: no such interface").arg(name);
        return false;
    }
    const struct device *ptp = ptpClockOf(iface);
    if (!ptp) {
        data->error = QStringLiteral("%1 has no PTP hardware clock").arg(name);
        return false;
    }
    data->device = QString::fromUtf8(ptp->name);
    data->handle = ptp;
    data->clockId = PtpClock;
    data->hardware = true;
    return true;
}

qint64 readClock(const QTsnClockData &clock) {
    if (clock.clockId == RealTimeClock) {
        timespec ts{};
        if (clock_gettime(CLOCK_REALTIME, &ts) != 0)
            return -1;
        return static_cast<qint64>(ts.tv_sec) * NanosecondsPerSecond + ts.tv_nsec;
    }
#if defined(CONFIG_PTP_CLOCK)
    if (clock.clockId == PtpClock) {
        net_ptp_time t{};
        if (ptp_clock_get(deviceOf(clock), &t) < 0)
            return -1;
        return static_cast<qint64>(t.second) * NanosecondsPerSecond + static_cast<qint64>(t.nanosecond);
    }
#endif
    return -1;
}

bool sleepUntil(const QTsnClockData &clock, qint64 time) {
    // Sleep in kernel ticks until shortly before the time, allowing a tick for rounding up, then poll the clock.
    const qint64 spin = static_cast<qint64>(CONFIG_NT_TSN_SPIN_US) * 1000;
    const qint64 tick = NanosecondsPerSecond / CONFIG_SYS_CLOCK_TICKS_PER_SEC;
    for (;;) {
        const qint64 now = readClock(clock);
        if (now < 0)
            return false;
        const qint64 left = time - now;
        if (left <= 0)
            return true;
        if (left > spin + tick)
            k_sleep(K_NSEC(left - spin - tick));
    }
}

// --- Interfaces -----------------------------------------------------------------------------------

QStringList interfaceNames() {
    QStringList names;
    for (const QtPrivate::ZephyrInterface &i : QtPrivate::zephyrInterfaces())
        names.append(QString::fromStdString(i.name));
    return names;
}

bool interfaceInfo(const QString &name, InterfaceInfo *info) {
    *info = InterfaceInfo();
    QtPrivate::ZephyrInterface found;
    struct net_if *iface = interfaceByName(name, &found);
    if (!iface)
        return false;
    info->index = found.index;
    info->transmitQueues = NET_TC_TX_COUNT;
    info->receiveQueues = NET_TC_RX_COUNT;
    info->offloads = OffloadKnown;
    const unsigned caps = capabilitiesOf(iface);
#if defined(CONFIG_NET_L2_ETHERNET)
    if (caps & ETHERNET_PRIORITY_QUEUES) {
        ethernet_config config{};
        if (net_eth_get_hw_config(iface, ETHERNET_CONFIG_TYPE_PRIORITY_QUEUES_NUM, &config) == 0 &&
            config.priority_queues_num > 0)
            info->transmitQueues = config.priority_queues_num;
    }
    if (caps & ETHERNET_LINK_5000BASE)
        info->linkSpeed = 5000;
    else if (caps & ETHERNET_LINK_2500BASE)
        info->linkSpeed = 2500;
    else if (caps & ETHERNET_LINK_1000BASE)
        info->linkSpeed = 1000;
    else if (caps & ETHERNET_LINK_100BASE)
        info->linkSpeed = 100;
    else if (caps & ETHERNET_LINK_10BASE)
        info->linkSpeed = 10;
    if (caps & ETHERNET_QBV)
        info->offloads |= OffloadScheduling;
    if (caps & ETHERNET_QAV)
        info->offloads |= OffloadCreditShaping;
    if (caps & ETHERNET_TXTIME)
        info->offloads |= OffloadLaunchTime;
    if (caps & ETHERNET_QBU)
        info->offloads |= OffloadPreemption;
#endif
    if (ptpClockOf(iface)) {
        info->clockIndex = 0;
        info->transmitTimestamps = true;
        info->receiveTimestamps = true;
    }
    return true;
}

bool setHardwareTimestamping(const QString &name, bool transmit, bool receive, QString *error) {
    // Zephyr's drivers timestamp every frame once gPTP needs it; there is nothing to switch.
    struct net_if *iface = interfaceByName(name);
    if (!iface) {
        *error = QStringLiteral("%1: no such interface").arg(name);
        return false;
    }
    if ((transmit || receive) && !ptpClockOf(iface)) {
        *error = QStringLiteral("%1 has no hardware timestamps (no PTP clock)").arg(name);
        return false;
    }
    return true;
}

bool applyConfiguration(const QTsnConfiguration &c, const QString &name, const InterfaceInfo &info, QString *error) {
    struct net_if *iface = net_if_get_by_index(info.index);
    if (!iface) {
        *error = QStringLiteral("%1: no such interface").arg(name);
        return false;
    }
    if (c.offload() == QTsnConfiguration::TxTimeAssist) {
        *error = QStringLiteral("txtime-assist is not available on Zephyr; use full offload");
        return false;
    }
    if (c.trafficClassCount() > NET_TC_TX_COUNT) {
        *error = QStringLiteral("%1 traffic classes, but Zephyr was built with CONFIG_NET_TC_TX_COUNT=%2")
                     .arg(c.trafficClassCount())
                     .arg(NET_TC_TX_COUNT);
        return false;
    }
    for (int p = 0; p < 8; ++p) {
        const int built = net_tx_priority2tc(static_cast<enum net_priority>(p));
        if (c.trafficClassForPriority(p) != built) {
            *error = QStringLiteral("Zephyr maps priority %1 to traffic class %2 (CONFIG_NET_TC_TX_COUNT=%3); the "
                                    "configuration maps it to %4")
                         .arg(p)
                         .arg(built)
                         .arg(NET_TC_TX_COUNT)
                         .arg(c.trafficClassForPriority(p));
            return false;
        }
    }
    const QTsnSchedule schedule = c.schedule();
    const QList<QTsnConfiguration::QueueRange> queues = c.queues();
    if (!schedule.isEmpty() && !(info.offloads & OffloadScheduling)) {
        *error = QStringLiteral("%1 does not offload 802.1Qbv, and Zephyr has no software scheduler").arg(name);
        return false;
    }
    if (!c.launchTimes().isEmpty() && !(info.offloads & OffloadLaunchTime)) {
        *error = QStringLiteral("%1 does not offload launch times (ETHERNET_TXTIME)").arg(name);
        return false;
    }
    if (!c.creditShapers().isEmpty() && !(info.offloads & OffloadCreditShaping)) {
        *error = QStringLiteral("%1 does not offload 802.1Qav").arg(name);
        return false;
    }
    const QTsnConfiguration::FramePreemption preemption = c.framePreemption();
    if (preemption.preemptibleClasses && !(info.offloads & OffloadPreemption)) {
        *error = QStringLiteral("%1 does not offload 802.1Qbu frame preemption").arg(name);
        return false;
    }
    for (int size : c.maxSdu()) {
        if (size > 0) {
            *error = QStringLiteral("Zephyr has no per-class maximum frame size (queueMaxSDU)");
            return false;
        }
    }
    if (!c.streamFilters().isEmpty()) {
        *error = QStringLiteral("Zephyr has no 802.1Qci stream filters");
        return false;
    }
#if defined(CONFIG_NET_L2_ETHERNET_MGMT)
    auto failed = [error, &name](const char *what, int rc) {
        *error = QStringLiteral("%1: %2: %3").arg(name, QLatin1String(what), errnoText(-rc));
        return false;
    };
    if (!schedule.isEmpty()) {
        ethernet_req_params params{};
        params.qbv_param.port_id = 0;
        params.qbv_param.state = ETHERNET_QBV_STATE_TYPE_ADMIN;
        params.qbv_param.type = ETHERNET_QBV_PARAM_TYPE_TIME;
        const qint64 base = schedule.baseTime();
        const qint64 cycle = schedule.effectiveCycleTime();
        params.qbv_param.base_time.second = static_cast<uint64_t>(base / NanosecondsPerSecond);
        params.qbv_param.base_time.fract_nsecond = static_cast<uint64_t>(base % NanosecondsPerSecond) << 16;
        params.qbv_param.cycle_time.second = static_cast<uint64_t>(cycle / NanosecondsPerSecond);
        params.qbv_param.cycle_time.nanosecond = static_cast<uint32_t>(cycle % NanosecondsPerSecond);
        params.qbv_param.extension_time = static_cast<uint32_t>(schedule.cycleTimeExtension());
        int rc = setQbv(iface, &params);
        if (rc < 0)
            return failed("802.1Qbv times", rc);
        const QList<QTsnSchedule::Entry> entries = schedule.entries();
        params.qbv_param.type = ETHERNET_QBV_PARAM_TYPE_GATE_CONTROL_LIST_LEN;
        params.qbv_param.gate_control_list_len = static_cast<uint32_t>(entries.size());
        rc = setQbv(iface, &params);
        if (rc < 0)
            return failed("802.1Qbv list length", rc);
        for (qsizetype row = 0; row < entries.size(); ++row) {
            const QTsnSchedule::Entry &e = entries.at(row);
            params.qbv_param.type = ETHERNET_QBV_PARAM_TYPE_GATE_CONTROL_LIST;
            for (int tc = 0; tc < NET_TC_TX_COUNT; ++tc)
                params.qbv_param.gate_control.gate_status[tc] = (e.gateMask >> tc) & 1U;
            params.qbv_param.gate_control.operation =
                e.command == QTsnSchedule::SetAndHold      ? ETHERNET_SET_AND_HOLD_MAC_STATE
                : e.command == QTsnSchedule::SetAndRelease ? ETHERNET_SET_AND_RELEASE_MAC_STATE
                                                           : ETHERNET_SET_GATE_STATE;
            params.qbv_param.gate_control.time_interval = static_cast<uint32_t>(e.interval);
            params.qbv_param.gate_control.row = static_cast<uint16_t>(row);
            rc = setQbv(iface, &params);
            if (rc < 0)
                return failed("802.1Qbv gate control list", rc);
        }
        params.qbv_param.type = ETHERNET_QBV_PARAM_TYPE_STATUS;
        params.qbv_param.enabled = true;
        rc = setQbv(iface, &params);
        if (rc < 0)
            return failed("802.1Qbv enable", rc);
    }
    for (const QTsnConfiguration::LaunchTime &l : c.launchTimes()) {
        const QTsnConfiguration::QueueRange r = queues.value(l.trafficClass);
        for (int q = r.offset; q < r.offset + r.count; ++q) {
            ethernet_req_params params{};
            params.txtime_param.type = ETHERNET_TXTIME_PARAM_TYPE_ENABLE_QUEUES;
            params.txtime_param.queue_id = q;
            params.txtime_param.enable_txtime = true;
            const int rc = setTxTime(iface, &params);
            if (rc < 0)
                return failed("launch time", rc);
        }
    }
    const QMap<int, QTsnCreditShaper> shapers = c.creditShapers();
    for (auto it = shapers.cbegin(); it != shapers.cend(); ++it) {
        const QTsnConfiguration::QueueRange r = queues.value(it.key());
        for (int q = r.offset; q < r.offset + r.count; ++q) {
            ethernet_req_params params{};
            params.qav_param.queue_id = q;
            params.qav_param.type = ETHERNET_QAV_PARAM_TYPE_IDLE_SLOPE;
            params.qav_param.idle_slope = static_cast<unsigned int>(it.value().idleSlope() * 1000);
            int rc = setQav(iface, &params);
            if (rc < 0)
                return failed("802.1Qav idle slope", rc);
            params.qav_param.type = ETHERNET_QAV_PARAM_TYPE_STATUS;
            params.qav_param.enabled = true;
            rc = setQav(iface, &params);
            if (rc < 0)
                return failed("802.1Qav enable", rc);
        }
    }
    if (preemption.preemptibleClasses) {
        ethernet_req_params params{};
        params.qbu_param.port_id = 0;
        params.qbu_param.type = ETHERNET_QBU_PARAM_TYPE_PREEMPTION_STATUS_TABLE;
        for (int tc = 0; tc < NET_TC_TX_COUNT; ++tc)
            params.qbu_param.frame_preempt_statuses[tc] =
                c.isPreemptible(tc) ? ETHERNET_QBU_STATUS_PREEMPTABLE : ETHERNET_QBU_STATUS_EXPRESS;
        int rc = setQbu(iface, &params);
        if (rc < 0)
            return failed("802.1Qbu preemption table", rc);
        params = ethernet_req_params{};
        params.qbu_param.type = ETHERNET_QBR_PARAM_TYPE_ADDITIONAL_FRAGMENT_SIZE;
        // Zephyr counts fragments with their FCS, in steps of 64 octets; the configuration counts without it.
        params.qbu_param.additional_fragment_size = static_cast<uint8_t>((preemption.minFragmentSize + 4) / 64 - 1);
        rc = setQbu(iface, &params);
        if (rc < 0)
            return failed("802.1Qbr fragment size", rc);
        params = ethernet_req_params{};
        params.qbu_param.type = ETHERNET_QBU_PARAM_TYPE_STATUS;
        params.qbu_param.enabled = true;
        rc = setQbu(iface, &params);
        if (rc < 0)
            return failed("802.1Qbu enable", rc);
    }
    return true;
#else
    if (!schedule.isEmpty() || !c.launchTimes().isEmpty() || !c.creditShapers().isEmpty() ||
        preemption.preemptibleClasses) {
        *error = QStringLiteral("offloads need CONFIG_NET_L2_ETHERNET_MGMT");
        return false;
    }
    return true;
#endif
}

bool resetConfiguration(const QString &name, const InterfaceInfo &info, QString *error) {
    struct net_if *iface = net_if_get_by_index(info.index);
    if (!iface) {
        *error = QStringLiteral("%1: no such interface").arg(name);
        return false;
    }
#if defined(CONFIG_NET_L2_ETHERNET_MGMT)
    bool ok = true;
    auto note = [&](const char *what, int rc) {
        if (rc < 0 && ok) {
            *error = QStringLiteral("%1: %2: %3").arg(name, QLatin1String(what), errnoText(-rc));
            ok = false;
        }
    };
    if (info.offloads & OffloadScheduling) {
        ethernet_req_params params{};
        params.qbv_param.state = ETHERNET_QBV_STATE_TYPE_ADMIN;
        params.qbv_param.type = ETHERNET_QBV_PARAM_TYPE_STATUS;
        params.qbv_param.enabled = false;
        note("802.1Qbv disable", setQbv(iface, &params));
    }
    for (int q = 0; q < info.transmitQueues; ++q) {
        if (info.offloads & OffloadCreditShaping) {
            ethernet_req_params params{};
            params.qav_param.queue_id = q;
            params.qav_param.type = ETHERNET_QAV_PARAM_TYPE_STATUS;
            params.qav_param.enabled = false;
            note("802.1Qav disable", setQav(iface, &params));
        }
        if (info.offloads & OffloadLaunchTime) {
            ethernet_req_params params{};
            params.txtime_param.type = ETHERNET_TXTIME_PARAM_TYPE_ENABLE_QUEUES;
            params.txtime_param.queue_id = q;
            params.txtime_param.enable_txtime = false;
            note("launch time disable", setTxTime(iface, &params));
        }
    }
    if (info.offloads & OffloadPreemption) {
        ethernet_req_params params{};
        params.qbu_param.type = ETHERNET_QBU_PARAM_TYPE_STATUS;
        params.qbu_param.enabled = false;
        note("802.1Qbu disable", setQbu(iface, &params));
    }
    return ok;
#else
    ARG_UNUSED(error);
    return true;
#endif
}

bool resetStreamFilters(const QString &name, const InterfaceInfo &info, int chain, QString *error) {
    // Zephyr has no stream filters, so there are none to remove.
    ARG_UNUSED(name);
    ARG_UNUSED(info);
    ARG_UNUSED(chain);
    ARG_UNUSED(error);
    return true;
}

bool preemptionState(const QString &name, PreemptionState *state, QString *error) {
    *state = PreemptionState();
    struct net_if *iface = interfaceByName(name);
    if (!iface) {
        *error = QStringLiteral("%1: no such interface").arg(name);
        return false;
    }
    state->supported = (capabilitiesOf(iface) & ETHERNET_QBU) != 0;
#if defined(CONFIG_NET_L2_ETHERNET_MGMT)
    if (!state->supported)
        return true;
    ethernet_req_params params{};
    params.qbu_param.type = ETHERNET_QBU_PARAM_TYPE_STATUS;
    if (getQbu(iface, &params) == 0)
        state->enabled = params.qbu_param.enabled;
    params = ethernet_req_params{};
    params.qbu_param.type = ETHERNET_QBR_PARAM_TYPE_LINK_PARTNER_STATUS;
    const bool partner = getQbu(iface, &params) == 0 && params.qbu_param.link_partner_status;
    // Zephyr reports the partner's support, not a verification in progress.
    state->verifyStatus = !state->enabled ? 0 : partner ? 3 : 4;
    state->active = state->enabled && partner;
    params = ethernet_req_params{};
    params.qbu_param.type = ETHERNET_QBR_PARAM_TYPE_ADDITIONAL_FRAGMENT_SIZE;
    if (getQbu(iface, &params) == 0)
        state->minFragmentSize = (params.qbu_param.additional_fragment_size + 1) * 64 - 4;
#endif
    return true;
}

// --- Time synchronisation -----------------------------------------------------------------------

#if defined(CONFIG_NET_GPTP)
namespace {

quint64 clockIdentity(const uint8_t *id) {
    quint64 value = 0;
    for (int i = 0; i < GPTP_CLOCK_ID_LEN; ++i)
        value = (value << 8) | id[i];
    return value;
}

QTsnTimeSync::PortState portStateOf(enum gptp_port_state state) {
    switch (state) {
    case GPTP_PORT_INITIALIZING:
        return QTsnTimeSync::Initializing;
    case GPTP_PORT_FAULTY:
        return QTsnTimeSync::Faulty;
    case GPTP_PORT_DISABLED:
        return QTsnTimeSync::Disabled;
    case GPTP_PORT_LISTENING:
        return QTsnTimeSync::Listening;
    case GPTP_PORT_PRE_MASTER:
        return QTsnTimeSync::PreMaster;
    case GPTP_PORT_MASTER:
        return QTsnTimeSync::Master;
    case GPTP_PORT_PASSIVE:
        return QTsnTimeSync::Passive;
    case GPTP_PORT_UNCALIBRATED:
        return QTsnTimeSync::Uncalibrated;
    case GPTP_PORT_SLAVE:
        return QTsnTimeSync::Slave;
    }
    return QTsnTimeSync::UnknownState;
}

} // namespace
#endif

bool queryTimeSync(const QString &serverPath, int domain, int timeoutMs, QTsnTimeSync::Status *status, QString *error) {
    // Zephyr's gPTP runs in the network stack; there is no daemon to ask. Its data sets are read directly: the
    // parent data set names the grandmaster, the first port's role and peer delay are the port's.
    ARG_UNUSED(serverPath);
    ARG_UNUSED(domain);
    ARG_UNUSED(timeoutMs);
    *status = QTsnTimeSync::Status();
#if defined(CONFIG_NET_GPTP)
    struct gptp_domain *gptp = gptp_get_domain();
    if (!gptp) {
        *error = QStringLiteral("gPTP is not running");
        return false;
    }
    net_ptp_time ingress{};
    bool present = false;
    const bool captured = gptp_event_capture(&ingress, &present) == 0;
    status->valid = true;
    status->grandmasterPresent = present;
    const struct gptp_parent_ds &parent = gptp->parent_ds;
    status->grandmasterIdentity = clockIdentity(parent.gm_id);
    status->parentIdentity = clockIdentity(parent.port_id.clk_id);
    status->grandmasterPriority1 = parent.gm_priority1;
    status->grandmasterPriority2 = parent.gm_priority2;
    status->grandmasterClockClass = parent.gm_clk_quality.clock_class;
    status->stepsRemoved = gptp->current_ds.steps_removed;
    // Ports are numbered from 1; the first is the one Nt Tsn's interfaces use.
    struct gptp_port_ds *port = nullptr;
    struct gptp_port_param_ds *params = nullptr;
    struct gptp_port_states *states = nullptr;
    struct gptp_port_bmca_data *bmca = nullptr;
    struct net_if *iface = nullptr;
    if (gptp_get_port_data(gptp, 1, &port, &params, &states, &bmca, &iface) == 0 && port) {
        status->portState = portStateOf(gptp->global_ds.selected_role[1]);
        status->peerMeanPathDelay = static_cast<qint64>(port->neighbor_prop_delay);
        status->meanPathDelay = status->peerMeanPathDelay;
        status->rateRatio = port->neighbor_rate_ratio;
    }
    if (captured)
        status->ingressTime =
            static_cast<qint64>(ingress.second) * NanosecondsPerSecond + static_cast<qint64>(ingress.nanosecond);
    return true;
#else
    *error = QStringLiteral("Zephyr was built without gPTP (CONFIG_NET_GPTP)");
    return false;
#endif
}

// --- Sockets --------------------------------------------------------------------------------------

int setPriorityOption(int fd, int priority) {
    // Zephyr's priorities are those of enum net_priority, 0 to 7, and the option is one byte.
    if (priority < 0 || priority > 7)
        return EINVAL;
    const auto value = static_cast<uint8_t>(priority);
    return zsock_setsockopt(fd, ZSOCK_SOL_SOCKET, ZSOCK_SO_PRIORITY, &value, sizeof value) == 0 ? 0 : errno;
}

int bindToInterfaceOption(int fd, const QString &name) {
    net_ifreq request{};
    const QByteArray n = name.toUtf8();
    if (n.size() >= static_cast<qsizetype>(sizeof request.ifr_name))
        return EINVAL;
    std::memcpy(request.ifr_name, n.constData(), static_cast<std::size_t>(n.size()));
    return zsock_setsockopt(fd, ZSOCK_SOL_SOCKET, ZSOCK_SO_BINDTODEVICE, &request, sizeof request) == 0 ? 0 : errno;
}

int setLaunchTimeOption(int fd, const QTsnClockData &clock, bool deadlineMode, bool reportErrors) {
    // Zephyr takes the launch time by the interface's PTP clock, and has neither of the options. Only a driver with
    // ETHERNET_TXTIME holds a frame until its time: any other sends it at once, so the launch time would be accepted
    // and then ignored. Refuse it unless the clock is the PTP clock of an interface that offloads launch times.
    ARG_UNUSED(deadlineMode);
    ARG_UNUSED(reportErrors);
    if (clock.clockId != PtpClock)
        return ENOTSUP;
    bool offloaded = false;
    for (const QtPrivate::ZephyrInterface &i : QtPrivate::zephyrInterfaces()) {
        struct net_if *iface = net_if_get_by_index(i.index);
        if (iface && ptpClockOf(iface) == deviceOf(clock) && (capabilitiesOf(iface) & ETHERNET_TXTIME))
            offloaded = true;
    }
    if (!offloaded)
        return ENOTSUP;
    const int on = 1;
    return zsock_setsockopt(fd, ZSOCK_SOL_SOCKET, ZSOCK_SO_TXTIME, &on, sizeof on) == 0 ? 0 : errno;
}

int setTimestampingOption(int fd, bool software, bool hardware, bool transmitSoftware, bool transmitHardware) {
    // Zephyr's sockets have no error queue to return transmit timestamps on.
    if (transmitSoftware || transmitHardware)
        return ENOTSUP;
    // The driver's timestamps are the only ones; ask for them when either kind is wanted.
    const uint8_t flags = (software || hardware) ? static_cast<uint8_t>(ZSOCK_SOF_TIMESTAMPING_RX_HARDWARE) : 0;
    return zsock_setsockopt(fd, ZSOCK_SOL_SOCKET, ZSOCK_SO_TIMESTAMPING, &flags, sizeof flags) == 0 ? 0 : errno;
}

qint64 receiveTimestamp(const void *controlMessage) {
    const auto *message = static_cast<const struct net_cmsghdr *>(controlMessage);
    if (message->cmsg_level != ZSOCK_SOL_SOCKET || message->cmsg_type != ZSOCK_SO_TIMESTAMPING)
        return -1;
    net_ptp_time t{};
    std::memcpy(&t, NET_CMSG_DATA(message), sizeof t);
    if (t.second == 0 && t.nanosecond == 0)
        return -1;
    return static_cast<qint64>(t.second) * NanosecondsPerSecond + static_cast<qint64>(t.nanosecond);
}

bool readErrorQueue(int fd, ErrorQueueEntry *entry) {
    // Zephyr reports neither frames dropped for their launch time nor transmit timestamps.
    ARG_UNUSED(fd);
    ARG_UNUSED(entry);
    return false;
}

} // namespace QtTsnPrivate
