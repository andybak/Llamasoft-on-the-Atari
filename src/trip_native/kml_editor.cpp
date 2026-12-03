#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include "kml_editor_ids.h"
#include "kml_player.h"

namespace trip_native {
namespace {
struct Editor {
  KmlBank bank;
  int program = 0, keySlot = -1, input = -1, output = -1;
  HWND window{};
  std::vector<int> keySlots;
  HFONT font{};
  int Selected(int id) const { return int(SendDlgItemMessageW(window, id, CB_GETCURSEL, 0, 0)); }
  void Select(int id, int index) { SendDlgItemMessageW(window, id, CB_SETCURSEL, index, 0); }
  void Add(int id, const std::wstring& label) {
    SendDlgItemMessageW(window, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
  }
  void Status(const std::string& msg) { SetDlgItemTextA(window, ID_STATUS, msg.c_str()); }
  void ShowSource() {
    auto src = bank.Source(program);
    SetDlgItemTextA(window, ID_SOURCE, src.c_str());
    SendDlgItemMessageW(window, ID_SOURCE, EM_SETMODIFY, FALSE, 0);
  }
  bool ApplySource() {
    if (!SendDlgItemMessageW(window, ID_SOURCE, EM_GETMODIFY, 0, 0)) return true;
    auto control = GetDlgItem(window, ID_SOURCE);
    int len = GetWindowTextLengthA(control);
    std::string src(len + 1, '\0');
    GetWindowTextA(control, src.data(), len + 1);
    src.resize(len);
    std::string error;
    if (!bank.Compile(program, src, error)) {
      Status(error);
      return false;
    }
    Status("");
    SendMessageW(control, EM_SETMODIFY, FALSE, 0);
    return true;
  }
  void ShowKey() {
    int key = keySlots[Selected(ID_KEY)];
    Select(ID_ASSIGN, std::max(0, bank.keys[key] + 1));
    Select(ID_TRACK, std::max(0, bank.channels[key] + 1));
  }
  void Init() {
    Add(ID_ASSIGN, L"Unassigned");
    for (int i = 1; i <= 128; ++i) {
      auto label = std::to_wstring(i);
      Add(ID_PROGRAM, label);
      Add(ID_ASSIGN, label);
    }
    Add(ID_TRACK, L"Automatic");
    for (int i = 1; i <= 8; ++i) Add(ID_TRACK, std::to_wstring(i));
    for (const auto& binding : KmlPlayer::Keyboard()) {
      int slot = KmlPlayer::KeySlot(binding.scan);
      keySlots.push_back(slot);
      std::wstring label(binding.label.begin(), binding.label.end());
      Add(ID_KEY, label);
    }
    for (int id : {ID_MIDI_IN, ID_MIDI_OUT}) {
      Add(id, L"Automatic");
      for (auto& name : KmlMidi::Devices(id == ID_MIDI_IN)) Add(id, name);
      Select(id, 1 + (id == ID_MIDI_IN ? input : output));
    }
    Select(ID_PROGRAM, program);
    auto key = std::find(keySlots.begin(), keySlots.end(), keySlot);
    Select(ID_KEY, key == keySlots.end() ? 0 : int(key - keySlots.begin()));
    ShowKey();
    font = CreateFontW(-MulDiv(11, GetDpiForWindow(window), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                       ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH,
                       L"Consolas");
    SendDlgItemMessageW(window, ID_SOURCE, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    SendDlgItemMessageW(window, ID_SOURCE, EM_SETLIMITTEXT, 320000, 0);
    ShowSource();
  }
  void Save() {
    if (!ApplySource()) return;
    std::vector<uint8_t> bytes;
    std::string error;
    if (!bank.Encode(bytes, error)) {
      Status(error);
      return;
    }
    wchar_t dest[32768] = L"Untitled.kml";
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = window;
    dialog.lpstrFile = dest;
    dialog.nMaxFile = std::size(dest);
    dialog.lpstrFilter = L"KML script banks (*.kml)\0*.kml\0";
    dialog.lpstrDefExt = L"kml";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) return;
    auto dir = std::filesystem::path(dest).parent_path();
    wchar_t temp[MAX_PATH];
    if (!GetTempFileNameW(dir.c_str(), L"kml", 0, temp)) {
      Status("Could not create the bank file");
      return;
    }
    auto file =
        CreateFileW(temp, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    bool ok = file != INVALID_HANDLE_VALUE &&
              WriteFile(file, bytes.data(), DWORD(bytes.size()), &written, nullptr) &&
              written == bytes.size();
    if (file != INVALID_HANDLE_VALUE && !CloseHandle(file)) ok = false;
    if (ok) ok = MoveFileExW(temp, dest, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(temp);
    Status(ok ? "Bank saved" : "Could not save the bank");
  }
};
INT_PTR CALLBACK Dialog(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
  auto editor = reinterpret_cast<Editor*>(GetWindowLongPtrW(window, DWLP_USER));
  if (msg == WM_INITDIALOG) {
    editor = reinterpret_cast<Editor*>(lp);
    SetWindowLongPtrW(window, DWLP_USER, lp);
    editor->window = window;
    editor->Init();
    return TRUE;
  }
  if (!editor) return FALSE;
  if (msg == WM_CLOSE) {
    EndDialog(window, IDCANCEL);
    return TRUE;
  }
  if (msg != WM_COMMAND) return FALSE;
  int id = LOWORD(wp);
  if (HIWORD(wp) == CBN_SELCHANGE) {
    if (id == ID_PROGRAM) {
      if (editor->ApplySource()) {
        editor->program = editor->Selected(id);
        editor->ShowSource();
      } else
        editor->Select(id, editor->program);
    }
    if (id == ID_KEY) editor->ShowKey();
    if (id == ID_ASSIGN || id == ID_TRACK) {
      int key = editor->keySlots[editor->Selected(ID_KEY)];
      editor->bank.keys[key] = editor->Selected(ID_ASSIGN) - 1;
      editor->bank.channels[key] = editor->Selected(ID_TRACK) - 1;
    }
    return TRUE;
  }
  editor->input = editor->Selected(ID_MIDI_IN) - 1;
  editor->output = editor->Selected(ID_MIDI_OUT) - 1;
  if (id == IDCANCEL || ((id == IDOK || id == ID_PLAY) && editor->ApplySource())) {
    EndDialog(window, id);
    return TRUE;
  }
  if (id == ID_SAVE) {
    editor->Save();
    return TRUE;
  }
  return FALSE;
}
}  // namespace
void KmlPlayer::Edit(SDL_Window* owner, const KmlBinding* binding) {
  Editor editor;
  editor.bank = machine.bank;
  editor.program = binding ? binding->program : last_program_;
  if (binding) editor.keySlot = KeySlot(binding->scan);
  editor.input = midi_.Input();
  editor.output = midi_.Output();
  HWND hwnd = static_cast<HWND>(
      SDL_GetPointerProperty(SDL_GetWindowProperties(owner), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(ID_KML_EDITOR), hwnd, Dialog,
                                reinterpret_cast<LPARAM>(&editor));
  if (editor.font) DeleteObject(editor.font);
  if (result == -1) {
    machine.error = "Could not open KML editor";
    return;
  }
  if (result != IDOK && result != ID_PLAY) return;
  if (name.empty()) {
    std::vector<uint8_t> bytes;
    if (!editor.bank.Encode(bytes, machine.error) || !Load(bytes, "Untitled", directory, {})) return;
  } else {
    machine.Stop();
    machine.bank = std::move(editor.bank);
    RefreshBindings();
  }
  machine.error.clear();
  midi_.Select(editor.input, editor.output);
  last_program_ = editor.program;
  if (result == ID_PLAY) machine.Start(editor.program);
}
}  // namespace trip_native
