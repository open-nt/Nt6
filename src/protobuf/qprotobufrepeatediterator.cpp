// MIT License - see LICENSE
#include <QtProtobuf/qprotobufrepeatediterator.h>

/*!
    \class QProtobufRepeatedIterator
    \inmodule NtProtobuf
    \brief The QProtobufRepeatedIterator class walks a list of messages, and adds to it, through QProtobufMessage.
    \since 6.0

    The iterator reaches the items of a repeated message field without knowing their class: next()
    returns each item in turn, and addNext() makes a new item that push() then appends.

    \code
    tutorial::AddressBook book;
    auto people = book.property("people").value<tutorial::PersonRepeated>();
    QProtobufRepeatedIterator it = QProtobufRepeatedIterator::fromList(&people);
    while (it.hasNext())
        qDebug() << it.next()->property("name");
    it.addNext()->setProperty("name", QStringLiteral("Grace"));
    it.push();
    book.setProperty("people", QVariant::fromValue(people));
    \endcode

    \differences
    The iterator is made with fromList(), which Qt does not have, over a list that property()
    returned or any QList of generated messages. It does not walk the entries of a map.
    \enddifferences

    \sa QProtobufMessage::property()
*/

/*!
    \fn QProtobufRepeatedIterator::QProtobufRepeatedIterator()

    Constructs an iterator over no list, which is not valid.

    \sa isValid()
*/

/*!
    \fn template <typename T> QProtobufRepeatedIterator QProtobufRepeatedIterator::fromList(QList<T> *list)

    Returns an iterator over \a list, a list of a generated message class, positioned before its
    first item. The list must outlive the iterator. A null \a list gives an iterator that is not
    valid.
*/

/*!
    Constructs an iterator that takes over the list and position of \a other, which is left not
    valid.
*/
QProtobufRepeatedIterator::QProtobufRepeatedIterator(QProtobufRepeatedIterator &&other) noexcept
    : m_list(std::move(other.m_list)), m_index(other.m_index) {
    other.m_index = 0;
}

/*!
    Takes over the list and position of \a other, which is left not valid, and returns a reference
    to this iterator.
*/
QProtobufRepeatedIterator &QProtobufRepeatedIterator::operator=(QProtobufRepeatedIterator &&other) noexcept {
    if (this != &other) {
        m_list = std::move(other.m_list);
        m_index = other.m_index;
        other.m_index = 0;
    }
    return *this;
}

/*!
    Destroys the iterator. An item made by addNext() that was not pushed is dropped.
*/
QProtobufRepeatedIterator::~QProtobufRepeatedIterator() noexcept = default;

/*!
    Returns \c true if the iterator is over a list; otherwise returns \c false.
*/
bool QProtobufRepeatedIterator::isValid() const noexcept { return m_list != nullptr; }

/*!
    Returns \c true if there is an item after the current position; otherwise returns \c false.

    \sa next()
*/
bool QProtobufRepeatedIterator::hasNext() const noexcept { return m_list && m_index < m_list->size(); }

/*!
    Returns the next item and moves past it, or \c nullptr if there is none.

    \sa hasNext()
*/
QProtobufMessage *QProtobufRepeatedIterator::next() {
    if (!hasNext())
        return nullptr;
    return m_list->at(m_index++);
}

/*!
    Returns a new, empty item to be filled in, which push() appends to the list; \c nullptr if
    the iterator is not valid. Calling it again before push() starts the item over.

    \sa push()
*/
QProtobufMessage *QProtobufRepeatedIterator::addNext() { return m_list ? m_list->makePending() : nullptr; }

/*!
    Appends the item that addNext() made to the list, and moves past it.

    \sa addNext()
*/
void QProtobufRepeatedIterator::push() {
    if (!m_list)
        return;
    const qsizetype before = m_list->size();
    m_list->pushPending();
    if (m_list->size() > before && m_index == before)
        m_index = m_list->size();
}
