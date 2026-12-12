/*
 * Web 控制面板：HTTP 服务线程实现。
 *
 * 仅使用 POSIX socket（Linux / macOS / BSD）。Windows 与 Emscripten 下
 * Start() 直接返回 false，不影响其他平台构建。
 */

#include "WebControl.h"

#include "../LawnApp.h"
#include "../Lawn/Board.h"
#include "../Lawn/SeedPacket.h"	// SeedBank 的完整定义（读 mNumPackets）
#include "../Lawn/System/PlayerInfo.h"
#include "Lineup.h"
#include "AiClient.h"
#include "PvzpLog.h"	// PvzpLogLn（上游 #554 已从 Common.h 拆到独立头）
#include "../SexyAppFramework/FileSystem.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <filesystem>
#include <cstdio>
#include <format>
#include <cstring>
#include <string>
#include <vector>

#if defined(__EMSCRIPTEN__) || defined(_WIN32)
#define PVZP_WEBCONTROL_DISABLED 1
#else
#define PVZP_WEBCONTROL_DISABLED 0
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

WebControlServer* gWebControl = nullptr;

namespace
{
	constexpr int		kMaxRequestBytes = 65536;	// POST body（AI 配置）需要更大上限
	constexpr int		kPollTimeoutMs = 200;

	// 从 JSON body 里取字符串字段，例如 {"model":"gpt-4o"}
	// 只处理简单的 "key":"value" 形式，值里允许转义引号
	bool FindJsonString(const std::string& theBody, const char* theName, std::string& theOut)
	{
		std::string aKey = std::string("\"") + theName + "\":";
		size_t aPos = theBody.find(aKey);
		if (aPos == std::string::npos)
			return false;
		aPos += aKey.size();
		while (aPos < theBody.size() && (theBody[aPos] == ' ' || theBody[aPos] == '\t'))
			aPos++;
		if (aPos >= theBody.size() || theBody[aPos] != '"')
			return false;
		aPos++;

		std::string aValue;
		while (aPos < theBody.size())
		{
			char aChar = theBody[aPos++];
			if (aChar == '"')
			{
				theOut = aValue;
				return true;
			}
			if (aChar == '\\' && aPos < theBody.size())
			{
				char anEsc = theBody[aPos++];
				switch (anEsc)
				{
				case 'n': aValue += '\n'; break;
				case 't': aValue += '\t'; break;
				case 'r': aValue += '\r'; break;
				case '"': aValue += '"'; break;
				case '\\': aValue += '\\'; break;
				case '/': aValue += '/'; break;
				default: aValue += anEsc; break;
				}
				continue;
			}
			aValue += aChar;
		}
		return false;
	}

	// 从 JSON body 里取布尔字段，例如 {"syncCheats":true}
	bool FindJsonBool(const std::string& theBody, const char* theName, bool& theOut)
	{
		std::string aKey = std::string("\"") + theName + "\":";
		size_t aPos = theBody.find(aKey);
		if (aPos == std::string::npos)
			return false;
		aPos += aKey.size();
		while (aPos < theBody.size() && (theBody[aPos] == ' ' || theBody[aPos] == '\t'))
			aPos++;
		if (theBody.compare(aPos, 4, "true") == 0) { theOut = true; return true; }
		if (theBody.compare(aPos, 5, "false") == 0) { theOut = false; return true; }
		if (aPos < theBody.size() && (theBody[aPos] == '1' || theBody[aPos] == '0'))
		{
			theOut = (theBody[aPos] == '1');
			return true;
		}
		return false;
	}

	// 从查询串里取整型参数值，例如 "?speed=8&auto=1"
	bool FindIntParam(const std::string& theQuery, const char* theName, int& theOut)
	{
		std::string aKey = std::string(theName) + "=";
		size_t aPos = theQuery.find(aKey);
		if (aPos == std::string::npos)
			return false;

		aPos += aKey.size();
		int aValue = 0;
		bool aAny = false;
		while (aPos < theQuery.size() && theQuery[aPos] >= '0' && theQuery[aPos] <= '9')
		{
			aValue = aValue * 10 + (theQuery[aPos] - '0');
			aAny = true;
			aPos++;
		}
		if (!aAny)
			return false;

		theOut = aValue;
		return true;
	}
}

WebControlServer::~WebControlServer()
{
	Stop();
}

bool WebControlServer::Start(LawnApp* theApp, const std::string& theBindAddress, int thePort, std::string& theError)
{
	// 恢复上次保存的开关与 AI 配置（主线程，尚未创建工作线程）
	if (theApp)
	{
		mApp = theApp;
		LoadConfig();
	}

#if PVZP_WEBCONTROL_DISABLED
	(void)theApp;
	(void)theBindAddress;
	(void)thePort;
	theError = "web control is not supported on this platform";
	return false;
#else
	if (mRunning.load())
	{
		theError = "already running";
		return false;
	}

	mApp = theApp;
	mPort = thePort;

	mListenFd = ::socket(AF_INET, SOCK_STREAM, 0);
	if (mListenFd < 0)
	{
		theError = std::string("socket() failed: ") + std::strerror(errno);
		return false;
	}

	int aReuse = 1;
	::setsockopt(mListenFd, SOL_SOCKET, SO_REUSEADDR, &aReuse, sizeof(aReuse));

	sockaddr_in aAddr{};
	aAddr.sin_family = AF_INET;
	aAddr.sin_port = htons(static_cast<uint16_t>(thePort));
	if (::inet_pton(AF_INET, theBindAddress.c_str(), &aAddr.sin_addr) != 1)
	{
		theError = "invalid bind address: " + theBindAddress;
		::close(mListenFd);
		mListenFd = -1;
		return false;
	}

	if (::bind(mListenFd, reinterpret_cast<sockaddr*>(&aAddr), sizeof(aAddr)) < 0)
	{
		theError = std::string("bind() failed on port ") + std::to_string(thePort) + ": " + std::strerror(errno);
		::close(mListenFd);
		mListenFd = -1;
		return false;
	}

	if (::listen(mListenFd, 8) < 0)
	{
		theError = std::string("listen() failed: ") + std::strerror(errno);
		::close(mListenFd);
		mListenFd = -1;
		return false;
	}

	mStopRequested.store(false);
	mRunning.store(true);
	mThread = std::thread(&WebControlServer::ServerLoop, this);
	return true;
#endif
}

void WebControlServer::Stop()
{
#if !PVZP_WEBCONTROL_DISABLED
	if (!mRunning.load() && mListenFd < 0)
		return;

	mStopRequested.store(true);
	mRunning.store(false);

	// 先停同步线程（它可能在做网络请求），再停 HTTP 服务线程
	StopSync();

	if (mThread.joinable())
		mThread.join();

	if (mListenFd >= 0)
	{
		::close(mListenFd);
		mListenFd = -1;
	}
#endif
}

void WebControlServer::LoadConfig()
{
	if (!mApp)
		return;

	mConfigPath = GetAppDataPath("cheats.cfg");
	FILE* aFile = OpenDiskFile(PathFromU8(mConfigPath), "rb");
	if (!aFile)
		return;		// 没有配置文件，用默认值

	char aLine[2048];
	while (std::fgets(aLine, sizeof(aLine), aFile))
	{
		std::string aStr(aLine);
		while (!aStr.empty() && (aStr.back() == '\n' || aStr.back() == '\r'))
			aStr.pop_back();
		if (aStr.empty() || aStr[0] == '#')
			continue;

		size_t aEq = aStr.find('=');
		if (aEq == std::string::npos)
			continue;
		std::string aKey = aStr.substr(0, aEq);
		std::string aVal = aStr.substr(aEq + 1);
		bool aOn = (aVal == "1");

		// 开关
		if (aKey == "autoSun")				mApp->mAutoCollectSun = aOn;
		else if (aKey == "healthBars")		mApp->mShowHealthBars = aOn;
		else if (aKey == "shieldBars")		mApp->mShowShieldBars = aOn;
		else if (aKey == "headlessZero")		mApp->mHeadlessZeroHealth = aOn;
		else if (aKey == "snapZombiesOnly")	mApp->mSnapZombiesOnly = aOn;
		else if (aKey == "peaAsCob")		mApp->mPeaAsCob = aOn;
		else if (aKey == "projDamage")		mApp->mShowProjectileDamage = aOn;
		else if (aKey == "damageText")		mApp->mShowDamageText = aOn;
		else if (aKey == "cooldown")		mApp->mShowCooldown = aOn;
		else if (aKey == "infiniteSun")		mApp->mInfiniteSun = aOn;
		else if (aKey == "noCooldown")		mApp->mNoCooldown = aOn;
		else if (aKey == "freePlanting")	mApp->mFreePlanting = aOn;
		else if (aKey == "godMode")			mApp->mGodMode = aOn;
		else if (aKey == "pauseSpawning")	mApp->mPauseSpawning = aOn;
		else if (aKey == "plantCountdown")	mApp->mShowPlantCountdown = aOn;
		else if (aKey == "wavePrediction")	mApp->mShowWavePrediction = aOn;
		else if (aKey == "unitNames")		mApp->mShowUnitNames = aOn;
		else if (aKey == "zombieSpeed")		mApp->mShowZombieSpeed = aOn;
		else if (aKey == "autoCoins")		mApp->mAutoCollectCoins = aOn;
		else if (aKey == "stats")			mApp->mShowStats = aOn;
		else if (aKey == "speed")
		{
			int aSpeed = 1;
			try { aSpeed = std::stoi(aVal); } catch (...) { aSpeed = 1; }
			mApp->mGameSpeed = std::clamp(aSpeed, 1, 32);
		}
		// AI 配置
		else if (aKey == "aiBaseUrl" || aKey == "aiApiKey" ||
				 aKey == "aiModel" || aKey == "aiEffort")
		{
			std::lock_guard<std::mutex> aLock(mAiConfigMutex);
			if (aKey == "aiBaseUrl")		mAiBaseUrl = aVal;
			else if (aKey == "aiApiKey")	mAiApiKey = aVal;
			else if (aKey == "aiModel")		mAiModel = aVal;
			else							mAiEffort = aVal;
		}
		// WebDAV 配置
		else if (aKey == "webdavUrl" || aKey == "webdavUser" || aKey == "webdavPass" ||
				 aKey == "webdavDir" || aKey == "webdavSyncCheats")
		{
			std::lock_guard<std::mutex> aLock(mWebDavMutex);
			if (aKey == "webdavUrl")			mWebDav.mUrl = aVal;
			else if (aKey == "webdavUser")		mWebDav.mUser = aVal;
			else if (aKey == "webdavPass")		mWebDav.mPass = aVal;
			else if (aKey == "webdavDir")		mWebDav.mRemoteDir = aVal;
			else								mWebDav.mSyncCheats = aOn;
		}
	}
	std::fclose(aFile);
	// 用加载后的状态生成一份基准文本：如果文件本来就是规范化格式，
	// PollCommands 首帧就不会重复写盘；文件缺键或格式不规范时会补写一次
	mLastSavedConfig = BuildConfigText();
	PvzpLogLn("Web control: config loaded from {}", mConfigPath);
}

