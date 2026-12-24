// MIT License - see LICENSE
#pragma once

#include <QtGui/qpainter.h>

#include <utility>

class QPainterStateGuard {
public:
    /*!
        \enum QPainterStateGuard::InitialState

        This enum tells whether the guard saves the state of the painter when it is made.

        \value Save It saves the state.
        \value NoSave It does not.
    */
    enum class InitialState : quint8 { Save, NoSave };

    /*!
        Constructs a guard for \a painter that saves its state if \a state is InitialState::Save.
    */
    explicit QPainterStateGuard(QPainter *painter, InitialState state = InitialState::Save) : m_painter(painter) {
        if (state == InitialState::Save)
            save();
    }
    /*!
        Constructs a guard that takes the saves of \a other.
    */
    QPainterStateGuard(QPainterStateGuard &&other) noexcept
        : m_painter(std::exchange(other.m_painter, nullptr)), m_level(std::exchange(other.m_level, 0)) {}
    /*!
        Restores every state that the guard saved, then makes it take the saves of \a other.
    */
    QPainterStateGuard &operator=(QPainterStateGuard &&other) noexcept {
        QPainterStateGuard moved(std::move(other));
        swap(moved);
        return *this;
    }
    QPainterStateGuard(const QPainterStateGuard &) = delete;
    QPainterStateGuard &operator=(const QPainterStateGuard &) = delete;
    /*!
        Restores every state of the painter that the guard saved.
    */
    ~QPainterStateGuard() {
        while (m_level > 0)
            restore();
    }

    /*! Swaps this guard with \a other. */
    void swap(QPainterStateGuard &other) noexcept {
        std::swap(m_painter, other.m_painter);
        std::swap(m_level, other.m_level);
    }
    /*! Saves the state of the painter. */
    void save() {
        if (!m_painter)
            return;
        m_painter->save();
        ++m_level;
    }
    /*! Restores the state that the guard saved last; does nothing if it saved none. */
    void restore() {
        if (!m_painter || m_level == 0)
            return;
        m_painter->restore();
        --m_level;
    }

private:
    QPainter *m_painter;
    int m_level = 0;
};
