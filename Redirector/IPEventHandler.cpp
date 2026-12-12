#include "IPEventHandler.h"

// Never manufacture Echo Replies or simulated latency. Full IP transport belongs
// to the independent IP Tunnel plane; the legacy IP hook preserves real packets.
void ipSend(const char* buffer, int length, PNF_IP_PACKET_OPTIONS options)
{
    nf_ipPostSend(buffer, length, options);
}
void ipReceive(const char* buffer, int length, PNF_IP_PACKET_OPTIONS options)
{
    nf_ipPostReceive(buffer, length, options);
}
