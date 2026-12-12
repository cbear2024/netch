#include "EventHandler.h"

#include "TCPHandler.h"
#include "Utils.h"
#include "AsyncUdp.h"

#include <optional>

extern bool filterParent;
extern bool filterTCP;
extern bool filterUDP;
extern bool filterDNS;
extern mutex ruleLock;

extern bool dnsOnly;

extern vector<wregex> bypassList;
extern vector<wregex> handleList;

extern atomic<USHORT> tcpListen;

DWORD CurrentID = 0;

atomic_ullong UP = { 0 };
atomic_ullong DL = { 0 };

struct ProcessInfo
{
	wstring name;
	DWORD parentId = 0;
	// Creation time (FILETIME ticks) detects a parent PID that was recycled by a
	// newer, unrelated process. 0 when unknown.
	ULONGLONG createTime = 0;
	bool parentLoaded = false;
};

// Launchers often start games through helpers (launcher -> bootstrapper ->
// game, or service -> anti-cheat). Follow the parent chain this far when
// "filter parent" is enabled.
constexpr int MaxParentDepth = 6;
constexpr size_t MaxProcessCacheEntries = 4096;

struct ProcessCacheEntry
{
	ProcessInfo info;
	bool bypass = false;
	bool handle = false;
	bool classified = false;
	HANDLE processHandle = NULL;
};

struct ProcessDecision
{
	ProcessInfo info;
	bool bypass = false;
	bool handle = false;
};

// Process callbacks are frequent, while process names and parent IDs are
// stable for the lifetime of a process. Keep the expensive Win32 lookups and
// regex matching out of the hot path. The synchronization handle also lets us
// discard an entry when Windows reuses a PID.
mutex processCacheLock;
unordered_map<DWORD, ProcessCacheEntry> processCache;

wstring ConvertIP(PSOCKADDR addr)
{
	WCHAR buffer[MAX_PATH] = L"";
	DWORD bufferLength = MAX_PATH;

	if (addr->sa_family == AF_INET)
	{
		WSAAddressToStringW(addr, sizeof(SOCKADDR_IN), NULL, buffer, &bufferLength);
	}
	else
	{
		WSAAddressToStringW(addr, sizeof(SOCKADDR_IN6), NULL, buffer, &bufferLength);
	}

	return buffer;
}

wstring GetProcessNameUncached(DWORD id)
{
	if (id == 0)
	{
		return L"Idle";
	}

	if (id == 4)
	{
		return L"System";
	}

	wchar_t name[MAX_PATH];
	// Prefer the DOS path so exact rules match the executable selected in Explorer.
	if (const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id))
	{
		DWORD length = MAX_PATH;
		const auto resolved = QueryFullProcessImageNameW(process, 0, name, &length);
		CloseHandle(process);
		if (resolved)
		{
			wchar_t expanded[MAX_PATH];
			const auto expandedLength = GetLongPathNameW(name, expanded, MAX_PATH);
			return expandedLength && expandedLength < MAX_PATH ? expanded : name;
		}
	}
	if (!nf_getProcessNameFromKernel(id, name, MAX_PATH))
	{
		if (!nf_getProcessNameW(id, name, MAX_PATH))
		{
			return L"Unknown";
		}
	}

	wchar_t data[MAX_PATH];
	if (GetLongPathNameW(name, data, MAX_PATH))
	{
		return data;
	}

	return name;
}

DWORD GetParentProcessId(DWORD id)
{
	PROCESSENTRY32W process;
	memset(&process, 0, sizeof(process));
	process.dwSize = sizeof(process);

	const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE)
		return 0;

	DWORD parentId = 0;
	if (Process32FirstW(snapshot, &process))
	{
		do
		{
			if (process.th32ProcessID == id)
			{
				parentId = process.th32ParentProcessID;
				break;
			}
		} while (Process32NextW(snapshot, &process));
	}

	CloseHandle(snapshot);
	return parentId;
}

struct ProcessBasicInformationRaw
{
	LONG_PTR ExitStatus;
	PVOID PebBaseAddress;
	ULONG_PTR AffinityMask;
	LONG_PTR BasePriority;
	ULONG_PTR UniqueProcessId;
	ULONG_PTR InheritedFromUniqueProcessId;
};

using NtQueryInformationProcessFn = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);

