// MIT License - see LICENSE
//
// Page about the ntdisplayemu tool for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page ntdisplayemu.html
    \title ntdisplayemu
    \ingroup tools
    \brief A bench of emulated displays, switches and LEDs, for developing Nt GPIO programs without the hardware.

    \c ntdisplayemu shows on the desktop what a small board would have on its front panel: SSD1322 OLED panels on
    SPI, HD44780 character LCDs on a PCF8574 I2C backpack or on GPIO lines, and every GPIO line a program opens.
    Inputs become switches and buttons to click, outputs LEDs that light up. Start it, then start the program with
    \c NT_GPIO_EMULATOR set to the bench's name: QGpioLine, QSpiDevice and QI2cDevice then talk to the bench
    instead of \c{/dev}.

    \badcode
    ntdisplayemu &
    NT_GPIO_EMULATOR=ntdisplayemu ./myapp
    NT_GPIO_EMULATOR=ntdisplayemu ./myguiapp -platform ssd1322:dc=gpiochip0:25:reset=gpiochip0:24
    \endcode

    The second program draws with Nt GUI on the OLED through the \c ssd1322 platform, so a widget application for
    the panel can be tried on the desktop. The \c zephyr/displays example of \l{Nt Examples} runs on it.

    \section1 Options

    Without options the bench has one 256x64 SSD1322 on \c spidev0.0 (D/C on \c{gpiochip0:25}, reset on
    \c{gpiochip0:24}) and one 16x2 HD44780 on \c i2c-1 at address \c 0x27. Options replace that:

    \table
    \header \li Option \li Meaning
    \row \li \c{--ssd1322 <spec>} \li Adds an SSD1322: \c{spi=}, \c{dc=}, \c{reset=}, \c{size=WxH},
         \c{offset=}
    \row \li \c{--hd44780 <spec>} \li Adds an HD44780, on I2C (\c{i2c=}, \c{address=}, \c{size=CxR}) or on
         GPIO lines (\c{rs=}, \c{e=}, \c{d4=} to \c{d7=}, \c{size=CxR})
    \row \li \c{--switch <line>} \li Declares an input line, \c NAME or \c{NAME=label}
    \row \li \c{--button <line>} \li Declares a push button, \c NAME or \c{NAME=label}; \c{,high} makes it
         pull the line high instead of low
    \row \li \c{--led <line>} \li Declares an output line, \c NAME or \c{NAME=label}
    \row \li \c{--name <name>} \li The name the programs give in \c NT_GPIO_EMULATOR (default
         \c ntdisplayemu), so that several benches can run
    \endtable

    \badcode
    ntdisplayemu --ssd1322 spi=spidev1.0,dc=gpiochip0:5,reset=gpiochip0:6,size=256x64,offset=28 \
                 --hd44780 i2c=i2c-1,address=0x3f,size=20x4 \
                 --switch gpiochip0:17=PTT --led gpiochip0:16=Power \
                 --button gpiochip0:20=Up --button gpiochip0:21=Select,high
    \endcode

    The colour of each OLED panel (white, green, yellow or red) is chosen in the window, as the panel fitted to a
    board would be; neither the command line nor the program sets it.

    \sa {Nt Tools}, QGpioLine, QSpiDevice, QI2cDevice
*/
