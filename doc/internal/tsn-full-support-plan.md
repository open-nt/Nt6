# Nt Tsn: full support plan (phase 3)

Status: phase 3 implemented on `feature/nt-tsn-full` (see the table at the end). Phases 1 (Linux) and 2 (Zephyr)
are on `main` since 6.2.3.

## What Nt Tsn had after phase 2

| Area | Standard | Linux | Zephyr |
|---|---|---|---|
| Network time (read a PTP clock, sleep to it) | 802.1AS (consumer) | `CLOCK_TAI` kept by ptp4l/phc2sys, `/dev/ptpN` | driver PTP clock kept by Zephyr gPTP |
| Gate schedule | 802.1Qbv | `taprio` (software, txtime-assist, full offload) | `NET_REQUEST_ETHERNET_SET_QBV_PARAM` |
| Credit-based shaper | 802.1Qav | `cbs` (software or offload) | `NET_REQUEST_ETHERNET_SET_QAV_PARAM` |
| Launch time | 802.1Qbv/i210 LaunchTime | `etf` and `SO_TXTIME` | `SO_TXTIME` on `ETHERNET_TXTIME` drivers |
| Priority map, queues | 802.1Q | `mqprio`/`taprio` map | fixed by `CONFIG_NET_TC_TX_COUNT` |
| Receive timestamps | | `SO_TIMESTAMPING` | `SO_TIMESTAMPING` |
| Configuration as JSON, validation, tc commands | | yes | yes |
| Monitor: wake latency, missed cycles, clock offset | | yes | yes |
| Planning tool | | `nttsnplanner` | (plans for both) |

## Gaps found in the review

1. **Frame preemption (802.1Qbu / 802.3br).** No way to mark traffic classes express or preemptible, nor to turn on
   the MAC merge layer (pMAC, verification, minimum fragment size). Without it a scheduled window needs a full-frame
   guard band.
2. **Queue max SDU (802.1Qbv `queueMaxSDU`).** Not settable, although taprio has it since Linux 6.3.
3. **Per-stream filtering and policing (802.1Qci, PSFP).** Nothing on ingress: no stream gates, no flow meters, no
   max-SDU filter. Linux has it as `clsact` + `flower` with the `gate` and `police` actions, which the Microchip
   LAN966x/LAN969x switches and the NXP ENETC/NETC offload.
4. **Frame replication and elimination (802.1CB, FRER).** No sequence numbering or duplicate elimination. Linux has no
   FRER in the kernel, so it belongs in user space for end stations.
5. **gPTP status (802.1AS).** Nt Tsn reads the synchronised clock but cannot tell whether it is synchronised: no port
   state, grandmaster, offset from master or `gmPresent`.
6. **Transmit timestamps.** `QTsnUdpSocket` timestamps only what it receives; measuring when a frame really left needs
   `SOF_TIMESTAMPING_TX_*` from the error queue.
7. **Configuration of bridges (802.1Qcc / YANG).** A `QTsnConfiguration` cannot be handed to a TSN switch that is
   configured over NETCONF/RESTCONF with the IEEE YANG modules (`ieee802-dot1q-sched-bridge`,
   `ieee802-dot1q-preemption-bridge`, `ieee802-dot1q-psfp-bridge`).
8. **Backends.** A Microchip TSN switch (part not yet chosen) and the Jetson AGX Orin `nvethernet` TSN ioctl.
9. **Layer-2 streams.** Only UDP sockets; IEEE 1722 and other raw Ethernet streams need an `AF_PACKET` socket.

## Plan

