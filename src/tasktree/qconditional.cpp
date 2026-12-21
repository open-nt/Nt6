// MIT License - see LICENSE
#include <QtTaskTree/qconditional.h>

namespace QtTaskTree {

// The branches from the last to the first: each is the "else" of the one before it.
Group ThenItem::build(const Branches &branches, const GroupItems &otherwise) {
    GroupItems rest = otherwise;
    for (qsizetype i = branches.size() - 1; i >= 0; --i) {
        const auto &[condition, body] = branches.at(i);
        const Storage<bool> taken(false);
        const auto onCondition = [taken] { *taken = true; };
        const auto onRest = [taken] { return *taken ? SetupResult::StopWithError : SetupResult::Continue; };
        rest = {Group{taken, stopOnSuccess,
                      Group{Group{condition, onGroupDone(onCondition, CallDoneFlag::OnSuccess)}, Group(body)},
                      Group{onGroupSetup(onRest), Group(rest)}}};
    }
    return Group(rest);
}

ThenItem::ThenItem(const Branches &branches) : Group(build(branches, {})), m_branches(branches) {}

ThenItem::ThenItem(const If &ifItem, const Then &thenItem)
    : ThenItem(Branches{{ifItem.m_condition, thenItem.m_children}}) {}

ThenItem::ThenItem(const ElseIfItem &elseIfItem, const Then &thenItem)
    : ThenItem(elseIfItem.m_branches + Branches{{elseIfItem.m_condition, thenItem.m_children}}) {}

Group ThenItem::withElse(const Else &elseItem) const { return build(m_branches, elseItem.m_children); }

} // namespace QtTaskTree
