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

#include "hosts_manager.h"
#include "hosts_accesscontroller.h"
#include "hosts_scheduler.h"
#include "gmap/gmap_devices.h"
#include "gmap/gmap_device.h"

#include <stdlib.h>
#include <string.h>

#include <debug/sahtrace_macros.h>

#define ME "hosts-ac"

static int hosts_accesscontroller_update_in_gmap(const cstring_t phy_address, bool allow) {
    int rv = -1;
    bool ok = false;
    char* dev_key = NULL;

    dev_key = gmap_devices_findByMac(phy_address);
    when_null_trace(dev_key, exit, ERROR, "No device for %s", phy_address);
    if(allow) {
        ok = gmap_device_clearTag(dev_key, "wanblock", NULL, gmap_traverse_this);
    } else {
        ok = gmap_device_setTag(dev_key, "wanblock", NULL, gmap_traverse_this);
    }
    rv = ok? 0:1;

exit:
    free(dev_key);
    return rv;
}

int hosts_accesscontrol_enforce(const cstring_t phy_address, const bool force) {
    int rv = 0;
    amxd_object_t* ac_obj = NULL;
    bool allow_access = false;
    bool current_access = true;
    const cstring_t policy = NULL;
    amxc_var_t* config = hosts_manager_get_config();

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);

    policy = GET_CHAR(amxd_object_get_param_value(ac_obj, "AccessPolicy"), NULL);
    current_access = amxd_object_get_value(bool, ac_obj, "CurrentAccess", NULL);

    if(!amxd_object_get_value(bool, ac_obj, "Enable", NULL)) {
        // If accesscontrol is disabled -> always allow
        allow_access = true;
    } else if(strcmp(policy, "Deny") == 0) {
        // When AccessPolicy is "Deny" -> always block
        allow_access = false;
    } else if(strcmp(policy, "Allow") == 0) {
        amxd_object_t* schedule_templ = amxd_object_findf(ac_obj, "Schedule.");
        // When AccessPolicy is "Allow"
        //    -> allow access when no schedules available
        //    -> block access when a schedule is available, unless schedule items are available
        allow_access = true;
        // currently only check if an schedule instance is available
        if(!GET_BOOL(config, "ignore-disabled")) {
            if(amxd_object_first_instance(schedule_templ) != NULL) {
                allow_access = false;
            }
        } else {
            // more logical would be to check if an enabled instance is available
            // The code below implements that check
            // When added move the declaration to the beginning of the scope
            amxc_llist_t paths;
            amxc_llist_init(&paths);
            amxd_object_resolve_pathf(schedule_templ, &paths, "[Enable==true].");
            if(!amxc_llist_is_empty(&paths)) {
                allow_access = false;
            }
            amxc_llist_clean(&paths, amxc_string_list_it_free);
        }
    }

    // Allow or block access based on previously determined conditions
    // If current_access is already what it should be, do not update it
    // unless the force parameter is set (used when the address is changed or a new instance was created)
    if((allow_access != current_access) || force) {
        if(allow_access) {
            rv = hosts_accesscontroller_allow_host(phy_address);
            SAH_TRACE_ERROR("Allow Host PhysAddress: %s - %i!", phy_address, rv);
        } else {
            rv = hosts_accesscontroller_block_host(phy_address);
            SAH_TRACE_ERROR("Block Host PhysAddress: %s - %i!", phy_address, rv);
        }
    }

    // this will active or deactive the schedules if needed.
    hosts_scheduler_update_ac_schedule(ac_obj);

exit:
    return rv;
}

int hosts_accesscontroller_allow_host(const cstring_t phy_address) {
    int rv = -1;
    amxd_object_t* accesscontrol_object = NULL;

    accesscontrol_object = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    if(accesscontrol_object != NULL) {
        rv = amxd_object_set_value(bool, accesscontrol_object, "CurrentAccess", true);
        when_failed_trace(rv, exit, ERROR, "Allow host physaddress '%s' failed: %i!", phy_address, rv);
    }

    SAH_TRACEZ_INFO(ME, "Allowing host physaddress '%s'", phy_address);
    rv = hosts_accesscontroller_update_in_gmap(phy_address, true);
    when_failed_trace(rv, exit, ERROR, "Allow host physaddress '%s' failed: %i!", phy_address, rv);

exit:
    return rv;
}

int hosts_accesscontroller_block_host(const cstring_t phy_address) {
    int rv = -1;
    amxd_object_t* accesscontrol_object = NULL;

    accesscontrol_object = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    if(accesscontrol_object != NULL) {
        rv = amxd_object_set_value(bool, accesscontrol_object, "CurrentAccess", false);
        when_failed_trace(rv, exit, ERROR, "Block host physaddress '%s' failed: %i!", phy_address, rv);
    }

    SAH_TRACEZ_INFO(ME, "Blocking host physaddress '%s'", phy_address);
    rv = hosts_accesscontroller_update_in_gmap(phy_address, false);
    when_failed_trace(rv, exit, ERROR, "Block host physaddress '%s' failed: %i!", phy_address, rv);

exit:
    return rv;
}

int hosts_accesscontroller_start_interval_wrapper(UNUSED const char* function_name,
                                                  amxc_var_t* args,
                                                  UNUSED amxc_var_t* ret) {
    int retval = 0;
    amxd_dm_t* dm = hosts_manager_get_dm();
    const char* phy_address = GET_CHAR(args, "AccessControlId");
    const char* schedule_id = GET_CHAR(args, "ScheduleId");
    amxd_object_t* ac_sched_obj = NULL;

    ac_sched_obj = amxd_dm_findf(dm, "Hosts.AccessControl.[PhysAddress=='%s'].Schedule.[Alias=='%s'].",
                                 phy_address, schedule_id);
    if((ac_sched_obj != NULL) && hosts_scheduler_is_flex_time(ac_sched_obj)) {
        hosts_scheduler_flex_time_start_day(phy_address, ac_sched_obj);
    } else {
        if(!hosts_scheduler_is_flex_active(ac_sched_obj)) {
            retval = hosts_accesscontroller_allow_host(phy_address);
        }
    }

    return retval;
}

int hosts_accesscontroller_end_interval_wrapper(UNUSED const char* function_name,
                                                amxc_var_t* args,
                                                UNUSED amxc_var_t* ret) {
    int retval = 0;
    amxd_dm_t* dm = hosts_manager_get_dm();
    const char* phy_address = GET_CHAR(args, "AccessControlId");
    const char* schedule_id = GET_CHAR(args, "ScheduleId");
    amxd_object_t* ac_sched_obj = NULL;

    ac_sched_obj = amxd_dm_findf(dm, "Hosts.AccessControl.[PhysAddress=='%s'].Schedule.[Alias=='%s'].",
                                 phy_address, schedule_id);
    if((ac_sched_obj != NULL) && hosts_scheduler_is_flex_time(ac_sched_obj)) {
        hosts_scheduler_flex_time_stop_day(phy_address, ac_sched_obj);
    } else {
        if(!hosts_scheduler_is_flex_active(ac_sched_obj)) {
            retval = hosts_accesscontroller_block_host(phy_address);
        }
    }

    return retval;
}
