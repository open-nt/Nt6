// MIT License - see LICENSE
#pragma once

#include <qul/global.h>
#include <qul/rootitem.h>

#include <cstddef>
#include <cstdint>

namespace Qul {

namespace Platform {
class PlatformContext;
}

/*!
    \class Qul::ApplicationConfiguration
    \brief How an Application uses the platform, given when it is constructed.

    \differences
    Nt has a subset of the settings of Qt for MCUs. It stores textCacheSize() but does not read it.
    \enddifferences

    \sa Qul::Application
*/
struct ApplicationConfiguration {
    /*! Constructs a configuration with no text cache, on the first screen. */
    ApplicationConfiguration() = default;
    /*!
        Returns the size of the cache of decoded and transformed glyphs, in bytes; 0, the default, for none.

        \sa setTextCacheSize()
    */
    std::size_t textCacheSize() const { return m_textCacheSize; }
    /*! Sets the size of the glyph cache to \a size bytes. */
    void setTextCacheSize(std::size_t size) { m_textCacheSize = size; }
    /*!
        Returns the index of the screen to show the root item on, among the screens of the platform. The default
        is 0.

        \sa setScreenIndex()
    */
    int screenIndex() const { return m_screenIndex; }
    /*! Sets the index of the screen to show the root item on to \a index. An index out of range means screen 0. */
    void setScreenIndex(int index) { m_screenIndex = index; }

private:
    std::size_t m_textCacheSize = 0;
    int m_screenIndex = 0;
};

/*!
    \class Qul::ApplicationSettings
    \brief Settings of an Application that may change while it runs.

    Application::settings() returns them.

    \differences
    Nt stores maximumUpdateInterval but its engine does not read it.
    \enddifferences
*/
struct ApplicationSettings {
    /*! The longest the engine waits between two updates, in milliseconds, when nothing else wakes it. */
    int maximumUpdateInterval = 1000;
};

/*!
    \class Qul::Application
    \brief Runs the engine, which shows the root item on the screen and updates it.

    A program sets up the platform, makes one Application, gives it the root item of a document that
    \c ntqmltocpp compiled, and runs it:

    \code
    #include "AppScreen.h"

    #include <qul/application.h>
    #include <qul/qul.h>

    int main()
    {
        Qul::initHardware();
        Qul::initPlatform();
        static Qul::Application app;
        static AppScreen screen;
        app.setRootItem(&screen);
        app.exec();
        return 0;
    }
    \endcode

    A program with an event loop of its own calls update() instead of exec().

    \differences
    On the headless platform, which Qt for MCUs does not have, exec() returns once nothing is pending.
    \enddifferences

    \sa Qul::ApplicationConfiguration, Qul::RootItem
*/
class Application {
public:
    /*! Constructs the application with the default ApplicationConfiguration. */
    Application();
    /*!
        Constructs the application with the configuration \a config. It becomes instance(), and the engine starts
        on the screen that \a config names, switching on its display.
    */
    explicit Application(const ApplicationConfiguration &config);
    /*! Destroys the application; instance() becomes null. */
    ~Application();
    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;

    /*!
        Shows \a root on the screen. A root item whose width or height is not set, and not bound, is given the
        size of the screen. The root item must outlive the application.
    */
    void setRootItem(RootItem *root);
    /*!
        Runs the engine in the platform's main loop, Platform::PlatformContext::exec(). It returns only on
        platforms whose loop can end.

        \sa update()
    */
    void exec();
    /*!
        Updates the engine once if an update is due: events, timers, animations, then the frame. Returns the time,
        in milliseconds of the platform's clock, at which it wants to be updated again; \c UINT64_MAX when nothing
        is pending.
    */
    uint64_t update();

    /*! Returns the settings of the application, which may be changed while it runs. */
    ApplicationSettings &settings();

    /*! Returns the application that exists, or null if there is none. */
    static Application *instance();

private:
    ApplicationConfiguration m_config;
    ApplicationSettings m_settings;
};

} // namespace Qul
