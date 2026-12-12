#include "Based.h"
#include "EventHandler.h"
#include "IPEventHandler.h"
#include "Utils.h"
#include "AsyncUdp.h"

extern bool filterLoopback;
extern bool filterIntranet;
extern bool filterParent;
extern bool filterICMP;
extern bool filterTCP;
extern bool filterUDP;
extern bool filterDNS;
bool prioritizeGameUdp = false;

extern DWORD icmping;

extern bool dnsOnly;
extern bool dnsProx;
extern string dnsHost;
extern USHORT dnsPort;

extern wstring tgtHost;
extern wstring tgtPort;
extern string tgtUsername;
extern string tgtPassword;

extern vector<wregex> bypassList;
extern vector<wregex> handleList;
extern mutex ruleLock;

extern atomic_ullong UP;
extern atomic_ullong DL;

NF_EventHandler EventHandler = {
	threadStart,
	threadEnd,
	tcpConnectRequest,
	tcpConnected,
	tcpClosed,
	tcpReceive,
	tcpSend,
	tcpCanReceive,
	tcpCanSend,
	udpCreated,
	udpConnectRequest,
	udpClosed,
	udpReceive,
	udpSend,
	udpCanReceive,
	udpCanSend
};

NF_IPEventHandler IPEventHandler = {
	ipReceive,
	ipSend
};

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID lpReserved)
{
	UNREFERENCED_PARAMETER(hModule);
	UNREFERENCED_PARAMETER(dwReason);
	UNREFERENCED_PARAMETER(lpReserved);

	return TRUE;
}

