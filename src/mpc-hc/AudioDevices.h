/*
 * (C) 2026 see Authors.txt
 *
 * This file is part of MPC-HC.
 *
 * MPC-HC is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * MPC-HC is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#pragma once

#include <mmdeviceapi.h>
#include <vector>

namespace AudioDevices
{
    struct Endpoint {
        CString name;
        CString id;
        DWORD state; // one of the DEVICE_STATE_ flags
    };

    // The audio output endpoints in the given states, a mask of DEVICE_STATE_ flags.
    // An endpoint whose name can't be read is still listed, with an empty name.
    std::vector<Endpoint> GetRenderEndpoints(DWORD stateMask);

    // Windows can give a device a new endpoint ID, for example when its cable moves to another port.
    // The old ID is then left behind as not present, or is gone altogether.
    // Takes the endpoints in every state. Returns the new ID when savedId is missing or not present and
    // exactly one active endpoint has the saved name. Returns an empty string otherwise, including when
    // the saved endpoint is only unplugged or disabled, and when two active endpoints have that name.
    CString FindMovedEndpoint(const std::vector<Endpoint>& allEndpoints, const CString& savedId, const CString& savedName);
}
