// MIT License - see LICENSE
#pragma once

#include <QtTaskTree/qtasktree.h>

#include <utility>

namespace QtTaskTree {

class ElseIfItem;
class ThenItem;

/*!
    \class QtTaskTree::If
    \inmodule NtTaskTree
    \brief The If class begins a conditional element.

    The condition is a task, a group or a function. If it succeeds, the body in Then runs; otherwise the next ElseIf is
    tried, or the body in Else runs:

    \code
    const Group recipe {
        If (hasCacheTask && !isStaleTask) >> Then {
            readCacheTask
        } >> ElseIf ([] { return isOnline() ? DoneResult::Success : DoneResult::Error; }) >> Then {
            downloadTask
        } >> Else {
            QSyncTask(reportOffline),
            errorItem
        }
    };
    \endcode

    The result of the whole is the result of the body that ran.

    \differences
    If no condition succeeds and there is no Else, the element reports success. Qt does not document this case.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::Then, QtTaskTree::Else, QtTaskTree::ElseIf
*/
class If {
public:
    /*!
        Constructs the element with \a condition.
    */
    explicit If(const ExecutableItem &condition) : m_condition(condition) {}
    /*!
        Constructs the element with a condition that calls \a handler, as \c{If (QSyncTask(handler))} does.
    */
    template <typename Handler, std::enable_if_t<!std::is_base_of_v<ExecutableItem, std::decay_t<Handler>> &&
                                                     !std::is_same_v<std::decay_t<Handler>, If>,
                                                 bool> = true>
    explicit If(Handler &&handler) : m_condition(QSyncTask(std::forward<Handler>(handler))) {}

private:
    friend class ThenItem;
    ExecutableItem m_condition;
};

/*!
    \class QtTaskTree::ElseIf
    \inmodule NtTaskTree
    \brief The ElseIf class is another condition of a conditional element, for when those before it failed.

    It follows a Then and is followed by one. See If for an example.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::If
*/
class ElseIf {
public:
    /*!
        Constructs the element with \a condition.
    */
    explicit ElseIf(const ExecutableItem &condition) : m_condition(condition) {}
    /*!
        Constructs the element with a condition that calls \a handler, as \c{ElseIf (QSyncTask(handler))} does.
    */
    template <typename Handler, std::enable_if_t<!std::is_base_of_v<ExecutableItem, std::decay_t<Handler>> &&
                                                     !std::is_same_v<std::decay_t<Handler>, ElseIf>,
                                                 bool> = true>
    explicit ElseIf(Handler &&handler) : m_condition(QSyncTask(std::forward<Handler>(handler))) {}

private:
    friend class ElseIfItem;
    ExecutableItem m_condition;
};

/*!
    \class QtTaskTree::Then
    \inmodule NtTaskTree
    \brief The Then class is the body that a conditional element runs when the condition before it succeeds.

    See If for an example.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::If
*/
class Then {
public:
    /*!
        Constructs a body of \a children.
    */
    explicit Then(const GroupItems &children) : m_children(children) {}
    /*!
        \overload
    */
    explicit Then(std::initializer_list<GroupItem> children) : m_children(children) {}

private:
    friend class ThenItem;
    GroupItems m_children;
};

/*!
    \class QtTaskTree::Else
    \inmodule NtTaskTree
    \brief The Else class is the body that a conditional element runs when no condition succeeds.

    See If for an example.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::If
*/
class Else {
public:
    /*!
        Constructs a body of \a children.
    */
    explicit Else(const GroupItems &children) : m_children(children) {}
    /*!
        \overload
    */
    explicit Else(std::initializer_list<GroupItem> children) : m_children(children) {}

private:
    friend class ThenItem;
    GroupItems m_children;
};

/*!
    \internal
    A conditional element up to a Then, which can be used as it is or go on.
*/
class ThenItem : public Group {
public:
    ThenItem(const If &ifItem, const Then &thenItem);
    ThenItem(const ElseIfItem &elseIfItem, const Then &thenItem);

    Group withElse(const Else &elseItem) const;

private:
    friend class ElseIfItem;
    using Branches = QList<std::pair<ExecutableItem, GroupItems>>;
    explicit ThenItem(const Branches &branches);
    static Group build(const Branches &branches, const GroupItems &otherwise);

    Branches m_branches;
};

/*!
    \internal
    A conditional element up to an ElseIf, which needs a Then.
*/
class ElseIfItem {
public:
    ElseIfItem(const ThenItem &thenItem, const ElseIf &elseIfItem)
        : m_branches(thenItem.m_branches), m_condition(elseIfItem.m_condition) {}

private:
    friend class ThenItem;
    ThenItem::Branches m_branches;
    ExecutableItem m_condition;
};

/*!
    \internal
*/
inline ThenItem operator>>(const If &ifItem, const Then &thenItem) { return ThenItem(ifItem, thenItem); }
/*!
    \internal
*/
inline ThenItem operator>>(const ElseIfItem &elseIfItem, const Then &thenItem) {
    return ThenItem(elseIfItem, thenItem);
}
/*!
    \internal
*/
inline ElseIfItem operator>>(const ThenItem &thenItem, const ElseIf &elseIfItem) {
    return ElseIfItem(thenItem, elseIfItem);
}
/*!
    \internal
*/
inline Group operator>>(const ThenItem &thenItem, const Else &elseItem) { return thenItem.withElse(elseItem); }

} // namespace QtTaskTree
