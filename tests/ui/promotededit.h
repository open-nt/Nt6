// MIT License - see LICENSE
#pragma once

#include <QtWidgets/qplaintextedit.h>

// The class that mainwindow.ui promotes a QPlainTextEdit to, for the ntuic test.
class PromotedEdit : public QPlainTextEdit {
public:
    using QPlainTextEdit::QPlainTextEdit;
};
