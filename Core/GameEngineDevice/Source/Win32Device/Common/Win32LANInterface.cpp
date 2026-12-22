/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//                                                                            //
//  (c) 2001-2003 Electronic Arts Inc.                                        //
//                                                                            //
////////////////////////////////////////////////////////////////////////////////

// Win32LANInterface.cpp ///////////////////////////////////////////////////////
// Windows implementation of local network interface operations
////////////////////////////////////////////////////////////////////////////////

#include "Win32Device/Common/Win32LANInterface.h"
#include "GameClient/ClientInstance.h"
#include "GameNetwork/WarpzoneNet.h"
#include <stdlib.h>

// GeneralsX @feature Mr. Meesseeks 17/09/2026 Windows fallback implementation of LAN interface device operations.
// Preserves existing Windows behavior (IPEnumeration relies on gethostname/gethostbyname, LANAPI falls back to m_broadcastAddr).
Int Win32LANInterface::getLocalHostAddresses(UnsignedInt *outAddrs, Int maxAddrs)
{
	(void)outAddrs;
	(void)maxAddrs;
	return 0;
}

Int Win32LANInterface::getSubnetBroadcastAddresses(UnsignedInt localIP, UnsignedInt *outAddrs, Int maxAddrs)
{
	(void)localIP;
	(void)outAddrs;
	(void)maxAddrs;
	return 0;
}

// GeneralsX @bugfix Mr. Meesseeks 29/09/2026 Windows fallback for real local adapter matching (excluding loopback).
Bool Win32LANInterface::isRealLocalInterfaceAddress(UnsignedInt ip)
{
	if (ip == 0 || (ip >> 24) == 127)
	{
		return FALSE;
	}
#ifdef _WIN32
	UnsignedInt addrs[16];
	Int count = getLocalHostAddresses(addrs, ARRAY_SIZE(addrs));
	for (Int i = 0; i < count; ++i)
	{
		if (addrs[i] == ip)
		{
			return TRUE;
		}
	}
#endif
	return FALSE;
}

// GeneralsX @bugfix Mr. Meesseeks 29/09/2026 Windows fallback test for local host IPv4 address.
Bool Win32LANInterface::isLocalHostAddress(UnsignedInt ip)
{
	if (ip == 0)
	{
		return FALSE;
	}
	// 127.0.0.0/8 loopback range
	if ((ip >> 24) == 127)
	{
		return TRUE;
	}
	return isRealLocalInterfaceAddress(ip);
}

Int LANInterfaceDevice::getLocalHostAddresses(UnsignedInt *outAddrs, Int maxAddrs)
{
	return Win32LANInterface::getLocalHostAddresses(outAddrs, maxAddrs);
}

Int LANInterfaceDevice::getSubnetBroadcastAddresses(UnsignedInt localIP, UnsignedInt *outAddrs, Int maxAddrs)
{
	// Warpzone: online, the "LAN" is the Warpzone room
	if (WarpzoneNet::online())
	{
		if (maxAddrs < 1)
			return 0;
		outAddrs[0] = 0xFFFFFFFFu;
		return 1;
	}
	// Warpzone: multi client instances on one machine (CNC_INSTANCE=N) talk over 127.0.0.1-8,
	// like the POSIX build, so a Windows build under Wine meets Linux instances in the LAN lobby.
	if (multiInstanceLoopbackIP() != 0)
	{
		Int count = 0;
		for (UnsignedInt n = 1; n <= 8 && count < maxAddrs; ++n)
			outAddrs[count++] = (127u << 24) | n;
		return count;
	}
	return Win32LANInterface::getSubnetBroadcastAddresses(localIP, outAddrs, maxAddrs);
}

Bool LANInterfaceDevice::isLocalHostAddress(UnsignedInt ip)
{
	if (WarpzoneNet::online())
		return ip != 0 && ip == WarpzoneNet::localIP();
	const UnsignedInt own = multiInstanceLoopbackIP();
	if (own != 0 && (ip >> 24) == 127)
		return ip == own;
	return Win32LANInterface::isLocalHostAddress(ip);
}

Bool LANInterfaceDevice::isRealLocalInterfaceAddress(UnsignedInt ip)
{
	if (WarpzoneNet::online())
		return FALSE;
	return Win32LANInterface::isRealLocalInterfaceAddress(ip);
}

// Warpzone: the loopback multi instance LAN mode (CNC_INSTANCE=N -> 127.0.0.N), as on POSIX;
// only with CNC_INSTANCE (RTS_MULTI_INSTANCE debug builds keep the stock behaviour).
UnsignedInt LANInterfaceDevice::multiInstanceLoopbackIP()
{
	static const bool fromEnv = getenv("CNC_INSTANCE") != nullptr;
	if (!fromEnv || !rts::ClientInstance::isMultiInstance())
		return 0;
	return (127u << 24) | (rts::ClientInstance::getInstanceId() & 0xFFFFFFu);
}
