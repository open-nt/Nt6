// MIT License - see LICENSE
#include <QtVirtualKeyboard/qvirtualkeyboardabstractinputmethod.h>
#include <QtVirtualKeyboard/qvirtualkeyboardselectionlistmodel.h>

#include <algorithm>

/*!
    \class QVirtualKeyboardSelectionListModel
    \inmodule NtVirtualKeyboard
    \since 6.0
    \brief The QVirtualKeyboardSelectionListModel class is a list model of the words that an input method offers.

    The model reads its items from a selection list of an input method, its data source. The keyboard shows the
    word candidates of QVirtualKeyboardInputEngine::wordCandidateListModel() over its keys, and selectItem() gives
    the word that the user taps back to the input method.
*/

/*!
    \enum QVirtualKeyboardSelectionListModel::Type

    The kind of a selection list.

    \value WordCandidateList The words that the input method offers for the text that it composes.
*/

/*!
    \enum QVirtualKeyboardSelectionListModel::Role

    The data of an item.

    \value Display The text of the item.
    \value WordCompletionLength The number of characters that the item adds to the text that is composed.
    \value Dictionary The QVirtualKeyboardSelectionListModel::DictionaryType of the dictionary the item comes from.
    \value CanRemoveSuggestion Whether removeItem() can take the item out of its dictionary.
*/

/*!
    \enum QVirtualKeyboardSelectionListModel::DictionaryType

    The dictionary that an item comes from.

    \value Default The dictionary of the input method.
    \value User The dictionary of the words that the user typed.
*/

/*!
    Constructs an empty model with the given \a parent.
*/
QVirtualKeyboardSelectionListModel::QVirtualKeyboardSelectionListModel(QObject *parent) : QAbstractListModel(parent) {}

/*!
    Destroys the model.
*/
QVirtualKeyboardSelectionListModel::~QVirtualKeyboardSelectionListModel() = default;

/*!
    Makes the model read the selection list \a type of \a dataSource; \c nullptr makes it empty.
*/
void QVirtualKeyboardSelectionListModel::setDataSource(QVirtualKeyboardAbstractInputMethod *dataSource, Type type) {
    if (m_changed)
        QObject::disconnect(m_changed);
    if (m_activeChanged)
        QObject::disconnect(m_activeChanged);
    m_changed = {};
    m_activeChanged = {};
    m_source = dataSource;
    m_type = type;
    if (dataSource) {
        m_changed = connect(dataSource, &QVirtualKeyboardAbstractInputMethod::selectionListChanged, this,
                            [this](Type changed) { sourceChanged(changed); });
        m_activeChanged = connect(dataSource, &QVirtualKeyboardAbstractInputMethod::selectionListActiveItemChanged,
                                  this, [this](Type changed, int index) { sourceActiveItemChanged(changed, index); });
    }
    sourceChanged(type);
}

/*!
    Returns the input method that the model reads, or \c nullptr.
*/
QVirtualKeyboardAbstractInputMethod *QVirtualKeyboardSelectionListModel::dataSource() const { return m_source.data(); }

/*!
    Returns the number of items.
*/
int QVirtualKeyboardSelectionListModel::count() const { return m_count; }

/*!
    Returns the number of items; \a parent must be the root.
*/
int QVirtualKeyboardSelectionListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_count;
}

/*!
    Returns the data for \a role of the item at \a index; the roles are those of
    QVirtualKeyboardSelectionListModel::Role.
*/
QVariant QVirtualKeyboardSelectionListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_count)
        return {};
    return dataAt(index.row(), static_cast<Role>(role));
}

/*!
    Returns the names of the roles: \c display, \c wordCompletionLength, \c dictionaryType and
    \c canRemoveSuggestion.
*/
QHash<int, QByteArray> QVirtualKeyboardSelectionListModel::roleNames() const {
    return {{static_cast<int>(Role::Display), QByteArrayLiteral("display")},
            {static_cast<int>(Role::WordCompletionLength), QByteArrayLiteral("wordCompletionLength")},
            {static_cast<int>(Role::Dictionary), QByteArrayLiteral("dictionaryType")},
            {static_cast<int>(Role::CanRemoveSuggestion), QByteArrayLiteral("canRemoveSuggestion")}};
}

/*!
    Gives the item at \a index to the input method as the one that the user selected.
*/
void QVirtualKeyboardSelectionListModel::selectItem(int index) {
    if (index < 0 || index >= m_count || !m_source)
        return;
    emit itemSelected(index);
    m_source->selectionListItemSelected(m_type, index);
}

/*!
    Asks the input method to take the item at \a index out of its dictionary.
*/
void QVirtualKeyboardSelectionListModel::removeItem(int index) {
    if (index < 0 || index >= m_count || !m_source)
        return;
    m_source->selectionListRemoveItem(m_type, index);
}

/*!
    Returns the data for \a role of the item at \a index.
*/
QVariant QVirtualKeyboardSelectionListModel::dataAt(int index, Role role) const {
    if (index < 0 || index >= m_count || !m_source)
        return {};
    return m_source->selectionListData(m_type, role, index);
}

void QVirtualKeyboardSelectionListModel::sourceChanged(Type type) {
    if (type != m_type)
        return;
    const int count = m_source ? std::max(0, m_source->selectionListItemCount(m_type)) : 0;
    beginResetModel();
    const bool countChange = count != m_count;
    m_count = count;
    endResetModel();
    if (countChange)
        emit countChanged();
}

void QVirtualKeyboardSelectionListModel::sourceActiveItemChanged(Type type, int index) {
    if (type == m_type)
        emit activeItemChanged(index);
}
