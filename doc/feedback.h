// MIT License - see LICENSE
//
// Overview page about Nt Feedback for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page nt-feedback.html
    \title Using Nt Feedback
    \ingroup guides
    \brief Tactile feedback: making a phone vibrate when the user presses something.

    Nt Feedback has the haptics of Qt Feedback, a module of Qt 5: QFeedbackEffect, QFeedbackHapticsEffect and
    QFeedbackActuator. Link with \c Nt::Feedback (or \c Qt6::Feedback) and include \c{<QtFeedback>}.

    \section1 Feedback for a press

    The system has short effects of its own for what the user does. Playing one takes one call and no object:

    \code
    connect(button, &QPushButton::pressed, [] { QFeedbackEffect::playThemeEffect(QFeedbackEffect::Press); });
    \endcode

    \c PressWeak is lighter (a key of a keyboard), \c PressStrong heavier (a long press), and
    \c DragCrossBoundary suits the steps of a slider. playThemeEffect() returns \c false, and does nothing, where the
    system cannot play the effect, so the call can stay in code that also runs on a desktop.

    \section1 A vibration of your own

    QFeedbackHapticsEffect vibrates for a time at an intensity:

    \code
    auto *alert = new QFeedbackHapticsEffect(this);
    alert->setDuration(600);
    alert->setIntensity(1.0);
    connect(alert, &QFeedbackEffect::stateChanged, [alert] {
        if (alert->state() == QFeedbackEffect::Stopped)
            qInfo() << "done";
    });
    alert->start();
    \endcode

    A duration of QFeedbackEffect::Infinite vibrates until stop(). pause() stops the vibration and start() then
    plays what was left. With setPeriod() the device pulses instead of vibrating without a break, which is how an
    alarm is told from a press: a period of 600 milliseconds is 300 on and 300 off.

    \section1 Actuators

    QFeedbackActuator::actuators() lists what the device can vibrate with; the list is empty on a device that has
    nothing. An actuator that the application disabled with setEnabled() plays no QFeedbackHapticsEffect, which is a
    simple way to give the user a setting for vibration.

    \section1 Platforms

    \table
    \header \li Platform \li Actuators \li Theme effects
    \row \li Android \li The vibrator of the device \li The predefined effects of Android 10 and later; short
         vibrations before
    \row \li Linux, Windows, macOS \li None yet \li None
    \endtable

    On Android the application needs the permission \c android.permission.VIBRATE, which the system grants without
    asking the user:

    \code
    nt_android_add_apk(myapp PACKAGE org.example.myapp PERMISSIONS VIBRATE)
    \endcode

    Theme effects are played as touch feedback, so a user who turned touch feedback off in the system's settings
    does not feel them. A QFeedbackHapticsEffect is not touch feedback and is played in any case, except in the
    modes in which the system silences all vibration.
*/
