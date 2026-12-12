#pragma once
#include "Based.h"

namespace AsyncUdp {
bool INIT();
void FREE(); // Must complete before nf_free / WSACleanup.
void RELEASE(); // Only after nf_free has drained driver callbacks.
bool Open(ENDPOINT_ID id, bool proxyGame, bool redirectDns, const unsigned char* local);
void Close(ENDPOINT_ID id);
// false means bypass; true means accepted OR explicitly dropped (never leak
// selected traffic directly when its queue or proxy is unavailable).
bool Send(ENDPOINT_ID, const unsigned char* target, const char*, int, PNF_UDP_OPTIONS);
ULONG64 Dropped();
ULONG64 PrioritySent();
}
