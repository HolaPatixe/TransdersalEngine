#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace Lost {
class TerminalUI {
public:
    void Open();
    void Close();
    bool IsOpen() const { return open_; }
    bool HandleKey(WPARAM key);
    void HandleChar(wchar_t value);
    void HandleClick(int x, int y, int width, int height);
    bool Tick();
    bool SetUnlocks(const bool unlocked[3]);
    void Paint(HDC dc, int width, int height) const;
private:
    enum class Stage { Closed, LoginBoot, Login, Granted, Bios, Desktop };
    enum class View { System, Archive, Personnel, IncidentLog, FieldNotes };
    struct File { const wchar_t* id; const wchar_t* title; const wchar_t* tag; const wchar_t* body; bool locked; };
    static const std::vector<File>& Files();
    void Login();
    void SelectView(int index);
    void OpenFile(int index);
    void CloseFile();
    void DrawView(HDC dc, RECT area) const;
    void DrawFileModal(HDC dc, int width, int height) const;
    void DrawLogin(HDC dc, RECT area) const;
    void SetAmbientAudio(bool enabled);
    bool open_ = false;
    Stage stage_ = Stage::Closed;
    View view_ = View::System;
    std::wstring passcode_;
    std::wstring statusMessage_;
    int bootLines_ = 0;
    int selectedFile_ = 0;
    int modalFile_ = -1;
    int modalScroll_ = 0;
    bool audioEnabled_ = true;
    bool unlockedBay_[3]{};
    ULONGLONG openedAt_ = 0;
    ULONGLONG stageAt_ = 0;
    DWORD lastClockSecond_ = 0xffffffffu;
};
}
