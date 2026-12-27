#include "Items.h"

#include <objbase.h>
#include <shellapi.h>

#include <algorithm>
#include <bit>
#include <stdexcept>

namespace Kawai::Services
{
namespace
{
constexpr wchar_t CLASS_NAME[] = L"Kawai.Overlay.Item";
}

Items::Items()
{
    WNDCLASSW type{};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpfnWndProc = handleMessage;
    type.lpszClassName = CLASS_NAME;
    type.hCursor = LoadCursorW(nullptr, IDC_HAND);
    if (!type.hCursor || !RegisterClassW(&type))
    {
        throw std::runtime_error("Cannot register overlay item class");
    }
    m_com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    if (m_com)
    {
        SHFILEINFOW info{};
        m_icons = std::bit_cast<HIMAGELIST>(
            SHGetFileInfoW(L"item.exe", FILE_ATTRIBUTE_NORMAL, &info, sizeof(info),
                           SHGFI_SYSICONINDEX | SHGFI_USEFILEATTRIBUTES));
    }
}

Items::~Items()
{
    m_items.clear();
    if (!UnregisterClassW(CLASS_NAME, GetModuleHandleW(nullptr)))
    {
        OutputDebugStringW(L"Cannot unregister overlay item class\n");
    }
    if (m_com)
    {
        CoUninitialize();
    }
}

Items::Item::~Item()
{
    if (m_window && !DestroyWindow(m_window))
    {
        OutputDebugStringW(L"Cannot release overlay item\n");
    }
}

LRESULT CALLBACK Items::handleMessage(HWND window, UINT message, WPARAM key, LPARAM data)
{
    if (message == WM_NCCREATE)
    {
        const auto* info = std::bit_cast<const CREATESTRUCTW*>(data);
        SetLastError(ERROR_SUCCESS);
        if (!SetWindowLongPtrW(window, GWLP_USERDATA,
                               std::bit_cast<LONG_PTR>(info->lpCreateParams)) &&
            GetLastError() != ERROR_SUCCESS)
        {
            return FALSE;
        }
    }
    const auto* item = std::bit_cast<const Item*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (item && message == WM_LBUTTONDOWN)
    {
        item->m_owner->m_click = item->m_id;
        return 0;
    }
    if (item && message == WM_PAINT)
    {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        if (dc)
        {
            item->m_owner->paintItem(*item, dc);
            EndPaint(window, &paint);
        }
        return 0;
    }
    if (message == WM_CLOSE)
    {
        return 0;
    }
    return DefWindowProcW(window, message, key, data);
}

void Items::paintItem(const Item& item, HDC dc)
{
    const auto& style = item.m_style;
    RECT box{0, 0, style.m_width, style.m_height};
    const int rgb = style.m_rgb;
    SetDCBrushColor(dc, RGB(rgb >> 16, rgb >> 8, rgb));
    FillRect(dc, &box, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    const int side = std::max(1, std::min(style.m_width, style.m_height) * 3 / 4);
    if (m_icons && style.m_icon >= 0 && style.m_icon < ImageList_GetImageCount(m_icons))
    {
        const auto icon = ImageList_GetIcon(m_icons, style.m_icon, ILD_TRANSPARENT);
        if (icon)
        {
            const bool drawn =
                DrawIconEx(dc, (style.m_width - side) / 2, (style.m_height - side) / 2, icon, side,
                           side, 0, nullptr, DI_NORMAL) != FALSE;
            if (!DestroyIcon(icon))
            {
                OutputDebugStringW(L"Cannot release overlay icon\n");
            }
            if (drawn)
            {
                return;
            }
        }
    }
    if (style.m_glyph)
    {
        const auto font = CreateFontW(-side, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI Symbol");
        const auto old = font ? SelectObject(dc, font) : nullptr;
        const wchar_t glyph = static_cast<wchar_t>(style.m_glyph);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, rgb > 0x909090 ? RGB(22, 25, 34) : RGB(248, 250, 255));
        DrawTextW(dc, &glyph, 1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        if (old)
        {
            SelectObject(dc, old);
        }
        if (font && !DeleteObject(font))
        {
            OutputDebugStringW(L"Cannot release overlay font\n");
        }
    }
}

void Items::showItem(const int32_t* args)
{
    const int id = args[0];
    const POINT point{args[1], args[2]};
    const Style style{args[3], args[4], args[5], args[6], args[7], args[8], args[9]};
    if (id <= 0 || style.m_width < 1 || style.m_width > 512 || style.m_height < 1 ||
        style.m_height > 512 || style.m_radius < 0 || style.m_radius > 256 || style.m_rgb < 0 ||
        style.m_rgb > 0xFFFFFF || style.m_alpha < 1 || style.m_alpha > 255 || style.m_glyph < 0 ||
        style.m_glyph > 0xffff || style.m_icon < -1)
    {
        throw std::invalid_argument("Invalid overlay item");
    }
    auto& item = m_items[id];
    if (!item.m_window)
    {
        item.m_owner = this;
        item.m_id = id;
        item.m_window =
            CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED, CLASS_NAME, L"", WS_POPUP, 0, 0, 0, 0,
                            nullptr, nullptr, GetModuleHandleW(nullptr), &item);
        if (!item.m_window)
        {
            throw std::runtime_error("Cannot create overlay item");
        }
    }
    const bool changed = item.m_style != style;
    if (!changed && item.m_origin.x == point.x && item.m_origin.y == point.y &&
        IsWindowVisible(item.m_window))
    {
        return;
    }
    if (changed)
    {
        const int diameter = 2 * style.m_radius;
        const auto region = diameter ? CreateRoundRectRgn(0, 0, style.m_width + 1,
                                                          style.m_height + 1, diameter, diameter)
                                     : CreateRectRgn(0, 0, style.m_width, style.m_height);
        if (!region || !SetWindowRgn(item.m_window, region, FALSE))
        {
            if (region && !DeleteObject(region))
            {
                OutputDebugStringW(L"Could not release overlay item region\n");
            }
            throw std::runtime_error("Cannot shape overlay item");
        }
        if (!SetLayeredWindowAttributes(item.m_window, 0, static_cast<BYTE>(style.m_alpha),
                                        LWA_ALPHA))
        {
            throw std::runtime_error("Cannot set overlay item opacity");
        }
    }
    item.m_style = style;
    item.m_origin = point;
    if (!SetWindowPos(item.m_window, HWND_TOPMOST, point.x, point.y, style.m_width, style.m_height,
                      SWP_NOACTIVATE | SWP_SHOWWINDOW) ||
        (changed && !InvalidateRect(item.m_window, nullptr, FALSE)))
    {
        throw std::runtime_error("Cannot show overlay item");
    }
}

void Items::removeItem(int id)
{
    if (id == 0)
    {
        m_items.clear();
        m_click = 0;
        return;
    }
    m_items.erase(id);
    if (m_click == id)
    {
        m_click = 0;
    }
}

void Items::takeClick(KawaiResult& result)
{
    if (m_click)
    {
        result = {1, {{"id", m_click}}};
        m_click = 0;
    }
}
} // namespace Kawai::Services
