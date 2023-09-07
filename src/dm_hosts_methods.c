/****************************************************************************
**
** Copyright (c) 2021 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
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

#define ME "hosts"

static void hosts_add_accesscontrol(amxd_trans_t* transaction, amxc_var_t* args) {
    amxd_object_t* ac_obj = NULL;
    const char* phy_address = GET_CHAR(args, "PhysAddress");

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress == '%s'].", phy_address);
    if(ac_obj == NULL) {
        // No access control found with specified physaddress
        // add one.
        amxd_trans_select_pathf(transaction, "Hosts.AccessControl.");
        amxd_trans_add_inst(transaction, 0, NULL);
        amxd_trans_set_value(cstring_t, transaction, "PhysAddress", phy_address);
    } else {
        // Otherwise select the found object
        amxd_trans_select_object(transaction, ac_obj);
    }
    // Update the parameters if needed.
    amxd_trans_set_value(cstring_t, transaction, "AccessPolicy", GET_CHAR(args, "AccessPolicy"));
    if(GET_ARG(args, "HostName") != NULL) {
        amxd_trans_set_value(cstring_t, transaction, "HostName", GET_CHAR(args, "HostName"));
    }
    amxd_trans_set_value(bool, transaction, "Enable", GET_BOOL(args, "Active"));
}

amxd_status_t _blockHost(UNUSED amxd_object_t* object,
                         UNUSED amxd_function_t* func,
                         amxc_var_t* args,
                         amxc_var_t* ret) {
    int rv = 0;
    amxd_trans_t transaction;
    const char* phy_address = GET_CHAR(args, "PhysAddress");

    amxd_trans_init(&transaction);
    when_str_empty(phy_address, exit);

    amxd_trans_select_pathf(&transaction, "Hosts.AccessControl.[PhysAddress == '%s'].", phy_address);
    amxd_trans_set_value(cstring_t, &transaction, "AccessPolicy", "Deny");
    rv = amxd_trans_apply(&transaction, hosts_manager_get_dm());

    amxc_var_set(bool, ret, rv == amxd_status_ok);

exit:
    amxd_trans_clean(&transaction);
    return rv;
}

amxd_status_t _allowHost(UNUSED amxd_object_t* object,
                         UNUSED amxd_function_t* func,
                         amxc_var_t* args,
                         amxc_var_t* ret) {
    amxd_status_t rv = amxd_status_unknown_error;
    amxd_trans_t transaction;
    const char* phy_address = GET_CHAR(args, "PhysAddress");

    amxd_trans_init(&transaction);
    when_str_empty(phy_address, exit);

    amxd_trans_select_pathf(&transaction, "Hosts.AccessControl.[PhysAddress == '%s'].", phy_address);
    amxd_trans_set_value(cstring_t, &transaction, "AccessPolicy", "Allow");
    rv = amxd_trans_apply(&transaction, hosts_manager_get_dm());

    amxc_var_set(bool, ret, rv == amxd_status_ok);

exit:
    amxd_trans_clean(&transaction);
    return rv;
}


amxd_status_t _scheduleAccessControl(UNUSED amxd_object_t* object,
                                     UNUSED amxd_function_t* func,
                                     amxc_var_t* args,
                                     amxc_var_t* ret) {
    amxd_status_t rv = amxd_status_unknown_error;
    amxd_trans_t transaction;

    amxd_trans_init(&transaction);

    hosts_add_accesscontrol(&transaction, args);

    rv = amxd_trans_apply(&transaction, hosts_manager_get_dm());

    amxc_var_set(bool, ret, rv == amxd_status_ok);

    amxd_trans_clean(&transaction);
    return rv;
}

amxd_status_t _removeAccessControl(UNUSED amxd_object_t* object,
                                   UNUSED amxd_function_t* func,
                                   amxc_var_t* args,
                                   amxc_var_t* ret) {
    amxd_status_t rv = amxd_status_unknown_error;
    amxd_trans_t transaction;
    amxd_object_t* ac_obj = NULL;
    const char* phy_address = GET_CHAR(args, "PhysAddress");

    amxd_trans_init(&transaction);
    when_str_empty(phy_address, exit);

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress == '%s'].", phy_address);
    when_null(ac_obj, exit);
    amxd_trans_select_pathf(&transaction, "Hosts.AccessControl.");
    amxd_trans_del_inst(&transaction, amxd_object_get_index(ac_obj), NULL);

    rv = amxd_trans_apply(&transaction, hosts_manager_get_dm());

    amxc_var_set(bool, ret, rv == amxd_status_ok);

exit:
    amxd_trans_clean(&transaction);
    return rv;
}

amxd_status_t _addscheduleAccessControl(UNUSED amxd_object_t* object,
                                        UNUSED amxd_function_t* func,
                                        amxc_var_t* args,
                                        amxc_var_t* ret) {
    amxd_status_t rv = amxd_status_unknown_error;
    amxd_trans_t transaction;
    const char* phy_address = GET_CHAR(args, "PhysAddress");

    amxd_trans_init(&transaction);
    when_str_empty(phy_address, exit);

    hosts_add_accesscontrol(&transaction, args);

    amxd_trans_select_pathf(&transaction, ".Schedule.");
    amxd_trans_add_inst(&transaction, 0, NULL);
    amxd_trans_set_value(cstring_t, &transaction, "Day", GET_CHAR(args, "Day"));
    amxd_trans_set_value(cstring_t, &transaction, "StartTime", GET_CHAR(args, "StartTime"));
    amxd_trans_set_value(uint32_t, &transaction, "Duration", GET_UINT32(args, "Duration"));
    amxd_trans_set_value(bool, &transaction, "Enable", true);

    rv = amxd_trans_apply(&transaction, hosts_manager_get_dm());

    amxc_var_set(bool, ret, rv == amxd_status_ok);

exit:
    amxd_trans_clean(&transaction);
    return rv;
}

amxd_status_t _removeScheduleAccessControl(UNUSED amxd_object_t* object,
                                           UNUSED amxd_function_t* func,
                                           amxc_var_t* args,
                                           amxc_var_t* ret) {
    amxd_status_t rv = amxd_status_unknown_error;
    amxd_object_t* ac_obj = NULL;
    amxd_object_t* temp_obj = NULL;
    int result = 0;
    amxd_trans_t trans;
    amxc_var_t schedule;
    const char* phy_address = GET_CHAR(args, "PhysAddress");

    amxc_var_init(&schedule);
    amxd_trans_init(&trans);
    when_str_empty(phy_address, exit);

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s'].", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);
    temp_obj = amxd_object_findf(ac_obj, ".Schedule.");

    amxd_trans_select_pathf(&trans, "Hosts.AccessControl.[PhysAddress=='%s'].Schedule.", phy_address);
    amxd_object_for_each(instance, it, temp_obj) {
        int endresult = 0;
        amxd_object_t* schedule_obj = amxc_container_of(it, amxd_object_t, it);
        amxd_object_get_params(schedule_obj, &schedule, amxd_dm_access_public);
        amxc_var_compare(GET_ARG(&schedule, "Day"), GET_ARG(args, "Day"), &result);
        endresult = result;
        amxc_var_compare(GET_ARG(&schedule, "StartTime"), GET_ARG(args, "StartTime"), &result);
        endresult += result;
        amxc_var_compare(GET_ARG(&schedule, "Duration"), GET_ARG(args, "Duration"), &result);
        endresult += result;

        if(endresult == 0) {
            amxd_trans_del_inst(&trans, amxd_object_get_index(schedule_obj), NULL);
        }
    }

    rv = amxd_trans_apply(&trans, hosts_manager_get_dm());
    amxc_var_set(bool, ret, rv == amxd_status_ok);

exit:
    amxd_trans_clean(&trans);
    amxc_var_clean(&schedule);
    return rv;
}
