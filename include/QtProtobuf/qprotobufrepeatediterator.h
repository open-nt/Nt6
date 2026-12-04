// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtProtobuf/qprotobufmessage.h>

#include <memory>
#include <optional>
#include <type_traits>

class QProtobufRepeatedIterator {
public:
    constexpr QProtobufRepeatedIterator() noexcept = default;
    QProtobufRepeatedIterator(QProtobufRepeatedIterator &&other) noexcept;
    QProtobufRepeatedIterator &operator=(QProtobufRepeatedIterator &&other) noexcept;
    QProtobufRepeatedIterator(const QProtobufRepeatedIterator &) = delete;
    QProtobufRepeatedIterator &operator=(const QProtobufRepeatedIterator &) = delete;
    ~QProtobufRepeatedIterator() noexcept;

    bool isValid() const noexcept;
    bool hasNext() const noexcept;
    QProtobufMessage *next();
    QProtobufMessage *addNext();
    void push();

    template <typename T> static QProtobufRepeatedIterator fromList(QList<T> *list) {
        static_assert(std::is_base_of_v<QProtobufMessage, T>, "a list of generated messages");
        QProtobufRepeatedIterator it;
        if (list)
            it.m_list.reset(new List<T>(list));
        return it;
    }

private:
    struct Interface {
        virtual ~Interface() = default;
        virtual qsizetype size() const = 0;
        virtual QProtobufMessage *at(qsizetype index) = 0;
        virtual QProtobufMessage *makePending() = 0;
        virtual void pushPending() = 0;
    };
    template <typename T> struct List final : Interface {
        explicit List(QList<T> *target) : list(target) {}
        qsizetype size() const override { return list->size(); }
        QProtobufMessage *at(qsizetype index) override { return &(*list)[index]; }
        QProtobufMessage *makePending() override {
            pending.emplace();
            return &*pending;
        }
        void pushPending() override {
            if (pending) {
                list->append(std::move(*pending));
                pending.reset();
            }
        }
        QList<T> *list;
        std::optional<T> pending;
    };

    std::unique_ptr<Interface> m_list;
    qsizetype m_index = 0;
};
