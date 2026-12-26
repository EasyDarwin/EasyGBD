
// EasyGBD_DemoDlg.cpp: 实现文件
//

#include "pch.h"
#include "framework.h"
#include "EasyGBD_Demo.h"
#include "EasyGBD_DemoDlg.h"
#include "afxdialogex.h"
#include <objbase.h>
#include <winver.h>

#pragma comment(lib, "version.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

static COLORREF SUCCESS_COLOR = RGB(103, 194, 58);
static COLORREF DANGER_COLOR = RGB(245, 108, 108);

// 后台释放流客户端的任务上下文，句柄和会话由释放线程负责回收
typedef struct __STREAM_DEINIT_TASK_T
{
	Easy_Handle			handle;
	STREAM_SESSION_T*	pSession;
}STREAM_DEINIT_TASK;



// 用于应用程序“关于”菜单项的 CAboutDlg 对话框

class CAboutDlg : public CDialogEx
{
public:
	CAboutDlg();

// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_ABOUTBOX };
#endif

	protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV 支持

// 实现
protected:
	DECLARE_MESSAGE_MAP()
};

CAboutDlg::CAboutDlg() : CDialogEx(IDD_ABOUTBOX)
{
}

void CAboutDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
END_MESSAGE_MAP()


// CEasyGBDDemoDlg 对话框



CEasyGBDDemoDlg::CEasyGBDDemoDlg(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_EASYGBD_DEMO_DIALOG, pParent)
{
	m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);
	pGBDVideoDlg = NULL;

	InitMutex(&mLogMutex);
	mLogPostPending = 0;
	memset(&mGB28181Device, 0x00, sizeof(GB28181_DEVICE_T));

	//memset(&mGB28181DeviceList, 0x00, sizeof(GB28181_DEVICE_LIST_T));

	sourceType = -1;
	InitMutex(&mutexLocalFrame);
	InitMutex(&mutexGB28181);
	memset(localFrameQueue, 0x00, sizeof(localFrameQueue));
	localFrameQueueHead = 0;
	localFrameQueueCount = 0;
	localFrameBufferPool.clear();
	mFrameEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
	isPreview = false;
	streamClientHandle = NULL;
	mStreamSession = NULL;
	pRenderThread = NULL;
	findLocalKeyframe = false;
	memset(&localVideoRender, 0x00, sizeof(localVideoRender));

	mPreviewBusy = false;
	mPreviewOpThread = NULL;
	mPreviewAction = PREVIEW_ACTION_OPEN;
	mPreviewSourceType = -1;
	mPreviewAudioDeviceIndex = -1;
	memset(mPreviewURL, 0x00, sizeof(mPreviewURL));
	mPreviewResult = 0;
	memset(mPreviewError, 0x00, sizeof(mPreviewError));
	mAudioOpened = false;
	mPreviewStartTick = 0;
	mFirstFrameRendered = false;
}

void CEasyGBDDemoDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CEasyGBDDemoDlg, CDialogEx)
	ON_WM_SYSCOMMAND()
	ON_WM_PAINT()
	ON_WM_QUERYDRAGICON()
	ON_BN_CLICKED(IDC_BUTTON_STARTUP, &CEasyGBDDemoDlg::OnBnClickedButtonStart)
	ON_WM_DESTROY()
	ON_BN_CLICKED(IDC_BUTTON_SHUTDOWN, &CEasyGBDDemoDlg::OnBnClickedButtonShutdown)
	ON_BN_CLICKED(IDC_BUTTON_BROWSE, &CEasyGBDDemoDlg::OnBnClickedButtonBrowse)
	ON_BN_CLICKED(IDC_BUTTON_SELECT_FILE, &CEasyGBDDemoDlg::OnBnClickedButtonSelectFile)
	ON_MESSAGE(WM_UPDATE_LOG, OnUpdateLog)
	ON_MESSAGE(WM_PREVIEW_OP_DONE, OnPreviewOpDone)
	ON_CBN_SELCHANGE(IDC_COMBO_SOURCE_TYPE, &CEasyGBDDemoDlg::OnCbnSelchangeComboSourceType)
	ON_BN_CLICKED(IDC_BUTTON_SET_LONG_LAT, &CEasyGBDDemoDlg::OnBnClickedButtonSetLongLat)
	ON_BN_CLICKED(IDC_MFCBUTTON_BROWSE, &CEasyGBDDemoDlg::OnBnClickedMfcbuttonBrowse)
	ON_BN_CLICKED(IDC_MFCBUTTON_STARTUP, &CEasyGBDDemoDlg::OnBnClickedMfcbuttonStartup)
END_MESSAGE_MAP()


// CEasyGBDDemoDlg 消息处理程序

void SetEditText(char* str, CEdit* pEdt)
{
	wchar_t wszText[1024] = { 0 };
	MByteToWChar(str, wszText, _countof(wszText));

	pEdt->SetWindowTextW(wszText);
}
void SetEditText(int value, CEdit* pEdt)
{
	wchar_t wszText[32] = { 0 };
	_snwprintf_s(wszText, _countof(wszText), _TRUNCATE, TEXT("%d"), value);

	pEdt->SetWindowTextW(wszText);
}

static CString GetAppVersionString()
{
	CString strVersion;
	HMODULE hModule = GetModuleHandle(NULL);
	HRSRC hRes = FindResource(hModule, MAKEINTRESOURCE(VS_VERSION_INFO), RT_VERSION);
	if (NULL == hRes)
	{
		return strVersion;
	}
	HGLOBAL hData = LoadResource(hModule, hRes);
	if (NULL == hData)
	{
		return strVersion;
	}
	const void* pData = LockResource(hData);
	if (NULL == pData)
	{
		return strVersion;
	}

	struct LANGANDCODEPAGE
	{
		WORD wLanguage;
		WORD wCodePage;
	};
	LANGANDCODEPAGE* lpTranslate = NULL;
	UINT cbTranslate = 0;
	if (!VerQueryValue(pData, TEXT("\\VarFileInfo\\Translation"), (LPVOID*)&lpTranslate, &cbTranslate)
		|| NULL == lpTranslate
		|| cbTranslate < sizeof(LANGANDCODEPAGE))
	{
		return strVersion;
	}

	TCHAR szSubBlock[64] = { 0 };
	_stprintf_s(szSubBlock, _countof(szSubBlock), TEXT("\\StringFileInfo\\%04x%04x\\FileVersion"),
		lpTranslate[0].wLanguage, lpTranslate[0].wCodePage);
	LPCTSTR lpVersion = NULL;
	UINT nVersionLen = 0;
	if (VerQueryValue(pData, szSubBlock, (LPVOID*)&lpVersion, &nVersionLen) && NULL != lpVersion && nVersionLen > 0)
	{
		strVersion = lpVersion;
		strVersion.Trim();
	}
	return strVersion;
}

