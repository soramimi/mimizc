#pragma once

#include "popup.h"
#include "protocol/commands.pb.h"

namespace mimizc {
inline Page FromOutput(const mozc::commands::Output& out) {
  Page page;
  const auto& w = out.candidate_window();
  if (!w.candidate_size()) return page;
  page.first = w.candidate(0).index();
  page.total = w.size();
  using namespace mozc::commands;
  switch (out.has_status() ? out.status().mode() : out.mode()) {
    case HIRAGANA: page.mode = "あ"; break;
    case FULL_KATAKANA: page.mode = "ア"; break;
    case HALF_KATAKANA: page.mode = "ｱ"; break;
    case FULL_ASCII: page.mode = "Ａ"; break;
    default: page.mode = "A"; break;
  }
  auto utf8 = [](const auto& s) { return QString::fromUtf8(s.data(), s.size()); };
  for (const auto& c : w.candidate()) {
    const auto& a = c.annotation();
    Item item;
    if (c.has_id()) item.id = c.id();
    item.text = utf8(a.prefix()) + utf8(c.value()) + utf8(a.suffix());
    item.shortcut = utf8(a.shortcut());
    item.description = utf8(a.description());
    item.speech = utf8(a.a11y_description());
    item.focused = w.has_focused_index() && c.index() == w.focused_index();
    page.items.append(item);
  }
  return page;
}

// X11 and Win32 supply physical coordinates. Qt uses logical sizes, but
// retains the native monitor origin on these platforms.
inline bool Show(Popup& popup, const Page& page, QPoint anchor, int lineHeight,
                 const Appearance& a, std::function<void(int)> select) {
  if (a.standard || page.items.isEmpty()) return false;
  for (auto* screen : QApplication::screens()) {
    const auto origin = screen->geometry().topLeft();
    const auto scale = screen->devicePixelRatio();
    if (!QRect(origin, screen->size()*scale).contains(anchor)) continue;
    QRect caret(origin + (anchor-origin)/scale, QSize(1, qMax(1, qRound(lineHeight/scale))));
    popup.Present(page, caret, screen->availableGeometry(), a, std::move(select));
    return true;
  }
  return false;
}
}  // namespace mimizc
