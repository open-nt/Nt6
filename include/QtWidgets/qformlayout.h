// MIT License - see LICENSE
#pragma once

#include <QtWidgets/qlayout.h>

#include <vector>

class QFormLayout : public QLayout {
    Q_OBJECT
    Q_PROPERTY(FieldGrowthPolicy fieldGrowthPolicy READ fieldGrowthPolicy WRITE setFieldGrowthPolicy RESET
                   resetFieldGrowthPolicy)
    Q_PROPERTY(RowWrapPolicy rowWrapPolicy READ rowWrapPolicy WRITE setRowWrapPolicy RESET resetRowWrapPolicy)
    Q_PROPERTY(Qt::Alignment labelAlignment READ labelAlignment WRITE setLabelAlignment RESET resetLabelAlignment)
    Q_PROPERTY(Qt::Alignment formAlignment READ formAlignment WRITE setFormAlignment RESET resetFormAlignment)
    Q_PROPERTY(int horizontalSpacing READ horizontalSpacing WRITE setHorizontalSpacing)
    Q_PROPERTY(int verticalSpacing READ verticalSpacing WRITE setVerticalSpacing)
public:
    enum FieldGrowthPolicy { FieldsStayAtSizeHint, ExpandingFieldsGrow, AllNonFixedFieldsGrow };
    enum RowWrapPolicy { DontWrapRows, WrapLongRows, WrapAllRows };
    enum ItemRole { LabelRole = 0, FieldRole = 1, SpanningRole = 2 };
    Q_ENUM(FieldGrowthPolicy)
    Q_ENUM(RowWrapPolicy)
    Q_ENUM(ItemRole)

    explicit QFormLayout(QWidget *parent = nullptr);
    ~QFormLayout() override;

    void addRow(QWidget *label, QWidget *field);
    void addRow(QWidget *label, QLayout *field);
    void addRow(const QString &labelText, QWidget *field);
    void addRow(const QString &labelText, QLayout *field);
    void addRow(QWidget *widget);
    void addRow(QLayout *layout);
    void insertRow(int row, QWidget *label, QWidget *field);
    void insertRow(int row, QWidget *label, QLayout *field);
    void insertRow(int row, const QString &labelText, QWidget *field);
    void insertRow(int row, const QString &labelText, QLayout *field);
    void insertRow(int row, QWidget *widget);
    void insertRow(int row, QLayout *layout);
    void removeRow(int row);
    void removeRow(QWidget *widget);
    void removeRow(QLayout *layout);
    struct TakeRowResult {
        QLayoutItem *labelItem;
        QLayoutItem *fieldItem;
    };
    TakeRowResult takeRow(int row);
    TakeRowResult takeRow(QWidget *widget);
    TakeRowResult takeRow(QLayout *layout);
    void setRowVisible(int row, bool on);
    void setRowVisible(QWidget *widget, bool on);
    void setRowVisible(QLayout *layout, bool on);
    bool isRowVisible(int row) const;
    bool isRowVisible(QWidget *widget) const;
    bool isRowVisible(QLayout *layout) const;

    int rowCount() const { return static_cast<int>(m_rows.size()); }
    void setWidget(int row, ItemRole role, QWidget *widget);
    void setLayout(int row, ItemRole role, QLayout *layout);
    QLayoutItem *itemAt(int row, ItemRole role) const;
    void setItem(int row, ItemRole role, QLayoutItem *item);
    void getItemPosition(int index, int *rowPtr, ItemRole *rolePtr) const;
    void getWidgetPosition(QWidget *widget, int *row, ItemRole *role) const;
    void getLayoutPosition(QLayout *layout, int *row, ItemRole *role) const;
    QWidget *labelForField(QWidget *field) const;
    QWidget *labelForField(QLayout *field) const;

    FieldGrowthPolicy fieldGrowthPolicy() const { return m_growth; }
    void setFieldGrowthPolicy(FieldGrowthPolicy policy);
    void resetFieldGrowthPolicy();
    RowWrapPolicy rowWrapPolicy() const { return m_wrap; }
    void setRowWrapPolicy(RowWrapPolicy policy);
    void resetRowWrapPolicy();
    Qt::Alignment labelAlignment() const { return m_labelAlignment; }
    void setLabelAlignment(Qt::Alignment alignment);
    void resetLabelAlignment();
    Qt::Alignment formAlignment() const { return m_formAlignment; }
    void setFormAlignment(Qt::Alignment alignment);
    void resetFormAlignment();
    int horizontalSpacing() const;
    void setHorizontalSpacing(int spacing);
    int verticalSpacing() const;
    void setVerticalSpacing(int spacing);

    void addItem(QLayoutItem *item) override;
    QLayoutItem *itemAt(int index) const override;
    QLayoutItem *takeAt(int index) override;
    int count() const override;
    QSize sizeHint() const override;
    QSize minimumSize() const override;
    Qt::Orientations expandingDirections() const override;
    bool hasHeightForWidth() const override;
    int heightForWidth(int w) const override;
    int minimumHeightForWidth(int w) const override;
    void setGeometry(const QRect &rect) override;

private:
    struct Row {
        QLayoutItem *label = nullptr;
        QLayoutItem *field = nullptr; // the spanning item of a row with only one
        bool labelOwned = false;
        bool fieldOwned = false;
        bool spanning = false;
        bool visible = true;
    };
    int rowOf(QWidget *widget) const;
    int rowOf(QLayout *layout) const;
    struct Metrics;
    void setItem(int row, ItemRole role, QLayoutItem *item, bool owned);
    int insertEmptyRow(int row);
    QWidget *newLabel(const QString &text);
    Metrics measure(int width) const;
    int labelColumn(const Metrics &m, int width) const;
    int fieldWidth(const QLayoutItem *item, bool spanning, int available) const;
    void fit(Metrics &m, int width) const;
    int heightAtWidth(int w, bool minimum) const;
    QSize total(bool minimum) const;
    bool wraps(const Row &row, int width, int labelWidth) const;

    std::vector<Row> m_rows;
    FieldGrowthPolicy m_growth = AllNonFixedFieldsGrow;
    RowWrapPolicy m_wrap = DontWrapRows;
    Qt::Alignment m_labelAlignment = Qt::AlignLeft;
    Qt::Alignment m_formAlignment = Qt::AlignLeft | Qt::AlignTop;
    int m_horizontalSpacing = -1;
    int m_verticalSpacing = -1;
    QLayoutItem *replaceAt(int index, QLayoutItem *item) override;
    void dump() const;
};