BOOL CEasyGBDDemoDlg::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	// 将“关于...”菜单项添加到系统菜单中。

	// IDM_ABOUTBOX 必须在系统命令范围内。
	ASSERT((IDM_ABOUTBOX & 0xFFF0) == IDM_ABOUTBOX);
	ASSERT(IDM_ABOUTBOX < 0xF000);

	CMenu* pSysMenu = GetSystemMenu(FALSE);
	if (pSysMenu != nullptr)
	{
		BOOL bNameValid;
		CString strAboutMenu;
		bNameValid = strAboutMenu.LoadString(IDS_ABOUTBOX);
		ASSERT(bNameValid);
		if (!strAboutMenu.IsEmpty())
		{
			pSysMenu->AppendMenu(MF_SEPARATOR);
			pSysMenu->AppendMenu(MF_STRING, IDM_ABOUTBOX, strAboutMenu);
		}
	}

	// 设置此对话框的图标。  当应用程序主窗口不是对话框时，框架将自动
	//  执行此操作
	SetIcon(m_hIcon, TRUE);			// 设置大图标
	SetIcon(m_hIcon, FALSE);		// 设置小图标

	// TODO: 在此添加额外的初始化代码

	SetWindowText(TEXT("EasyGBD_Demo"));

	CString strVersion = GetAppVersionString();
	if (!strVersion.IsEmpty())
	{
		CString strTitle;
		strTitle.Format(TEXT("EasyGBD_Demo v%s"), strVersion.GetString());
		SetWindowText(strTitle);
	}

	if (pGBDVideoDlg == NULL)
	{
		pGBDVideoDlg = new EasyGBD_VideoDlg();
		pGBDVideoDlg->Create(ID_GBD_DIALOG_VIDEO, this);
	}
	pGBDVideoDlg->ShowWindow(SW_SHOW);

	CRect	rcGrpClient;
	CStatic* pGrp = (CStatic*)GetDlgItem(IDC_STATIC_LOCAL);
	pGrp->GetWindowRect(&rcGrpClient);
	ScreenToClient(&rcGrpClient);
	CRect	rcDlg;
	rcDlg.SetRect(rcGrpClient.left + 10, rcGrpClient.top + 25,
		rcGrpClient.right - 10, rcGrpClient.bottom - 12);
	pGBDVideoDlg->MoveWindow(&rcDlg);

	pComboxProtocolType = (CComboBox*)GetDlgItem(IDC_COMBO_PROTOCOL_TYPE);
	pEdtServerSipID = (CEdit*)GetDlgItem(IDC_EDIT_SERVER_SIPID);
	pEdtServerSipDomain = (CEdit*)GetDlgItem(IDC_EDIT_SERVER_SIP_DOMAIN);
	pEdtServerIP = (CEdit*)GetDlgItem(IDC_EDIT_SERVER_IP);
	pEdtServerPort = (CEdit*)GetDlgItem(IDC_EDIT_SERVER_PORT);
	pEdtRegExpire = (CEdit*)GetDlgItem(IDC_EDIT_REG_EXPIRE);
	pEdtHeartbeatCount = (CEdit*)GetDlgItem(IDC_EDIT_HEARTBEAT_COUNT);
	pEdtHeartbeatInterval = (CEdit*)GetDlgItem(IDC_EDIT_HEARTBEAT_INTERVAL);
	pComboxProtocol = (CComboBox*)GetDlgItem(IDC_COMBO_PROTOCOL);
	pEdtPassword = (CEdit*)GetDlgItem(IDC_EDIT_PASSWORD);
	pEdtLocalSipID = (CEdit*)GetDlgItem(IDC_EDIT_LOCAL_SIPID);
	pEdtLocalPort = (CEdit*)GetDlgItem(IDC_EDIT_LOCAL_PORT);
	pEdtDeviceName = (CEdit*)GetDlgItem(IDC_EDIT_DEVICE_NAME);
	pEdtSourceURL = (CEdit*)GetDlgItem(IDC_EDIT_SOURCE_URL);

	pEdtChannel = (CEdit*)GetDlgItem(IDC_EDIT_CHANNLE);

	pBtnStartup = (CButton*)GetDlgItem(IDC_BUTTON_STARTUP);

	pMfcBtnStartup = (CMFCButton*)GetDlgItem(IDC_MFCBUTTON_STARTUP);
	if (!mGB28181Device.isStart)
	{
		pMfcBtnStartup->m_bTransparent = FALSE;
		pMfcBtnStartup->m_bDontUseWinXPTheme = TRUE;
		pMfcBtnStartup->m_bDrawFocus = FALSE;
		pMfcBtnStartup->SetFaceColor(SUCCESS_COLOR);
		pMfcBtnStartup->SetWindowTextW(TEXT("开始"));
	}
	CFont* pFont = GetFont();
	LOGFONT lf;
	pFont->GetLogFont(&lf);
	lf.lfHeight = 25;
	m_MfcBtnStartupFontLarge.CreateFontIndirectW(&lf);
	pMfcBtnStartup->SetFont(&m_MfcBtnStartupFontLarge);

	pMfcBtnPreview = (CMFCButton*)GetDlgItem(IDC_MFCBUTTON_BROWSE);
	if (!isPreview)
	{
		pMfcBtnPreview->m_bTransparent = FALSE;
		pMfcBtnPreview->m_bDontUseWinXPTheme = TRUE;
		pMfcBtnPreview->m_bDrawFocus = FALSE;
		pMfcBtnPreview->SetFaceColor(SUCCESS_COLOR);
		pMfcBtnPreview->SetWindowTextW(TEXT("开启预览"));
	}

	pBtnShutdown = (CButton*)GetDlgItem(IDC_BUTTON_SHUTDOWN);
	pRichEditLog = (CRichEditCtrl*)GetDlgItem(IDC_RICHEDIT2_LOG);
	if (NULL != pRichEditLog)
	{
		pRichEditLog->LimitText(LOG_MAX_CHARS + 1024);
	}

	pComboxSourceType = (CComboBox*)GetDlgItem(IDC_COMBO_SOURCE_TYPE);
	pComboxCameraList = (CComboBox*)GetDlgItem(IDC_COMBO_CAMERA_LIST);
	pComboxAudioList = (CComboBox*)GetDlgItem(IDC_COMBO_AUDIO_LIST);

	CMFCLinkCtrl* linkCtrl = (CMFCLinkCtrl*)GetDlgItem(IDC_MFCLINK1);
	linkCtrl->m_bDrawFocus = FALSE;

	pComboxSourceType->AddString(TEXT("本机设备"));
	pComboxSourceType->AddString(TEXT("网络串流"));
	pComboxSourceType->SetCurSel(0);
	pEdtSourceURL->ShowWindow(SW_HIDE);
	CWnd* pBtnSelectFile = GetDlgItem(IDC_BUTTON_SELECT_FILE);
	if (NULL != pBtnSelectFile)
	{
		pBtnSelectFile->ShowWindow(SW_HIDE);
	}

	pComboxProtocolType->AddString(TEXT("GB/T28181"));
	//pComboxProtocolType->AddString(TEXT("国网B"));
	pComboxProtocolType->SetCurSel(0);

	pEdtServerSipID->SetWindowTextW(TEXT("34020000002000000001"));
	pEdtServerSipDomain->SetWindowTextW(TEXT("3402000000"));
	pEdtServerIP->SetWindowTextW(TEXT("demo.easygbs.com"));
	//pEdtServerIP->SetWindowTextW(TEXT("192.168.0.77"));
	//

	time_t currentTime = time(NULL);
	unsigned int randValue = currentTime & 0xFFFFF;

	wchar_t wszRandSipID[32] = { 0 };
	//wsprintf(wszRandSipID, TEXT("34020000001110%06d"), randValue);
	wsprintf(wszRandSipID, TEXT("34020000002000000001"));
	/*wchar_t wszDeviceName[32] = { 0 };
	wsprintf(wszDeviceName, TEXT("EasyGBD-win-%06d"), randValue);*/
	int sipIdLen = (int)wcslen(wszRandSipID);
	for (int i = sipIdLen; i > 20; i--)
	{
		wszRandSipID[i - 1] = TEXT('\0');
	}

	pEdtServerPort->SetWindowTextW(TEXT("30310"));
	pEdtRegExpire->SetWindowTextW(TEXT("3600"));
	pEdtHeartbeatCount->SetWindowTextW(TEXT("3"));
	pEdtHeartbeatInterval->SetWindowTextW(TEXT("60"));
	pComboxProtocol->AddString(TEXT("UDP"));
	pComboxProtocol->AddString(TEXT("TCP"));
	pComboxProtocol->SetCurSel(0);
	pEdtPassword->SetWindowTextW(TEXT("12345678"));
	pEdtLocalSipID->SetWindowTextW(wszRandSipID);// TEXT("34020000001110000009"));
	pEdtLocalPort->SetWindowTextW(TEXT("15090"));
	//pEdtDeviceName->SetWindowTextW(wszDeviceName);
#ifdef _DEBUG
	pEdtSourceURL->SetWindowTextW(TEXT("G:/test3.mp4"));
#endif

	wchar_t wszPath[MAX_PATH] = { 0 };
	GetModuleFileNameW(NULL, wszPath, _countof(wszPath));
	wchar_t* pLastSlash = wcsrchr(wszPath, L'\\');
	if (pLastSlash != NULL)
	{
		*(pLastSlash + 1) = L'\0';
	}
	else
	{
		wszPath[0] = L'\0';
	}

	wcsncat_s(wszPath, _countof(wszPath), TEXT("rtsp://"), _TRUNCATE);
#ifndef _DEBUG
	pEdtSourceURL->SetWindowTextW(wszPath);
#endif


	// ===================
	// 从配置文件中加载
	XmlConfig	cfg;
	XML_CONFIG_T	config;
	cfg.LoadConfig(SERVER_CONFIG_FILENAME, &config);
	pComboxProtocolType->SetCurSel(config.SipType);
	SetEditText(config.serverSipID, pEdtServerSipID);
	SetEditText(config.serverDomain, pEdtServerSipDomain);
	SetEditText(config.serverIP, pEdtServerIP);

	SetEditText(config.serverSipPort, pEdtServerPort);
	SetEditText(config.registerExpire, pEdtRegExpire);
	SetEditText(config.heartbeatCount, pEdtHeartbeatCount);
	SetEditText(config.heartbeatInterval, pEdtHeartbeatInterval);

	if ((0 == strcmp(config.protocol, "tcp")) || (0 == strcmp(config.protocol, "TCP")))
		pComboxProtocol->SetCurSel(1);
	else
		pComboxProtocol->SetCurSel(0);

	SetEditText(config.password, pEdtPassword);
	SetEditText(config.localSipID, pEdtLocalSipID);
	SetEditText(config.localPort, pEdtLocalPort);
	SetEditText(config.deviceName, pEdtDeviceName);
	SetEditText(config.sourcePath, pEdtSourceURL);

	SetEditText(config.channels.cid, pEdtChannel);

	GetDlgItem(IDC_EDIT_LONG)->SetWindowTextW(TEXT("100.0"));
	GetDlgItem(IDC_EDIT_LAT)->SetWindowTextW(TEXT("50.1"));

	LoadLocalDevice();

	OnBnClickedButtonShutdown();

	return TRUE;  // 除非将焦点设置到控件，否则返回 TRUE
}

void CEasyGBDDemoDlg::LoadLocalDevice()
{
	wchar_t wszName[64] = { 0 };
	LOCAL_DEVICE_MAP::iterator itVideoDevice = LocalVideoDeviceMap.begin();
	while (itVideoDevice != LocalVideoDeviceMap.end())
	{
		memset(wszName, 0x00, sizeof(wszName));

		wchar_t wszCamera[64] = { 0 };
		MByteToWChar(itVideoDevice->first.data(), wszCamera, sizeof(wszCamera) / sizeof(wszCamera[0]));

		pComboxCameraList->AddString(wszCamera);
		itVideoDevice++;
	}
	if (pComboxCameraList->GetCount() > 0) pComboxCameraList->SetCurSel(0);


	libAudioCapturer_Init();
	AUDIO_CAPTURER_DEVICE_MAP	audioCapturerDeviceMap;
	libAudioCapturer_GetAudioCaptureDeviceList(&audioCapturerDeviceMap);
	AUDIO_CAPTURER_DEVICE_MAP::iterator itAudioDevice = audioCapturerDeviceMap.begin();
	while (itAudioDevice != audioCapturerDeviceMap.end())
	{
		memset(wszName, 0x00, sizeof(wszName));
		MByteToWChar(itAudioDevice->second.description, wszName, sizeof(wszName) / sizeof(wszName[0]));

		pComboxAudioList->AddString(wszName);
		itAudioDevice++;
	}
	if (pComboxAudioList->GetCount() > 0) pComboxAudioList->SetCurSel(0);
}

