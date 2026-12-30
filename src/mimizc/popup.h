#pragma once

#include "appearance.h"
#include <QApplication>
#include <QHeaderView>
#include <QScreen>
#include <QTableWidget>
#include <QVBoxLayout>
#include <optional>

namespace mimizc {
struct Item {
  std::optional<int> id;
  QString shortcut, text, description, speech;
  bool focused;
};
struct Page {
  QList<Item> items;
  QString mode;
  int first = 0, total = 0;
};

class Popup final : public QWidget {
 public:
  Popup() : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint |
                                 Qt::WindowDoesNotAcceptFocus | Qt::WindowStaysOnTopHint) {
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_QuitOnClose, false);
    setAccessibleName(tr("Mimizc 変換候補"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->addWidget(&table);
    layout->addWidget(&footer);
    footer.setMargin(4);
    footer.setTextFormat(Qt::PlainText);
    table.setAccessibleName(tr("変換候補一覧"));
    table.setFrameShape(QFrame::NoFrame);
    table.setFocusPolicy(Qt::NoFocus);
    table.setEditTriggers(QAbstractItemView::NoEditTriggers);
    table.setSelectionMode(QAbstractItemView::NoSelection);
    table.setShowGrid(false);
    table.horizontalHeader()->hide();
    table.verticalHeader()->hide();
    table.setWordWrap(false);
    connect(&table, &QTableWidget::cellPressed, this, [this](int row, int col) {
      pressed = table.item(row, col)->data(Qt::UserRole);
    });
    connect(&table, &QTableWidget::cellClicked, this, [this](int row, int col) {
      auto id = table.item(row, col)->data(Qt::UserRole);
      if (isVisible() && id.isValid() && pressed == id && select) {
        pressed.clear();
        auto callback = select;
        callback(id.toInt());
      }
    });
  }

  void Clear() {
    hide();
    pressed.clear();
    select = {};
    table.clearContents();
    footer.clear();
  }

  void Present(const Page& page, const QRect& caret, const QRect& area,
               const Appearance& a, std::function<void(int)> callback) {
    if (page.items.empty() || !area.isValid()) return Clear();
    pressed.clear();
    select = std::move(callback);
    QFont font = QApplication::font();
    if (!a.family.isEmpty()) font.setFamily(a.family);
    font.setPointSize(a.points);
    table.setFont(font);
    QPalette p = QApplication::palette();
    if (a.theme) {
      p.setColor(QPalette::Base, a.theme == 2 ? QColor("#222731") : QColor("#ffffff"));
      p.setColor(QPalette::Text, a.theme == 2 ? QColor("#f2f4fa") : QColor("#202633"));
      p.setColor(QPalette::Highlight, QColor("#275da5"));
      p.setColor(QPalette::HighlightedText, Qt::white);
    }
    QColor accent(a.accent);
    if (accent.isValid()) {
      p.setColor(QPalette::Highlight, accent);
      p.setColor(QPalette::HighlightedText, Qt::white);
    }
    p.setColor(QPalette::Window, p.color(QPalette::Base));
    p.setColor(QPalette::WindowText, p.color(QPalette::Text));
    setPalette(p);
    table.setPalette(p);
    table.clearContents();
    table.setRowCount(a.horizontal ? 1 : page.items.size());
    table.setColumnCount(a.horizontal ? page.items.size() : 1);
    int focus = 0;
    for (int i = 0; i < page.items.size(); ++i) {
      const Item& c = page.items[i];
      QString text = "  " + c.shortcut + "  " + c.text + "  ";
      if (a.descriptions && !c.description.isEmpty()) text += "  " + c.description + "  ";
      auto* cell = new QTableWidgetItem(text);
      if (c.id) cell->setData(Qt::UserRole, *c.id);
      cell->setData(Qt::AccessibleTextRole, text);
      cell->setData(Qt::AccessibleDescriptionRole, c.speech);
      if (c.focused) {
        focus = i;
        cell->setBackground(p.highlight());
        cell->setForeground(p.highlightedText());
      }
      table.setItem(a.horizontal ? 0 : i, a.horizontal ? i : 0, cell);
    }
    table.verticalHeader()->setMinimumSectionSize(1);
    table.verticalHeader()->setDefaultSectionSize(table.fontMetrics().height() + 2*a.spacing + 4);
    table.resizeColumnsToContents();
    footer.setText(QString("  %1     %2–%3 / %4     Mimizc")
                       .arg(page.mode).arg(page.first + 1)
                       .arg(page.first + page.items.size()).arg(page.total));
    int width = qMax(footer.sizeHint().width(), table.horizontalHeader()->length());
    int height = table.verticalHeader()->length() + footer.sizeHint().height();
    const QSize size = QSize(width + 4, height + 4).boundedTo(area.size());
    int y = caret.bottom()+1;
    if (y + size.height() > area.bottom()+1) y = caret.top()-size.height();
    setGeometry(qBound(area.left(), caret.left(), area.right()-size.width()+1),
                qBound(area.top(), y, area.bottom()-size.height()+1),
                size.width(), size.height());
    show();
    table.scrollToItem(table.item(a.horizontal ? 0 : focus, a.horizontal ? focus : 0));
  }
 private:
  QTableWidget table;
  QLabel footer;
  QVariant pressed;
  std::function<void(int)> select;
};
}  // namespace mimizc
