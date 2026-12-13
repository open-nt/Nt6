// MIT License - see LICENSE
#include "widgetbox_p.h"

#include "formwindow_p.h"
#include "uibuilder_p.h"

#include <QtCore/qfile.h>
#include <QtCore/qhash.h>
#include <QtCore/qmimedata.h>
#include <QtIcons/qiconfont.h>
#include <QtGui/qdrag.h>
#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include <QtSvg/qsvgrenderer.h>
#include <QtWidgets/qstyleoption.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qstyleditemdelegate.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qboxlayout.h>

static void initDesignerIcons() { Q_INIT_RESOURCE(ntdesignericons); }

namespace QtDesignerPrivate {

namespace {
// The icon that assets/designer-icons has for the class, drawn at the sizes of a tool bar and a list; null for none.
QIcon drawnIcon(const QString &className) {
    static const bool initialized = (initDesignerIcons(), true);
    Q_UNUSED(initialized)
    QString name = className;
    if (name.startsWith(QLatin1Char('@')))
        name.remove(0, 1);
    const QString file = QStringLiteral(":/nt/designer-icons/") + name + QStringLiteral(".svg");
    if (!QFile::exists(file))
        return QIcon();
    QSvgRenderer renderer(file);
    if (!renderer.isValid())
        return QIcon();
    QIcon icon;
    for (int extent : {16, 24, 32, 48, 64}) {
        QPixmap pixmap(extent * 2, extent * 2);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        renderer.render(&painter, QRectF(0, 0, extent * 2, extent * 2));
        painter.end();
        pixmap.setDevicePixelRatio(2.0);
        icon.addPixmap(pixmap);
        // Disabled: the same picture, faint.
        QPixmap faint(pixmap.size());
        faint.setDevicePixelRatio(2.0);
        faint.fill(Qt::transparent);
        QPainter dim(&faint);
        dim.setOpacity(0.35);
        dim.drawPixmap(0, 0, pixmap);
        dim.end();
        icon.addPixmap(faint, QIcon::Disabled);
    }
    return icon;
}
} // namespace

QIcon drawnDesignerIcon(const QString &name) { return drawnIcon(name); }

QIcon widgetBoxIcon(const QString &className) {
    if (const QIcon drawn = drawnIcon(className); !drawn.isNull())
        return drawn;
    static const QHash<QString, QString> names = {
        {QStringLiteral("QVBoxLayout"), QStringLiteral("view-list")},
        {QStringLiteral("QHBoxLayout"), QStringLiteral("view-dual")},
        {QStringLiteral("QGridLayout"), QStringLiteral("table-cells")},
        {QStringLiteral("QFormLayout"), QStringLiteral("table-list")},
        {QStringLiteral("@HorizontalSpacer"), QStringLiteral("arrows-left-right")},
        {QStringLiteral("@VerticalSpacer"), QStringLiteral("arrows-up-down")},
        {QStringLiteral("QPushButton"), QStringLiteral("hand-pointer")},
        {QStringLiteral("QToolButton"), QStringLiteral("wrench")},
        {QStringLiteral("QRadioButton"), QStringLiteral("radio-checked")},
        {QStringLiteral("QCheckBox"), QStringLiteral("checkbox-checked")},
        {QStringLiteral("QCommandLinkButton"), QStringLiteral("circle-arrow-right")},
        {QStringLiteral("QDialogButtonBox"), QStringLiteral("list-check")},
        {QStringLiteral("QListView"), QStringLiteral("list-ol")},
        {QStringLiteral("QTreeView"), QStringLiteral("folder-tree")},
        {QStringLiteral("QTableView"), QStringLiteral("table")},
        {QStringLiteral("QColumnView"), QStringLiteral("view-dual")},
        {QStringLiteral("QUndoView"), QStringLiteral("edit-undo")},
        {QStringLiteral("QListWidget"), QStringLiteral("list-ol")},
        {QStringLiteral("QTreeWidget"), QStringLiteral("sitemap")},
        {QStringLiteral("QTableWidget"), QStringLiteral("table-cells")},
        {QStringLiteral("QGroupBox"), QStringLiteral("object-select")},
        {QStringLiteral("QScrollArea"), QStringLiteral("up-down")},
        {QStringLiteral("QToolBox"), QStringLiteral("layer-group")},
        {QStringLiteral("QTabWidget"), QStringLiteral("folder")},
        {QStringLiteral("QStackedWidget"), QStringLiteral("clone")},
        {QStringLiteral("QFrame"), QStringLiteral("view-restore")},
        {QStringLiteral("QWidget"), QStringLiteral("window-maximize")},
        {QStringLiteral("QMdiArea"), QStringLiteral("view-grid")},
        {QStringLiteral("QDockWidget"), QStringLiteral("sidebar-show")},
        {QStringLiteral("QComboBox"), QStringLiteral("caret-down")},
        {QStringLiteral("QFontComboBox"), QStringLiteral("font")},
        {QStringLiteral("QLineEdit"), QStringLiteral("input-keyboard")},
        {QStringLiteral("QTextEdit"), QStringLiteral("file-lines")},
        {QStringLiteral("QPlainTextEdit"), QStringLiteral("text-x-generic")},
        {QStringLiteral("QSpinBox"), QStringLiteral("up-down")},
        {QStringLiteral("QDoubleSpinBox"), QStringLiteral("hashtag")},
        {QStringLiteral("QTimeEdit"), QStringLiteral("stopwatch")},
        {QStringLiteral("QDateEdit"), QStringLiteral("calendar-days")},
        {QStringLiteral("QDateTimeEdit"), QStringLiteral("clock-rotate-left")},
        {QStringLiteral("QDial"), QStringLiteral("gauge")},
        {QStringLiteral("QScrollBar"), QStringLiteral("left-right")},
        {QStringLiteral("QSlider"), QStringLiteral("preferences-other")},
        {QStringLiteral("QKeySequenceEdit"), QStringLiteral("input-keyboard")},
        {QStringLiteral("QLabel"), QStringLiteral("paragraph")},
        {QStringLiteral("QTextBrowser"), QStringLiteral("globe")},
        {QStringLiteral("QGraphicsView"), QStringLiteral("image-x-generic")},
        {QStringLiteral("QCalendarWidget"), QStringLiteral("calendar-week")},
        {QStringLiteral("QLCDNumber"), QStringLiteral("calculator")},
        {QStringLiteral("QProgressBar"), QStringLiteral("process-working")},
    };
    QString name = names.value(className, QStringLiteral("cube"));
    if (!QIconFont::hasIcon(name))
        name = QStringLiteral("cube");
    const QIcon glyph = QIconFont::icon(name, QApplication::palette().color(QPalette::Text));
    if (!glyph.isNull() && !glyph.pixmap(16, 16).isNull())
        return glyph;
    // Without FreeType the font draws nothing: the plain widget's picture stands in.
    return drawnIcon(QStringLiteral("QWidget"));
}

QList<WidgetBoxCategory> defaultWidgetBox() {
    const QStringList known = QtUiPrivate::UiBuilder::widgetClasses();
    auto entry = [](const char *cls, const char *title) {
        return WidgetBoxEntry{QString::fromLatin1(cls), QString::fromLatin1(title),
                              widgetBoxIcon(QString::fromLatin1(cls)), QString()};
    };
    QList<WidgetBoxCategory> all = {
        {QStringLiteral("Layouts"),
         {entry("QVBoxLayout", "Vertical Layout"), entry("QHBoxLayout", "Horizontal Layout"),
          entry("QGridLayout", "Grid Layout"), entry("QFormLayout", "Form Layout")}},
        {QStringLiteral("Spacers"),
         {entry("@HorizontalSpacer", "Horizontal Spacer"), entry("@VerticalSpacer", "Vertical Spacer")}},
        {QStringLiteral("Buttons"),
         {entry("QPushButton", "Push Button"), entry("QToolButton", "Tool Button"),
          entry("QRadioButton", "Radio Button"), entry("QCheckBox", "Check Box"),
          entry("QCommandLinkButton", "Command Link Button"), entry("QDialogButtonBox", "Button Box")}},
        {QStringLiteral("Item Views (Model-Based)"),
         {entry("QListView", "List View"), entry("QTreeView", "Tree View"), entry("QTableView", "Table View"),
          entry("QColumnView", "Column View"), entry("QUndoView", "Undo View")}},
        {QStringLiteral("Item Widgets (Item-Based)"),
         {entry("QListWidget", "List Widget"), entry("QTreeWidget", "Tree Widget"),
          entry("QTableWidget", "Table Widget")}},
        {QStringLiteral("Containers"),
         {entry("QGroupBox", "Group Box"), entry("QScrollArea", "Scroll Area"), entry("QToolBox", "Tool Box"),
          entry("QTabWidget", "Tab Widget"), entry("QStackedWidget", "Stacked Widget"), entry("QFrame", "Frame"),
          entry("QWidget", "Widget"), entry("QMdiArea", "MDI Area"), entry("QDockWidget", "Dock Widget")}},
        {QStringLiteral("Input Widgets"),
         {entry("QComboBox", "Combo Box"), entry("QFontComboBox", "Font Combo Box"), entry("QLineEdit", "Line Edit"),
          entry("QTextEdit", "Text Edit"), entry("QPlainTextEdit", "Plain Text Edit"), entry("QSpinBox", "Spin Box"),
          entry("QDoubleSpinBox", "Double Spin Box"), entry("QTimeEdit", "Time Edit"), entry("QDateEdit", "Date Edit"),
          entry("QDateTimeEdit", "Date/Time Edit"), entry("QDial", "Dial"), entry("QScrollBar", "Scroll Bar"),
          entry("QSlider", "Slider"), entry("QKeySequenceEdit", "Key Sequence Edit")}},
        {QStringLiteral("Display Widgets"),
         {entry("QLabel", "Label"), entry("QTextBrowser", "Text Browser"), entry("QGraphicsView", "Graphics View"),
          entry("QCalendarWidget", "Calendar Widget"), entry("QLCDNumber", "LCD Number"),
          entry("QProgressBar", "Progress Bar")}}};
    // Only the classes that the form builder makes.
    const QStringList layouts = QtUiPrivate::UiBuilder::layoutClasses();
    for (auto &c : all)
        c.entries.removeIf([&](const WidgetBoxEntry &e) {
            return !known.contains(e.className) && !layouts.contains(e.className) &&
                   !e.className.startsWith(QLatin1Char('@'));
        });
    all.removeIf([](const WidgetBoxCategory &c) { return c.entries.isEmpty(); });
    return all;
}

namespace {

// The widgets are not indented below their category, as in Qt Designer: the tree has no indentation, and the arrow of a
// category is drawn here, with its name beside it.
class WidgetBoxDelegate : public QStyledItemDelegate {
public:
    explicit WidgetBoxDelegate(QTreeWidget *tree) : QStyledItemDelegate(tree), m_tree(tree) {}
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        if (index.parent().isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem shifted = option;
        shifted.rect.adjust(kArrowWidth, 0, 0, 0);
        QStyledItemDelegate::paint(painter, shifted, index);
        QStyleOption arrow;
        arrow.initFrom(m_tree);
        arrow.rect = QRect(option.rect.left(), option.rect.top(), kArrowWidth, option.rect.height());
        arrow.palette.setColor(QPalette::ButtonText, option.palette.color(QPalette::Text));
        m_tree->style()->drawPrimitive(m_tree->isExpanded(index) ? QStyle::PE_IndicatorArrowDown
                                                                 : QStyle::PE_IndicatorArrowRight,
                                       &arrow, painter, m_tree);
    }

private:
    static constexpr int kArrowWidth = 18;
    QTreeWidget *m_tree;
};

} // namespace

WidgetBoxTree::WidgetBoxTree(QWidget *parent) : QTreeWidget(parent) {
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setIndentation(0);
    setIconSize(QSize(22, 22));
    setItemDelegate(new WidgetBoxDelegate(this));
    setSelectionMode(QAbstractItemView::SingleSelection);
    // A click on a category opens or closes it.
    connect(this, &QTreeWidget::itemClicked, this, [](QTreeWidgetItem *item) {
        if (item && !item->parent())
            item->setExpanded(!item->isExpanded());
    });
}

void WidgetBoxTree::mousePressEvent(QMouseEvent *event) {
    QTreeWidget::mousePressEvent(event);
    m_press = event->pos();
    QTreeWidgetItem *item = itemAt(event->pos());
    m_pressed = item && item->parent() ? item->data(0, Qt::UserRole).toString() : QString();
}

void WidgetBoxTree::mouseMoveEvent(QMouseEvent *event) {
    if (!(event->buttons() & Qt::LeftButton) || m_pressed.isEmpty() ||
        (event->pos() - m_press).manhattanLength() < QApplication::startDragDistance()) {
        QTreeWidget::mouseMoveEvent(event);
        return;
    }
    auto *mime = new QMimeData;
    mime->setData(QLatin1String(WidgetMimeType), m_pressed.toUtf8());
    mime->setText(m_pressed);
    auto *drag = new QDrag(this);
    drag->setMimeData(mime);
    m_pressed.clear();
    drag->exec(Qt::CopyAction);
}

WidgetBox::WidgetBox(QWidget *parent)
    : QWidget(parent), m_filter(new QLineEdit(this)), m_tree(new WidgetBoxTree(this)) {
    m_filter->setPlaceholderText(tr("Filter"));
    m_filter->setClearButtonEnabled(true);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_filter);
    layout->addWidget(m_tree);
    connect(m_filter, &QLineEdit::textChanged, this, &WidgetBox::filter);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        if (item->parent())
            emit widgetActivated(item->data(0, Qt::UserRole).toString());
    });
    setCategories(defaultWidgetBox());
}