int Easy_APICALL __EasyStreamClientCallBack(void* _channelPtr, int _frameType, void* pBuf, EASY_FRAME_INFO* _frameInfo)
{
	STREAM_SESSION_T* pSession = (STREAM_SESSION_T*)_channelPtr;
	if (NULL == pSession || NULL == _frameInfo)		return 0;
	if (0 == InterlockedCompareExchange(&pSession->active, 1, 1))		return 0;

	GB28181_CHANNEL_T* pChannel = pSession->pChannel;
	if (NULL == pChannel)		return 0;
	CEasyGBDDemoDlg* pThis = pSession->pThis;
	if (NULL == pThis)		return 0;

	if (_frameType == EASY_SDK_VIDEO_FRAME_FLAG)
	{
		//Sleep(33);
		if (_frameInfo->codec == EASY_SDK_VIDEO_CODEC_RAWVIDEO)
		{
			EASY_FRAME_INFO frameInfo = *_frameInfo;
			frameInfo.length = frameInfo.width * frameInfo.height * 3 / 2;
			pThis->ProcessLocalVideoToQueue(pBuf, &frameInfo, 1);		// 将视频帧送入队列
		}
		else {
			bool needSetFormat = false;
			bool sendStatusOn = false;
			unsigned int videoCodec = 0;

			pThis->LockGB28181();
			if (pThis->mGB28181Device.isStart)
			{
				if ((pChannel->videoCodec < 1 && (pChannel->mediaInfo.u32AudioCodec > 0 || pChannel->videoFrameNum > 25))
					|| pChannel->videoCodec != (int)_frameInfo->codec)
				{
					needSetFormat = true;

					libGB28181Device_SetVideoFormat(pChannel->id, _frameInfo->codec, 0, 0, 0);
					if (pThis->sourceType == 1)
					{
						libGB28181Device_SetAudioFormat(pChannel->id, pChannel->mediaInfo.u32AudioCodec,
							pChannel->mediaInfo.u32AudioSamplerate,
							pChannel->mediaInfo.u32AudioChannel > 2 ? 2 : pChannel->mediaInfo.u32AudioChannel,
							pChannel->mediaInfo.u32AudioBitsPerSample);
					}

					pChannel->videoCodec = _frameInfo->codec;
				}
				pChannel->videoFrameNum++;
				sendStatusOn = (pChannel->sendStatus == 1);
				videoCodec = (unsigned int)pChannel->videoCodec;
			}
			pThis->UnlockGB28181();

			if (needSetFormat)
			{
				pThis->OutputLog("设置视频编码格式: %s\n", _frameInfo->codec == EASY_SDK_VIDEO_CODEC_H264 ? "H264" : "H265");
			}

			if (sendStatusOn)
			{
				unsigned int frameType = _frameInfo->type;
				if (videoCodec == EASY_SDK_VIDEO_CODEC_H264 && NULL != pBuf && _frameInfo->length >= 5)
				{
					const unsigned char* buf = (const unsigned char*)pBuf;
					int nalOffset = -1;
					if (buf[0] == 0x00 && buf[1] == 0x00 && buf[2] == 0x00 && buf[3] == 0x01)
					{
						nalOffset = 4;
					}
					else if (buf[0] == 0x00 && buf[1] == 0x00 && buf[2] == 0x01)
					{
						nalOffset = 3;
					}
					if (nalOffset > 0 && (unsigned int)nalOffset < _frameInfo->length)
					{
						int v = buf[nalOffset] & 0x1f;
						frameType = (v == 7 || v == 8 || v == 5) ? 1 : 2;
					}
				}
				if (frameType == 0x01)
				{
					const unsigned char* buf = (const unsigned char*)pBuf;
					if (NULL != buf && _frameInfo->length >= 8)
					{
						pThis->OutputLog("推送关键帧: %d  Bytes: %02X %02X %02X %02X %02X %02X %02X %02X\n", _frameInfo->length,
							buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7]);
					}
				}

				pThis->LockGB28181();
				if (pThis->mGB28181Device.isStart && pChannel->sendStatus == 1)
				{
					libGB28181Device_AddVideoData(pChannel->id, (char*)pBuf, _frameInfo->length, frameType);
				}
				pThis->UnlockGB28181();
			}
			if (pThis->sourceType == 1)
			{
				pThis->ProcessLocalVideoToQueue(pBuf, _frameInfo, 0);		// 将视频帧送入队列
			}
		}
	}
	else if (_frameType == EASY_SDK_AUDIO_FRAME_FLAG)
	{
		pThis->LockGB28181();
		pChannel->mediaInfo.u32AudioCodec = _frameInfo->codec;
		pChannel->mediaInfo.u32AudioSamplerate = _frameInfo->sample_rate;
		pChannel->mediaInfo.u32AudioChannel = _frameInfo->channels;
		pChannel->mediaInfo.u32AudioBitsPerSample = _frameInfo->bits_per_sample;

		if (pThis->mGB28181Device.isStart && pChannel->sendStatus == 1)
		{
			libGB28181Device_AddAudioData(pChannel->id, _frameInfo->codec, (char*)pBuf, _frameInfo->length, _frameInfo->length);
		}
		pThis->UnlockGB28181();

		//if (pChannel->sendStatus == 1)
		//{
		//	if (NULL == pChannel->atcHandle)
		//	{
		//	    ATC_Init(&pChannel->atcHandle, pChannel->audioOutputFormat,//TRANSCODE_AUDIO_TYPE_AAC,
		//	        //pChannel->srcAudioCodec, frameinfo->sample_rate, 1, frameinfo->bitsPerSample);
		//	        pChannel->srcAudioCodec, _frameInfo->sample_rate, _frameInfo->channels, _frameInfo->bits_per_sample);
		//	}
		//	if (pChannel->atcHandle)
		//	{
		//	    unsigned char* dstBuf = NULL;
		//	    int dstBufSize = 0;
		//	    if (0 == ATC_Transcode(pChannel->atcHandle, &dstBuf, &dstBufSize, (unsigned char*)pBuf, _frameInfo->length))
		//	    {
		//	        //printf("Audio frame length: %d   -->    %d\n", frameinfo->length, dstBufSize);

		//	        //if (NULL != pChannel->pDSPlayer)
		//	        //{
		//	        //    pChannel->pDSPlayer->Write((char*)dstBuf, dstBufSize);
		//	        //}

		//	        if (pChannel->sendStatus == 1)
		//	        {
		//	            libGB28181Device_AddAudioData(pChannel->id, pChannel->audioOutputFormat, (char*)dstBuf, dstBufSize, dstBufSize);// dstBufSize);
		//	            //libGB28181Device_AddAudioData(7, (char*)dstBuf, dstBufSize, dstBufSize);// dstBufSize);
		//	        }

		//	        //if (NULL == pChannel->fDat)
		//	        //{
		//	        //    //pGB28181Device->fDat = fopen("1.aac", "wb");
		//	        //    pChannel->fDat = fopen("1.711u", "wb");
		//	        //}
		//	        //if (NULL != pChannel->fDat)
		//	        //{
		//	        //    fwrite(pBuf, 1, _frameInfo->length, pChannel->fDat);
		//	        //}
		//	    }
		//	}

		//	//libGB28181Device_AddAudioData(pChannel->id, _frameInfo->codec, (char*)pBuf, _frameInfo->length, _frameInfo->length);
		//}
	}
	else if (_frameType == EASY_SDK_EVENT_FRAME_FLAG)
	{
		if (_frameInfo->codec == EASY_STREAM_CLIENT_STATE_DISCONNECTED)
		{
			pThis->OutputLog("当前视频源已断开!\n");
		}
		else if (_frameInfo->codec == EASY_STREAM_CLIENT_STATE_CONNECTED)
		{
			pThis->OutputLog("当前视频源连接成功!\n");
		}
		/*else if (_frameInfo->codec == EASY_STREAM_CLIENT_STATE_EXIT)
		{
			pThis->OutputLog("当前视频源已正常断开连接!\n");
		}*/
		else if (_frameInfo->codec == EASY_STREAM_CLIENT_STATE_CONNECT_FAILED)
		{
			pThis->OutputLog("当前视频源连接失败!\n");
		}
		else if (_frameInfo->codec == EASY_STREAM_CLIENT_STATE_CONNECTING)
		{
			pThis->OutputLog("当前视频源连接中...\n");
		}
		else if (_frameInfo->codec == EASY_STREAM_CLIENT_STATE_CONNECTED)
		{
			pThis->OutputLog("当前视频源连接成功.\n");
		}
		else if (_frameInfo->codec == EASY_STREAM_CLIENT_STATE_CONNECT_ABORT)
		{
			pThis->OutputLog("当前视频源连接异常中断.\n");
		}
	}
	else if (_frameType == EASY_SDK_MEDIA_INFO_FLAG)
	{
		EASY_MEDIA_INFO_T* pMediaInfo = (EASY_MEDIA_INFO_T*)pBuf;

		//memcpy(&pChannel->mediaInfo, pMediaInfo, sizeof(EASY_MEDIA_INFO_T));// pChannel = pMediaInfo->u32AudioCodec;

	}

	return 0;
}

int CALLBACK __AudioDataCallBack(void* userptr, char* pbuf, const int bufsize)
{
	GB28181_CHANNEL_T* pChannel = (GB28181_CHANNEL_T*)userptr;
	if (NULL == pChannel)		return 0;
	CEasyGBDDemoDlg* pThis = (CEasyGBDDemoDlg*)pChannel->userptr;
	if (NULL == pThis)			return 0;

	pThis->LockGB28181();
	if (pThis->mGB28181Device.isStart && pChannel->sendStatus == 1) {
		if (pChannel->mediaInfo.u32AudioCodec == 0)
		{
			pChannel->mediaInfo.u32AudioCodec = EASY_SDK_AUDIO_CODEC_G711U;
			libGB28181Device_SetAudioFormat(pChannel->id, EASY_SDK_AUDIO_CODEC_G711U, 8000, 1, 16);
		}
		libGB28181Device_AddAudioData(pChannel->id, EASY_SDK_AUDIO_CODEC_G711U, (char*)pbuf, bufsize, bufsize);
	}
	pThis->UnlockGB28181();
	return 0;
}

#ifdef _WIN32
DWORD WINAPI __VideoRenderThread(void* lpParam)
#else
void* __LocalVideoRenderThread(void* lpParam)
#endif
{
	OSTHREAD_OBJ_T* pThread = (OSTHREAD_OBJ_T*)lpParam;
	CEasyGBDDemoDlg* pThis = (CEasyGBDDemoDlg*)pThread->userPtr;
	pThread->flag = THREAD_STATUS_RUNNING;

	while (pThread->flag != THREAD_STATUS_EXIT)
	{
		int ret = pThis->ProcessLocalVideoFromQueue(0);
		if (ret < 0)
		{
			if (NULL != pThis->mFrameEvent)
			{
				WaitForSingleObject(pThis->mFrameEvent, 50);
			}
			else
			{
				Sleep(5);
			}
		}
	}

	pThis->ProcessLocalVideoFromQueue(1);

	pThread->flag = THREAD_STATUS_INIT;


	return 0;
}

