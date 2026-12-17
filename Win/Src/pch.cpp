// pch.cpp: 与预编译标头对应的源文件

#include "pch.h"
#include "strmif.h"

#pragma comment(lib, "setupapi.lib")
#define VI_MAX_CAMERAS 20
DEFINE_GUID(CLSID_SystemDeviceEnum, 0x62be5d10, 0x60eb, 0x11d0, 0xbd, 0x3b, 0x00, 0xa0, 0xc9, 0x11, 0xce, 0x86);
//DEFINE_GUID(CLSID_VideoInputDeviceCategory, 0x860bb310, 0x5d01, 0x11d0, 0xbd, 0x3b, 0x00, 0xa0, 0xc9, 0x11, 0xce, 0x86);
DEFINE_GUID(IID_ICreateDevEnum, 0x29840822, 0x5b84, 0x11d0, 0xbd, 0x3b, 0x00, 0xa0, 0xc9, 0x11, 0xce, 0x86);

#include <dshow.h>
#include <uuids.h>
#pragma comment(lib, "strmiids.lib")

static bool MByteToWCharWithCP(UINT codePage, LPCSTR lpcszStr, LPWSTR lpwszStr, DWORD dwSize)
{
	if (NULL == lpwszStr || 0 == dwSize)
	{
		return false;
	}
	lpwszStr[0] = L'\0';
	if (NULL == lpcszStr)
	{
		return false;
	}

	int dwMinSize = MultiByteToWideChar(codePage, 0, lpcszStr, -1, NULL, 0);
	if (dwMinSize <= 0 || (DWORD)dwMinSize > dwSize)
	{
		return false;
	}
	if (0 == MultiByteToWideChar(codePage, 0, lpcszStr, -1, lpwszStr, dwMinSize))
	{
		lpwszStr[0] = L'\0';
		return false;
	}
	lpwszStr[dwSize - 1] = L'\0';
	return true;
}

static bool WCharToMByteWithCP(UINT codePage, LPCWSTR lpcwszStr, LPSTR lpszStr, DWORD dwSize)
{
	if (NULL == lpszStr || 0 == dwSize)
	{
		return false;
	}
	lpszStr[0] = '\0';
	if (NULL == lpcwszStr)
	{
		return false;
	}

	int dwMinSize = WideCharToMultiByte(codePage, 0, lpcwszStr, -1, NULL, 0, NULL, FALSE);
	if (dwMinSize <= 0 || (DWORD)dwMinSize > dwSize)
	{
		return false;
	}
	if (0 == WideCharToMultiByte(codePage, 0, lpcwszStr, -1, lpszStr, dwMinSize, NULL, FALSE))
	{
		lpszStr[0] = '\0';
		return false;
	}
	lpszStr[dwSize - 1] = '\0';
	return true;
}

bool MByteToWChar(LPCSTR lpcszStr, LPWSTR lpwszStr, DWORD dwSize)
{
	if (NULL == lpwszStr || 0 == dwSize)
	{
		return false;
	}
	lpwszStr[0] = L'\0';
	if (NULL == lpcszStr)
	{
		return false;
	}
	// 优先按UTF-8解析；来自第三方库的非UTF-8本地编码文本回退到系统代码页
	int minSize = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, lpcszStr, -1, NULL, 0);
	if (minSize > 0 && (DWORD)minSize <= dwSize)
	{
		return MByteToWCharWithCP(CP_UTF8, lpcszStr, lpwszStr, dwSize);
	}
	return MByteToWCharWithCP(CP_ACP, lpcszStr, lpwszStr, dwSize);
}

bool MByteToWCharEx(LPCSTR lpcszStr, LPWSTR lpwszStr, DWORD dwSize)
{
	return MByteToWChar(lpcszStr, lpwszStr, dwSize);
}

bool WCharToMByteEx(LPCWSTR lpcwszStr, LPSTR lpszStr, DWORD dwSize)
{
	return WCharToMByteWithCP(CP_UTF8, lpcwszStr, lpszStr, dwSize);
}

bool WCharToMByte(LPCWSTR lpcwszStr, LPSTR lpszStr, DWORD dwSize)
{
	return WCharToMByteWithCP(CP_UTF8, lpcwszStr, lpszStr, dwSize);
}