// Parent PID and creation time from one process handle. Much cheaper than a
// Toolhelp snapshot of every process on the system.
bool QueryProcessLineage(DWORD id, DWORD& parentId, ULONGLONG& createTime)
{
	static const auto query = [] {
		NtQueryInformationProcessFn function{};
		const auto address = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess");
		static_assert(sizeof(function) == sizeof(address));
		memcpy(&function, &address, sizeof(function));
		return function;
	}();

	const auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
	if (handle == NULL)
		return false;

	bool ok = false;
	FILETIME creation{}, exitTime{}, kernelTime{}, userTime{};
	if (GetProcessTimes(handle, &creation, &exitTime, &kernelTime, &userTime))
	{
		createTime = (static_cast<ULONGLONG>(creation.dwHighDateTime) << 32) | creation.dwLowDateTime;

		ProcessBasicInformationRaw basic{};
		ULONG returned = 0;
		if (query != NULL && query(handle, 0 /* ProcessBasicInformation */, &basic, sizeof(basic), &returned) >= 0)
		{
			parentId = static_cast<DWORD>(basic.InheritedFromUniqueProcessId);
			ok = true;
		}
	}

	CloseHandle(handle);
	return ok;
}

bool IsProcessAlive(HANDLE processHandle)
{
	return processHandle != NULL && WaitForSingleObject(processHandle, 0) == WAIT_TIMEOUT;
}

ProcessInfo LoadProcessInfo(DWORD id, bool includeParent)
{
	if (id == 0)
		return { L"Idle", 0 };

	if (id == 4)
		return { L"System", 0 };

	optional<ProcessInfo> cached;
	{
		lock_guard<mutex> lg(processCacheLock);
		auto it = processCache.find(id);
		if (it != processCache.end())
		{
			if (IsProcessAlive(it->second.processHandle))
			{
				if (!includeParent || it->second.info.parentLoaded)
					return it->second.info;

				// Cached by a lookup that did not need the parent; add it now.
				cached = it->second.info;
			}
			else
			{
				CloseHandle(it->second.processHandle);
				processCache.erase(it);
			}
		}
	}

	ProcessInfo info;
	info.name = cached ? cached->name : GetProcessNameUncached(id);
	if (includeParent)
	{
		if (!QueryProcessLineage(id, info.parentId, info.createTime))
		{
			info.parentId = GetParentProcessId(id);
			info.createTime = 0;
		}
		info.parentLoaded = true;
	}

	// A process that cannot be opened is still returned to the caller, but is
	// intentionally not cached because its lifetime cannot be tracked safely.
	const auto processHandle = OpenProcess(SYNCHRONIZE, FALSE, id);
	if (processHandle == NULL)
		return info;

	lock_guard<mutex> lg(processCacheLock);
	auto it = processCache.find(id);
	if (it != processCache.end())
	{
		if (IsProcessAlive(it->second.processHandle))
		{
			CloseHandle(processHandle);
			if (info.parentLoaded && !it->second.info.parentLoaded)
				it->second.info = info;
			return it->second.info;
		}

		CloseHandle(it->second.processHandle);
		processCache.erase(it);
	}

	ProcessCacheEntry entry;
	// Process churn must not accumulate an unbounded number of process handles.
	// Eviction changes only caching; classification is recomputed on the next hit.
	if (processCache.size() >= MaxProcessCacheEntries)
	{
		auto victim = processCache.begin();
		CloseHandle(victim->second.processHandle);
		processCache.erase(victim);
	}
	entry.info = info;
	entry.processHandle = processHandle;
	processCache.emplace(id, move(entry));
	return info;
}

bool MatchesAny(const vector<wregex>& rules, const wstring& name)
{
	for (const auto& rule : rules)
	{
		if (regex_search(name, rule))
			return true;
	}

	return false;
}