std::string WebControlServer::BuildConfigText()
{
	std::string aOut;
	aOut += "# PvZ-Portable 作弊器与 AI 配置（网页控制面板自动保存）\n";

	auto AddBool = [&aOut](const char* theKey, bool theValue)
	{
		aOut += std::format("{}={}\n", theKey, theValue ? 1 : 0);
	};
	AddBool("autoSun", mApp->mAutoCollectSun);
	AddBool("healthBars", mApp->mShowHealthBars);
	AddBool("shieldBars", mApp->mShowShieldBars);
	AddBool("headlessZero", mApp->mHeadlessZeroHealth);
	AddBool("snapZombiesOnly", mApp->mSnapZombiesOnly);
	AddBool("peaAsCob", mApp->mPeaAsCob);
	AddBool("projDamage", mApp->mShowProjectileDamage);
	AddBool("damageText", mApp->mShowDamageText);
	AddBool("cooldown", mApp->mShowCooldown);
	AddBool("infiniteSun", mApp->mInfiniteSun);
	AddBool("noCooldown", mApp->mNoCooldown);
	AddBool("freePlanting", mApp->mFreePlanting);
	AddBool("godMode", mApp->mGodMode);
	AddBool("pauseSpawning", mApp->mPauseSpawning);
	AddBool("plantCountdown", mApp->mShowPlantCountdown);
	AddBool("wavePrediction", mApp->mShowWavePrediction);
	AddBool("unitNames", mApp->mShowUnitNames);
	AddBool("zombieSpeed", mApp->mShowZombieSpeed);
	AddBool("autoCoins", mApp->mAutoCollectCoins);
	AddBool("stats", mApp->mShowStats);
	aOut += std::format("speed={}\n", mApp->mGameSpeed);

	{
		std::lock_guard<std::mutex> aLock(mAiConfigMutex);
		aOut += std::format("aiBaseUrl={}\n", mAiBaseUrl);
		aOut += std::format("aiApiKey={}\n", mAiApiKey);
		aOut += std::format("aiModel={}\n", mAiModel);
		aOut += std::format("aiEffort={}\n", mAiEffort);
	}
	{
		std::lock_guard<std::mutex> aLock(mWebDavMutex);
		aOut += std::format("webdavUrl={}\n", mWebDav.mUrl);
		aOut += std::format("webdavUser={}\n", mWebDav.mUser);
		aOut += std::format("webdavPass={}\n", mWebDav.mPass);
		aOut += std::format("webdavDir={}\n", mWebDav.mRemoteDir.empty() ? "PvZPortable" : mWebDav.mRemoteDir);
		aOut += std::format("webdavSyncCheats={}\n", mWebDav.mSyncCheats ? 1 : 0);
	}

	return aOut;
}

void WebControlServer::SaveConfig()
{
	if (!mApp)
		return;
	if (mConfigPath.empty())
		mConfigPath = GetAppDataPath("cheats.cfg");

	std::string aOut = BuildConfigText();
	// 内容没变就不重复写盘：PollCommands 每帧都会调用本函数
	if (aOut == mLastSavedConfig)
		return;
	if (WriteDiskFile(PathFromU8(mConfigPath), aOut.data(), aOut.size()))
	{
		mLastSavedConfig = aOut;
		PvzpLogLn("Web control: config saved to {}", mConfigPath);
	}
}

bool WebControlServer::StartSync(SyncDirection theDirection)
{
	if (mSyncBusy.load())
		return false;
	if (!mApp)
		return false;

	// 同步会读写 userdata，游戏在关卡内时拒绝，避免与游戏自己的存档写入冲突
	if (mApp->mBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING)
	{
		std::lock_guard<std::mutex> aLock(mSyncMutex);
		mSyncError = "请先退出关卡再上传或下载存档";
		mSyncStatus.store(static_cast<int>(AiStatus::ERROR));
		return false;
	}

	{
		std::lock_guard<std::mutex> aLock(mSyncMutex);
		mSyncResult.clear();
		mSyncError.clear();
	}
	// 方向在启动时记录，工作线程据此执行
	mSyncDirection.store(static_cast<int>(theDirection));
	mSyncBusy.store(true);
	mSyncStatus.store(1);	// running

	if (!mSyncThread.joinable())
	{
		mSyncStopRequested.store(false);
		mSyncThread = std::thread(&WebControlServer::SyncWorkerLoop, this);
	}
	return true;
}

void WebControlServer::StopSync()
{
	mSyncStopRequested.store(true);
	if (mSyncThread.joinable())
		mSyncThread.join();
}

void WebControlServer::SyncWorkerLoop()
{
	while (!mSyncStopRequested.load())
	{
		if (!mSyncBusy.load())
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			continue;
		}

		WebDavConfig aConfig;
		{
			std::lock_guard<std::mutex> aLock(mWebDavMutex);
			aConfig = mWebDav;
		}

		std::string aSaveDir = GetAppDataPath("");
		std::string aUserDataDir = GetAppDataPath("userdata");
		std::error_code anEc;
		std::filesystem::create_directories(PathFromU8(aUserDataDir), anEc);

		std::vector<std::string> aExtra;
		if (aConfig.mSyncCheats)
			aExtra.push_back(GetAppDataPath("cheats.cfg"));

		WebDavSyncResult aResult;
		std::string anError;
		SyncDirection aDirection = static_cast<SyncDirection>(mSyncDirection.load());
		bool aOk = WebDavSync::Sync(aConfig, aUserDataDir, aExtra, aResult, anError, aDirection);

		std::string aSummary;
		if (aOk)
		{
			aSummary = std::format("上传 {} · 下载 {} · 跳过 {} · 失败 {}",
				aResult.mUploaded, aResult.mDownloaded, aResult.mSkipped, aResult.mFailed);
			for (const std::string& aLine : aResult.mLog)
				aSummary += "\n" + aLine;
		}

		// 下载覆盖了磁盘上的 user1.dat，但内存里的 mPlayerInfo 还是旧数据。
		// 退出时 WriteCurrentUserConfig() 会把内存写回磁盘，把刚下载的存档覆盖掉，
		// 所以必须在这里重新读盘。
		// 只调 LoadDetails()，不碰 ProfileMgr::Load()：后者会重建 profile map，
		// 使 mPlayerInfo 悬空。LoadDetails() 读不到文件时会 Reset()，所以只在
		// 确实下载了 user1.dat 时才调
		if (aOk && aResult.mDownloaded > 0 && mApp && mApp->mPlayerInfo)
		{
			bool aUserDownloaded = false;
			for (const std::string& aLine : aResult.mLog)
			{
				if (aLine.starts_with("user1.dat 已下载"))
				{
					aUserDownloaded = true;
					break;
				}
			}
			if (aUserDownloaded)
			{
				mApp->mPlayerInfo->LoadDetails();
				PvzpLogLn("Web: reloaded player info after download");
			}
		}

		{
			std::lock_guard<std::mutex> aLock(mSyncMutex);
			if (aOk)
			{
				mSyncResult = aSummary;
				mSyncStatus.store(2);	// done
			}
			else
			{
				mSyncError = anError;
				mSyncStatus.store(3);	// error
			}
		}
		mSyncBusy.store(false);
	}
}

void WebControlServer::ServerLoop()
{
#if !PVZP_WEBCONTROL_DISABLED
	while (!mStopRequested.load())
	{
		pollfd aPfd{};
		aPfd.fd = mListenFd;
		aPfd.events = POLLIN;

		int aReady = ::poll(&aPfd, 1, kPollTimeoutMs);
		if (aReady < 0)
		{
			if (errno == EINTR)
				continue;
			break;
		}
		if (aReady == 0)
			continue;

		sockaddr_in aClientAddr{};
		socklen_t aClientLen = sizeof(aClientAddr);
		int aClientFd = ::accept(mListenFd, reinterpret_cast<sockaddr*>(&aClientAddr), &aClientLen);
		if (aClientFd < 0)
			continue;

		HandleClient(aClientFd);
		::close(aClientFd);
	}
#endif
}