bool CEasyGBDDemoDlg::PrepareOpenSource(int& sourceTypeOut, char* urlOut, int urlSize, int& audioDeviceIndex, CString& errorMsg)
{
	sourceTypeOut = -1;
	audioDeviceIndex = -1;
	if (NULL == urlOut || urlSize <= 0)
	{
		return false;
	}
	urlOut[0] = '\0';
	if (NULL != pGBDVideoDlg)
	{
		localVideoRender.renderHwnd = pGBDVideoDlg->GetSafeHwnd();
	}

	int nIndex = (NULL != pComboxSourceType) ? pComboxSourceType->GetCurSel() : -1;
	if (nIndex == 0)
	{
		if (pComboxCameraList->GetCount() < 1 || pComboxAudioList->GetCount() < 1)
		{
			errorMsg = TEXT("没有找到视频或音频采集设备");
			return false;
		}

		if (pComboxCameraList->GetCurSel() < 0 || pComboxAudioList->GetCurSel() < 0)
		{
			errorMsg = TEXT("请选择视频和音频采集设备");
			return false;
		}

		wchar_t wszCamera[1024] = { 0 };
		pComboxCameraList->GetWindowText(wszCamera, _countof(wszCamera));
		char szCamera[980] = { 0 };
		if (!WCharToMByteEx(wszCamera, szCamera, _countof(szCamera)) || '\0' == szCamera[0])
		{
			errorMsg = TEXT("请选择有效的视频采集设备");
			return false;
		}
		_snprintf_s(urlOut, (size_t)urlSize, _TRUNCATE, "video=%s", szCamera);
		audioDeviceIndex = pComboxAudioList->GetCurSel();
	}
	else if (nIndex > 2 || nIndex < 0)
	{
		errorMsg = TEXT("选择类型错误");
		return false;
	}
	else
	{
		GetEditText(urlOut, urlSize, pEdtSourceURL);

		bool isLocalFile = false;
		if ('\0' != urlOut[0])
		{
			wchar_t wszLocalPath[1024] = { 0 };
			if (MByteToWChar(urlOut, wszLocalPath, _countof(wszLocalPath)) && '\0' != wszLocalPath[0])
			{
				DWORD dwAttr = GetFileAttributesW(wszLocalPath);
				isLocalFile = (INVALID_FILE_ATTRIBUTES != dwAttr) && (0 == (dwAttr & FILE_ATTRIBUTE_DIRECTORY));
			}
		}

		if ('\0' == urlOut[0] || (!isLocalFile && (int)strlen(urlOut) < 16))
		{
			errorMsg = TEXT("请输入有效的流地址或选择本地视频文件");
			if (NULL != pEdtSourceURL)	pEdtSourceURL->SetFocus();
			urlOut[0] = '\0';
			return false;
		}
	}

	sourceTypeOut = nIndex;
	return true;
}

bool CEasyGBDDemoDlg::OpenSourceInternal(int nIndex, const char* szURL, int audioDeviceIndex)
{
	sourceType = nIndex;
	mGB28181Device.pChannel.userptr = this;
	mPreviewStartTick = GetTickCount64();
	mFirstFrameRendered = false;
	findLocalKeyframe = false;

	// 开启阶段就允许回调入队，避免连接初期到达的首个关键帧因 isPreview 仍为 false 被丢弃
	isPreview = true;

	// 先启动渲染线程，首个关键帧到达后可立即解码显示
	if (NULL == pRenderThread)
	{
		CreateOSThread(&pRenderThread, __VideoRenderThread, this, 0);
	}

	// rtsp
	if (streamClientHandle == NULL)
	{
		EasyStreamClient_Init(&streamClientHandle, 0);
		if (NULL == streamClientHandle)
		{
			return false;
		}

		EasyStreamClient_SetAudioEnable(streamClientHandle, 1);
		if (nIndex == 1)
		{
			EasyStreamClient_SetAudioOutFormat(streamClientHandle, EASY_SDK_AUDIO_CODEC_G711U, 8000, 1);
		}

		EasyStreamClient_SetCallback(streamClientHandle, __EasyStreamClientCallBack);

		STREAM_SESSION_T* pSession = new STREAM_SESSION_T;
		pSession->pChannel = &mGB28181Device.pChannel;
		pSession->pThis = this;
		pSession->active = 1;
		mStreamSession = pSession;

		ULONGLONG openStartTick = GetTickCount64();
		EasyStreamClient_OpenStream(streamClientHandle, (char*)szURL, EASY_RTP_OVER_TCP, pSession, 1000, 20, 1);
		OutputLog("视频源打开返回耗时: %u ms\n", (unsigned int)(GetTickCount64() - openStartTick));
	}

	// 音频采集放在视频流启动之后，避免打开音频设备阻塞视频首帧显示
	if (nIndex == 0 && NULL != szURL && '\0' != szURL[0])
	{
		int openDeviceRet = libAudioCapturer_OpenAudioCaptureDevice(audioDeviceIndex);
		if (openDeviceRet == 0)
		{
			mAudioOpened = true;

			int samplerate = 8000;			// 采样率
			int bitPerSamples = 16;			// 采样精度
			int channels = 1;				// 通道数
			int pcm_buf_size_per_sec = samplerate * bitPerSamples * channels / 8;			// 每秒数据量		比如8000*16*1/8=16000
			int pcm_buf_size_per_ms = pcm_buf_size_per_sec / 1000;							// 每毫秒数据量		16000/1000=16
			int interval_ms = 20;															// 间隔20毫秒
			int bytes_per_20ms = pcm_buf_size_per_ms * interval_ms;							// 每20毫秒数据量

			unsigned int audioCodec = AUDIO_CODEC_ID_MULAW;

			libAudioCapturer_StartAudioCapture(audioCodec, bytes_per_20ms,
				samplerate, bitPerSamples, channels, __AudioDataCallBack, &mGB28181Device.pChannel);

			libGB28181Device_SetAudioFormat(mGB28181Device.pChannel.id, EASY_SDK_AUDIO_CODEC_G711U, 8000, 1, 16);
		}
	}
	return true;
}

bool CEasyGBDDemoDlg::OpenSource()
{
	int nIndex = -1;
	int audioDeviceIndex = -1;
	char szURL[1024] = { 0 };
	CString errorMsg;
	if (!PrepareOpenSource(nIndex, szURL, sizeof(szURL), audioDeviceIndex, errorMsg))
	{
		if (!errorMsg.IsEmpty())
		{
			MessageBox(errorMsg);
		}
		return false;
	}

	bool ok = OpenSourceInternal(nIndex, szURL, audioDeviceIndex);
	if (!ok)
	{
		CloseSource();
		sourceType = -1;
	}
	return ok;
}

DWORD WINAPI CEasyGBDDemoDlg::StreamDeinitThreadProc(void* lpParam)
{
	STREAM_DEINIT_TASK* pTask = (STREAM_DEINIT_TASK*)lpParam;
	if (NULL == pTask)
	{
		return 0;
	}

	HRESULT hrCo = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	EasyStreamClient_Deinit(pTask->handle);
	if (SUCCEEDED(hrCo))
	{
		CoUninitialize();
	}

	delete pTask->pSession;
	delete pTask;
	return 0;
}

bool CEasyGBDDemoDlg::CloseSource()
{
	isPreview = false;
	findLocalKeyframe = false;

	// 先屏蔽旧流回调，避免释放期间回调访问正在销毁的渲染资源
	STREAM_SESSION_T* pSession = mStreamSession;
	mStreamSession = NULL;
	if (NULL != pSession)
	{
		InterlockedExchange(&pSession->active, 0);
	}

	if (NULL != streamClientHandle)
	{
		Easy_Handle handleToClose = streamClientHandle;
		streamClientHandle = NULL;

		STREAM_DEINIT_TASK* pTask = new STREAM_DEINIT_TASK;
		pTask->handle = handleToClose;
		pTask->pSession = pSession;
		pSession = NULL;

		HANDLE hDeinitThread = CreateThread(NULL, 0, StreamDeinitThreadProc, pTask, 0, NULL);
		if (NULL != hDeinitThread)
		{
			// 虚拟摄像头等设备停止出帧时，底层取流线程可能阻塞，导致 Deinit 长时间不返回；
			// 超时后不再等待，由后台线程在退出时自行回收资源，保证关闭预览不卡死
			DWORD waitRet = WaitForSingleObject(hDeinitThread, STREAM_DEINIT_WAIT_TIMEOUT_MS);
			if (WAIT_OBJECT_0 != waitRet)
			{
				OutputLog("视频源释放超时，已转入后台释放\n");
			}
			CloseHandle(hDeinitThread);
		}
		else
		{
			EasyStreamClient_Deinit(handleToClose);
			delete pTask->pSession;
			delete pTask;
		}
	}
	else if (NULL != pSession)
	{
		delete pSession;
	}

	if (mAudioOpened)
	{
		libAudioCapturer_StopAudioCapture();
		libAudioCapturer_CloseAudioCaptureDevice();
		mAudioOpened = false;
	}

	if (pRenderThread)
	{
		if (NULL != mFrameEvent)
		{
			SetEvent(mFrameEvent);
		}
		DeleteOSThread(&pRenderThread);
		pRenderThread = NULL;
	}
	if (localVideoRender.transcodeHandle)
	{
		TransCode_Release(&localVideoRender.transcodeHandle);
		localVideoRender.transcodeHandle = NULL;
	}
	if (localVideoRender.d3dHandle)
	{
		D3D_Release(&localVideoRender.d3dHandle);
		localVideoRender.d3dHandle = NULL;
	}
	sourceType = -1;
	return true;
}

void CEasyGBDDemoDlg::StartPreviewOperation(int action)
{
	if (mPreviewBusy)
	{
		return;
	}

	mPreviewAction = action;
	mPreviewResult = 0;
	mPreviewError[0] = '\0';
	mPreviewBusy = true;
	UpdateSelectFileButton();

	if (NULL != pMfcBtnPreview)
	{
		pMfcBtnPreview->EnableWindow(FALSE);
		pMfcBtnPreview->SetWindowTextW(action == PREVIEW_ACTION_OPEN ? TEXT("开启中...") : TEXT("关闭中..."));
	}
	if (NULL != pMfcBtnStartup)
	{
		pMfcBtnStartup->EnableWindow(FALSE);
	}
	if (action == PREVIEW_ACTION_OPEN)
	{
		if (NULL != pComboxSourceType)	pComboxSourceType->EnableWindow(FALSE);
		OutputLog("正在开启预览...\n");
	}
	else
	{
		OutputLog("正在关闭预览...\n");
	}

	mPreviewOpThread = CreateThread(NULL, 0, PreviewOpThreadProc, this, 0, NULL);
	if (NULL == mPreviewOpThread)
	{
		mPreviewBusy = false;
		UpdateSelectFileButton();
		if (action == PREVIEW_ACTION_OPEN)
		{
			if (NULL != pComboxSourceType)	pComboxSourceType->EnableWindow(TRUE);
			sourceType = -1;
		}
		if (NULL != pMfcBtnPreview)
		{
			pMfcBtnPreview->EnableWindow(TRUE);
			pMfcBtnPreview->SetWindowTextW(isPreview ? TEXT("关闭预览") : TEXT("开启预览"));
		}
		if (NULL != pMfcBtnStartup)
		{
			pMfcBtnStartup->EnableWindow(TRUE);
		}
		MessageBox(TEXT("创建预览操作线程失败"));
	}
}

