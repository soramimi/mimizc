#include "mimizc/input_control.h"

#include <cassert>

int main() {
  using namespace mimizc;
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
