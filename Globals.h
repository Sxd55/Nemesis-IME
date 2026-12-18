// Globals.h - 全局声明（P3 自研 TSF TIP 最小骨架）
// 自写实现；设计参照微软官方 Windows-classic-samples / MsLearn 的 TSF 文档与
// 示例思路（MIT），未复制任何 GPL 代码。详见 README_TSF_验证.md 的许可与出处。
#pragma once

#include <windows.h>
#include <msctf.h>
#include <new>      // std::nothrow

// ---- TIP 身份 ----
// CLSID_TextService : 本 TIP 的 COM 组件 ID
// GUID_TEXTSERVICE_PROFILE : TSF 语言 Profile ID（用于在输入法列表里标识本 TIP）
extern const CLSID CLSID_TextService;
extern const GUID GUID_TEXTSERVICE_PROFILE;

// 语言：0x0804 = zh-CN（本骨架先只做 a-z 原样上屏，挂在中文输入法列表下便于切换）
#define TIP_LANGID 0x0804

// 列表里显示的名字（utf-8 源码 + /utf-8 编译）
extern const WCHAR TIP_DESCRIPTION[];
extern const WCHAR TIP_PROFILE_DESC[];

// ---- DLL 全局 ----
extern HINSTANCE g_hInst;      // 模块句柄
extern LONG g_cRefDll;         // 存活对象计数（DllCanUnloadNow 用）

// Crash diagnostics retain only exception/module metadata. Legacy TipCrumb is a
// no-op: no input text, key history, register contents or process memory dumps.
void TipCrumb(const char* fmt, ...);
void TipCrashInit();

// ---- 供 build.bat / register.bat 使用的固定产物名 ----
#define TIP_DLL_NAME L"tip_x64.dll"