void WebControlServer::HandleClient(int theSocketFd)
{
#if !PVZP_WEBCONTROL_DISABLED
	// 接收超时：防止客户端连上却不发数据，导致 Stop() 的 join() 卡死
	timeval aTimeout{};
	aTimeout.tv_sec = 2;
	aTimeout.tv_usec = 0;
	::setsockopt(theSocketFd, SOL_SOCKET, SO_RCVTIMEO, &aTimeout, sizeof(aTimeout));
	::setsockopt(theSocketFd, SOL_SOCKET, SO_SNDTIMEO, &aTimeout, sizeof(aTimeout));

	std::string aRequest;
	char aBuffer[2048];
	while (aRequest.size() < kMaxRequestBytes)
	{
		ssize_t aRead = ::recv(theSocketFd, aBuffer, sizeof(aBuffer), 0);
		if (aRead <= 0)
			break;
		aRequest.append(aBuffer, static_cast<size_t>(aRead));
		size_t aHeaderEnd = aRequest.find("\r\n\r\n");
		if (aHeaderEnd != std::string::npos)
		{
			// 有 body 时要按 Content-Length 读完，不能只等头部结束
			size_t aContentLength = 0;
			std::string aHeaders = aRequest.substr(0, aHeaderEnd);
			std::string aLower = aHeaders;
			std::transform(aLower.begin(), aLower.end(), aLower.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			size_t aPos = aLower.find("content-length:");
			if (aPos != std::string::npos)
			{
				try { aContentLength = std::stoul(aHeaders.substr(aPos + 15)); }
				catch (...) { aContentLength = 0; }
			}
			if (aContentLength == 0)
				break;
			size_t aBodyHave = aRequest.size() - (aHeaderEnd + 4);
			if (aBodyHave >= aContentLength)
				break;
		}
	}

	if (aRequest.empty())
		return;

	// 解析 "GET /path?query HTTP/1.1"
	size_t aSpace = aRequest.find(' ');
	if (aSpace == std::string::npos)
		return;
	size_t aSecondSpace = aRequest.find(' ', aSpace + 1);
	if (aSecondSpace == std::string::npos)
		return;

	std::string aTarget = aRequest.substr(aSpace + 1, aSecondSpace - aSpace - 1);
	std::string aPath = aTarget;
	std::string aQuery;
	// 请求体（POST JSON）
	std::string aBody;
	{
		size_t aHeaderEnd = aRequest.find("\r\n\r\n");
		if (aHeaderEnd != std::string::npos)
			aBody = aRequest.substr(aHeaderEnd + 4);
	}
	size_t aQuestion = aTarget.find('?');
	if (aQuestion != std::string::npos)
	{
		aPath = aTarget.substr(0, aQuestion);
		aQuery = aTarget.substr(aQuestion + 1);
	}

	std::string aResponse;

	if (aPath == "/" || aPath == "/index.html")
	{
		aResponse = BuildResponse(200, "OK", "text/html; charset=utf-8", BuildIndexHtml());
	}
	else if (aPath == "/api/state")
	{
		aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8", BuildStateJson());
	}
	else if (aPath == "/api/ai/config")
	{
		// GET：回显当前配置（默认只监听本机，key 回显可接受，用户明确要求持久化）
		if (aBody.empty())
		{
			std::lock_guard<std::mutex> aLock(mAiConfigMutex);
			aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8",
				std::format("{{\"baseUrl\":\"{}\",\"apiKey\":\"{}\",\"model\":\"{}\",\"effort\":\"{}\"}}",
					PvzpJsonEscape(mAiBaseUrl), PvzpJsonEscape(mAiApiKey),
					PvzpJsonEscape(mAiModel), PvzpJsonEscape(mAiEffort)));
		}
		else
		{
		// POST：保存配置
		std::string aBaseUrl, anApiKey, aModel, anEffort;
		FindJsonString(aBody, "baseUrl", aBaseUrl);
		FindJsonString(aBody, "apiKey", anApiKey);
		FindJsonString(aBody, "model", aModel);
		FindJsonString(aBody, "effort", anEffort);
		{
			std::lock_guard<std::mutex> aLock(mAiConfigMutex);
			if (!aBaseUrl.empty())
				mAiBaseUrl = aBaseUrl;
			if (!anApiKey.empty())
				mAiApiKey = anApiKey;
			if (!aModel.empty())
				mAiModel = aModel;
			mAiEffort = anEffort;
		}
		// 保存成功后回显（不含 key 内容，只标明是否已设置）
		aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8",
			std::format("{{\"ok\":true,\"hasKey\":{},\"baseUrl\":\"{}\",\"model\":\"{}\"}}",
				anApiKey.empty() ? "false" : "true",
				PvzpJsonEscape(aBaseUrl), PvzpJsonEscape(aModel)));
		}
	}
	else if (aPath == "/api/ai/recommend")
	{
		// 配置可以随请求一起发（不落盘）；已提交过请求时拒绝
		std::string aBaseUrl, anApiKey, aModel, anEffort;
		FindJsonString(aBody, "baseUrl", aBaseUrl);
		FindJsonString(aBody, "apiKey", anApiKey);
		FindJsonString(aBody, "model", aModel);
		FindJsonString(aBody, "effort", anEffort);
		{
			std::lock_guard<std::mutex> aLock(mAiConfigMutex);
			if (!aBaseUrl.empty())
				mAiBaseUrl = aBaseUrl;
			if (!anApiKey.empty())
				mAiApiKey = anApiKey;
			if (!aModel.empty())
				mAiModel = aModel;
			if (!aBaseUrl.empty() || !anApiKey.empty() || !aModel.empty())
				mAiEffort = anEffort;
		}

		AiConfig aConfig;
		{
			std::lock_guard<std::mutex> aLock(mAiConfigMutex);
			aConfig.mBaseUrl = mAiBaseUrl;
			aConfig.mApiKey = mAiApiKey;
			aConfig.mModel = mAiModel;
			aConfig.mEffort = mAiEffort;
		}
		std::string aLineup;
		{
			std::lock_guard<std::mutex> aLock(mLineupMutex);
			aLineup = mLineupJson;
		}

		std::string aErr;
		if (aConfig.mBaseUrl.empty() || aConfig.mApiKey.empty() || aConfig.mModel.empty())
			aErr = "请先填写 API 地址、Key 和模型";
		else if (aLineup.find("\"available\":true") == std::string::npos)
			aErr = "当前不在关卡中，无法获取阵容数据";
		else if (!mAi.StartRequest(aConfig, aLineup))
			aErr = "已有请求在进行中";

		if (!aErr.empty())
			aResponse = BuildResponse(400, "Bad Request", "application/json; charset=utf-8",
				std::format("{{\"ok\":false,\"error\":\"{}\"}}", PvzpJsonEscape(aErr)));
		else
			aResponse = BuildResponse(202, "Accepted", "application/json; charset=utf-8",
				"{\"ok\":true,\"status\":\"running\"}");
	}
	else if (aPath == "/api/ai/state")
	{
		AiStatus aStatus = mAi.GetStatus();
		const char* aStatusStr = "idle";
		switch (aStatus)
		{
		case AiStatus::RUNNING:	aStatusStr = "running"; break;
		case AiStatus::DONE:	aStatusStr = "done"; break;
		case AiStatus::ERROR:	aStatusStr = "error"; break;
		default:				aStatusStr = "idle"; break;
		}
		std::string aJson = std::format("{{\"status\":\"{}\"", aStatusStr);
		if (aStatus == AiStatus::DONE)
			aJson += ",\"result\":" + mAi.GetResult();
		else if (aStatus == AiStatus::ERROR)
			aJson += std::format(",\"error\":\"{}\"", PvzpJsonEscape(mAi.GetError()));
		// 思考过程可能很长，前端自行截断
		std::string aReasoning = mAi.GetReasoning();
		if (!aReasoning.empty())
			aJson += std::format(",\"reasoning\":\"{}\"", PvzpJsonEscape(aReasoning));
		aJson += "}";
		aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8", aJson);
	}
	else if (aPath == "/api/webdav/config")
	{
		if (aBody.empty())
		{
			// GET：回显配置
			std::lock_guard<std::mutex> aLock(mWebDavMutex);
			aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8",
				std::format("{{\"url\":\"{}\",\"user\":\"{}\",\"pass\":\"{}\",\"dir\":\"{}\",\"syncCheats\":{}}}",
					PvzpJsonEscape(mWebDav.mUrl), PvzpJsonEscape(mWebDav.mUser),
					PvzpJsonEscape(mWebDav.mPass), PvzpJsonEscape(mWebDav.mRemoteDir),
					mWebDav.mSyncCheats ? "true" : "false"));
		}
		else
		{
			// POST：保存配置
			std::string aUrl, aUser, aPass, aDir;
			bool aCheats = false;
			FindJsonString(aBody, "url", aUrl);
			FindJsonString(aBody, "user", aUser);
			FindJsonString(aBody, "pass", aPass);
			FindJsonString(aBody, "dir", aDir);
			FindJsonBool(aBody, "syncCheats", aCheats);
			{
				std::lock_guard<std::mutex> aLock(mWebDavMutex);
				if (!aUrl.empty() || !aUser.empty() || !aPass.empty())
				{
					mWebDav.mUrl = aUrl;
					mWebDav.mUser = aUser;
					mWebDav.mPass = aPass;
				}
				if (!aDir.empty())
					mWebDav.mRemoteDir = aDir;
				else if (mWebDav.mRemoteDir.empty())
					mWebDav.mRemoteDir = "PvZPortable";
				mWebDav.mSyncCheats = aCheats;
			}
			aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8", "{\"ok\":true}");
		}
	}
	else if (aPath == "/api/webdav/status")
	{
		// 本地存档摘要（读文件，毫秒级，不需要工作线程）
		std::string aLocal = WebDavSync::DescribeLocalSave(GetAppDataPath("userdata/user1.dat"));
		std::string aJson = "{\"ok\":true";
		aJson += std::format(",\"local\":\"{}\"", PvzpJsonEscape(aLocal));
		{
			std::lock_guard<std::mutex> aLock(mWebDavMutex);
			aJson += std::format(",\"configured\":{}", mWebDav.mUrl.empty() ? "false" : "true");
			aJson += std::format(",\"url\":\"{}\"", PvzpJsonEscape(mWebDav.mUrl));
		}
		aJson += "}";
		aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8", aJson);
	}
	else if (aPath == "/api/webdav/upload" || aPath == "/api/webdav/download")
	{
		SyncDirection aDirection = (aPath == "/api/webdav/upload")
			? SyncDirection::Upload : SyncDirection::Download;
		bool aOk = StartSync(aDirection);
		if (!aOk)
		{
			std::lock_guard<std::mutex> aLock(mSyncMutex);
			aResponse = BuildResponse(400, "Bad Request", "application/json; charset=utf-8",
				std::format("{{\"ok\":false,\"error\":\"{}\"}}",
					PvzpJsonEscape(mSyncError.empty() ? "已有同步在进行" : mSyncError)));
		}
		else
		{
			aResponse = BuildResponse(202, "Accepted", "application/json; charset=utf-8",
				"{\"ok\":true,\"status\":\"running\"}");
		}
	}
	else if (aPath == "/api/webdav/syncstate")
	{
		int aStatus = mSyncStatus.load();
		const char* aStatusStr = "idle";
		if (aStatus == 1) aStatusStr = "running";
		else if (aStatus == 2) aStatusStr = "done";
		else if (aStatus == 3) aStatusStr = "error";

		std::string aJson = std::format("{{\"status\":\"{}\"", aStatusStr);
		{
			std::lock_guard<std::mutex> aLock(mSyncMutex);
			if (aStatus == 2)
				aJson += std::format(",\"result\":\"{}\"", PvzpJsonEscape(mSyncResult));
			else if (aStatus == 3)
				aJson += std::format(",\"error\":\"{}\"", PvzpJsonEscape(mSyncError));
		}
		aJson += "}";
		aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8", aJson);
	}
	else if (aPath == "/api/lineup")
	{
		// 阵容数据直接读游戏对象，必须在主线程采集；HTTP 线程只拿到已生成的字符串
		std::string aLineup;
		{
			std::lock_guard<std::mutex> aLock(mLineupMutex);
			aLineup = mLineupJson;
		}
		aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8", aLineup);
	}
	else if (aPath == "/api/set")
	{
		int aValue = 0;
		if (FindIntParam(aQuery, "speed", aValue))
			mPendingSpeed.store(aValue < 1 ? 1 : (aValue > 32 ? 32 : aValue));
		if (FindIntParam(aQuery, "auto", aValue))
			mPendingAutoSun.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "bars", aValue))
			mPendingHealthBars.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "shield", aValue))
			mPendingShieldBars.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "headless", aValue))
			mPendingHeadlessZero.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "proj", aValue))
			mPendingProjDamage.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "dmgtext", aValue))
			mPendingDamageText.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "cooldown", aValue))
			mPendingCooldown.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "infsun", aValue))
			mPendingInfiniteSun.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "nocd", aValue))
			mPendingNoCooldown.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "freeplant", aValue))
			mPendingFreePlanting.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "god", aValue))
			mPendingGodMode.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "pausespawn", aValue))
			mPendingPauseSpawn.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "plantcd", aValue))
			mPendingPlantCountdown.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "wavepred", aValue))
			mPendingWavePrediction.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "names", aValue))
			mPendingUnitNames.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "zspeed", aValue))
			mPendingZombieSpeed.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "autocoin", aValue))
			mPendingAutoCoins.store(aValue ? 1 : 0);
		// 一次性动作：只要带参数就触发
		if (FindIntParam(aQuery, "win", aValue) && aValue)
			mPendingWinLevel.store(1);
		if (FindIntParam(aQuery, "clear", aValue) && aValue)
			mPendingClearZombies.store(1);
		// 加金币：传入的是界面显示金额，单位是美元。
		// 内部 mCoins 上限 99999（十分之一美元），对应界面 $999,990
		if (FindIntParam(aQuery, "addcoins", aValue) && aValue > 0)
			mPendingAddCoins.store(std::min(aValue, 999990));
		if (FindIntParam(aQuery, "cleargraves", aValue) && aValue)
			mPendingClearGraves.store(1);
		if (FindIntParam(aQuery, "clearfog", aValue) && aValue)
			mPendingClearFog.store(1);
		if (FindIntParam(aQuery, "snap", aValue) && aValue)
			mPendingSnap.store(1);
		if (FindIntParam(aQuery, "snapzombies", aValue))
			mPendingSnapZombiesOnly.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "peacob", aValue))
			mPendingPeaAsCob.store(aValue ? 1 : 0);
		if (FindIntParam(aQuery, "stats", aValue))
			mPendingStats.store(aValue ? 1 : 0);

		aResponse = BuildResponse(200, "OK", "application/json; charset=utf-8", "{\"ok\":true}");
	}
	else
	{
		aResponse = BuildResponse(404, "Not Found", "text/plain; charset=utf-8", "not found");
	}

	// MSG_NOSIGNAL 是 Linux 专有；其他 POSIX 平台靠 SO_NOSIGPIPE 或忽略 SIGPIPE