DWORD WINAPI CEasyGBDDemoDlg::PreviewOpThreadProc(void* lpParam)
{
	CEasyGBDDemoDlg* pThis = (CEasyGBDDemoDlg*)lpParam;
	if (NULL == pThis)
	{
		return 0;
	}

	// 采集库/解码库可能使用COM，保持与原UI线程一致的初始化环境
	HRESULT hrCo = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

	if (pThis->mPreviewAction == PREVIEW_ACTION_OPEN)
	{
		bool ok = pThis->OpenSourceInternal(pThis->mPreviewSourceType, pThis->mPreviewURL, pThis->mPreviewAudioDeviceIndex);
		if (!ok)
		{
			pThis->CloseSource();
			pThis->sourceType = -1;
			pThis->mPreviewResult = -1;
			SafeStrCopy(pThis->mPreviewError, sizeof(pThis->mPreviewError), "打开视频源失败");
		}
		else
		{
			pThis->mPreviewResult = 0;
		}
	}
	else
	{
		pThis->CloseSource();
		pThis->mPreviewResult = 0;
	}

	if (SUCCEEDED(hrCo))
	{
		CoUninitialize();
	}

	pThis->PostMessage(WM_PREVIEW_OP_DONE);
	return 0;
}

void CEasyGBDDemoDlg::OnSysCommand(UINT nID, LPARAM lParam)
{
	if ((nID & 0xFFF0) == IDM_ABOUTBOX)
	{
		CAboutDlg dlgAbout;
		dlgAbout.DoModal();
	}
	else
	{
		CDialogEx::OnSysCommand(nID, lParam);
	}
}

// 如果向对话框添加最小化按钮，则需要下面的代码
//  来绘制该图标。  对于使用文档/视图模型的 MFC 应用程序，
//  这将由框架自动完成。

void CEasyGBDDemoDlg::OnPaint()
{
	if (IsIconic())
	{
		CPaintDC dc(this); // 用于绘制的设备上下文

		SendMessage(WM_ICONERASEBKGND, reinterpret_cast<WPARAM>(dc.GetSafeHdc()), 0);

		// 使图标在工作区矩形中居中
		int cxIcon = GetSystemMetrics(SM_CXICON);
		int cyIcon = GetSystemMetrics(SM_CYICON);
		CRect rect;
		GetClientRect(&rect);
		int x = (rect.Width() - cxIcon + 1) / 2;
		int y = (rect.Height() - cyIcon + 1) / 2;

		// 绘制图标
		dc.DrawIcon(x, y, m_hIcon);
	}
	else
	{
		CDialogEx::OnPaint();
	}
}

//当用户拖动最小化窗口时系统调用此函数取得光标
//显示。
HCURSOR CEasyGBDDemoDlg::OnQueryDragIcon()
{
	return static_cast<HCURSOR>(m_hIcon);
}



void CEasyGBDDemoDlg::OnBnClickedButtonStart()
{
	// TODO: 在此添加控件通知处理程序代码
	if (mPreviewBusy)
	{
		return;
	}
	if (!isPreview)
	{
		MessageBox(TEXT("请先开启预览！"));
		return;
	}

	wchar_t wszServerSipId[32] = { 0 };
	char szServerSipId[32] = { 0 };
	pEdtServerSipID->GetWindowTextW(wszServerSipId, _countof(wszServerSipId));
	WCharToMByte(wszServerSipId, szServerSipId, _countof(szServerSipId));

	wchar_t wszServerIP[64] = { 0 };
	char szServerIP[64] = { 0 };
	pEdtServerIP->GetWindowTextW(wszServerIP, _countof(wszServerIP));
	WCharToMByte(wszServerIP, szServerIP, _countof(szServerIP));

	wchar_t wszServerPort[16] = { 0 };
	char szServerPort[16] = { 0 };
	pEdtServerPort->GetWindowTextW(wszServerPort, _countof(wszServerPort));
	WCharToMByte(wszServerPort, szServerPort, _countof(szServerPort));

	wchar_t wszRegExpire[16] = { 0 };
	char szRegExpire[16] = { 0 };
	pEdtRegExpire->GetWindowTextW(wszRegExpire, _countof(wszRegExpire));
	WCharToMByte(wszRegExpire, szRegExpire, _countof(szRegExpire));

	wchar_t wszHeartbeatCount[16] = { 0 };
	char szHeartbeatCount[16] = { 0 };
	pEdtHeartbeatCount->GetWindowTextW(wszHeartbeatCount, _countof(wszHeartbeatCount));
	WCharToMByte(wszHeartbeatCount, szHeartbeatCount, _countof(szHeartbeatCount));

	wchar_t wszHeartbeatInterval[16] = { 0 };
	char szHeartbeatInterval[16] = { 0 };
	pEdtHeartbeatInterval->GetWindowTextW(wszHeartbeatInterval, _countof(wszHeartbeatInterval));
	WCharToMByte(wszHeartbeatInterval, szHeartbeatInterval, _countof(szHeartbeatInterval));

	int protocol = pComboxProtocol->GetCurSel();

	wchar_t wszPassword[32] = { 0 };
	char szPassword[32] = { 0 };
	pEdtPassword->GetWindowTextW(wszPassword, _countof(wszPassword));
	WCharToMByte(wszPassword, szPassword, _countof(szPassword));

	wchar_t wszLocalSipID[32] = { 0 };
	char szLocalSipID[32] = { 0 };
	pEdtLocalSipID->GetWindowTextW(wszLocalSipID, _countof(wszLocalSipID));
	WCharToMByte(wszLocalSipID, szLocalSipID, _countof(szLocalSipID));

	wchar_t wszLocalPort[16] = { 0 };
	char szLocalPort[16] = { 0 };
	pEdtLocalPort->GetWindowTextW(wszLocalPort, _countof(wszLocalPort));
	WCharToMByte(wszLocalPort, szLocalPort, _countof(szLocalPort));

	wchar_t wszDeviceName[128] = { 0 };
	char szDeviceName[128] = { 0 };
	pEdtDeviceName->GetWindowTextW(wszDeviceName, _countof(wszDeviceName));
	WCharToMByte(wszDeviceName, szDeviceName, _countof(szDeviceName));

	wchar_t wszSourceURL[1024] = { 0 };
	char szSourceURL[1024] = { 0 };
	pEdtSourceURL->GetWindowTextW(wszSourceURL, _countof(wszSourceURL));
	WCharToMByte(wszSourceURL, szSourceURL, _countof(szSourceURL));

	if (!mGB28181Device.isStart)
	{
		// 保持配置
		XmlConfig	cfg;
		XML_CONFIG_T	config;
		memset(&config, 0x00, sizeof(config));
		SafeStrCopy(config.serverSipID, sizeof(config.serverSipID), szServerSipId);
		wchar_t wszServerSipSerial[16] = { 0 };
		pEdtServerSipDomain->GetWindowTextW(wszServerSipSerial, _countof(wszServerSipSerial));
		WCharToMByte(wszServerSipSerial, config.serverDomain, _countof(config.serverDomain));
		SafeStrCopy(config.serverIP, sizeof(config.serverIP), szServerIP);
		config.serverSipPort = atoi(szServerPort);
		config.registerExpire = atoi(szRegExpire);
		config.heartbeatCount = atoi(szHeartbeatCount);
		config.heartbeatInterval = atoi(szHeartbeatInterval);
		SafeStrCopy(config.protocol, sizeof(config.protocol), protocol == 0 ? "UDP" : "TCP");
		SafeStrCopy(config.password, sizeof(config.password), szPassword);
		SafeStrCopy(config.localSipID, sizeof(config.localSipID), szLocalSipID);
		config.localPort = atoi(szLocalPort);
		SafeStrCopy(config.deviceName, sizeof(config.deviceName), szDeviceName);
		SafeStrCopy(config.sourcePath, sizeof(config.sourcePath), szSourceURL);

		wchar_t wszChannelID[32] = { 0 };
		pEdtChannel->GetWindowTextW(wszChannelID, _countof(wszChannelID));
		WCharToMByte(wszChannelID, config.channels.cid, _countof(config.channels.cid));

		cfg.SaveConfig(SERVER_CONFIG_FILENAME, &config);

		int ret = Startup(szServerSipId, config.serverDomain, szServerIP, atoi(szServerPort), atoi(szRegExpire), atoi(szHeartbeatCount), atoi(szHeartbeatInterval),
			protocol, szPassword, szLocalSipID, atoi(szLocalPort), szDeviceName, szSourceURL, &config.channels);
		if (ret < 0)
		{
			return;
		}
		pBtnStartup->SetWindowTextW(TEXT("停止"));
	}
	else
	{
		Shutdown();
		pBtnStartup->SetWindowTextW(TEXT("开始"));
	}

	/*pBtnStartup->EnableWindow(FALSE);
	pBtnShutdown->EnableWindow(TRUE);*/
}


void CEasyGBDDemoDlg::OnBnClickedButtonShutdown()
{
	if (mPreviewBusy)
	{
		return;
	}
	Shutdown();

	/*pBtnStartup->EnableWindow(TRUE);
	pBtnShutdown->EnableWindow(FALSE);*/
}


int CEasyGBDDemoDlg::OutputLog(char* szFormat, ...)
{
	char	pbuf[1024] = { 0 };

	va_list args;
	va_start(args, szFormat);
	vsnprintf(pbuf, sizeof(pbuf) - 1, szFormat, args);
	va_end(args);



	LockLogMutex();
	mLogVector.push_back(pbuf);
	UnlockLogMutex();

	// 合并日志刷新通知，避免高频日志造成窗口消息队列堆积
	if (0 == InterlockedExchange(&mLogPostPending, 1))
	{
		if (!PostMessage(WM_UPDATE_LOG))
		{
			InterlockedExchange(&mLogPostPending, 0);
		}
	}

	return 0;
}

LRESULT CEasyGBDDemoDlg::OnUpdateLog(WPARAM, LPARAM)
{

	OutputLog2UI();
	return 0;
}

void CEasyGBDDemoDlg::OutputLog2UI()
{
	InterlockedExchange(&mLogPostPending, 0);

	// 锁内仅交换日志容器，UI 操作放到锁外批量执行
	LOG_VECTOR logs;
	LockLogMutex();
	logs.swap(mLogVector);
	UnlockLogMutex();

	if (logs.empty() || NULL == pRichEditLog)
	{
		return;
	}

	CStringW text;
	for (LOG_VECTOR::iterator it = logs.begin(); it != logs.end(); ++it)
	{
		wchar_t wszBuf[1024] = { 0 };
		if (MByteToWChar(it->c_str(), wszBuf, _countof(wszBuf)))
		{
			text += wszBuf;
		}
	}
	if (text.IsEmpty())
	{
		return;
	}

	// 单批日志超过上限时仅保留最后部分
	if (text.GetLength() > LOG_MAX_CHARS)
	{
		text = text.Right(LOG_MAX_CHARS);
	}

	// 追加前先裁剪最早的内容，保证 UI 中文本长度有上限
	int curLen = pRichEditLog->GetWindowTextLength();
	int removeChars = curLen + text.GetLength() - LOG_MAX_CHARS;
	if (removeChars > 0 && curLen > 0)
	{
		if (removeChars > curLen)	removeChars = curLen;
		pRichEditLog->SetSel(0, removeChars);
		pRichEditLog->ReplaceSel(TEXT(""));
	}

	pRichEditLog->SetSel(-1, -1);
	pRichEditLog->ReplaceSel(text);
	pRichEditLog->SetSel(-1, -1);
}