void WidgetBox::setCategories(const QList<WidgetBoxCategory> &categories) {
    m_tree->clear();
    for (const WidgetBoxCategory &c : categories) {
        auto *top = new QTreeWidgetItem(m_tree, QStringList{c.name});
        top->setFlags(Qt::ItemIsEnabled);
        QFont f = top->font(0);
        f.setBold(true);
        top->setFont(0, f);
        for (const WidgetBoxEntry &e : c.entries) {
            auto *item = new QTreeWidgetItem(top, QStringList{e.title});
            item->setData(0, Qt::UserRole, e.className);
            item->setToolTip(0, e.toolTip.isEmpty() ? e.className : e.toolTip);
            if (!e.icon.isNull())
                item->setIcon(0, e.icon);
        }
        top->setExpanded(true);
    }
}

QStringList WidgetBox::classNames() const {
    QStringList names;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        for (int j = 0; j < m_tree->topLevelItem(i)->childCount(); ++j)
            names << m_tree->topLevelItem(i)->child(j)->data(0, Qt::UserRole).toString();
    return names;
}

void WidgetBox::filter(const QString &text) {
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = m_tree->topLevelItem(i);
        bool any = false;
        for (int j = 0; j < top->childCount(); ++j) {
            QTreeWidgetItem *c = top->child(j);
            const bool match = text.isEmpty() || c->text(0).contains(text, Qt::CaseInsensitive) ||
                               c->data(0, Qt::UserRole).toString().contains(text, Qt::CaseInsensitive);
            c->setHidden(!match);
            any = any || match;
        }
        top->setHidden(!any);
        if (any && !text.isEmpty())
            top->setExpanded(true);
    }
}

} // namespace QtDesignerPrivate

#include "moc_widgetbox_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
