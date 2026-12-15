// MIT License - see LICENSE
//
// The Statistics dialog of ntlinguist, laid out as Qt Linguist's: characters and words of the source texts and the
// translations, and the messages by state and warnings. It follows the files while it is open.
#pragma once

#include "datamodel.h"

#include <QtWidgets/qdialog.h>

class QLabel;

namespace NtLinguistApp {

class StatisticsDialog : public QDialog {
    Q_OBJECT
public:
    explicit StatisticsDialog(QWidget *parent = nullptr);

    void setStatistics(const MultiDataModel::Statistics &statistics);
    // The figure shown by the label `name` ("totalMessagesTextbox").
    QString figure(const QString &name) const;

private:
    QLabel *value(const char *name);
};

} // namespace NtLinguistApp
