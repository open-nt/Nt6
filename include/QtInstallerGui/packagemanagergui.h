// MIT License - see LICENSE
#pragma once

#include <QtWidgets/qwizard.h>

#include <QtInstaller/packagemanagercore.h>

#include <memory>

class QPainter;

namespace QInstaller {

class PackageManagerGuiPrivate;

class PackageManagerPage : public QWizardPage {
    Q_OBJECT

public:
    explicit PackageManagerPage(PackageManagerCore *core);
    ~PackageManagerPage() override;

    PackageManagerCore *packageManagerCore() const { return m_core; }
    virtual bool isInterruptible() const { return false; }
    virtual bool isSkipped() const { return false; }

    void initializePage() override;
    void cleanupPage() override;
    bool validatePage() override;

Q_SIGNALS:
    void entered();
    void left();

protected:
    virtual void entering();
    virtual void leaving();

private:
    PackageManagerCore *m_core;
};

class PackageManagerGui : public QWizard {
    Q_OBJECT

public:
    explicit PackageManagerGui(PackageManagerCore *core, QWidget *parent = nullptr);
    ~PackageManagerGui() override;

    PackageManagerCore *packageManagerCore() const;

    Q_INVOKABLE QWidget *pageById(int id) const;
    Q_INVOKABLE QWidget *currentPageWidget() const;
    Q_INVOKABLE void clickButton(int wizardButton, int delayInMs = 0);
    Q_INVOKABLE bool isButtonEnabled(int wizardButton);

    int nextId() const override;
    void reject() override;

    static QString defaultStyleSheet();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void paintLogo(QPainter *painter);

    friend class PackageManagerGuiPrivate;
    std::unique_ptr<PackageManagerGuiPrivate> d;
};

} // namespace QInstaller