ProcessDecision ClassifyProcess(DWORD id)
{
	const auto info = LoadProcessInfo(id, filterParent);

	{
		lock_guard<mutex> lg(processCacheLock);
		auto it = processCache.find(id);
		if (it != processCache.end() && IsProcessAlive(it->second.processHandle) && it->second.classified)
			return { it->second.info, it->second.bypass, it->second.handle };
	}

	bool bypass;
	bool handle;
	{
		lock_guard<mutex> lg(ruleLock);
		bypass = MatchesAny(bypassList, info.name);
		handle = MatchesAny(handleList, info.name);
	}

	// Include child processes: walk up the parent chain (outside ruleLock,
	// lookups may open processes) until an ancestor matches a handle rule.
	if (!bypass && !handle && filterParent)
	{
		auto child = info;
		for (int depth = 0; depth < MaxParentDepth && child.parentId != 0 && child.parentId != 4; depth++)
		{
			const auto parent = LoadProcessInfo(child.parentId, true);

			// A parent created after its child means the PID was reused by an
			// unrelated process. Without creation times only trust the direct
			// parent, as before.
			const bool lineageKnown = child.createTime != 0 && parent.createTime != 0;
			if (lineageKnown && parent.createTime > child.createTime)
				break;

			bool matched;
			{
				lock_guard<mutex> lg(ruleLock);
				matched = MatchesAny(handleList, parent.name);
			}

			if (matched)
			{
				handle = true;
				break;
			}

			if (!lineageKnown)
				break;

			child = parent;
		}
	}

	lock_guard<mutex> lg(processCacheLock);
	auto it = processCache.find(id);
	if (it != processCache.end() && IsProcessAlive(it->second.processHandle))
	{
		it->second.bypass = bypass;
		it->second.handle = handle;
		it->second.classified = true;
		return { it->second.info, bypass, handle };
	}

	return { info, bypass, handle };
}

void eh_clearProcessCache()
{
	lock_guard<mutex> lg(processCacheLock);
	for (auto& [id, entry] : processCache)
	{
		(void)id;
		if (entry.processHandle != NULL)
			CloseHandle(entry.processHandle);
	}
	processCache.clear();
}

bool eh_init()
{
	eh_clearProcessCache();
	CurrentID = GetCurrentProcessId();

	if (!AsyncUdp::INIT())
		return false;

	if (!TCPHandler::INIT())
	{
		AsyncUdp::FREE();
		return false;
	}

	return true;
}

void eh_free()
{
	TCPHandler::FREE();
	AsyncUdp::FREE();
	TCPHandler::RELEASE();
	AsyncUdp::RELEASE();
	eh_clearProcessCache();

	UP = 0;
	DL = 0;
}

void eh_stop()
{
	AsyncUdp::FREE();
	TCPHandler::FREE();
}

void threadStart()
{

}

void threadEnd()
{

}

void tcpConnectRequest(ENDPOINT_ID id, PNF_TCP_CONN_INFO info)
{
	if (CurrentID == info->processId)
	{
		nf_tcpDisableFiltering(id);
		return;
	}

	if (!filterTCP)
	{
		nf_tcpDisableFiltering(id);

		REDIRECTOR_TRACE_W("[Redirector][EventHandler][tcpConnectRequest][" << id << "][" << info->processId << "][!filterTCP] " << LoadProcessInfo(info->processId, false).name);
		return;
	}

	const auto decision = ClassifyProcess(info->processId);

	if (decision.bypass)
	{
		nf_tcpDisableFiltering(id);

		REDIRECTOR_TRACE_W("[Redirector][EventHandler][tcpConnectRequest][" << id << "][" << info->processId << "][checkBypassName] " << decision.info.name);
		return;
	}

	if (!decision.handle)
	{
		nf_tcpDisableFiltering(id);

		REDIRECTOR_TRACE_W("[Redirector][EventHandler][tcpConnectRequest][" << id << "][" << info->processId << "][!checkHandleName] " << decision.info.name);
		return;
	}

	if (info->ip_family != AF_INET && info->ip_family != AF_INET6)
	{
		nf_tcpDisableFiltering(id);

		REDIRECTOR_TRACE_W("[Redirector][EventHandler][tcpConnectRequest][" << id << "][" << info->processId << "][!IPv4 && !IPv6] " << decision.info.name);
		return;
	}

	SOCKADDR_IN6 client;
	memcpy(&client, info->localAddress, sizeof(SOCKADDR_IN6));

	SOCKADDR_IN6 remote;
	memcpy(&remote, info->remoteAddress, sizeof(SOCKADDR_IN6));
	if (!TCPHandler::CreateHandler(id, client, remote))
	{
		info->filteringFlag = NF_BLOCK;
		return;
	}

	if (info->ip_family == AF_INET)
	{
		SOCKADDR_IN addr{};
		addr.sin_family = AF_INET;
		addr.sin_addr.S_un.S_addr = htonl(INADDR_LOOPBACK);
		addr.sin_port = tcpListen;
		memcpy(info->remoteAddress, &addr, sizeof(addr));
	}

	if (info->ip_family == AF_INET6)
	{
		SOCKADDR_IN6 addr{};
		addr.sin6_family = AF_INET6;
		IN6ADDR_SETLOOPBACK(&addr);
		addr.sin6_port = tcpListen;
		memcpy(info->remoteAddress, &addr, sizeof(addr));
	}

	REDIRECTOR_TRACE_W("[Redirector][EventHandler][tcpConnectRequest][" << id << "][" << info->processId << "] " << ConvertIP((PSOCKADDR)&client) << " -> " << ConvertIP((PSOCKADDR)&remote));
}

