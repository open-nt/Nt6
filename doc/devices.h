// MIT License - see LICENSE
//
// The devices Nt runs on, for the NDoc documentation: the same list as "Supported hardware" in README.md. This file
// holds only a documentation comment and is not part of the library.

/*!
    \page supported-devices.html
    \title Supported Devices
    \ingroup platforms
    \brief The boards, computers and phones Nt runs on, and what each one supports.

    Nt runs on Linux, Zephyr, Android, Windows and the web. This page lists the devices it is built and run on,
    with what works on each. Where a row names Nt Tsn, it says how \l{Using Nt Tsn}{time-sensitive networking}
    runs a gate schedule there: in software, accurate to tens of microseconds, or in the network card, accurate to
    nanoseconds.

    \section1 Linux

    \table
    \header \li Device \li What runs
    \row \li \b{Generic Linux}: x86-64 and arm64 PCs and boards
         \li All modules; audio through ALSA (and PipeWire or PulseAudio), cameras through Video4Linux2. Nt Tsn runs a
             gate schedule in software on any multi-queue network card, and in hardware on cards that offload it:
             Intel i210 (launch time, \c TxTimeAssist) and Intel i225 and i226 (the whole schedule, \c FullOffload).
    \row \li \b{NXP i.MX 95} (Cortex-A55)
         \li The arm64 packages. Nt Tsn uses gPTP and offloads \c taprio and \c cbs to the ENETC ports and the NETC
             switch (\c FullOffload). Its Cortex-M cores, under Zephyr, can run 802.1Qbv on the NETC switch's DSA
             ports (\c CONFIG_NET_QBV).
    \row \li \b{NVIDIA Jetson AGX Orin}
         \li The arm64 packages and the snap, on Ubuntu. Nt Tsn uses gPTP on the MGBE (10GbE) port with linuxptp;
             its driver sets scheduled traffic through a private ioctl rather than tc, so Nt Tsn runs the schedule in
             software.
    \endtable

    \section1 Zephyr

    \table
    \header \li Device \li What runs
    \row \li \b{NXP i.MX RT1170}: MIMXRT1170-EVKB (i.MX RT1176, revision B; \c mimxrt1170_evk/mimxrt1176/cm7)
         \li The primary embedded target. Nt GPIO (the user LEDs and button) and Nt Multimedia audio (headphones and
             a headset microphone on its WM8962, with QAudioHeadset) run on it; Nt Core and Nt Network build for it.
             Nt Tsn runs on its ENET controller with gPTP, following ptp4l or as grandmaster; on a direct link a
             1 ms cycle timer wakes within 36 us in 99.9% of cycles. The real-time thread keeps the schedule, as
             Zephyr's driver offloads none of 802.1Qbv, 802.1Qav or launch time. The \c zephyr/tsn-probe sample
             of the examples lets \l{Using Nt TSN Planner}{Nt TSN Planner} test it over the network.
    \row \li NXP MIMXRT1170-EVK (revision A; \c{mimxrt1170_evk@A/mimxrt1176/cm7})
         \li Nt Multimedia audio builds for its WM8960, untested, without QAudioHeadset.
    \row \li Arm MPS2 AN385 in QEMU (\c mps2/an385)
         \li Runs the self-checking sample, without audio.
    \endtable

    \section1 Android, Windows and the web

    \table
    \header \li Device \li What runs
    \row \li x86-64 Android emulator (Android 15; NDK r25 or r30, API 26 or newer)
         \li Qt 6 Widgets, OpenGL ES, Vulkan (in software) and multi-touch apps run.
    \row \li Motorola moto g04s (\c arm64-v8a, Mali-G57; Android 14, NDK r30)
         \li Qt 6 Widgets, OpenGL ES and Vulkan apps run and survive the background; touch, the on-screen keyboard,
             the clipboard and the QJniObject tests work.
    \row \li Windows 64-bit (a MinGW-w64 cross build from x86-64 Linux)
         \li The Core and platform tests, and Widgets programs with the Fluent style, run on Windows and under
             Wine 10.
    \endtable

    \sa {Nt on Zephyr}, {Nt on Android}, {Nt on Windows}, {Nt on the Web}, {Using Nt Tsn}, {Installing Nt}
*/
