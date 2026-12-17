// pch.h: 这是预编译标头文件。
// 下方列出的文件仅编译一次，提高了将来生成的生成性能。
// 这还将影响 IntelliSense 性能，包括代码完成和许多代码浏览功能。
// 但是，如果此处列出的文件中的任何一个在生成之间有更新，它们全部都将被重新编译。
// 请勿在此处添加要频繁更新的文件，这将使得性能优势无效。

#ifndef PCH_H
#define PCH_H

// 添加要在此处预编译的标头
#include "framework.h"
#include <map>
#include <vector>
#include <string>

bool MByteToWCharEx(LPCSTR lpcszStr, LPWSTR lpwszStr, DWORD dwSize);
bool WCharToMByteEx(LPCWSTR lpcwszStr, LPSTR lpszStr, DWORD dwSize);
bool MByteToWChar(LPCSTR lpcszStr, LPWSTR lpwszStr, DWORD dwSize);
bool WCharToMByte(LPCWSTR lpcwszStr, LPSTR lpszStr, DWORD dwSize);
void SafeStrCopy(char* dst, size_t dstSize, const char* src);

void GetEditText(char* out, int size, CEdit* pEdt);

typedef std::vector<std::string>			MEDIA_PROPERTY_VECTOR;
typedef std::map<std::string, MEDIA_PROPERTY_VECTOR>       LOCAL_DEVICE_MAP;
extern LOCAL_DEVICE_MAP LocalVideoDeviceMap;
extern LOCAL_DEVICE_MAP LocalAudioDeviceMap;
int listDevices(LOCAL_DEVICE_MAP& list, REFGUID guidValue);

#endif //PCH_H
