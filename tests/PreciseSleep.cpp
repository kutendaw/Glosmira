// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// The ordinary Sleep may take 15 ms instead of 5, which would starve the fake sound cards of the tests.
#define NOMINMAX
#include <windows.h>

void preciseSleep (double ms)
{
    struct Timer { HANDLE h = CreateWaitableTimerExW (nullptr, nullptr, 0x2 /* high resolution */, TIMER_ALL_ACCESS); ~Timer() { if (h != nullptr) CloseHandle (h); } };
    static thread_local Timer t; LARGE_INTEGER due; due.QuadPart = -(LONGLONG) (ms * 10000);
    if (t.h != nullptr && SetWaitableTimer (t.h, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject (t.h, INFINITE); else Sleep ((DWORD) ms);
}