void tcpConnected(ENDPOINT_ID id, PNF_TCP_CONN_INFO info)
{
	UNREFERENCED_PARAMETER(id);
	UNREFERENCED_PARAMETER(info);

	REDIRECTOR_TRACE_W("[Redirector][EventHandler][tcpConnected][" << id << "][" << info->processId << "][" << ConvertIP((PSOCKADDR)info->remoteAddress) << "] " << LoadProcessInfo(info->processId, false).name);
}

void tcpCanSend(ENDPOINT_ID id)
{
	UNREFERENCED_PARAMETER(id);
}

void tcpSend(ENDPOINT_ID id, const char* buffer, int length)
{
	UP += length;

	nf_tcpPostSend(id, buffer, length);
}

void tcpCanReceive(ENDPOINT_ID id)
{
	UNREFERENCED_PARAMETER(id);
}

void tcpReceive(ENDPOINT_ID id, const char* buffer, int length)
{
	DL += length;

	nf_tcpPostReceive(id, buffer, length);
}

void tcpClosed(ENDPOINT_ID id, PNF_TCP_CONN_INFO info)
{
	UNREFERENCED_PARAMETER(info);
	TCPHandler::DeleteHandler(id);

	REDIRECTOR_TRACE("[Redirector][EventHandler][tcpClosed][%llu][%lu]\n", id, info->processId);
}

void udpCreated(ENDPOINT_ID id, PNF_UDP_CONN_INFO info)
{
    if (CurrentID == info->processId)
    {
        nf_udpDisableFiltering(id);
        return;
    }
    const auto decision = ClassifyProcess(info->processId);
    const bool proxyGame = filterUDP && !decision.bypass && decision.handle;
    const bool redirectDns = filterDNS && (!dnsOnly || proxyGame);
    if (!proxyGame && !redirectDns)
    {
        nf_udpDisableFiltering(id);
        return;
    }
    // Failed admission is fail-closed: unknown endpoints are dropped by Send,
    // never silently sent directly when the bounded endpoint table is full.
    AsyncUdp::Open(id, proxyGame, redirectDns, info->localAddress);
}
void udpConnectRequest(ENDPOINT_ID id, PNF_UDP_CONN_REQUEST info)
{
	UNREFERENCED_PARAMETER(id);
	UNREFERENCED_PARAMETER(info);
}

void udpCanSend(ENDPOINT_ID id)
{
	UNREFERENCED_PARAMETER(id);
}

void udpSend(ENDPOINT_ID id, const unsigned char* target, const char* buffer, int length, PNF_UDP_OPTIONS options)
{
    // Bounded copy/admission only. Handshake, DNS, UDP sends and receives are
    // performed by the Asio executor, never by this Netfilter callback.
    if (!AsyncUdp::Send(id, target, buffer, length, options))
        nf_udpPostSend(id, target, buffer, length, options);
}
void udpCanReceive(ENDPOINT_ID id)
{
	UNREFERENCED_PARAMETER(id);
}

void udpReceive(ENDPOINT_ID id, const unsigned char* target, const char* buffer, int length, PNF_UDP_OPTIONS options)
{
	nf_udpPostReceive(id, target, buffer, length, options);
}

void udpClosed(ENDPOINT_ID id, PNF_UDP_CONN_INFO info)
{
    UNREFERENCED_PARAMETER(info);
    AsyncUdp::Close(id);
}
