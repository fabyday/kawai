#pragma once

#include "Native/KawaiService.h"

#include <Windows.h>
#include <commctrl.h>

#include <map>

namespace Kawai::Services
{
class Items
{
  public:
    Items();
    ~Items();
    Items(const Items&) = delete;
    Items& operator=(const Items&) = delete;

    void showItem(const int32_t* args);
    void removeItem(int id);
    void takeClick(KawaiResult& result);

  private:
    struct Style
    {
        int m_width;
        int m_height;
        int m_radius;
        int m_rgb;
        int m_alpha;
        int m_icon;
        int m_glyph;
        bool operator==(const Style&) const = default;
    };
    struct Item
    {
        Items* m_owner{};
        int m_id{};
        HWND m_window{};
        Style m_style{};
        POINT m_origin{};
        ~Item();
    };

    static LRESULT CALLBACK handleMessage(HWND window, UINT message, WPARAM key, LPARAM data);
    void paintItem(const Item& item, HDC dc);
    std::map<int, Item> m_items;
    int m_click = 0;
    HIMAGELIST m_icons = nullptr;
    bool m_com = false;
};
} // namespace Kawai::Services
