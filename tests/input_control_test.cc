#include "mimizc/input_control.h"

#include <cassert>

int main() {
  using namespace mimizc;
  const auto manual = InputControl::Parse("version=1\nmanual=true");
  assert(manual.manual && !manual.unified);
  const auto both = InputControl::Parse("manual=true\r\nversion=1\r\nunified=true");
  assert(both.manual && both.unified);
  const auto off = InputControl::Parse("version=1\nmanual=false\nunified=false");
  assert(!off.manual && !off.unified);
  assert(!InputControl::Parse("version=1\nmanual=true\nmanual=true").manual);
  assert(!InputControl::Parse("manual=true").manual);
  assert(!InputControl::Parse("version=1\nalways_switch=true").always_switch);
  assert(!InputControl::Parse("version=1\nunified=false\nalways_switch=true").always_switch);
  assert(InputControl::Parse("version=1\nunified=true\nalways_switch=true").always_switch);
  assert(InputControl::Parse("version=1\nalways_switch=true\nmanual=true\nunified=true").manual);
  assert(!InputControl::Parse("version=1\nunified=true\nalways_switch=true\nalways_switch=false").unified);
  ManualOpen state;
  assert(!state.Consume(0));
  const auto old = state.Issue();
  const auto next = state.Issue();
  assert(state.Consume(next) && !state.Consume(next) && !state.Consume(old));
  for (bool open : {true, false}) {
    state.ResetConflict();
    assert(!state.RequestRestore(open, {}));
    assert(!state.RequestRestore(open, open));
    assert(state.RequestRestore(!open, open));
    assert(!state.RequestRestore(!open, open));
  }
  assert(IsNotepadBody(L"Notepad", L"NotepadTextBox", L"RichEditD2DPT", true, false));
  assert(!IsNotepadBody(L"Other", L"NotepadTextBox", L"RichEditD2DPT", true, false));
  assert(!IsNotepadBody(L"Notepad", L"Search", L"RichEditD2DPT", true, false));
  assert(!IsNotepadBody(L"Notepad", L"NotepadTextBox", L"Edit", true, false));
  assert(!IsNotepadBody(L"Notepad", L"NotepadTextBox", L"RichEditD2DPT", false, false));
  assert(!IsNotepadBody(L"Notepad", L"NotepadTextBox", L"RichEditD2DPT", true, true));
  FocusSync sync;
  assert(!sync.Begin(0, true) && sync.deferred());
  sync.Move(1);
  assert(!sync.Resume(0) && !sync.Begin(0, false));
  assert(!sync.Begin(1, true) && !sync.pending());
  assert(sync.Resume(1) && sync.pending());
  assert(!sync.Resume(1) && sync.Begin(1, false));
  assert(!sync.Begin(1, false));  // duplicate completion
  sync.Move(2);
  assert(sync.Begin(2, false));
  assert(InputControl::Parse("\xef\xbb\xbfversion=1\r\nunified=true\r\n").unified);
  for (auto invalid : {"", "unified=true", "version=2\nunified=true",
                       "version=1\nunified=false", "version=1\nunified=yes",
                       "version=1\nunified=true\nunified=false"}) {
    assert(!InputControl::Parse(invalid).unified);
  }
  for (bool on : {false, true}) {
    auto held = DecideOpen(OpenEvent::Focus, true, true, true, !on, on, !on);
    assert(held.defer && held.effective == on && !held.publish && !held.set_windows);
    auto focus = DecideOpen(OpenEvent::Focus, true, true, false, !on, !on, on);
    assert(focus.effective == on && focus.set_windows && !focus.publish);
    auto init = DecideOpen(OpenEvent::Focus, true, true, false, on, on, {});
    assert(init.publish && !init.set_windows && init.effective == on);
    auto key = DecideOpen(OpenEvent::KeyCommand, true, true, false, !on, on, !on);
    assert(key.publish && key.effective == on);
    for (auto event : {OpenEvent::External, OpenEvent::KeyCommand, OpenEvent::Focus}) {
      for (bool enabled : {false, true}) {
        for (bool eligible : {false, true}) {
          if (enabled && eligible && event != OpenEvent::External) continue;
          auto result = DecideOpen(event, enabled, eligible, false, on, on, !on);
          assert(result.effective == on && !result.set_windows && !result.publish);
        }
      }
    }
  }
}