#ifdef MSG_NOSIGNAL
	::send(theSocketFd, aResponse.data(), aResponse.size(), MSG_NOSIGNAL);
#else
	::send(theSocketFd, aResponse.data(), aResponse.size(), 0);
#endif
#else
	(void)theSocketFd;
#endif
}

std::string WebControlServer::BuildStateJson() const
{
	std::string aJson = "{";
	aJson += "\"sun\":" + std::to_string(mState.mSunMoney.load());
	aJson += ",\"level\":" + std::to_string(mState.mLevel.load());
	aJson += ",\"wave\":" + std::to_string(mState.mCurrentWave.load());
	aJson += ",\"waves\":" + std::to_string(mState.mNumWaves.load());
	aJson += ",\"zombies\":" + std::to_string(mState.mZombieCount.load());
	aJson += ",\"plants\":" + std::to_string(mState.mPlantCount.load());
	aJson += ",\"mode\":" + std::to_string(mState.mGameMode.load());
	aJson += ",\"scene\":" + std::to_string(mState.mGameScene.load());
	aJson += ",\"paused\":" + std::string(mState.mPaused.load() ? "true" : "false");
	aJson += ",\"hasBoard\":" + std::string(mState.mHasBoard.load() ? "true" : "false");
	aJson += ",\"autoSun\":" + std::string(mAutoCollectSun.load() ? "true" : "false");
	aJson += ",\"healthBars\":" + std::string(mShowHealthBars.load() ? "true" : "false");
	aJson += ",\"shieldBars\":" + std::string(mShowShieldBars.load() ? "true" : "false");
	aJson += ",\"headlessZero\":" + std::string(mHeadlessZeroHealth.load() ? "true" : "false");
	aJson += ",\"snapZombiesOnly\":" + std::string(mSnapZombiesOnly.load() ? "true" : "false");
	aJson += ",\"peaAsCob\":" + std::string(mPeaAsCob.load() ? "true" : "false");
	aJson += ",\"speed\":" + std::to_string(mGameSpeed.load());
	aJson += ",\"projDamage\":" + std::string(mShowProjectileDamage.load() ? "true" : "false");
	aJson += ",\"damageText\":" + std::string(mShowDamageText.load() ? "true" : "false");
	aJson += ",\"cooldown\":" + std::string(mShowCooldown.load() ? "true" : "false");
	aJson += ",\"infiniteSun\":" + std::string(mInfiniteSun.load() ? "true" : "false");
	aJson += ",\"noCooldown\":" + std::string(mNoCooldown.load() ? "true" : "false");
	aJson += ",\"freePlanting\":" + std::string(mFreePlanting.load() ? "true" : "false");
	aJson += ",\"sunScoreMode\":" + std::string(mSunScoreMode.load() ? "true" : "false");
	aJson += ",\"godMode\":" + std::string(mGodMode.load() ? "true" : "false");
	aJson += ",\"pauseSpawning\":" + std::string(mPauseSpawning.load() ? "true" : "false");
	aJson += ",\"plantCountdown\":" + std::string(mShowPlantCountdown.load() ? "true" : "false");
	aJson += ",\"wavePrediction\":" + std::string(mShowWavePrediction.load() ? "true" : "false");
	aJson += ",\"unitNames\":" + std::string(mShowUnitNames.load() ? "true" : "false");
	aJson += ",\"zombieSpeed\":" + std::string(mShowZombieSpeed.load() ? "true" : "false");
	aJson += ",\"autoCoins\":" + std::string(mAutoCollectCoins.load() ? "true" : "false");
	aJson += ",\"stats\":" + std::string(mShowStats.load() ? "true" : "false");
	aJson += ",\"coins\":" + std::to_string(mPlayerCoins.load());
	aJson += "}";
	return aJson;
}

std::string WebControlServer::BuildResponse(int theStatus, const char* theStatusText,
	const std::string& theContentType, const std::string& theBody) const
{
	std::string aResponse = "HTTP/1.1 " + std::to_string(theStatus) + " " + theStatusText + "\r\n";
	aResponse += "Content-Type: " + theContentType + "\r\n";
	aResponse += "Content-Length: " + std::to_string(theBody.size()) + "\r\n";
	aResponse += "Cache-Control: no-store\r\n";
	aResponse += "Connection: close\r\n";
	aResponse += "\r\n";
	aResponse += theBody;
	return aResponse;
}

