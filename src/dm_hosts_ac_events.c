/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2023 SoftAtHome
**
** Redistribution and use in source and binary forms, with or without modification,
** are permitted provided that the following conditions are met:
**
** 1. Redistributions of source code must retain the above copyright notice,
** this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above copyright notice,
** this list of conditions and the following disclaimer in the documentation
** and/or other materials provided with the distribution.
**
** Subject to the terms and conditions of this license, each copyright holder
** and contributor hereby grants to those receiving rights under this license
** a perpetual, worldwide, non-exclusive, no-charge, royalty-free, irrevocable
** (except for failure to satisfy the conditions of this license) patent license
** to make, have made, use, offer to sell, sell, import, and otherwise transfer
** this software, where such license applies only to those patent claims, already
** acquired or hereafter acquired, licensable by such copyright holder or contributor
** that are necessarily infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright holders and
** non-copyrightable additions of contributors, in source or binary form) alone;
** or
**
** (b) combination of their Contribution(s) with the work of authorship to which
** such Contribution(s) was added by such copyright holder or contributor, if,
** at the time the Contribution is added, such addition causes such combination
** to be necessarily infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any copyright
** holder or contributor is granted under this license, whether expressly, by
** implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
** AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
** IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
** ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE
** LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
** DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
** SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
** CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
** OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
** USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "hosts_manager.h"
#include "dm_hosts_accesscontrol.h"
#include "hosts_accesscontroller.h"
#include "hosts_scheduler.h"

#include <gmap/gmap.h>
#include <debug/sahtrace_macros.h>

#define ME "hosts-dm-ac"

void _ac_event_ac_added(UNUSED const cstring_t const event_name,
                        const amxc_var_t* const event_data,
                        UNUSED void* const priv) {
    const cstring_t phy_address = GETP_CHAR(event_data, "parameters.PhysAddress");
    hosts_accesscontrol_enforce(phy_address, true);
}

void _ac_event_ac_changed(UNUSED const cstring_t const event_name,
                          const amxc_var_t* const event_data,
                          UNUSED void* const priv) {
    amxd_object_t* ac_obj = NULL;
    cstring_t new_phy_address = NULL;
    const cstring_t old_phy_address = NULL;

    ac_obj = amxd_dm_signal_get_object(hosts_manager_get_dm(), event_data);

    old_phy_address = GETP_CHAR(event_data, "parameters.PhysAddress.from");
    new_phy_address = amxd_object_get_value(cstring_t, ac_obj, "PhysAddress", NULL);

    if((old_phy_address != NULL)) {
        if(!(amxd_object_get_value(bool, ac_obj, "CurrentAccess", NULL))) {
            hosts_accesscontroller_allow_host(old_phy_address);
        }
        hosts_scheduler_remove_all_ac_schedules(old_phy_address);
    }

    hosts_accesscontrol_enforce(new_phy_address, (old_phy_address != NULL));

    free(new_phy_address);
}

void _ac_event_ac_removed(UNUSED const cstring_t const event_name,
                          const amxc_var_t* const event_data,
                          UNUSED void* const priv) {
    const cstring_t phy_address = GETP_CHAR(event_data, "parameters.PhysAddress");
    bool currect_access = GETP_BOOL(event_data, "parameters.CurrentAccess");

    hosts_scheduler_remove_all_ac_schedules(phy_address);
    if(!currect_access) {
        hosts_accesscontroller_allow_host(phy_address);
    }
}