int CALLBACK __GB28181DeviceCALLBACK(void* userPtr, void* recordPtr, int channelId, int eventType, char* eventParams, int paramLength)
{
	if (channelId < 0)		return 0;

	GB28181_DEVICE_T* pGB28181Device = (GB28181_DEVICE_T*)userPtr;
	GB28181_CHANNEL_T* pChannel = &pGB28181Device->pChannel;

	if (NULL == pChannel)		return 0;

	CEasyGBDDemoDlg* pThis = (CEasyGBDDemoDlg*)pChannel->userptr;
	if (NULL == pThis)		return 0;

	if (GB28181_DEVICE_EVENT_CONNECTING == eventType)
	{
		pThis->OutputLog("GB/T28181服务连接中...  %s\n", eventParams);

	}
	else if (GB28181_DEVICE_EVENT_REGISTER_ING == eventType)
	{
		pThis->OutputLog("GB/T28181 注册中....\n");
	}
	else if (GB28181_DEVICE_EVENT_REGISTER_TIMEOUT == eventType)
	{
		pThis->OutputLog("GB/T28181 注册超时....\n");
	}
	if (GB28181_DEVICE_EVENT_REGISTER_OK == eventType)
	{
		pThis->OutputLog("GB/T28181 注册成功.\n");
	}
	else if (GB28181_DEVICE_EVENT_REGISTER_AUTH_FAIL == eventType)
	{
		pThis->OutputLog("GB/T28181 鉴权失败.\n");
	}

	else if (GB28181_DEVICE_EVENT_START_AUDIO_VIDEO == eventType)
	{
		pThis->OutputLog("GB/T28181 请求视频.  ID: %s\n", eventParams);
		pThis->LockGB28181();
		pChannel->sendStatus = 1;
		pThis->UnlockGB28181();
	}
	else if (GB28181_DEVICE_EVENT_STOP_AUDIO_VIDEO == eventType)
	{
		pThis->OutputLog("GB/T28181 停止视频.  ID: %s\n", eventParams);
		pThis->LockGB28181();
		pChannel->sendStatus = 0;
		pThis->UnlockGB28181();
	}
	else if (GB28181_DEVICE_EVENT_TALK_AUDIO_DATA == eventType)
	{
		pThis->OutputLog("GB/T28181 音频对讲数据...  size:%d\n", paramLength);

		static FILE* f = fopen("1_talk.pcm", "wb");
		if (f)
		{
			fwrite(eventParams, 1, paramLength, f);
		}

	}
	else if (GB28181_DEVICE_EVENT_SUBSCRIBE_ALARM == eventType)
	{
		pThis->OutputLog("GB/T28181 订阅报警:%d.\n", paramLength);
	}
	else if (GB28181_DEVICE_EVENT_SUBSCRIBE_CATALOG == eventType)
	{
		pThis->OutputLog("GB/T28181 订阅目录:%d.\n", paramLength);
	}
	else if (GB28181_DEVICE_EVENT_SUBSCRIBE_MOBILEPOSITION == eventType)
	{
		pThis->OutputLog("GB/T28181 订阅位置:%d.\n", paramLength);
	}
	//

	return 0;
}



int		CEasyGBDDemoDlg::Startup(const char* serverSIPId, const char* serverSIPDomain, const char* serverIP, const int serverPort,
								const int reg_expires, const int heartbeatCount, const int heartbeatInterval,
								const int protocol, const char* password,
								const char* localSIPId, const int localPort, 
								const char* deviceName, const char* sourceURL, XML_CHANNEL_T *channels)
{
	int ret = 0;

	OutputLog("启动中...\n");
	if (!mGB28181Device.isStart)
	{
		// 每次启动复位通道运行状态，保留回调上下文指针
		LockGB28181();
		mGB28181Device.pChannel.userptr = this;
		mGB28181Device.pChannel.id = 0;
		mGB28181Device.pChannel.sendStatus = 0;
		mGB28181Device.pChannel.videoCodec = 0;
		mGB28181Device.pChannel.videoFrameNum = 0;
		memset(&mGB28181Device.pChannel.mediaInfo, 0x00, sizeof(EASY_MEDIA_INFO_T));
		mGB28181Device.pChannel.longitude = 121.29;
		mGB28181Device.pChannel.latitude = 31.14;
		UnlockGB28181();

		GB28181_DEVICE_INFO_T   gb28181DeviceInfo;
		memset(&gb28181DeviceInfo, 0x00, sizeof(GB28181_DEVICE_INFO_T));
		SafeStrCopy(gb28181DeviceInfo.device_name, sizeof(gb28181DeviceInfo.device_name), deviceName);

		gb28181DeviceInfo.version = 0;
		SafeStrCopy(gb28181DeviceInfo.server_id, sizeof(gb28181DeviceInfo.server_id), serverSIPId);
		SafeStrCopy(gb28181DeviceInfo.server_domain, sizeof(gb28181DeviceInfo.server_domain), serverSIPDomain);
		SafeStrCopy(gb28181DeviceInfo.server_ip, sizeof(gb28181DeviceInfo.server_ip), serverIP);
		gb28181DeviceInfo.server_port = serverPort;
		gb28181DeviceInfo.reg_expires = reg_expires;
		gb28181DeviceInfo.heartbeat_count = heartbeatCount;
		gb28181DeviceInfo.heartbeat_interval = heartbeatInterval;
		gb28181DeviceInfo.protocol = protocol; //0 - udp; 1 - tcp
		gb28181DeviceInfo.media_protocol = protocol;
		SafeStrCopy(gb28181DeviceInfo.password, sizeof(gb28181DeviceInfo.password), password);
		gb28181DeviceInfo.log_enable = 1;         // log enable flag
		gb28181DeviceInfo.log_level = 0;          // log level(0:TRACE,1:DEBUG,2:INFO,3:WARNING,4:ERROR,5:FATAL)

		SafeStrCopy(gb28181DeviceInfo.device_id, sizeof(gb28181DeviceInfo.device_id), localSIPId);
		gb28181DeviceInfo.localSipPort = localPort;

		gb28181DeviceInfo.channel_nums = 1;
		int i = 0;
		SafeStrCopy(gb28181DeviceInfo.channel[i].id, sizeof(gb28181DeviceInfo.channel[i].id), channels->cid);
		SafeStrCopy(gb28181DeviceInfo.channel[i].name, sizeof(gb28181DeviceInfo.channel[i].name), "EasyIPC");
		SafeStrCopy(gb28181DeviceInfo.channel[i].model, sizeof(gb28181DeviceInfo.channel[i].model), "EasyGBD");
		_snprintf_s(gb28181DeviceInfo.channel[i].owner, sizeof(gb28181DeviceInfo.channel[i].owner), _TRUNCATE, "Owner %02d", i + 1);
		SafeStrCopy(gb28181DeviceInfo.channel[i].manufacturer, sizeof(gb28181DeviceInfo.channel[i].manufacturer), "TSINGSEE");

		int createRet = libGB28181Device_Create(&gb28181DeviceInfo/*为NULL则表示从当前目录下读取config.xml*/, __GB28181DeviceCALLBACK, (void*)&mGB28181Device);
		if (0 != createRet)
		{
			OutputLog("创建GB28181设备失败: %d\n", createRet);
			mGB28181Device.isStart = false;
			return -998;
		}

		LockGB28181();
		mGB28181Device.isStart = true;
		UnlockGB28181();

		if (sourceType < 0)
		{
			if (!OpenSource())
			{
				LockGB28181();
				mGB28181Device.isStart = false;
				UnlockGB28181();
				libGB28181Device_Release();
				sourceType = -1;
				return -999;
			}
		}

		OutputLog("已启动..\n");
	}
	else
	{
		OutputLog("启动中...\n");
		ret = -1000;
		return ret;
	}


	return ret;
}
void	CEasyGBDDemoDlg::Shutdown()
{
	//if (mGB28181DeviceList.pGB28181Device)
	//{
	//	for (int i = 0; i < mGB28181DeviceList.nDeviceNum; i++)
	//	{
	//		for (int ch = 0; ch < MAX_GB28181_CHANNEL_NUM; ch++)
	//		{
	//			if (0 == strcmp(mGB28181DeviceList.pGB28181Device[i].pChannel[ch].sourceURL, "\0"))    continue;

	//			mGB28181DeviceList.pGB28181Device[i].pChannel[ch].sendStatus = 0;

	//			EasyStreamClient_Deinit(mGB28181DeviceList.pGB28181Device[i].pChannel[ch].streamClientHandle);
	//			mGB28181DeviceList.pGB28181Device[i].pChannel[ch].streamClientHandle = NULL;

	//			//ATC_Deinit(&mGB28181Device.pChannel[i].atcHandle);

	//			if (NULL != mGB28181DeviceList.pGB28181Device[i].pChannel[ch].fDat)
	//			{
	//				fclose(mGB28181DeviceList.pGB28181Device[i].pChannel[ch].fDat);
	//				mGB28181DeviceList.pGB28181Device[i].pChannel[ch].fDat = NULL;
	//			}
	//		}

	//		delete[]mGB28181DeviceList.pGB28181Device[i].pChannel;
	//		mGB28181DeviceList.pGB28181Device[i].pChannel = NULL;
	//	}

	//	delete[]mGB28181DeviceList.pGB28181Device;
	//	mGB28181DeviceList.pGB28181Device = NULL;
	//}

	if (!mGB28181Device.isStart)
	{
		return;
	}
	OutputLog("停止中...\n");

	// 先停止向GB28181推送，并阻止回调继续访问库
	LockGB28181();
	mGB28181Device.pChannel.sendStatus = 0;
	mGB28181Device.isStart = false;
	UnlockGB28181();

	// 未开启预览时先关闭采集源，确保回调完全停止后再释放设备
	if (!isPreview)
	{
		CloseSource();
		if (NULL != pComboxSourceType)	pComboxSourceType->EnableWindow(TRUE);
	}

	libGB28181Device_Release();

	if (NULL != mGB28181Device.pChannel.fDat)
	{
		fclose(mGB28181Device.pChannel.fDat);
		mGB28181Device.pChannel.fDat = NULL;
	}

	// 复位通道运行状态，保证再次启动时重新设置音视频格式
	LockGB28181();
	mGB28181Device.pChannel.sendStatus = 0;
	mGB28181Device.pChannel.videoCodec = 0;
	mGB28181Device.pChannel.videoFrameNum = 0;
	memset(&mGB28181Device.pChannel.mediaInfo, 0x00, sizeof(EASY_MEDIA_INFO_T));
	UnlockGB28181();

	OutputLog("已停止.\n");
}

