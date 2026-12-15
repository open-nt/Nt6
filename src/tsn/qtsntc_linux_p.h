// MIT License - see LICENSE
//
// The traffic-control constants and structures of <linux/pkt_cls.h> and <linux/tc_act/tc_gate.h> that the stream
// filters use. Those headers are not included: the ones of newer kernels (as on Enterprise Linux 9 and 10) declare
// tc_u32_sel with a struct group inside an anonymous union, which is not valid C++. The values are the kernel's ABI
// and do not change.
#pragma once

#include <linux/pkt_sched.h>

#include <cstdint>

namespace QtTsnPrivate::Tc {

// Actions (pkt_cls.h).
constexpr int TCA_ACT_KIND = 1;
constexpr int TCA_ACT_OPTIONS = 2;
constexpr int TC_ACT_OK = 0;
constexpr int TC_ACT_SHOT = 2;
constexpr int TC_ACT_PIPE = 3;
constexpr std::uint32_t TCA_CLS_FLAGS_SKIP_SW = 1U << 1;

// Flower classifier (pkt_cls.h).
constexpr int TCA_FLOWER_ACT = 3;
constexpr int TCA_FLOWER_KEY_ETH_TYPE = 8;
constexpr int TCA_FLOWER_KEY_IP_PROTO = 9;
constexpr int TCA_FLOWER_KEY_IPV4_DST = 12;
constexpr int TCA_FLOWER_KEY_IPV4_DST_MASK = 13;
constexpr int TCA_FLOWER_KEY_IPV6_DST = 16;
constexpr int TCA_FLOWER_KEY_IPV6_DST_MASK = 17;
constexpr int TCA_FLOWER_KEY_UDP_DST = 21;
constexpr int TCA_FLOWER_FLAGS = 22;
constexpr int TCA_FLOWER_KEY_VLAN_ID = 23;
constexpr int TCA_FLOWER_KEY_VLAN_PRIO = 24;
constexpr int TCA_FLOWER_KEY_VLAN_ETH_TYPE = 25;
constexpr int TCA_FLOWER_KEY_UDP_DST_MASK = 38;

// Police action (pkt_cls.h).
constexpr int TCA_POLICE_TBF = 1;
constexpr int TCA_POLICE_RATE = 2;
constexpr int TCA_POLICE_RESULT = 5;
constexpr int TCA_POLICE_RATE64 = 8;

struct tc_police {
    std::uint32_t index;
    int action;
    std::uint32_t limit;
    std::uint32_t burst;
    std::uint32_t mtu;
    struct tc_ratespec rate;
    struct tc_ratespec peakrate;
    int refcnt;
    int bindcnt;
    std::uint32_t capab;
};
static_assert(sizeof(tc_police) == 56, "struct tc_police is 56 bytes in the kernel's ABI");

// Gate action (tc_act/tc_gate.h).
constexpr int TCA_GATE_ONE_ENTRY = 1;
constexpr int TCA_GATE_PARMS = 2;
constexpr int TCA_GATE_PRIORITY = 4;
constexpr int TCA_GATE_ENTRY_LIST = 5;
constexpr int TCA_GATE_BASE_TIME = 6;
constexpr int TCA_GATE_CYCLE_TIME = 7;
constexpr int TCA_GATE_CYCLE_TIME_EXT = 8;
constexpr int TCA_GATE_CLOCKID = 10;
constexpr int TCA_GATE_ENTRY_INDEX = 1;
constexpr int TCA_GATE_ENTRY_GATE = 2;
constexpr int TCA_GATE_ENTRY_INTERVAL = 3;
constexpr int TCA_GATE_ENTRY_IPV = 4;
constexpr int TCA_GATE_ENTRY_MAX_OCTETS = 5;

struct tc_gate {
    std::uint32_t index;
    std::uint32_t capab;
    int action;
    int refcnt;
    int bindcnt;
};
static_assert(sizeof(tc_gate) == 20, "struct tc_gate is 20 bytes in the kernel's ABI");

} // namespace QtTsnPrivate::Tc
