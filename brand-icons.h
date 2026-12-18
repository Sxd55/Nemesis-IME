#pragma once
#include <windows.h>

namespace mnbrand {
inline constexpr int kApplicationIcon=101,kLightSurfaceIcon=102,kDarkSurfaceIcon=103;
inline constexpr wchar_t kLargeProperty[]=L"Mnemosyne.OwnLargeIcon";
inline constexpr wchar_t kSmallProperty[]=L"Mnemosyne.OwnSmallIcon";
inline UINT WindowDpi(HWND window) {
    using Function=UINT(WINAPI*)(HWND);
    auto function=reinterpret_cast<Function>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
    return function?function(window):96;
}
inline bool ApplyWindowIcons(HWND window,HINSTANCE module,UINT dpi=0) {
    if(!dpi)dpi=WindowDpi(window);if(!dpi)dpi=96;
    auto largeIcon=(HICON)LoadImageW(module,MAKEINTRESOURCEW(kApplicationIcon),IMAGE_ICON,MulDiv(32,dpi,96),MulDiv(32,dpi,96),0);
    auto smallIcon=(HICON)LoadImageW(module,MAKEINTRESOURCEW(kApplicationIcon),IMAGE_ICON,MulDiv(16,dpi,96),MulDiv(16,dpi,96),0);
    if(!largeIcon||!smallIcon){if(largeIcon)DestroyIcon(largeIcon);if(smallIcon)DestroyIcon(smallIcon);return false;}
    const auto oldLarge=(HICON)GetPropW(window,kLargeProperty),oldSmall=(HICON)GetPropW(window,kSmallProperty);
    if(!SetPropW(window,kLargeProperty,largeIcon)){DestroyIcon(largeIcon);DestroyIcon(smallIcon);return false;}
    if(!SetPropW(window,kSmallProperty,smallIcon)){
        if(oldLarge)SetPropW(window,kLargeProperty,oldLarge);else RemovePropW(window,kLargeProperty);
        DestroyIcon(largeIcon);DestroyIcon(smallIcon);return false;
    }
    SendMessageW(window,WM_SETICON,ICON_BIG,(LPARAM)largeIcon);
    SendMessageW(window,WM_SETICON,ICON_SMALL,(LPARAM)smallIcon);
    if(oldLarge)DestroyIcon(oldLarge);if(oldSmall)DestroyIcon(oldSmall);return true;
}
inline void ReleaseWindowIcons(HWND window) {
    const auto largeIcon=(HICON)RemovePropW(window,kLargeProperty),smallIcon=(HICON)RemovePropW(window,kSmallProperty);
    if(largeIcon){SendMessageW(window,WM_SETICON,ICON_BIG,0);DestroyIcon(largeIcon);}
    if(smallIcon){SendMessageW(window,WM_SETICON,ICON_SMALL,0);DestroyIcon(smallIcon);}
}
}
