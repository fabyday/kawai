#pragma once

#include "Native/KawaiService.h"

#include <Windows.h>

#include <future>
#include <map>
#include <optional>
#include <vector>

namespace Kawai::Services
{
class Desktop
{
  public:
    ~Desktop();
    void enumerateWindows(KawaiResult& result);
    void readWindow(int index, KawaiResult& result);
    bool setFrame(int id, RECT frame);
    bool activateWindow(int id);

  private:
    struct Entry
    {
        HWND m_window{};
        DWORD m_thread{};
        DWORD m_process{};
        ULONG_PTR m_class{};
        int m_id{};
        int m_icon = -2;
        bool m_present = false;
        std::optional<RECT> m_original;
        RECT m_target{};
        ULONGLONG m_lastMove{};
    };

    static BOOL CALLBACK collectWindow(HWND window, LPARAM context) noexcept;
    void recordWindow(HWND window);
    Entry* findWindow(int id);
    std::map<HWND, Entry> m_entries;
    std::vector<HWND> m_snapshot;
    int m_nextId = 1;
    int m_pendingId = 0;
    std::future<int> m_iconJob;
};
} // namespace Kawai::Services