namespace {
mutex lifecycleMutex;
bool winsockReady = false;
bool handlersReady = false;
bool nfAttempted = false;
bool running = false;

void Cleanup()
{
    if (nfAttempted) nf_deleteRules();
    // Close ingress/sink barriers, then cancel and drain all user-mode I/O.
    // The driver is still initialized while an in-flight injection finishes.
    if (handlersReady) eh_stop();
    if (nfAttempted) { nf_free(); nfAttempted = false; }
    // Only now may callback-owned engine objects and process handles be freed.
    if (handlersReady) { eh_free(); handlersReady = false; }
    if (winsockReady) { WSACleanup(); winsockReady = false; }
    running = false;
}
}
extern "C" {
	__declspec(dllexport) BOOL __cdecl aio_register(LPWSTR value)
	{
		lock_guard<mutex> lifecycle(lifecycleMutex);
		if (running || !value) return FALSE;
		auto status = nf_registerDriver(ws2s(value).c_str());
		if (status != NF_STATUS_SUCCESS)
		{
			printf("[Redirector][aio_register] nf_registerDriver: %d\n", status);
			return FALSE;
		}

		return TRUE;
	}

	__declspec(dllexport) BOOL __cdecl aio_unregister(LPWSTR value)
	{
		lock_guard<mutex> lifecycle(lifecycleMutex);
		if (running || !value) return FALSE;
		auto status = nf_unRegisterDriver(ws2s(value).c_str());
		if (status != NF_STATUS_SUCCESS)
		{
			printf("[Redirector][aio_unregister] nf_unRegisterDriver: %d\n", status);
			return FALSE;
		}

		return TRUE;
	}

	__declspec(dllexport) BOOL __cdecl aio_dial(int name, LPWSTR value)
	{
		lock_guard<mutex> lifecycle(lifecycleMutex);
		if (running || !value) return FALSE;
		switch (name)
		{
		case AIO_FILTERLOOPBACK:
			filterLoopback = (wstring(value).find(L"false") == wstring::npos);
			break;
		case AIO_FILTERINTRANET:
			filterIntranet = (wstring(value).find(L"false") == wstring::npos);
			break;
		case AIO_FILTERPARENT:
			filterParent = (wstring(value).find(L"false") == wstring::npos);
			eh_clearProcessCache();
			break;
		case AIO_FILTERICMP:
			filterICMP = (wstring(value).find(L"false") == wstring::npos);
			break;
		case AIO_FILTERTCP:
			filterTCP = (wstring(value).find(L"false") == wstring::npos);
			break;
		case AIO_FILTERUDP:
			filterUDP = (wstring(value).find(L"false") == wstring::npos);
			break;
		case AIO_FILTERDNS:
			filterDNS = (wstring(value).find(L"false") == wstring::npos);
			break;
		case AIO_ICMPING:
			icmping = atoi(ws2s(value).c_str());
			break;
		case AIO_DNSONLY:
			dnsOnly = (wstring(value).find(L"false") == wstring::npos);
			break;
		case AIO_DNSPROX:
			dnsProx = (wstring(value).find(L"false") == wstring::npos);
			break;
		case AIO_DNSHOST:
			dnsHost = ws2s(value);
			break;
		case AIO_DNSPORT:
			dnsPort = static_cast<USHORT>(atoi(ws2s(value).c_str()));
			break;
		case AIO_TGTHOST:
			tgtHost = wstring(value);
			break;
		case AIO_TGTPORT:
			tgtPort = wstring(value);
			break;
		case AIO_TGTUSER:
			tgtUsername = ws2s(value);
			break;
		case AIO_TGTPASS:
			tgtPassword = ws2s(value);
			break;
		case AIO_CLRNAME:
			{
				lock_guard<mutex> lg(ruleLock);
				bypassList.clear();
				handleList.clear();
			}
			eh_clearProcessCache();
			break;
		case AIO_BYPNAME:
			try
			{
				// Windows paths are case-insensitive; so are the rules.
				wregex checker(value, regex_constants::ECMAScript | regex_constants::icase | regex_constants::optimize);
				lock_guard<mutex> lg(ruleLock);
				bypassList.emplace_back(move(checker));
			}
			catch (const regex_error&) {
				return FALSE;
			}
			eh_clearProcessCache();
			break;
		case AIO_UDPPRIORITY:
			prioritizeGameUdp = wstring(value) == L"true";
			break;
		case AIO_ADDNAME:
			try
			{
				wregex checker(value, regex_constants::ECMAScript | regex_constants::icase | regex_constants::optimize);
				lock_guard<mutex> lg(ruleLock);
				handleList.emplace_back(move(checker));
			}
			catch (const regex_error&) {
				return FALSE;
			}
			eh_clearProcessCache();
			break;
		default:
			return FALSE;
		}

		return TRUE;
	}

	static BOOL Initialize()
	{
		WSADATA data;
		if (WSAStartup(MAKEWORD(2, 2), &data) != NO_ERROR)
		{
			puts("[Redirector][aio_init] WSAStartup != NO_ERROR");
			return FALSE;
		}

		winsockReady = true;
		nf_adjustProcessPriviledges();
		handlersReady = true;
		if (!eh_init())
		{
			puts("[Redirector][aio_init] !eh_init");
			return FALSE;
		}

		nfAttempted = true;
		if (nf_init("netfilter2", &EventHandler) != NF_STATUS_SUCCESS)
		{
			puts("[Redirector][aio_init] nf_init != NF_STATUS_SUCCESS");
			return FALSE;
		}

		NF_RULE rule;
		if (!filterLoopback)
		{
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			inet_pton(AF_INET, "127.0.0.1", rule.remoteIpAddress);
			inet_pton(AF_INET, "255.0.0.0", rule.remoteIpAddressMask);
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET6;
			rule.remoteIpAddress[15] = 1;
			memset(rule.remoteIpAddressMask, 0xff, sizeof(rule.remoteIpAddressMask));
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;
		}

		if (!filterIntranet)
		{
			/* 10.0.0.0/8 */
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			inet_pton(AF_INET, "10.0.0.0", rule.remoteIpAddress);
			inet_pton(AF_INET, "255.0.0.0", rule.remoteIpAddressMask);
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			/* 100.64.0.0/10 */
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			inet_pton(AF_INET, "100.64.0.0", rule.remoteIpAddress);
			inet_pton(AF_INET, "255.192.0.0", rule.remoteIpAddressMask);
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			/* 169.254.0.0/16 */
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			inet_pton(AF_INET, "169.254.0.0", rule.remoteIpAddress);
			inet_pton(AF_INET, "255.255.0.0", rule.remoteIpAddressMask);
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			/* 172.16.0.0/12 */
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			inet_pton(AF_INET, "172.16.0.0", rule.remoteIpAddress);
			inet_pton(AF_INET, "255.240.0.0", rule.remoteIpAddressMask);
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			/* 192.0.0.0/24 */
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			inet_pton(AF_INET, "192.0.0.0", rule.remoteIpAddress);
			inet_pton(AF_INET, "255.255.255.0", rule.remoteIpAddressMask);
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			/* 192.168.0.0/16 */
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			inet_pton(AF_INET, "192.168.0.0", rule.remoteIpAddress);
			inet_pton(AF_INET, "255.255.0.0", rule.remoteIpAddressMask);
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			/* 198.18.0.0/15 */
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			inet_pton(AF_INET, "198.18.0.0", rule.remoteIpAddress);
			inet_pton(AF_INET, "255.254.0.0", rule.remoteIpAddressMask);
			rule.filteringFlag = NF_ALLOW;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;
		}

		if (filterICMP)
		{
			nf_setIPEventHandler(&IPEventHandler);

			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			rule.protocol = IPPROTO_ICMP;
			rule.direction = NF_D_OUT;
			rule.filteringFlag = NF_FILTER_AS_IP_PACKETS;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;
		}

		if (filterTCP)
		{
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			rule.protocol = IPPROTO_TCP;
			rule.direction = NF_D_OUT;
			rule.filteringFlag = NF_INDICATE_CONNECT_REQUESTS;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET6;
			rule.protocol = IPPROTO_TCP;
			rule.direction = NF_D_OUT;
			rule.filteringFlag = NF_INDICATE_CONNECT_REQUESTS;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;
		}

		if (filterUDP || filterDNS)
		{
			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET;
			rule.protocol = IPPROTO_UDP;
			rule.filteringFlag = NF_FILTER;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;

			memset(&rule, 0, sizeof(NF_RULE));
			rule.ip_family = AF_INET6;
			rule.protocol = IPPROTO_UDP;
			rule.filteringFlag = NF_FILTER;
			if (nf_addRule(&rule, FALSE) != NF_STATUS_SUCCESS) return FALSE;
		}

		return TRUE;
	}

    __declspec(dllexport) BOOL __cdecl aio_init()
    {
        lock_guard<mutex> lifecycle(lifecycleMutex);
        if (running) return TRUE;
        try
        {
            if (Initialize()) { running = true; return TRUE; }
        }
        catch (const std::exception& error)
        {
            printf("[Redirector] Initialization failed: %s\n", error.what());
        }
        Cleanup();
        return FALSE;
    }

    __declspec(dllexport) void __cdecl aio_free()
    {
        lock_guard<mutex> lifecycle(lifecycleMutex);
        Cleanup();
    }

    __declspec(dllexport) ULONG __cdecl aio_getAbiVersion() { return 0x00020000; }
    __declspec(dllexport) ULONG64 __cdecl aio_getUdpDropped()
    {
        lock_guard<mutex> lifecycle(lifecycleMutex);
        return AsyncUdp::Dropped();
    }
    __declspec(dllexport) ULONG64 __cdecl aio_getUdpPrioritySent()
    {
        lock_guard<mutex> lifecycle(lifecycleMutex);
        return AsyncUdp::PrioritySent();
    }
	__declspec(dllexport) ULONG64 __cdecl aio_getUP()
	{
		return UP;
	}

	__declspec(dllexport) ULONG64 __cdecl aio_getDL()
	{
		return DL;
	}
}