void CEasyGBDDemoDlg::OnDestroy()
{
	CDialogEx::OnDestroy();

	// 等待正在进行的预览开关操作完成，避免释放后仍访问资源
	if (NULL != mPreviewOpThread)
	{
		WaitForSingleObject(mPreviewOpThread, INFINITE);
		CloseHandle(mPreviewOpThread);
		mPreviewOpThread = NULL;
		mPreviewBusy = false;
	}

	CloseSource();
	libAudioCapturer_Deinit();
	Shutdown();
	if (NULL != mFrameEvent)
	{
		CloseHandle(mFrameEvent);
		mFrameEvent = NULL;
	}
	DeinitMutex(&mLogMutex);
	DeinitMutex(&mutexLocalFrame);
	DeinitMutex(&mutexGB28181);

	if (pGBDVideoDlg)
	{
		pGBDVideoDlg->DestroyWindow();
		delete pGBDVideoDlg;
		pGBDVideoDlg = NULL;
	}
}



void CEasyGBDDemoDlg::OnBnClickedButtonBrowse()
{
	if (mPreviewBusy)
	{
		return;
	}

	if (!isPreview)
	{
		int nIndex = -1;
		int audioDeviceIndex = -1;
		char szURL[1024] = { 0 };
		CString errorMsg;
		if (!PrepareOpenSource(nIndex, szURL, sizeof(szURL), audioDeviceIndex, errorMsg))
		{
			if (!errorMsg.IsEmpty())
			{
				MessageBox(errorMsg);
			}
			sourceType = -1;
			return;
		}

		mPreviewSourceType = nIndex;
		mPreviewAudioDeviceIndex = audioDeviceIndex;
		SafeStrCopy(mPreviewURL, sizeof(mPreviewURL), szURL);
		StartPreviewOperation(PREVIEW_ACTION_OPEN);
	}
	else
	{
		if (!mGB28181Device.isStart)
		{
			StartPreviewOperation(PREVIEW_ACTION_CLOSE);
		}
		else
		{
			MessageBox(TEXT("在启动中，不可关闭"));
			return;
		}
	}

	//wchar_t szDefaultOpenPath[MAX_PATH] = { 0 };
	//MByteToWChar(globalRecordingPath, szDefaultOpenPath, sizeof(szDefaultOpenPath) / sizeof(szDefaultOpenPath[0]));

	//CFileDialog file(TRUE, NULL, NULL, OFN_HIDEREADONLY | OFN_OVERWRITEPROMPT, L"媒体文件(*.*)|*.*||");
	////file.m_ofn.lpstrInitialDir = szDefaultOpenPath;
	//if (file.DoModal() != IDOK)		return;

	////获取文件名称
	//file.GetFileName();
	////获取文件路径,此处只想说明下file.GetPathName()的返回值类型。
	//CString filePath = file.GetPathName();

	//pEdtSourceURL->SetWindowTextW(filePath);
}

LRESULT CEasyGBDDemoDlg::OnPreviewOpDone(WPARAM, LPARAM)
{
	if (NULL != mPreviewOpThread)
	{
		WaitForSingleObject(mPreviewOpThread, INFINITE);
		CloseHandle(mPreviewOpThread);
		mPreviewOpThread = NULL;
	}
	mPreviewBusy = false;

	if (mPreviewAction == PREVIEW_ACTION_OPEN)
	{
		if (0 == mPreviewResult)
		{
			isPreview = true;
			if (NULL != pComboxSourceType)	pComboxSourceType->EnableWindow(FALSE);
			GetDlgItem(IDC_BUTTON_BROWSE)->SetWindowTextW(TEXT("关闭预览"));
			if (NULL != pMfcBtnPreview)
			{
				pMfcBtnPreview->SetWindowTextW(TEXT("关闭预览"));
				pMfcBtnPreview->SetFaceColor(DANGER_COLOR);
			}
		}
		else
		{
			isPreview = false;
			sourceType = -1;
			if (NULL != pComboxSourceType)	pComboxSourceType->EnableWindow(TRUE);
			GetDlgItem(IDC_BUTTON_BROWSE)->SetWindowTextW(TEXT("开启预览"));
			if (NULL != pMfcBtnPreview)
			{
				pMfcBtnPreview->SetWindowTextW(TEXT("开启预览"));
				pMfcBtnPreview->SetFaceColor(SUCCESS_COLOR);
			}
			wchar_t wszError[256] = { 0 };
			MByteToWChar(mPreviewError, wszError, _countof(wszError));
			MessageBox(wszError[0] ? wszError : TEXT("打开视频源失败"));
		}
	}
	else
	{
		isPreview = false;
		sourceType = -1;
		if (NULL != pComboxSourceType)	pComboxSourceType->EnableWindow(TRUE);
		GetDlgItem(IDC_BUTTON_BROWSE)->SetWindowTextW(TEXT("开启预览"));
		if (NULL != pMfcBtnPreview)
		{
			pMfcBtnPreview->SetWindowTextW(TEXT("开启预览"));
			pMfcBtnPreview->SetFaceColor(SUCCESS_COLOR);
		}
		if (NULL != pGBDVideoDlg)	pGBDVideoDlg->Invalidate();
	}

	if (NULL != pMfcBtnPreview)	pMfcBtnPreview->EnableWindow(TRUE);
	if (NULL != pMfcBtnStartup)	pMfcBtnStartup->EnableWindow(TRUE);
	UpdateSelectFileButton();
	return 0;
}





void CEasyGBDDemoDlg::UpdateSelectFileButton()
{
	CWnd* pBtnSelectFile = GetDlgItem(IDC_BUTTON_SELECT_FILE);
	if (NULL == pBtnSelectFile)
	{
		return;
	}
	int nIndex = (NULL != pComboxSourceType) ? pComboxSourceType->GetCurSel() : 0;
	bool isLocalVideo = (nIndex == 0);
	pBtnSelectFile->ShowWindow(isLocalVideo ? SW_HIDE : SW_SHOW);
	pBtnSelectFile->EnableWindow(!isLocalVideo && !isPreview && !mPreviewBusy);
}

void CEasyGBDDemoDlg::OnCbnSelchangeComboSourceType()
{
	// TODO: 在此添加控件通知处理程序代码
	bool isLocalVideo = pComboxSourceType->GetCurSel() == 0 ? true : false;
	if (pComboxCameraList)	pComboxCameraList->ShowWindow(isLocalVideo ? SW_SHOW : SW_HIDE);
	if (pComboxAudioList)	pComboxAudioList->ShowWindow(isLocalVideo ? SW_SHOW : SW_HIDE);

	if (NULL != pEdtSourceURL)	pEdtSourceURL->ShowWindow(isLocalVideo ? SW_HIDE : SW_SHOW);
	UpdateSelectFileButton();
}

void CEasyGBDDemoDlg::OnBnClickedButtonSelectFile()
{
	if (mPreviewBusy || isPreview || NULL == pEdtSourceURL)
	{
		return;
	}

	CString strInitPath;
	CString strCurrent;
	pEdtSourceURL->GetWindowText(strCurrent);
	strCurrent.Trim();
	if (!strCurrent.IsEmpty() && strCurrent.Find(TEXT("://")) < 0)
	{
		strInitPath = strCurrent;
	}

	CFileDialog file(TRUE, NULL, strInitPath,
		OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST,
		TEXT("视频文件(*.mp4;*.avi;*.mkv;*.flv;*.mov;*.wmv;*.ts;*.m4v;*.mpg;*.mpeg;*.h264;*.h265;*.264;*.265)|*.mp4;*.avi;*.mkv;*.flv;*.mov;*.wmv;*.ts;*.m4v;*.mpg;*.mpeg;*.h264;*.265;*.264;*.h265|所有文件(*.*)|*.*||"),
		this);
	if (file.DoModal() == IDOK)
	{
		pEdtSourceURL->SetWindowTextW(file.GetPathName());
		pEdtSourceURL->SetFocus();
	}
}

void CEasyGBDDemoDlg::RecycleFrameBufferLocked(char* pData, int capacity)
{
	if (NULL == pData)		return;
	if (localFrameBufferPool.size() < (size_t)LOCAL_FRAME_QUEUE_CAPACITY)
	{
		FRAME_BUFFER_T buffer;
		buffer.data = pData;
		buffer.capacity = capacity;
		localFrameBufferPool.push_back(buffer);
	}
	else
	{
		delete[] pData;
	}
}

void CEasyGBDDemoDlg::ProcessLocalVideoToQueue(void* pBuf, EASY_FRAME_INFO* _frameInfo, int rawVideo)
{
	if (!isPreview)		return;
	if (NULL == pBuf || NULL == _frameInfo || 0 == _frameInfo->length)		return;

	// 从缓冲池取出一块缓冲，在锁外完成拷贝以减少持锁时间
	char* pData = NULL;
	int capacity = 0;
	LockMutex(&mutexLocalFrame);
	if (!localFrameBufferPool.empty())
	{
		FRAME_BUFFER_T buffer = localFrameBufferPool.back();
		localFrameBufferPool.pop_back();
		pData = buffer.data;
		capacity = buffer.capacity;
	}
	UnlockMutex(&mutexLocalFrame);

	int frameLength = (int)_frameInfo->length;
	if (capacity < frameLength)
	{
		delete[] pData;
		pData = new char[frameLength];
		capacity = (NULL != pData) ? frameLength : 0;
	}
	if (NULL == pData)
	{
		return;
	}
	memcpy(pData, pBuf, frameLength);

	FRAME_INFO_T localFrameInfo;
	memset(&localFrameInfo, 0x00, sizeof(FRAME_INFO_T));
	memcpy(&localFrameInfo.info, _frameInfo, sizeof(EASY_FRAME_INFO));
	localFrameInfo.rawVideo = rawVideo;
	localFrameInfo.pbuf = pData;
	localFrameInfo.capacity = capacity;

	bool isRaw = (rawVideo == 0x01);
	bool isKeyFrame = isRaw || _frameInfo->type == EASY_SDK_VIDEO_FRAME_I || _frameInfo->type == EASY_SDK_VIDEO_FRAME_J;
	bool enqueued = false;

	LockMutex(&mutexLocalFrame);
	if (!isRaw && isKeyFrame && localFrameQueueCount > 0)
	{
		// 新关键帧到达时丢弃队列中的旧帧，直接从最新关键帧开始解码，避免起播/恢复时等待下一个关键帧
		for (int i = 0; i < localFrameQueueCount; i++)
		{
			int idx = (localFrameQueueHead + i) % LOCAL_FRAME_QUEUE_CAPACITY;
			RecycleFrameBufferLocked(localFrameQueue[idx].pbuf, localFrameQueue[idx].capacity);
			memset(&localFrameQueue[idx], 0x00, sizeof(FRAME_INFO_T));
		}
		localFrameQueueHead = 0;
		localFrameQueueCount = 0;
	}

	if (localFrameQueueCount >= LOCAL_FRAME_QUEUE_CAPACITY)
	{
		// 队列满时丢弃新帧，而不是挤出最旧帧，避免把关键帧挤出队列导致解码长时间停摆
		RecycleFrameBufferLocked(pData, capacity);
	}
	else
	{
		int tail = (localFrameQueueHead + localFrameQueueCount) % LOCAL_FRAME_QUEUE_CAPACITY;
		localFrameQueue[tail] = localFrameInfo;
		localFrameQueueCount++;
		enqueued = true;
	}
	UnlockMutex(&mutexLocalFrame);

	if (enqueued && NULL != mFrameEvent)
	{
		SetEvent(mFrameEvent);
	}
}