void SafeStrCopy(char* dst, size_t dstSize, const char* src)
{
	if (NULL == dst || 0 == dstSize)
	{
		return;
	}
	if (NULL == src)
	{
		dst[0] = '\0';
		return;
	}
	strncpy_s(dst, dstSize, src, _TRUNCATE);
}

void GetEditText(char* out, int size, CEdit* pEdt)
{
	if (NULL == pEdt || NULL == out || size <= 0)		return;
	wchar_t wszURL[1024] = { 0 };
	pEdt->GetWindowText(wszURL, _countof(wszURL));
	if (!WCharToMByteEx(wszURL, out, (DWORD)size))
	{
		out[0] = '\0';
	}
}

#define MAX_FRIENDLY_NAME_LENGTH	128
#define MAX_MONIKER_NAME_LENGTH		256
LOCAL_DEVICE_MAP LocalVideoDeviceMap;
LOCAL_DEVICE_MAP LocalAudioDeviceMap;

//列出硬件设备
int listDevices(LOCAL_DEVICE_MAP& list, REFGUID guidValue)
{
	ICreateDevEnum* pDevEnum = NULL;
	IEnumMoniker* pEnum = NULL;
	int deviceCounter = 0;

	HRESULT hr = CoCreateInstance(
		CLSID_SystemDeviceEnum,
		NULL,
		CLSCTX_INPROC_SERVER,
		IID_ICreateDevEnum,
		reinterpret_cast<void**>(&pDevEnum)
	);
	if (FAILED(hr) || NULL == pDevEnum)
	{
		return 0;
	}

	hr = pDevEnum->CreateClassEnumerator(guidValue, &pEnum, 0);
	if (hr == S_OK && NULL != pEnum)
	{
		IMoniker* pMoniker = NULL;
		while (pEnum->Next(1, &pMoniker, NULL) == S_OK)
		{
			IPropertyBag* pPropBag = NULL;
			hr = pMoniker->BindToStorage(0, 0, IID_IPropertyBag, (void**)(&pPropBag));
			if (FAILED(hr) || NULL == pPropBag)
			{
				pMoniker->Release();
				continue;
			}

			VARIANT varName;
			VariantInit(&varName);
			hr = pPropBag->Read(L"FriendlyName", &varName, 0);
			if (FAILED(hr))
			{
				hr = pPropBag->Read(L"Description", &varName, 0);
			}

			if (SUCCEEDED(hr) && varName.vt == VT_BSTR && NULL != varName.bstrVal)
			{
				MEDIA_PROPERTY_VECTOR	mediaPropertyVector;

				if (!IsEqualGUID(guidValue, CLSID_VideoInputDeviceCategory))
				{
					LPOLESTR pOleDisplayName = NULL;
					if (SUCCEEDED(pMoniker->GetDisplayName(NULL, NULL, &pOleDisplayName)) && NULL != pOleDisplayName)
					{
						wchar_t wszMonikerName[MAX_MONIKER_NAME_LENGTH] = { 0 };
						wcsncpy_s(wszMonikerName, _countof(wszMonikerName), pOleDisplayName, _TRUNCATE);

						char szMonikerName[MAX_MONIKER_NAME_LENGTH] = { 0 };
						WCharToMByteEx(wszMonikerName, szMonikerName, _countof(szMonikerName));
						mediaPropertyVector.push_back(szMonikerName);

						CoTaskMemFree(pOleDisplayName);
					}
				}

				char szDeviceName[MAX_FRIENDLY_NAME_LENGTH] = { 0 };
				WCharToMByteEx(varName.bstrVal, szDeviceName, _countof(szDeviceName));
				list.insert(LOCAL_DEVICE_MAP::value_type(szDeviceName, mediaPropertyVector));
				deviceCounter++;
			}

			VariantClear(&varName);
			pPropBag->Release();
			pMoniker->Release();
			pMoniker = NULL;
		}
	}

	if (NULL != pEnum)
	{
		pEnum->Release();
		pEnum = NULL;
	}
	if (NULL != pDevEnum)
	{
		pDevEnum->Release();
		pDevEnum = NULL;
	}
	return deviceCounter;
}

// 当使用预编译的头时，需要使用此源文件，编译才能成功。
