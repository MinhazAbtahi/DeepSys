#include "deepsys/network.h"

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#ifdef _MSC_VER
#pragma comment(lib, "iphlpapi.lib")
#endif

#ifndef IF_TYPE_SOFTWARE_LOOPBACK
#define IF_TYPE_SOFTWARE_LOOPBACK 24
#endif

static bool wide_to_utf8(const wchar_t *w, char *out, size_t out_len)
{
  if (out_len == 0) {
    return false;
  }
  out[0] = '\0';
  if (w == NULL || w[0] == L'\0') {
    return true;
  }
  const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)out_len - 1, NULL, NULL);
  if (n <= 0) {
    return false;
  }
  out[out_len - 1] = '\0';
  return true;
}

bool network_sample(network_stats *out)
{
  if (out == NULL) {
    return false;
  }

  out->interface_count = 0;

  PMIB_IF_TABLE2 table = NULL;
  const NETIO_STATUS st = GetIfTable2(&table);
  if (st != NO_ERROR || table == NULL) {
    return true;
  }

  const ULONG n = table->NumEntries;
  for (ULONG i = 0; i < n && out->interface_count < deepsys_net_if_max; i++) {
    const MIB_IF_ROW2 *row = &table->Table[i];

    if (row->Type == IF_TYPE_SOFTWARE_LOOPBACK) {
      continue;
    }

    net_interface *e = &out->interfaces[out->interface_count];
    memset(e, 0, sizeof(*e));

    e->index = row->InterfaceIndex;
    e->in_octets = row->InOctets;
    e->out_octets = row->OutOctets;

    const wchar_t *label = row->Alias[0] != L'\0' ? row->Alias : row->Description;
    if (!wide_to_utf8(label, e->name_utf8, sizeof(e->name_utf8))) {
      (void)snprintf(e->name_utf8, sizeof(e->name_utf8), "if%u", (unsigned int)row->InterfaceIndex);
    }

    out->interface_count++;
  }

  FreeMibTable(table);
  return true;
}