| # | Feature | API | Linux | Zephyr | Tests (no hardware) |
|---|---|---|---|---|---|
| 1 | Frame preemption | `QTsnConfiguration::FramePreemption`, `setFramePreemption()`, `QTsnInterface::FramePreemption` capability, `QTsnInterface::preemptionStatus()` | `fp` in taprio/mqprio tc entries; MAC merge with ethtool netlink `ETHTOOL_MSG_MM_SET` | `NET_REQUEST_ETHERNET_SET_QBU_PARAM` with `CONFIG_NET_QBU` | netlink message layout, tc/ethtool commands, JSON, validation |
| 2 | Queue max SDU | `QTsnConfiguration::setMaxSdu()` | `TCA_TAPRIO_TC_ENTRY_MAX_SDU` | refused if set (no driver API) | netlink layout, commands, JSON, validation |
| 3 | PSFP | `QTsnStreamFilter` (match, stream gate, flow meter, max SDU), `QTsnConfiguration::setStreamFilters()` | `clsact` + `flower` filters with `gate` and `police` actions over rtnetlink | refused with a clear error (no Zephyr API) | netlink layout, commands, JSON, validation |
| 4 | FRER | `QTsnSequenceRecovery` (vector and match recovery algorithms, 802.1CB 7.4.3), `QTsnRedundantUdpSocket` | user space over two or more interfaces | same code | algorithm cases; two paths on loopback with loss and duplicates |
| 5 | gPTP status | `QTsnTimeSync` (port state, grandmaster, offset, rate ratio, `gmPresent`), `QTsnMonitor::timeSync*` signals | ptp4l management over its Unix socket (`TIME_STATUS_NP`, `PORT_DATA_SET`, `PARENT_DATA_SET`) | `gptp_event_capture()` and the port data of Zephyr gPTP | a fake ptp4l on a Unix socket |
| 6 | Transmit timestamps | `QTsnUdpSocket::SoftwareTransmitTimestamps`/`HardwareTransmitTimestamps`, `takeTransmitTimestamps()` | `SOF_TIMESTAMPING_TX_*` with `OPT_ID` from the error queue | not offered (`UnsupportedError`) | software transmit timestamps on loopback |
| 7 | YANG | `QTsnConfiguration::toYang()` / `fromYang()` (RFC 7951 JSON) | platform independent | platform independent | round trip, known instance data |
| 8 | Backends | | Microchip LAN966x/LAN969x and NXP NETC through switchdev: features 1-3 already map onto them | i.MX RT1180/i.MX 95 Qbu with `CONFIG_NET_QBU` | (hardware) |
| 9 | Layer-2 socket | later | | | |

### Not in this phase, and why

- **NETCONF/RESTCONF transport.** Done since, outside this plan: Nt Restconf (`QRestconfClient`) and Nt Netconf
  (`QNetconfClient`) send the instance data of feature 7. Both were tried against a virtual switch
  (2026-12-29), not yet with a TSN schedule or a hardware switch.
- **Jetson AGX Orin backend.** The `nvethernet` TSN ioctl is private and needs the board to verify; the schedule keeps
  running in software there, as documented.
- **Layer-2 socket (`AF_PACKET`).** Useful for IEEE 1722; not needed by the current UDP streams.
- **Stream reservation (802.1Qat MSRP / 802.1Qcc UNI).** Admission is done offline by `validate()` and
  `nttsnplanner`; a dynamic reservation protocol has no user in the targets yet.

## Hardware-only checks

These cannot be verified without the boards and are marked as such in the pull request:

- MAC merge on a NIC (Intel i225/i226 have none; NXP ENETC, Microchip LAN966x and TI am65-cpsw do).
- PSFP offload (`skip_sw`) on LAN966x/LAN969x and NXP ENETC/NETC.
- gPTP status against a running ptp4l with a real grandmaster.
- Hardware transmit timestamps.
- Every Zephyr path (`CONFIG_NET_QBU`, gPTP status): this repository's CI does not build Zephyr; build
  `zephyr/qemu` and `zephyr/hello` of nt6-examples with west.

## Status

| # | Feature | State | Notes |
|---|---|---|---|
| 1 | Frame preemption | done | Linux: tc `fp` and ethtool MAC merge; Zephyr: `ETHERNET_QBU` (not compiled here) |
| 2 | Queue max SDU | done | Linux: taprio `max-sdu`; Zephyr refuses |
| 3 | PSFP | done | Linux: `clsact`/`flower`/`gate`/`police`; Zephyr refuses |
| 4 | FRER | done | `QTsnSequenceRecovery`, `QTsnRedundantUdpSocket` (6-byte R-tag-like header in the UDP payload) |
| 5 | gPTP status | done | ptp4l management (`CURRENT/PORT/PARENT_DATA_SET`, `TIME_STATUS_NP`); Zephyr `gptp_event_capture()` |
| 6 | Transmit timestamps | done | Linux only; Zephyr refuses with `UnsupportedError` |
| 7 | YANG | done | `ieee802-dot1q-bridge` traffic class table and selection algorithms, `ieee802-dot1q-sched-bridge`, `ieee802-dot1q-preemption-bridge` (802.1Qcw-2023). PSFP (`ieee802-dot1q-psfp-bridge`, which needs 802.1CB stream identification), CBS slopes and MAC merge settings are not in the export |
| 8 | Backends | covered by 1-3 for switchdev parts | Jetson deferred |
| 9 | Layer-2 socket | deferred | |