std::string WebControlServer::BuildIndexHtml() const
{
	return R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>PvZ 控制面板</title>
<style>
:root{
  color-scheme:dark;
  --bg:#0f172a; --card:#1b2336; --muted:#272f42; --border:#334155;
  --fg:#f8fafc; --fg-muted:#94a3b8;
  --accent:#22c55e; --accent-dim:#16a34a;
  --warn:#f59e0b; --danger:#ef4444;
  --radius:10px;
  --safe-b:env(safe-area-inset-bottom,0px);
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{
  margin:0;padding:12px 12px calc(16px + var(--safe-b));
  font:14px/1.5 system-ui,-apple-system,"Segoe UI","PingFang SC","Microsoft YaHei",sans-serif;
  background:var(--bg);color:var(--fg);
  max-width:720px;margin:0 auto;
}
header{display:flex;align-items:baseline;justify-content:space-between;gap:8px;margin:2px 0 12px}
h1{font-size:17px;margin:0;font-weight:650;letter-spacing:.01em}
.conn{font-size:12px;color:var(--fg-muted);white-space:nowrap}
.conn.off{color:var(--danger)}
.lineup h3{font-size:11px;margin:10px 0 6px;color:var(--fg-muted);font-weight:600;letter-spacing:.04em}
.chips{display:flex;flex-wrap:wrap;gap:5px}
.chip{
  display:inline-flex;align-items:baseline;gap:4px;padding:3px 8px;border-radius:999px;
  background:var(--muted);border:1px solid var(--border);font-size:12px;line-height:1.4;
  max-width:100%;
}
.chip .n{color:var(--fg-muted);font-variant-numeric:tabular-nums}
.chip.z{background:#2a1f2e;border-color:#4a3350}
.chip.p{background:#1f2a24;border-color:#33503d}
.empty{color:var(--fg-muted);font-size:12px;padding:4px 0}

/* AI 推荐 */
.field{margin-bottom:8px}
.field label{display:block;font-size:11px;color:var(--fg-muted);margin-bottom:3px}
.field input{
  width:100%;min-height:40px;padding:0 10px;border-radius:8px;
  border:1px solid var(--border);background:var(--muted);color:var(--fg);
  font:inherit;font-size:16px;  /* 16px 避免 iOS 聚焦时缩放 */
}
.field input:focus{outline:2px solid var(--accent);outline-offset:1px}
.ai-status{font-size:12px;color:var(--fg-muted);margin:8px 0 4px;min-height:18px}
.ai-status.run{color:var(--warn)}
.ai-status.err{color:var(--danger)}
.ai-status.ok{color:var(--accent)}
.ai-plan{margin-top:6px}
.ai-plan .item{
  display:flex;gap:8px;padding:7px 0;border-bottom:1px solid rgba(255,255,255,.05);
  font-size:13px;line-height:1.5;
}
.ai-plan .item:last-child{border-bottom:0}
.ai-plan .name{flex:none;font-weight:600;color:var(--accent);min-width:5.5em}
.ai-plan .why{color:var(--fg-muted)}
.ai-summary{
  margin-top:8px;padding:8px 10px;border-radius:8px;background:var(--muted);
  font-size:13px;line-height:1.6;color:var(--fg);
}
.wd-status{font-size:12px;color:var(--fg-muted);margin:8px 0 4px;min-height:18px}
.wd-status.run{color:var(--warn)}
.wd-status.ok{color:var(--accent)}
.wd-status.err{color:var(--danger)}
.wd-log{
  margin-top:6px;font-size:11px;color:var(--fg-muted);white-space:pre-wrap;
  max-height:160px;overflow:auto;background:var(--muted);
  padding:8px 10px;border-radius:8px;line-height:1.6;
}
.ai-reason{
  margin-top:8px;font-size:11px;color:var(--fg-muted);line-height:1.5;
  max-height:120px;overflow:auto;white-space:pre-wrap;word-break:break-word;
}
details.ai-more{margin-top:8px}
details.ai-more summary{
  cursor:pointer;font-size:11px;color:var(--fg-muted);user-select:none;padding:2px 0;
}

/* 状态区：紧凑网格 */
.stats{
  display:grid;grid-template-columns:repeat(3,1fr);gap:8px;margin-bottom:12px;
}
.stat{
  background:var(--card);border:1px solid var(--border);border-radius:var(--radius);
  padding:9px 10px;min-width:0;
}
.stat .k{font-size:11px;color:var(--fg-muted);display:block;margin-bottom:2px}
.stat .v{font-size:17px;font-weight:650;font-variant-numeric:tabular-nums;
  display:block;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.stat.wide{grid-column:span 3}
.stat.wide .v{font-size:14px;font-weight:600}

/* 分组卡片 */
.group{
  background:var(--card);border:1px solid var(--border);border-radius:var(--radius);
  margin-bottom:10px;overflow:hidden;
}
.group h2{
  font-size:12px;margin:0;padding:9px 12px 7px;color:var(--fg-muted);
  font-weight:600;letter-spacing:.06em;
  border-bottom:1px solid rgba(255,255,255,.06);
}

/* 开关行：整行可点，触控区 >=44px */
.row{
  display:flex;align-items:center;justify-content:space-between;gap:12px;
  padding:0 12px;min-height:46px;cursor:pointer;
  border-bottom:1px solid rgba(255,255,255,.04);
  user-select:none;
}
.row:last-child{border-bottom:0}
.row:active{background:rgba(255,255,255,.03)}
.row .label{font-size:14px;min-width:0}
.row .note{font-size:11px;color:var(--warn);margin-left:6px}
.switch{position:relative;width:44px;height:26px;flex:none;pointer-events:none}
.switch input{position:absolute;opacity:0;width:0;height:0}
.slider{
  position:absolute;inset:0;background:var(--muted);border-radius:26px;
  transition:background .16s ease;
}
.slider:before{
  content:"";position:absolute;width:20px;height:20px;left:3px;top:3px;
  background:#fff;border-radius:50%;
  transition:transform .16s ease;
}
input:checked+.slider{background:var(--accent)}
input:checked+.slider:before{transform:translateX(18px)}
input:focus-visible+.slider{outline:2px solid #fff;outline-offset:2px}

/* 倍速 */
.speed{padding:10px 12px 12px}
.speed .top{display:flex;justify-content:space-between;align-items:baseline;margin-bottom:6px}
.speed .val{font-size:19px;font-weight:700;font-variant-numeric:tabular-nums}
.speed .val small{font-size:12px;color:var(--fg-muted);font-weight:500;margin-left:2px}
input[type=range]{
  width:100%;height:28px;margin:0;background:transparent;accent-color:var(--accent);
  cursor:pointer;
}
.ticks{display:flex;justify-content:space-between;font-size:10px;color:var(--fg-muted);
  font-variant-numeric:tabular-nums;padding:0 2px}

/* 危险操作 */
.actions{display:grid;grid-template-columns:repeat(2,1fr);gap:8px;padding:12px}
.btn{
  min-height:44px;padding:0 12px;border-radius:8px;border:1px solid var(--border);
  background:var(--muted);color:var(--fg);font:inherit;font-weight:600;
  cursor:pointer;transition:background .12s,transform .08s;
}
.btn:hover{background:#333c52}
.btn:active{transform:scale(.98)}
.btn:focus-visible{outline:2px solid #fff;outline-offset:2px}
.btn.danger{border-color:#7f2a2a;background:#3a1f24;color:#fecaca}
.btn.danger:hover{background:#4a252b}

.hint{font-size:11px;color:var(--fg-muted);padding:0 12px 10px;line-height:1.6}
kbd{
  display:inline-block;min-width:18px;padding:0 4px;border-radius:4px;
  background:var(--muted);border:1px solid var(--border);
  font:600 11px/16px ui-monospace,Menlo,Consolas,monospace;text-align:center;
}

@media (min-width:560px){
  .stats{grid-template-columns:repeat(7,1fr)}
  .stat.wide{grid-column:span 7}
}
@media (prefers-reduced-motion:reduce){
  .slider,.slider:before,.btn{transition:none}
}
</style>
</head>
<body>
<header>
  <h1>植物大战僵尸 · 控制面板</h1>
  <span class="conn" id="conn">连接中</span>
</header>

<section class="stats" aria-label="游戏状态">
  <div class="stat"><span class="k">阳光</span><span class="v" id="sun">-</span></div>
  <div class="stat"><span class="k">关卡</span><span class="v" id="level">-</span></div>
  <div class="stat"><span class="k">波次</span><span class="v" id="wave">-</span></div>
  <div class="stat"><span class="k">僵尸</span><span class="v" id="zombies">-</span></div>
  <div class="stat"><span class="k">植物</span><span class="v" id="plants">-</span></div>
  <div class="stat"><span class="k">金额</span><span class="v" id="coins">-</span></div>
  <div class="stat wide"><span class="k">状态</span><span class="v" id="scene">-</span></div>
</section>

<section class="group">
  <h2>本局阵容 <span id="lineupMeta" style="font-weight:400;text-transform:none;letter-spacing:0"></span></h2>
  <div class="lineup" style="padding:0 12px 12px">
    <h3>可选植物</h3>
    <div class="chips" id="lineupPlants"><span class="empty">读取中…</span></div>
    <h3>僵尸阵容</h3>
    <div class="chips" id="lineupZombies"><span class="empty">读取中…</span></div>
  </div>
</section>

<section class="group">
  <h2>辅助显示</h2>
  <label class="row"><span class="label">显示血条与数值</span>
    <span class="switch"><input type="checkbox" id="bars"><span class="slider"></span></span></label>
  <label class="row"><span class="label">标出护盾与头盔</span>
    <span class="switch"><input type="checkbox" id="shield"><span class="slider"></span></span></label>
  <label class="row"><span class="label">掉头即视为死亡</span>
    <span class="switch"><input type="checkbox" id="headless"><span class="slider"></span></span></label>
  <label class="row"><span class="label">响指只处决僵尸</span>
    <span class="switch"><input type="checkbox" id="snapzombies"><span class="slider"></span></span></label>
  <label class="row"><span class="label">豌豆换成玉米加农炮子弹</span>
    <span class="switch"><input type="checkbox" id="peacob"><span class="slider"></span></span></label>
  <label class="row"><span class="label">子弹伤害值</span>
    <span class="switch"><input type="checkbox" id="proj"><span class="slider"></span></span></label>
  <label class="row"><span class="label">伤害飘字</span>
    <span class="switch"><input type="checkbox" id="dmgtext"><span class="slider"></span></span></label>
  <label class="row"><span class="label">植物倒计时</span>
    <span class="switch"><input type="checkbox" id="plantcd"><span class="slider"></span></span></label>
  <label class="row"><span class="label">出怪预测</span>
    <span class="switch"><input type="checkbox" id="wavepred"><span class="slider"></span></span></label>
  <label class="row"><span class="label">显示名称</span>
    <span class="switch"><input type="checkbox" id="names"><span class="slider"></span></span></label>
  <label class="row"><span class="label">僵尸移速</span>
    <span class="switch"><input type="checkbox" id="zspeed"><span class="slider"></span></span></label>
  <label class="row"><span class="label">DPS 与阳光效率</span>
    <span class="switch"><input type="checkbox" id="stats"><span class="slider"></span></span></label>
</section>

<section class="group">
  <h2>资源与种植</h2>
  <label class="row"><span class="label">自动捡阳光</span>
    <span class="switch"><input type="checkbox" id="auto"><span class="slider"></span></span></label>
  <label class="row"><span class="label">自动捡金币</span>
    <span class="switch"><input type="checkbox" id="autocoin"><span class="slider"></span></span></label>
  <label class="row"><span class="label">无限阳光<span class="note" id="sunNote"></span></span>
    <span class="switch"><input type="checkbox" id="infsun"><span class="slider"></span></span></label>
  <label class="row"><span class="label">种植不消耗阳光</span>
    <span class="switch"><input type="checkbox" id="freeplant"><span class="slider"></span></span></label>
  <label class="row"><span class="label">种植无冷却</span>
    <span class="switch"><input type="checkbox" id="nocd"><span class="slider"></span></span></label>
  <label class="row"><span class="label">显示种植冷却</span>
    <span class="switch"><input type="checkbox" id="cooldown"><span class="slider"></span></span></label>
</section>

<section class="group">
  <h2>战斗</h2>
  <label class="row"><span class="label">植物无敌</span>
    <span class="switch"><input type="checkbox" id="god"><span class="slider"></span></span></label>
  <label class="row"><span class="label">暂停刷怪</span>
    <span class="switch"><input type="checkbox" id="pausespawn"><span class="slider"></span></span></label>
  <div class="speed">
    <div class="top">
      <span>游戏倍速</span>
      <span class="val"><span id="speedVal">1</span><small>x</small></span>
    </div>
    <input type="range" id="speed" min="1" max="32" step="1" value="1" aria-label="游戏倍速">
    <div class="ticks"><span>1</span><span>8</span><span>16</span><span>24</span><span>32</span></div>
  </div>
</section>

<section class="group">
  <h2>立即动作</h2>
  <div class="actions">
    <button class="btn" id="btnCoins" type="button">+$1000 金额</button>
    <button class="btn" id="btnClear" type="button">清场</button>
    <button class="btn" id="btnGraves" type="button">清墓碑</button>
    <button class="btn" id="btnFog" type="button">一键除雾</button>
    <button class="btn danger" id="btnSnap" type="button">灭霸响指</button>
    <button class="btn danger" id="btnWin" type="button">直接通关</button>
  </div>
  <p class="hint">加金额一次性增加、不锁定；清场会杀死当前所有僵尸；清墓碑会移除所有墓碑与弹坑；一键除雾让雾永久散尽；灭霸响指让场上每个植物和僵尸各有 50% 概率被直接处决（僵尸不留尸体，表现同樱桃炸弹）；直接通关会立即结束本关。除加金额外都会弹窗确认。</p>
</section>

<section class="group">
  <h2>AI 推荐阵容</h2>
  <div style="padding:10px 12px 12px">
    <div class="field">
      <label for="aiBaseUrl">API 地址（OpenAI 兼容）</label>
      <input type="text" id="aiBaseUrl" placeholder="https://api.openai.com/v1" autocomplete="off">
    </div>
    <div class="field">
      <label for="aiKey">API Key（只存内存，不落盘）</label>
      <input type="password" id="aiKey" placeholder="sk-..." autocomplete="off">
    </div>
    <div class="field">
      <label for="aiModel">模型</label>
      <input type="text" id="aiModel" placeholder="gpt-4o-mini" autocomplete="off">
    </div>
    <div class="field">
      <label for="aiEffort">思考强度（可选）</label>
      <input type="text" id="aiEffort" placeholder="low / medium / high" autocomplete="off">
    </div>
    <button class="btn" id="btnAi" type="button" style="width:100%">生成推荐</button>
    <div class="ai-status" id="aiStatus"></div>
    <div class="ai-plan" id="aiPlan"></div>
    <details class="ai-more" id="aiMore" hidden>
      <summary>查看模型思考过程</summary>
      <div class="ai-reason" id="aiReason"></div>
    </details>
  </div>
</section>

<section class="group">
  <h2>存档上传与下载（WebDAV）</h2>
  <div style="padding:10px 12px 12px">
    <div class="field">
      <label for="wdUrl">WebDAV 地址</label>
      <input type="text" id="wdUrl" placeholder="https://webdav.example.com" autocomplete="off">
    </div>
    <div class="field">
      <label for="wdUser">用户名</label>
      <input type="text" id="wdUser" autocomplete="off">
    </div>
    <div class="field">
      <label for="wdPass">密码</label>
      <input type="password" id="wdPass" autocomplete="off">
    </div>
    <label class="row" style="padding:0;min-height:42px">
      <span class="label">包含作弊器配置（cheats.cfg）</span>
      <span class="switch"><input type="checkbox" id="wdCheats"><span class="slider"></span></span>
    </label>
    <div class="actions" style="margin-top:6px">
      <button class="btn" id="btnUpload" type="button">上传到云端</button>
      <button class="btn" id="btnDownload" type="button">从云端下载</button>
    </div>
    <div class="wd-status" id="wdStatus"></div>
    <div class="wd-log" id="wdLog" hidden></div>
  </div>
</section>

<p class="hint" style="padding:0 2px">
  键盘快捷键：<kbd>F1</kbd> 自动捡阳光 · <kbd>F2</kbd> 血条 · <kbd>F3</kbd> 倍速 ·
  <kbd>F4</kbd> 子弹伤害 · <kbd>F5</kbd> 飘字 · <kbd>F6</kbd> 种植冷却 ·
  <kbd>F7</kbd> 无限阳光 · <kbd>F8</kbd> 无冷却 · <kbd>F9</kbd> 免费种植 ·
  <kbd>F10</kbd> 植物倒计时 · <kbd>F11</kbd> 出怪预测 · <kbd>F12</kbd> 无敌
</p>

<script>
const $ = id => document.getElementById(id);
const SCENES = {0:'加载中',1:'主菜单',2:'关卡开场',3:'游戏中',4:'僵尸胜利',5:'结算',6:'制作人员',7:'挑战'};
const TOGGLES = [
  ['auto','auto'], ['bars','bars'], ['shield','shield'], ['headless','headless'],
  ['snapzombies','snapzombies'], ['peacob','peacob'],
  ['proj','proj'], ['dmgtext','dmgtext'],
  ['cooldown','cooldown'], ['infsun','infsun'], ['nocd','nocd'], ['freeplant','freeplant'],
  ['god','god'], ['pausespawn','pausespawn'], ['plantcd','plantcd'], ['wavepred','wavepred'],
  ['names','names'], ['zspeed','zspeed'], ['autocoin','autocoin'], ['stats','stats'],
];
const STATE_KEYS = {
  bars:'healthBars', shield:'shieldBars', headless:'headlessZero',
  snapzombies:'snapZombiesOnly', peacob:'peaAsCob',
  proj:'projDamage', dmgtext:'damageText', cooldown:'cooldown',
  infsun:'infiniteSun', nocd:'noCooldown', freeplant:'freePlanting', god:'godMode',
  pausespawn:'pauseSpawning', plantcd:'plantCountdown', wavepred:'wavePrediction',
  auto:'autoSun', names:'unitNames', zspeed:'zombieSpeed', autocoin:'autoCoins',
  stats:'stats',
};

async function send(params){
  try { await fetch('/api/set?' + params); } catch(e) {}
}

TOGGLES.forEach(([id, param]) => {
  $(id).addEventListener('change', () => send(param + '=' + ($(id).checked ? 1 : 0)));
});
$('speed').addEventListener('input', () => { $('speedVal').textContent = $('speed').value; });
$('speed').addEventListener('change', () => send('speed=' + $('speed').value));

$('btnCoins').addEventListener('click', () => send('addcoins=1000'));
$('btnClear').addEventListener('click', () => {
  if (confirm('清场：杀死当前所有僵尸？')) send('clear=1');
});
$('btnGraves').addEventListener('click', () => {
  if (confirm('清除所有墓碑与弹坑？')) send('cleargraves=1');
});
$('btnFog').addEventListener('click', () => {
  if (confirm('一键除雾：让迷雾永久散尽（本关不再回归）？')) send('clearfog=1');
});
$('btnSnap').addEventListener('click', () => {
  if (confirm('灭霸响指：场上每个植物和僵尸各有 50% 概率被直接处决？')) send('snap=1');
});

$('btnWin').addEventListener('click', () => {
  if (confirm('直接通关：立即结束本关？')) send('win=1');
});

function setConn(ok){
  const el = $('conn');
  el.textContent = ok ? '已连接' : '连接断开';
  el.className = 'conn' + (ok ? '' : ' off');
}

// ---- 本局阵容 ----
let lineupKey = '';
async function loadLineup(){
  try {
    const d = await (await fetch('/api/lineup')).json();
    if (!d.available) {
      $('lineupMeta').textContent = '（未进入关卡）';
      $('lineupPlants').innerHTML = '<span class="empty">进入关卡后显示</span>';
      $('lineupZombies').innerHTML = '<span class="empty">进入关卡后显示</span>';
      lineupKey = '';
      return;
    }
    // 关卡没变就不重绘
    const key = [d.level.mode, d.level.no, d.slots, d.zombieTotal].join('|');
    if (key === lineupKey) return;
    lineupKey = key;

    const L = d.level;
    const tags = [];
    if (L.no > 0) tags.push('第 ' + L.no + ' 关');
    if (L.isNight) tags.push('夜晚');
    if (L.hasPool) tags.push('泳池');
    if (L.hasFog) tags.push('雾');
    if (L.hasRoof) tags.push('屋顶');
    if (L.hasGraveStones) tags.push('墓碑');
    tags.push(L.rows + ' 行');
    tags.push(L.numWaves + ' 波');
    tags.push(d.slots + ' 槽位');
    $('lineupMeta').textContent = '· ' + tags.join(' · ');

    // 植物：名称 + 阳光消耗 + 理论 DPS
    if (!d.plants.length) {
      $('lineupPlants').innerHTML = '<span class="empty">无可用植物</span>';
    } else {
      $('lineupPlants').textContent = '';
      d.plants.forEach(p => {
        aiPlantNames[p.id] = p.name;   // 供 AI 推荐结果按 id 显示名称
        const el = document.createElement('span');
        el.className = 'chip p';
        el.textContent = p.name;
        const n = document.createElement('span');
        n.className = 'n';
        n.textContent = p.cost + (p.dps > 0 ? ' · ' + p.dps.toFixed(0) + ' DPS' : '');
        el.appendChild(n);
        $('lineupPlants').appendChild(el);
      });
    }

    // 僵尸：名称 + 数量 + 总血量
    if (!d.zombies.length) {
      $('lineupZombies').innerHTML = '<span class="empty">无僵尸数据</span>';
    } else {
      $('lineupZombies').textContent = '';
      d.zombies.forEach(z => {
        const el = document.createElement('span');
        el.className = 'chip z';
        el.textContent = z.name;
        const n = document.createElement('span');
        n.className = 'n';
        n.textContent = (z.count > 0 ? '×' + z.count + ' · ' : '') + z.totalHp + ' HP';
        el.appendChild(n);
        $('lineupZombies').appendChild(el);
      });
    }
  } catch(e) {
    $('lineupMeta').textContent = '（读取失败）';
  }
}

// ---- AI 推荐 ----
// 配置存 localStorage（浏览器侧），不写入游戏配置文件
const AI_FIELDS = ['aiBaseUrl', 'aiKey', 'aiModel', 'aiEffort'];
async function loadAiConfig(){
  // 优先从服务器读（游戏侧持久化在 savedir/cheats.cfg），换浏览器也能拿到
  try {
    const c = await (await fetch('/api/ai/config')).json();
    if (c.baseUrl) $('aiBaseUrl').value = c.baseUrl;
    if (c.apiKey)  $('aiKey').value = c.apiKey;
    if (c.model)   $('aiModel').value = c.model;
    if (c.effort)  $('aiEffort').value = c.effort;
    return;
  } catch(e) {}
  // 服务器不可用时退回 localStorage
  try {
    const c = JSON.parse(localStorage.getItem('pvz-ai') || '{}');
    AI_FIELDS.forEach(id => { if (c[id]) $(id).value = c[id]; });
  } catch(e) {}
}
function saveAiConfig(){
  const c = {
    baseUrl: $('aiBaseUrl').value.trim(),
    apiKey: $('aiKey').value.trim(),
    model: $('aiModel').value.trim(),
    effort: $('aiEffort').value.trim(),
  };
  // 同时存浏览器和游戏侧（游戏侧落盘到 savedir/cheats.cfg）
  try { localStorage.setItem('pvz-ai', JSON.stringify(c)); } catch(e) {}
  fetch('/api/ai/config', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify(c),
  }).catch(() => {});
}

let aiPolling = false;
let aiPlantNames = {};   // id -> 名称，从阵容数据缓存

function setAiStatus(text, cls){
  const el = $('aiStatus');
  el.textContent = text;
  el.className = 'ai-status' + (cls ? ' ' + cls : '');
}

async function aiSubmit(){
  saveAiConfig();
  const cfg = {
    baseUrl: $('aiBaseUrl').value.trim(),
    apiKey: $('aiKey').value.trim(),
    model: $('aiModel').value.trim(),
    effort: $('aiEffort').value.trim(),
  };
  if (!cfg.baseUrl || !cfg.apiKey || !cfg.model) {
    setAiStatus('请填写 API 地址、Key 和模型', 'err');
    return;
  }
  setAiStatus('正在请求…', 'run');
  $('aiPlan').textContent = '';
  $('aiMore').hidden = true;
  try {
    const r = await fetch('/api/ai/recommend', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify(cfg),
    });
    const d = await r.json();
    if (!d.ok) { setAiStatus(d.error || '请求失败', 'err'); return; }
    aiPolling = true;
  } catch(e) {
    setAiStatus('请求失败：' + e.message, 'err');
  }
}

function renderAiResult(d){
  const plan = $('aiPlan');
  plan.textContent = '';
  if (!d.result || !d.result.plants) { setAiStatus('AI 未返回有效推荐', 'err'); return; }

  d.result.plants.forEach(p => {
    const item = document.createElement('div');
    item.className = 'item';
    const name = document.createElement('span');
    name.className = 'name';
    // 用 id 从阵容数据取中文名，避免模型返回的名称与游戏不一致
    name.textContent = aiPlantNames[p.id] || ('#' + p.id);
    const why = document.createElement('span');
    why.className = 'why';
    why.textContent = p.reason || '';
    item.appendChild(name);
    item.appendChild(why);
    plan.appendChild(item);
  });

  if (d.result.summary) {
    const s = document.createElement('div');
    s.className = 'ai-summary';
    s.textContent = d.result.summary;
    plan.appendChild(s);
  }

  if (d.reasoning) {
    $('aiReason').textContent = d.reasoning;
    $('aiMore').hidden = false;
  }
  setAiStatus('已生成 ' + d.result.plants.length + ' 株推荐', 'ok');
}

async function aiPoll(){
  if (!aiPolling) return;
  try {
    const d = await (await fetch('/api/ai/state')).json();
    if (d.status === 'running') { setAiStatus('模型思考中…', 'run'); return; }
    aiPolling = false;
    if (d.status === 'done') renderAiResult(d);
    else if (d.status === 'error') setAiStatus(d.error || 'AI 请求失败', 'err');
  } catch(e) {
    aiPolling = false;
    setAiStatus('轮询失败：' + e.message, 'err');
  }
}

$('btnAi').addEventListener('click', aiSubmit);
AI_FIELDS.forEach(id => $(id).addEventListener('change', saveAiConfig));

// ---- WebDAV 存档同步 ----
let syncPolling = false;
let syncLabel = '同步';
const WD_FIELDS = ['wdUrl', 'wdUser', 'wdPass'];

function setWdStatus(text, cls){
  const el = $('wdStatus');
  el.textContent = text;
  el.className = 'wd-status' + (cls ? ' ' + cls : '');
}

async function loadWdConfig(){
  try {
    const c = await (await fetch('/api/webdav/config')).json();
    if (c.url)  $('wdUrl').value = c.url;
    if (c.user) $('wdUser').value = c.user;
    if (c.pass) $('wdPass').value = c.pass;
    $('wdCheats').checked = !!c.syncCheats;
    refreshWdStatus();
  } catch(e) {}
}

async function saveWdConfig(){
  const c = {
    url: $('wdUrl').value.trim(),
    user: $('wdUser').value.trim(),
    pass: $('wdPass').value.trim(),
    syncCheats: $('wdCheats').checked,
  };
  try {
    await fetch('/api/webdav/config', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify(c),
    });
  } catch(e) {}
}

async function refreshWdStatus(){
  try {
    const d = await (await fetch('/api/webdav/status')).json();
    if (d.local) setWdStatus('本地存档：' + d.local, 'ok');
    else setWdStatus('本地暂无存档', '');
  } catch(e) {}
}

// dir: 'upload' 或 'download'
async function doSync(dir){
  await saveWdConfig();
  $('wdLog').hidden = true;
  $('wdLog').textContent = '';
  const label = dir === 'upload' ? '上传' : '下载';
  syncLabel = label;
  setWdStatus('正在' + label + '…', 'run');
  try {
    const r = await fetch('/api/webdav/' + dir, {method: 'POST'});
    const d = await r.json();
    if (!d.ok) { setWdStatus(d.error || label + '失败', 'err'); return; }
    syncPolling = true;
  } catch(e) {
    setWdStatus(label + '请求失败：' + e.message, 'err');
  }
}

async function syncPoll(){
  if (!syncPolling) return;
  try {
    const d = await (await fetch('/api/webdav/syncstate')).json();
    if (d.status === 'running') { setWdStatus(syncLabel + '中…', 'run'); return; }
    syncPolling = false;
    if (d.status === 'done') {
      setWdStatus(syncLabel + '完成', 'ok');
      if (d.result) {
        $('wdLog').textContent = d.result;
        $('wdLog').hidden = false;
      }
      refreshWdStatus();
    } else if (d.status === 'error') {
      setWdStatus(d.error || syncLabel + '失败', 'err');
    }
  } catch(e) {
    syncPolling = false;
  }
}

$('btnUpload').addEventListener('click', () => {
  if (confirm('上传：用本地存档覆盖云端？')) doSync('upload');
});
$('btnDownload').addEventListener('click', () => {
  if (confirm('下载：用云端存档覆盖本地？本机进度会被替换。')) doSync('download');
});
WD_FIELDS.forEach(id => $(id).addEventListener('change', saveWdConfig));
$('wdCheats').addEventListener('change', saveWdConfig);

let lastState = null;
async function poll(){
  try {
    const s = await (await fetch('/api/state')).json();
    lastState = s;
    setConn(true);
    $('sun').textContent = s.sun;
    $('level').textContent = s.hasBoard ? s.level : '-';
    $('wave').textContent = s.hasBoard ? (s.wave + '/' + s.waves) : '-';
    $('zombies').textContent = s.zombies;
    $('plants').textContent = s.plants;
    $('coins').textContent = s.coins;
    $('scene').textContent = s.paused ? '已暂停' : (SCENES[s.scene] || ('场景 ' + s.scene));
    // 不覆盖用户正在操作的控件
    TOGGLES.forEach(([id]) => {
      if (document.activeElement !== $(id)) $(id).checked = !!s[STATE_KEYS[id]];
    });
    if (document.activeElement !== $('speed')) {
      $('speed').value = s.speed;
      $('speedVal').textContent = s.speed;
    }
    $('sunNote').textContent = (s.sunScoreMode && s.infiniteSun) ? '本关已自动停用' : '';
  } catch(e) {
    setConn(false);
  }
}
setInterval(poll, 500);
setInterval(loadLineup, 2000);
setInterval(aiPoll, 1000);
setInterval(syncPoll, 800);
poll();
loadLineup();
loadAiConfig();
loadWdConfig();
</script>
</body>
</html>
)HTML";
}

void WebControlServer::PollCommands()
{
	// 仅主线程调用：把网页请求落到游戏状态上
	int aSpeed = mPendingSpeed.exchange(-1);
	if (aSpeed >= 1 && mApp)
	{
		mApp->mGameSpeed = aSpeed;
		mGameSpeed.store(aSpeed);
	}

	int aAuto = mPendingAutoSun.exchange(-1);
	if (aAuto >= 0 && mApp)
	{
		mApp->mAutoCollectSun = (aAuto != 0);
		mAutoCollectSun.store(mApp->mAutoCollectSun);
	}

	int aBars = mPendingHealthBars.exchange(-1);
	if (aBars >= 0 && mApp)
	{
		mApp->mShowHealthBars = (aBars != 0);
		mShowHealthBars.store(mApp->mShowHealthBars);
	}

	int aShield = mPendingShieldBars.exchange(-1);
	if (aShield >= 0 && mApp)
	{
		mApp->mShowShieldBars = (aShield != 0);
		mShowShieldBars.store(mApp->mShowShieldBars);
	}

	int aHeadless = mPendingHeadlessZero.exchange(-1);
	if (aHeadless >= 0 && mApp)
	{
		mApp->mHeadlessZeroHealth = (aHeadless != 0);
		mHeadlessZeroHealth.store(mApp->mHeadlessZeroHealth);
	}

	int aProj = mPendingProjDamage.exchange(-1);
	if (aProj >= 0 && mApp)
	{
		mApp->mShowProjectileDamage = (aProj != 0);
		mShowProjectileDamage.store(mApp->mShowProjectileDamage);
	}

	int aDmgText = mPendingDamageText.exchange(-1);
	if (aDmgText >= 0 && mApp)
	{
		mApp->mShowDamageText = (aDmgText != 0);
		mShowDamageText.store(mApp->mShowDamageText);
	}

	int aCooldown = mPendingCooldown.exchange(-1);
	if (aCooldown >= 0 && mApp)
	{
		mApp->mShowCooldown = (aCooldown != 0);
		mShowCooldown.store(mApp->mShowCooldown);
	}

	int aInfSun = mPendingInfiniteSun.exchange(-1);
	if (aInfSun >= 0 && mApp)
	{
		mApp->mInfiniteSun = (aInfSun != 0);
		mInfiniteSun.store(mApp->mInfiniteSun);
	}

	int aNoCd = mPendingNoCooldown.exchange(-1);
	if (aNoCd >= 0 && mApp)
	{
		mApp->mNoCooldown = (aNoCd != 0);
		mNoCooldown.store(mApp->mNoCooldown);
	}

	int aFreePlant = mPendingFreePlanting.exchange(-1);
	if (aFreePlant >= 0 && mApp)
	{
		mApp->mFreePlanting = (aFreePlant != 0);
		mFreePlanting.store(mApp->mFreePlanting);
	}

	int aGod = mPendingGodMode.exchange(-1);
	if (aGod >= 0 && mApp)
	{
		mApp->mGodMode = (aGod != 0);
		mGodMode.store(mApp->mGodMode);
	}

	int aPauseSpawn = mPendingPauseSpawn.exchange(-1);
	if (aPauseSpawn >= 0 && mApp)
	{
		mApp->mPauseSpawning = (aPauseSpawn != 0);
		mPauseSpawning.store(mApp->mPauseSpawning);
	}

	int aPlantCd = mPendingPlantCountdown.exchange(-1);
	if (aPlantCd >= 0 && mApp)
	{
		mApp->mShowPlantCountdown = (aPlantCd != 0);
		mShowPlantCountdown.store(mApp->mShowPlantCountdown);
	}

	int aWavePred = mPendingWavePrediction.exchange(-1);
	if (aWavePred >= 0 && mApp)
	{
		mApp->mShowWavePrediction = (aWavePred != 0);
		mShowWavePrediction.store(mApp->mShowWavePrediction);
	}

	int aNames = mPendingUnitNames.exchange(-1);
	if (aNames >= 0 && mApp)
	{
		mApp->mShowUnitNames = (aNames != 0);
		mShowUnitNames.store(mApp->mShowUnitNames);
	}

	int aZSpeed = mPendingZombieSpeed.exchange(-1);
	if (aZSpeed >= 0 && mApp)
	{
		mApp->mShowZombieSpeed = (aZSpeed != 0);
		mShowZombieSpeed.store(mApp->mShowZombieSpeed);
	}

	int aAutoCoin = mPendingAutoCoins.exchange(-1);
	if (aAutoCoin >= 0 && mApp)
	{
		mApp->mAutoCollectCoins = (aAutoCoin != 0);
		mAutoCollectCoins.store(mApp->mAutoCollectCoins);
	}

	// 一次性动作：必须在主线程执行
	int aAddCoins = mPendingAddCoins.exchange(-1);
	if (aAddCoins > 0)
	{
		// 玩家金币存在 PlayerInfo；没有 Board（主菜单）时也要能加
		bool aOk = false;
		if (mApp && mApp->mPlayerInfo)
		{
			if (mApp->mBoard)
				aOk = mApp->mBoard->AddPlayerCoins(aAddCoins);
			else
			{
				// 与 Board::AddPlayerCoins 保持一致：mCoins 是十分之一美元
				mApp->mPlayerInfo->AddCoins(aAddCoins / 10);
				aOk = true;
			}
		}
		PvzpLogLn("Web: add {} coins {}", aAddCoins, aOk ? "applied" : "rejected");
	}

	int aWin = mPendingWinLevel.exchange(-1);
	if (aWin >= 0)
	{
		bool aOk = mApp && mApp->mBoard && mApp->mBoard->WinLevelNow();
		PvzpLogLn("Web: win level request {}", aOk ? "applied" : "rejected");
	}

	int aClear = mPendingClearZombies.exchange(-1);
	if (aClear >= 0)
	{
		bool aOk = mApp && mApp->mBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING;
		if (aOk)
			mApp->mBoard->ClearAllZombies();
		PvzpLogLn("Web: clear zombies request {}", aOk ? "applied" : "rejected");
	}

	int aStats = mPendingStats.exchange(-1);
	if (aStats >= 0 && mApp)
	{
		mApp->mShowStats = (aStats != 0);
		mShowStats.store(mApp->mShowStats);
	}

	int aClearGraves = mPendingClearGraves.exchange(-1);
	if (aClearGraves >= 0)
	{
		bool aOk = mApp && mApp->mBoard && mApp->mBoard->ClearGravesAndCraters();
		PvzpLogLn("Web: clear graves and craters request {}", aOk ? "applied" : "rejected");
	}

	int aClearFog = mPendingClearFog.exchange(-1);
	if (aClearFog >= 0)
	{
		bool aOk = mApp && mApp->mBoard && mApp->mBoard->ClearFogNow();
		PvzpLogLn("Web: clear fog request {}", aOk ? "applied" : "rejected");
	}

	int aSnap = mPendingSnap.exchange(-1);
	if (aSnap >= 0)
	{
		if (mApp && mApp->mBoard)
			mApp->mBoard->ThanosSnap();
		PvzpLogLn("Web: thanos snap request");
	}

	int aSnapZombies = mPendingSnapZombiesOnly.exchange(-1);
	if (aSnapZombies >= 0 && mApp)
	{
		mApp->mSnapZombiesOnly = (aSnapZombies != 0);
		mSnapZombiesOnly.store(mApp->mSnapZombiesOnly);
	}

	int aPeaCob = mPendingPeaAsCob.exchange(-1);
	if (aPeaCob >= 0 && mApp)
	{
		mApp->mPeaAsCob = (aPeaCob != 0);
		mPeaAsCob.store(mApp->mPeaAsCob);
	}

	// 同步键盘改动的状态回网页
	if (mApp)
	{
		if (mAutoCollectSun.load() != mApp->mAutoCollectSun)
			mAutoCollectSun.store(mApp->mAutoCollectSun);
		if (mShowHealthBars.load() != mApp->mShowHealthBars)
			mShowHealthBars.store(mApp->mShowHealthBars);
		if (mShowShieldBars.load() != mApp->mShowShieldBars)
			mShowShieldBars.store(mApp->mShowShieldBars);
		if (mHeadlessZeroHealth.load() != mApp->mHeadlessZeroHealth)
			mHeadlessZeroHealth.store(mApp->mHeadlessZeroHealth);
		if (mSnapZombiesOnly.load() != mApp->mSnapZombiesOnly)
			mSnapZombiesOnly.store(mApp->mSnapZombiesOnly);
		if (mPeaAsCob.load() != mApp->mPeaAsCob)
			mPeaAsCob.store(mApp->mPeaAsCob);
		if (mGameSpeed.load() != mApp->mGameSpeed)
			mGameSpeed.store(mApp->mGameSpeed);
		if (mShowProjectileDamage.load() != mApp->mShowProjectileDamage)
			mShowProjectileDamage.store(mApp->mShowProjectileDamage);
		if (mShowDamageText.load() != mApp->mShowDamageText)
			mShowDamageText.store(mApp->mShowDamageText);
		if (mShowCooldown.load() != mApp->mShowCooldown)
			mShowCooldown.store(mApp->mShowCooldown);
		if (mInfiniteSun.load() != mApp->mInfiniteSun)
			mInfiniteSun.store(mApp->mInfiniteSun);
		if (mNoCooldown.load() != mApp->mNoCooldown)
			mNoCooldown.store(mApp->mNoCooldown);
		if (mFreePlanting.load() != mApp->mFreePlanting)
			mFreePlanting.store(mApp->mFreePlanting);
		if (mGodMode.load() != mApp->mGodMode)
			mGodMode.store(mApp->mGodMode);
		if (mPauseSpawning.load() != mApp->mPauseSpawning)
			mPauseSpawning.store(mApp->mPauseSpawning);
		if (mShowPlantCountdown.load() != mApp->mShowPlantCountdown)
			mShowPlantCountdown.store(mApp->mShowPlantCountdown);
		if (mShowWavePrediction.load() != mApp->mShowWavePrediction)
			mShowWavePrediction.store(mApp->mShowWavePrediction);
		if (mShowUnitNames.load() != mApp->mShowUnitNames)
			mShowUnitNames.store(mApp->mShowUnitNames);
		if (mShowZombieSpeed.load() != mApp->mShowZombieSpeed)
			mShowZombieSpeed.store(mApp->mShowZombieSpeed);
		if (mAutoCollectCoins.load() != mApp->mAutoCollectCoins)
			mAutoCollectCoins.store(mApp->mAutoCollectCoins);
		if (mShowStats.load() != mApp->mShowStats)
			mShowStats.store(mApp->mShowStats);
	}

	// 配置持久化：内容有变化才写盘，无变化直接返回（见 SaveConfig）
	SaveConfig();
}

void WebControlServer::PublishState()
{
	// 仅主线程调用：把游戏状态写进原子量供网页读取
	if (!mApp)
		return;

	mState.mGameMode.store(static_cast<int>(mApp->mGameMode));
	mState.mGameScene.store(static_cast<int>(mApp->mGameScene));

	// 玩家金额在主菜单也要显示（mPlayerInfo 选档前可能为空）
	// mCoins 是十分之一美元的内部单位，这里换算成界面显示的金额
	mPlayerCoins.store(mApp->mPlayerInfo ? mApp->mPlayerInfo->mCoins * 10 : 0);

	Board* aBoard = mApp->mBoard;
	mState.mHasBoard.store(aBoard != nullptr);
	if (!aBoard)
		return;

	// 网页据此提示「无限阳光在此关卡已自动失效」
	mSunScoreMode.store(aBoard->IsSunScoreGameMode());

	// 阵容 JSON 只在关卡变化时重建，避免每帧重复生成
	int aLineupKey = static_cast<int>(mApp->mGameMode) * 10000 + aBoard->mLevel * 10 +
		(mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO ? 1 : 0);
	// 在种子选择界面买槽位升级时关卡号不变，必须把槽位数也算进 key
	int aLineupSlots = aBoard->mSeedBank ? aBoard->mSeedBank->mNumPackets : 0;
	// 商店购买的植物（机枪射手、双胞向日葵等）同样不改变关卡号与槽位数
	int aLineupShopMask = 0;
	for (int i = 0; i < 9; i++)
	{
		SeedType aShopSeed = static_cast<SeedType>(static_cast<int>(SeedType::SEED_GATLINGPEA) + i);
		if (mApp->HasSeedType(aShopSeed))
			aLineupShopMask |= 1 << i;
	}
	if (aLineupKey != mLineupKey || aLineupSlots != mLineupSlots || aLineupShopMask != mLineupShopMask)
	{
		mLineupKey = aLineupKey;
		mLineupSlots = aLineupSlots;
		mLineupShopMask = aLineupShopMask;
		std::string aLineup = PvzpBuildLineupJson(aBoard);
		std::lock_guard<std::mutex> aLock(mLineupMutex);
		mLineupJson = std::move(aLineup);
	}

	mState.mSunMoney.store(aBoard->mSunMoney);
	mState.mLevel.store(aBoard->mLevel);
	mState.mCurrentWave.store(aBoard->mCurrentWave);
	mState.mNumWaves.store(aBoard->mNumWaves);
	mState.mPaused.store(aBoard->mPaused);

	int aZombies = 0;
	for (Zombie* aZombie : aBoard->mZombies)
	{
		if (!aZombie->mDead && !aZombie->IsDeadOrDying())
			aZombies++;
	}
	mState.mZombieCount.store(aZombies);

	int aPlants = 0;
	for (Plant* aPlant : aBoard->mPlants)
	{
		if (!aPlant->mDead)
			aPlants++;
	}
	mState.mPlantCount.store(aPlants);
}
