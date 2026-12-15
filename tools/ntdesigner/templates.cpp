// MIT License - see LICENSE
#include "templates.h"

namespace {

QString dialogWithButtons(const QString &buttons, const QString &box, const QString &size) {
    return QStringLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>Dialog</class>
 <widget class="QDialog" name="Dialog">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>%1</width>
    <height>%2</height>
   </rect>
  </property>
  <property name="windowTitle">
   <string>Dialog</string>
  </property>
  <widget class="QDialogButtonBox" name="buttonBox">
   <property name="geometry">
    <rect>
     <x>%3</x>
     <y>%4</y>
     <width>%5</width>
     <height>%6</height>
    </rect>
   </property>
   <property name="orientation">
    <enum>Qt::Orientation::%7</enum>
   </property>
   <property name="standardButtons">
    <set>QDialogButtonBox::StandardButton::Cancel|QDialogButtonBox::StandardButton::Ok</set>
   </property>
  </widget>
 </widget>
 <resources/>
 <connections>
  <connection>
   <sender>buttonBox</sender>
   <signal>accepted()</signal>
   <receiver>Dialog</receiver>
   <slot>accept()</slot>
  </connection>
  <connection>
   <sender>buttonBox</sender>
   <signal>rejected()</signal>
   <receiver>Dialog</receiver>
   <slot>reject()</slot>
  </connection>
 </connections>
</ui>
)")
        .arg(size.section(QLatin1Char('x'), 0, 0), size.section(QLatin1Char('x'), 1, 1))
        .arg(box.section(QLatin1Char(','), 0, 0), box.section(QLatin1Char(','), 1, 1),
             box.section(QLatin1Char(','), 2, 2), box.section(QLatin1Char(','), 3, 3), buttons);
}

} // namespace

QString templateForClass(const QString &className) {
    // A wizard starts with two pages, as in Qt Designer.
    const QString pages = className == QLatin1String("QWizard")
                              ? QStringLiteral(R"(  <widget class="QWizardPage" name="wizardPage1">
   <property name="title">
    <string>Page 1</string>
   </property>
  </widget>
  <widget class="QWizardPage" name="wizardPage2">
   <property name="title">
    <string>Page 2</string>
   </property>
  </widget>
)")
                              : QString();
    return QStringLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>Form</class>
 <widget class="%1" name="Form">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>400</width>
    <height>300</height>
   </rect>
  </property>
  <property name="windowTitle">
   <string>Form</string>
  </property>
%2 </widget>
 <resources/>
 <connections/>
</ui>
)")
        .arg(className, pages);
}

QList<FormTemplate> formTemplates() {
    FormTemplate mainWindow{QStringLiteral("Main Window"), QStringLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>MainWindow</class>
 <widget class="QMainWindow" name="MainWindow">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>800</width>
    <height>600</height>
   </rect>
  </property>
  <property name="windowTitle">
   <string>MainWindow</string>
  </property>
  <widget class="QWidget" name="centralwidget"/>
  <widget class="QMenuBar" name="menubar">
   <property name="geometry">
    <rect>
     <x>0</x>
     <y>0</y>
     <width>800</width>
     <height>30</height>
    </rect>
   </property>
  </widget>
  <widget class="QStatusBar" name="statusbar"/>
 </widget>
 <resources/>
 <connections/>
</ui>
)")};
    // The buttons at the bottom span the dialog; those on the right are above each other.
    FormTemplate bottom{
        QStringLiteral("Dialog with Buttons Bottom"),
        dialogWithButtons(QStringLiteral("Horizontal"), QStringLiteral("30,240,341,32"), QStringLiteral("400x300"))};
    FormTemplate right{
        QStringLiteral("Dialog with Buttons Right"),
        dialogWithButtons(QStringLiteral("Vertical"), QStringLiteral("290,20,81,241"), QStringLiteral("400x300"))};
    FormTemplate none{QStringLiteral("Dialog without Buttons"), templateForClass(QStringLiteral("QDialog"))};
    none.contents.replace(QLatin1String("Form"), QLatin1String("Dialog"));
    FormTemplate widget{QStringLiteral("Widget"), templateForClass(QStringLiteral("QWidget"))};
    return {bottom, right, none, mainWindow, widget};
}