int		CEasyGBDDemoDlg::ProcessLocalVideoFromQueue(int clear)
{
	FRAME_INFO_T frame;
	memset(&frame, 0x00, sizeof(FRAME_INFO_T));
	bool hasFrame = false;

	LockMutex(&mutexLocalFrame);
	if (clear == 0)		// 逐帧处理
	{
		if (localFrameQueueCount > 0)
		{
			frame = localFrameQueue[localFrameQueueHead];
			memset(&localFrameQueue[localFrameQueueHead], 0x00, sizeof(FRAME_INFO_T));
			localFrameQueueHead = (localFrameQueueHead + 1) % LOCAL_FRAME_QUEUE_CAPACITY;
			localFrameQueueCount--;
			hasFrame = true;
		}
	}
	else
	{
		// 删除所有帧及缓冲池
		for (int i = 0; i < localFrameQueueCount; i++)
		{
			int idx = (localFrameQueueHead + i) % LOCAL_FRAME_QUEUE_CAPACITY;
			delete[] localFrameQueue[idx].pbuf;
			memset(&localFrameQueue[idx], 0x00, sizeof(FRAME_INFO_T));
		}
		localFrameQueueHead = 0;
		localFrameQueueCount = 0;
		for (FRAME_BUFFER_VECTOR::iterator it = localFrameBufferPool.begin(); it != localFrameBufferPool.end(); ++it)
		{
			delete[] it->data;
		}
		localFrameBufferPool.clear();
	}
	UnlockMutex(&mutexLocalFrame);

	if (clear != 0)		return 0;
	if (!hasFrame)		return -1;

	if (isPreview && NULL != frame.pbuf)
	{
		RenderVideo(&localVideoRender, frame.pbuf, &frame.info, frame.rawVideo);
	}

	if (NULL != frame.pbuf)
	{
		LockMutex(&mutexLocalFrame);
		RecycleFrameBufferLocked(frame.pbuf, frame.capacity);
		UnlockMutex(&mutexLocalFrame);
	}

	return 0;
}

void	CEasyGBDDemoDlg::RenderVideo(VIDEO_RENDER_T* pRender, void* pBuf, EASY_FRAME_INFO* _frameInfo, int rawVideo)
{
	if (NULL == pRender->transcodeHandle)
	{
		findLocalKeyframe = false;
		if (rawVideo == 0x01)
		{
			static int dstPixelFormat = 1;	//YUY2
			TransCode_CreateSws(&pRender->transcodeHandle, _frameInfo->width, _frameInfo->height, 0, _frameInfo->width, _frameInfo->height, dstPixelFormat);
		}
		else
		{
			// 编码帧, 需解码
			TransCode_Create(&pRender->transcodeHandle);

			int pixelFormat = 1;		//D3D_FORMAT_YUY2
			int transcodeCodecId = 0;
			//int transcodeCodecId = TRANSCODE_VIDEO_CODEC_ID_H264;	//TRANSCODE_VIDEO_CODEC_ID_MJPEG
			//if (_frameInfo->codec == EASY_SDK_VIDEO_CODEC_H265)	transcodeCodecId = TRANSCODE_VIDEO_CODEC_ID_H265;

			int HWDecoderId = -1;// 7;
			TransCode_Init(pRender->transcodeHandle, 0, HWDecoderId, 0, 0, pixelFormat, transcodeCodecId, -1, 25, 25, 1024 * 1024);

		}
	}

	if (NULL == pRender->transcodeHandle)
	{
		return;
	}

	unsigned char* rgbData = NULL;
	int rgbSize = 0;
	if (rawVideo == 0x01)
	{
		TransCode_SwsScale(pRender->transcodeHandle, (unsigned char*)pBuf, &rgbData, &rgbSize);
	}
	else
	{
		// 首个关键帧到达前跳过P/B帧，避免无效解码调用拖慢首帧显示
		if (!findLocalKeyframe && (_frameInfo->type == EASY_SDK_VIDEO_FRAME_P || _frameInfo->type == EASY_SDK_VIDEO_FRAME_B))
		{
			return;
		}

		TRANSCODE_DECODE_CALLBACK decodeCB = NULL;
		TRANSCODE_ENCODE_CALLBACK encodeCB = NULL;
		int width = 0, height = 0;
		int keyFrame = 0;
		int ret = TransCode_TransCodeVideo(pRender->transcodeHandle, (char*)pBuf, _frameInfo->length,
			&width, &height, (char**)&rgbData, (int*)&rgbSize, &keyFrame,
			decodeCB, NULL,
			encodeCB, NULL, 0, true);

		if (ret != 0)							return;
		if (width < 1 || height < 1)			return;
		if (rgbSize < width * height)			return;

		if (_frameInfo->width < 1)	_frameInfo->width = width;
		if (_frameInfo->height < 1)	_frameInfo->height = height;

		findLocalKeyframe = true;
	}

	if (NULL == rgbData)
	{
		return;
	}

	RECT rcSrc, rcDst;
	SetRect(&rcSrc, 0, 0, _frameInfo->width, _frameInfo->height);
	::GetClientRect(pRender->renderHwnd, &rcDst);

	// 窗口尺寸变化时才重建D3D，并直接按最新尺寸初始化，避免首帧创建后又被释放重建
	if (!EqualRect(&rcDst, &pRender->renderRect))
	{
		if (pRender->d3dHandle)
		{
			D3D_Release(&pRender->d3dHandle);
		}
		CopyRect(&pRender->renderRect, &rcDst);
	}

	if (NULL == pRender->d3dHandle)
	{
		char fontName[32] = { 0 };
		SafeStrCopy(fontName, sizeof(fontName), "Arial");
		D3D_FONT    d3dFont;
		memset(&d3dFont, 0x00, sizeof(D3D_FONT));
		MByteToWChar(fontName, d3dFont.name, sizeof(d3dFont.name) / sizeof(d3dFont.name[0]));
		d3dFont.size = 36;
		d3dFont.width = 36;
		D3D_Initial(&pRender->d3dHandle, pRender->renderHwnd, _frameInfo->width, _frameInfo->height, 0, 1, D3D_FORMAT_YUY2, &d3dFont);
	}

	if (pRender->d3dHandle)
	{
		int ret = D3D_UpdateData(pRender->d3dHandle, 0, rgbData, _frameInfo->width, _frameInfo->height, &rcSrc, NULL);
		if (ret != 0)
		{
			ret = D3D_UpdateData(pRender->d3dHandle, 0, rgbData, _frameInfo->width, _frameInfo->height, &rcSrc, NULL);
		}

		int ShownToScale = 1;
		D3D_Render(pRender->d3dHandle, pRender->renderHwnd, ShownToScale, &rcDst, 0, NULL);// 1, & osd);

		if (!mFirstFrameRendered)
		{
			mFirstFrameRendered = true;
			OutputLog("预览首帧显示耗时: %u ms\n", (unsigned int)(GetTickCount64() - mPreviewStartTick));
		}
	}
}

bool CEasyGBDDemoDlg::isNumber(const char* str) {
	if (str == NULL || *str == '\0') {
		return false; // 空指针或空字符串
	}

	int i = 0;
	// 检查开头的负号
	if (str[i] == '-') {
		i++;
		// 如果只有负号，不是有效数字
		if (str[i] == '\0') {
			return false;
		}
	}

	bool hasDot = false; // 标记是否已有小数点
	bool hasDigit = false; // 标记是否有数字

	for (; str[i] != '\0'; i++) {
		if (isdigit(str[i])) {
			hasDigit = true;
		}
		else if (str[i] == '.') {
			if (hasDot) {
				return false; // 多个小数点
			}
			hasDot = true;
		}
		else {
			return false; // 非法字符
		}
	}
	return hasDigit; // 至少有一个数字
}
void CEasyGBDDemoDlg::OnBnClickedButtonSetLongLat()
{
	// TODO: 在此添加控件通知处理程序代码
	wchar_t wszLong[16] = { 0 };
	char szLong[16] = { 0 };
	GetDlgItem(IDC_EDIT_LONG)->GetWindowTextW(wszLong, _countof(wszLong));
	WCharToMByte(wszLong, szLong, sizeof(szLong) / sizeof(szLong[0]));

	bool _isNumber = isNumber(szLong);
	if (!_isNumber) {
		MessageBox(TEXT("经度输入错误！"));
		return;
	}

	wchar_t wszLat[16] = { 0 };
	char szLat[16] = { 0 };
	GetDlgItem(IDC_EDIT_LAT)->GetWindowTextW(wszLat, _countof(wszLat));
	WCharToMByte(wszLat, szLat, sizeof(szLat) / sizeof(szLat[0]));
	_isNumber = isNumber(szLat);
	if (!_isNumber) {
		MessageBox(TEXT("纬度输入错误！"));
		return;
	}
	double longitude = atof(szLong);
	double latitude = atof(szLat);
	printf("longitude:%f;latitude:%f\n", longitude, latitude);
	libGB28181Device_SetLotLat(mGB28181Device.pChannel.id, longitude, latitude);
}


void CEasyGBDDemoDlg::OnBnClickedMfcbuttonBrowse()
{
	// TODO: 在此添加控件通知处理程序代码
	OnBnClickedButtonBrowse();
}


void CEasyGBDDemoDlg::OnBnClickedMfcbuttonStartup()
{
	// TODO: 在此添加控件通知处理程序代码
	OnBnClickedButtonStart();
	pMfcBtnStartup->SetWindowTextW(mGB28181Device.isStart ? TEXT("停止") : TEXT("开始"));
	pMfcBtnStartup->SetFaceColor(mGB28181Device.isStart ? DANGER_COLOR : SUCCESS_COLOR);
}
