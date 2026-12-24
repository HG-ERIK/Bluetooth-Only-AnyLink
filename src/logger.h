#pragma once

void LogInitEarly();
void LogInit(const char* appsDir); // earlier lines are kept in memory and written then
void LogInfo(const char* fmt, ...);
void LogError(const char* fmt, ...);
void ShowConsoleNotification(const wchar_t* message);
