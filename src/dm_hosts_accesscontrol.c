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

#include "hosts_manager.h"
#include "dm_hosts_accesscontrol.h"
#include "hosts_accesscontroller.h"
#include "hosts_scheduler.h"

#include <gmap/gmap.h>
#include <stdio.h>
#include <string.h>
#include <debug/sahtrace_macros.h>

#define ME "hosts-dm-ac"

static int day_string_to_number(amxc_string_t* day_str) {
    int day = 7;
    if(amxc_string_search(day_str, "Monday", 0) == 0) {
        day = 1;
    } else if(amxc_string_search(day_str, "Tuesday", 0) == 0) {
        day = 2;
    } else if(amxc_string_search(day_str, "Wednesday", 0) == 0) {
        day = 3;
    } else if(amxc_string_search(day_str, "Thursday", 0) == 0) {
        day = 4;
    } else if(amxc_string_search(day_str, "Friday", 0) == 0) {
        day = 5;
    } else if(amxc_string_search(day_str, "Saturday", 0) == 0) {
        day = 6;
    } else if(amxc_string_search(day_str, "Sunday", 0) == 0) {
        day = 0;
    }
    return day;
}

static int time_string_to_minutes(const cstring_t time_str) {
    int minutes = 0;
    int hours = 0;
    int rv = -1;

    when_str_empty(time_str, exit);

    if(sscanf(time_str, "%d:%d", &hours, &minutes) != 2) {
        SAH_TRACEZ_ERROR(ME, "Time found: %s.", time_str);
    } else {
        rv = (hours * 60) + minutes;
    }
exit:
    return rv;
}

static int check_schedule_active(amxd_object_t* schedule, struct tm* now) {
    int rv = 0;
    int day_number = 7;
    int duration = 0;
    int start = 0;
    int end = 0;
    int now_day = now->tm_wday;
    int now_time = now->tm_hour * 60 + now->tm_min;
    amxc_string_t day;
    const cstring_t starttime = GET_CHAR(amxd_object_get_param_value(schedule, "StartTime"), NULL);

    amxc_string_init(&day, 0);
    amxc_string_setf(&day, "%s", GET_CHAR(amxd_object_get_param_value(schedule, "Day"), NULL));
    day_number = day_string_to_number(&day);
    start = time_string_to_minutes(starttime);
    when_false_trace((start >= 0), exit, ERROR, "Time is not formed as expected");

    duration = amxd_object_get_value(int32_t, schedule, "Duration", NULL);

    if(duration == 0) {
        end = (24 * 60);
    } else {
        end = start + (duration / 60);
    }

    if(now_day == day_number) {
        if(((start <= now_time) && (now_time <= end))) {
            rv = 1;
        }
    }

    SAH_TRACEZ_INFO(ME, "minutes since midnight: time-start, time-end, time-now : %d -> %d -- %d", start, end, now_time);
exit:
    amxc_string_clean(&day);
    return rv;
}

static int enforce_ac(const cstring_t phy_address, const bool force) {
    int rv = 0;
    amxd_object_t* ac_obj = NULL;
    amxd_object_t* temp_obj = NULL;
    amxd_object_t* schedule_obj = NULL;
    amxc_var_t schedule;
    amxc_ts_t now;
    struct tm tmp;
    bool allow_access = false;
    bool current_access = true;
    const cstring_t policy = NULL;

    amxc_var_init(&schedule);

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);
    temp_obj = amxd_object_findf(ac_obj, ".Schedule.");

    amxc_ts_now(&now);
    amxc_ts_to_tm_local(&now, &tmp);

    policy = GET_CHAR(amxd_object_get_param_value(ac_obj, "AccessPolicy"), NULL);
    current_access = amxd_object_get_value(bool, ac_obj, "CurrentAccess", NULL);

    if(false == amxd_object_get_value(bool, ac_obj, "Enable", NULL)) {
        // If accesscontrol is disabled -> always allow
        allow_access = true;
    } else if(strcmp(policy, "Allow") != 0) {
        // When AccessPolicy is "Deny" -> always block
        allow_access = false;
    } else {
        // When no schedule exists or all schedules are disabled -> always allow
        allow_access = true;
        amxd_object_for_each(instance, it, temp_obj) {
            // Otherwise -> block, except within the scheduled times
            allow_access = false;
            schedule_obj = amxc_container_of(it, amxd_object_t, it);
            if((amxd_object_get_value(bool, schedule_obj, "Enable", NULL)) && (check_schedule_active(schedule_obj, &tmp) != 0)) {
                allow_access = true;
                break;
            }
        }
    }

    // Allow or block access based on previously determined conditions
    // If current_access is already what it should be, do not update it unless the force parameter is set (used when the address is changed)
    if((allow_access != current_access) || force) {
        if(allow_access) {
            rv = hosts_accesscontroller_allow_host(phy_address);
            when_failed_trace(rv, exit, ERROR, "Allow Host PhysAddress: %s - %i!", phy_address, rv);
        } else {
            rv = hosts_accesscontroller_block_host(phy_address);
            when_failed_trace(rv, exit, ERROR, "Block Host PhysAddress: %s - %i!", phy_address, rv);
        }
    }

exit:
    amxc_var_clean(&schedule);
    return rv;
}

static int set_ac_parameters(amxd_object_t* ac_obj, bool active, const cstring_t HostName) {
    int rv = 0;
    amxd_trans_t trans;
    int index = amxd_object_get_index(ac_obj);

    amxd_trans_init(&trans);

    amxd_trans_select_pathf(&trans, "Hosts.AccessControl.%i.", index);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(bool, &trans, "Enable", active);

    if(HostName != NULL) {
        amxd_trans_set_value(cstring_t, &trans, "HostName", HostName);
    }

    rv = amxd_trans_apply(&trans, hosts_manager_get_dm());
    if(rv != 0) {
        SAH_TRACEZ_ERROR(ME, "Problem applying data model transaction failed with %i", rv);
    }

    amxd_trans_clean(&trans);
    return rv;
}

static bool check_duration_limit(amxc_var_t* args) {
    bool rv = true;
    int start = 0;
    int duration = GET_INT32(args, "Duration");

    start = time_string_to_minutes(GET_CHAR(args, "StartTime"));
    when_false_trace((start >= 0), exit, ERROR, "Time is not formed as expected");

    if((start + duration / 60) > (24 * 60)) {
        rv = false;
        SAH_TRACEZ_ERROR(ME, "check_duration_limit NOK");
    }

    SAH_TRACEZ_INFO(ME, "check_duration_limit (1440) => start + duration: %i ", (start + duration / 60));
exit:
    return rv;
}
static bool check_schedule_parameters(amxc_var_t* args) {
    bool rv = false;
    amxc_var_t* day = GET_ARG(args, "Day");
    amxc_var_t* StartTime = GET_ARG(args, "StartTime");
    amxc_var_t* duration = GET_ARG(args, "Duration");

    if(((NULL != day) && (NULL != StartTime)) || ((NULL == day) && (NULL == StartTime) && (NULL == duration))) {
        rv = true;
    }
    return rv;
}

static int create_ac_schedule(amxd_object_t* ac_obj, amxc_var_t* args) {
    int rv = 0;
    amxd_trans_t trans;
    int index = amxd_object_get_index(ac_obj);

    amxd_trans_init(&trans);

    amxd_trans_select_pathf(&trans, "Hosts.AccessControl.%i.Schedule.", index);
    amxd_trans_add_inst(&trans, 0, NULL);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(cstring_t, &trans, "Day", GET_CHAR(args, "Day"));
    amxd_trans_set_value(cstring_t, &trans, "StartTime", GET_CHAR(args, "StartTime"));
    amxd_trans_set_value(uint32_t, &trans, "Duration", GET_UINT32(args, "Duration"));
    amxd_trans_set_value(bool, &trans, "Enable", true);
    rv = amxd_trans_apply(&trans, hosts_manager_get_dm());
    if(rv != 0) {
        SAH_TRACEZ_ERROR(ME, "Problem applying data model transaction failed with %i", rv);
    }


    amxd_trans_clean(&trans);
    return rv;
}
static amxd_object_t* create_ac(const cstring_t phy_address) {
    amxd_object_t* ac_obj = NULL;
    int rv = 0;
    amxd_trans_t trans;
    amxd_trans_init(&trans);

    amxd_trans_select_pathf(&trans, "Hosts.AccessControl.");
    amxd_trans_add_inst(&trans, 0, NULL);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(cstring_t, &trans, "PhysAddress", phy_address);
    amxd_trans_set_value(bool, &trans, "Enable", true);

    rv = amxd_trans_apply(&trans, hosts_manager_get_dm());
    when_failed_trace(rv, exit, ERROR, "Problem applying data model transaction - %i", rv);

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);

exit:
    amxd_trans_clean(&trans);
    return ac_obj;
}

// Event handlers
void _ac_event_ac_added(UNUSED const cstring_t const event_name,
                        const amxc_var_t* const event_data,
                        UNUSED void* const priv) {
    const cstring_t phy_address = GETP_CHAR(event_data, "parameters.PhysAddress");
    enforce_ac(phy_address, false);
}

void _ac_event_ac_changed(UNUSED const cstring_t const event_name,
                          const amxc_var_t* const event_data,
                          UNUSED void* const priv) {
    amxd_object_t* ac_obj = NULL;
    bool enable = NULL;
    const cstring_t new_phy_address = NULL;
    const cstring_t old_phy_address = NULL;
    amxc_var_t accesscontrol;
    amxc_var_init(&accesscontrol);

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "%s", GET_CHAR(event_data, "path"));
    new_phy_address = GET_CHAR(amxd_object_get_param_value(ac_obj, "PhysAddress"), NULL);
    amxd_object_get_params(ac_obj, &accesscontrol, amxd_dm_access_protected);

    enable = amxd_object_get_value(bool, ac_obj, "Enable", NULL);
    old_phy_address = GETP_CHAR(event_data, "parameters.PhysAddress.from");

    if((old_phy_address != NULL)) {
        if(!(amxd_object_get_value(bool, ac_obj, "CurrentAccess", NULL))) {
            hosts_accesscontroller_allow_host_in_gmap(old_phy_address);
        }
        hosts_scheduler_remove_all_ac_schedules(old_phy_address);
    }

    hosts_scheduler_remove_all_ac_schedules(new_phy_address);
    if(enable) {
        hosts_scheduler_add_all_ac_schedules(ac_obj);
    }

    enforce_ac(new_phy_address, (old_phy_address != NULL));
    amxc_var_clean(&accesscontrol);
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
    enforce_ac(phy_address, false);
}

void _ac_event_schedule_added(UNUSED const cstring_t const event_name,
                              const amxc_var_t* const event_data,
                              UNUSED void* const priv) {
    amxd_object_t* schedule_obj = amxd_dm_findf(hosts_manager_get_dm(), "%s%i.", GET_CHAR(event_data, "path"), GET_INT32(event_data, "index"));
    amxd_object_t* ac_obj = amxd_object_findf(schedule_obj, ".^.^");

    const cstring_t phy_address = GET_CHAR(amxd_object_get_param_value(ac_obj, "PhysAddress"), NULL);

    hosts_scheduler_add_schedule(schedule_obj);

    enforce_ac(phy_address, false);
}
void _ac_event_schedule_changed(UNUSED const cstring_t const event_name,
                                const amxc_var_t* const event_data,
                                UNUSED void* const priv) {
    const cstring_t phy_address = NULL;
    const cstring_t schedule_alias = NULL;
    amxc_var_t* data = NULL;
    amxc_var_t schedule;
    amxd_object_t* schedule_obj = amxd_dm_findf(hosts_manager_get_dm(), "%s.", GET_CHAR(event_data, "path"));
    amxd_object_t* ac_obj = amxd_object_findf(schedule_obj, ".^.^");

    amxc_var_init(&schedule);
    amxd_object_get_params(schedule_obj, &schedule, amxd_dm_access_public);

    phy_address = GET_CHAR(amxd_object_get_param_value(ac_obj, "PhysAddress"), NULL);
    schedule_alias = GETP_CHAR(event_data, "parameters.Alias.from");

    if(schedule_alias != NULL) {
        data = GET_ARG(&schedule, "Alias");
        amxc_var_set(cstring_t, data, schedule_alias);
    }
    hosts_scheduler_change_schedule(schedule_obj, &schedule);

    enforce_ac(phy_address, false);
    amxc_var_clean(&schedule);
}

void _ac_event_schedule_removed(UNUSED const cstring_t const event_name,
                                const amxc_var_t* const event_data,
                                UNUSED void* const priv) {
    amxc_var_t* schedule = NULL;
    amxd_object_t* temp_obj = amxd_dm_findf(hosts_manager_get_dm(), "%s.", GET_CHAR(event_data, "path"));
    amxd_object_t* ac_obj = amxd_object_findf(temp_obj, ".^");
    if(ac_obj == NULL) {
        SAH_TRACEZ_INFO(ME, "AccessControl has been removed");
        return;
    }
    const cstring_t phy_address = GET_CHAR(amxd_object_get_param_value(ac_obj, "PhysAddress"), NULL);

    schedule = GETP_ARG(event_data, "parameters");
    hosts_scheduler_remove_ac_schedule(ac_obj, schedule);
    enforce_ac(phy_address, false);
}

// Validation Function
amxd_status_t _check_schedule(amxd_object_t* object,
                              UNUSED amxd_param_t* param,
                              UNUSED amxd_action_t reason,
                              UNUSED const amxc_var_t* const args,
                              UNUSED amxc_var_t* const retval,
                              UNUSED void* priv) {
    amxd_status_t status = amxd_status_unknown_error;
    int rv = 0;
    bool duration_limit = false;
    amxc_var_t schedule;
    amxc_var_init(&schedule);

    amxd_object_get_params(object, &schedule, amxd_dm_access_public);

    if(false == GET_BOOL(&schedule, "Enable")) {
        status = amxd_status_ok;
        goto exit;
    }
    rv = time_string_to_minutes(GET_CHAR(&schedule, "StartTime"));
    when_false_trace((rv >= 0), exit, ERROR, "Time is not formed as expected");

    duration_limit = check_duration_limit(&schedule);
    when_false_trace(duration_limit, exit, ERROR, "Duration limit is not allowed!");
    when_true_status(duration_limit, exit, status = amxd_status_ok);

exit:
    amxc_var_clean(&schedule);
    return status;
}

// Datamodel methods
amxd_status_t _blockHost(UNUSED amxd_object_t* object,
                         UNUSED amxd_function_t* func,
                         amxc_var_t* args,
                         UNUSED amxc_var_t* ret) {
    int rv = 0;
    const cstring_t phy_address = GET_CHAR(args, "PhysAddress");
    when_str_empty(phy_address, exit);
    rv = hosts_accesscontroller_block_host(phy_address);
    SAH_TRACEZ_ERROR(ME, "_blockHost PhysAddress: %s - %i!", phy_address, rv);
exit:
    return rv == 0 ? amxd_status_ok : amxd_status_unknown_error;
}

amxd_status_t _allowHost(UNUSED amxd_object_t* object,
                         UNUSED amxd_function_t* func,
                         amxc_var_t* args,
                         UNUSED amxc_var_t* ret) {
    int rv = 0;
    const cstring_t phy_address = GET_CHAR(args, "PhysAddress");
    when_str_empty(phy_address, exit);
    rv = hosts_accesscontroller_allow_host(phy_address);
    SAH_TRACEZ_ERROR(ME, "_allowHost PhysAddress: %s - %i!", phy_address, rv);
exit:
    return rv == 0 ? amxd_status_ok : amxd_status_unknown_error;
}

amxd_status_t _scheduleAccessControl(UNUSED amxd_object_t* object,
                                     UNUSED amxd_function_t* func,
                                     amxc_var_t* args,
                                     UNUSED amxc_var_t* ret) {
    amxd_status_t amxdstatus = amxd_status_invalid_value;
    int rv = 0;
    amxd_object_t* ac_obj = NULL;
    bool duration = false;
    bool parameters = false;
    int searchresult = 0;
    const cstring_t phy_address = NULL;
    amxc_string_t requested_policy;

    amxc_string_init(&requested_policy, 0);
    amxc_string_setf(&requested_policy, "%s", GET_CHAR(args, "AccessPolicy"));

    phy_address = GET_CHAR(args, "PhysAddress");
    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);

    duration = check_duration_limit(args);
    parameters = check_schedule_parameters(args);
    when_false_trace((parameters && duration), exit, ERROR, "Schudele parameters are not valid");

    if(ac_obj == NULL) {
        ac_obj = create_ac(phy_address);
        when_null_trace(ac_obj, exit, ERROR, "can not add AccessControl Object - %i", amxdstatus);
        amxdstatus = amxd_object_set_value(cstring_t, ac_obj, "AccessPolicy", GET_CHAR(args, "AccessPolicy"));
        when_failed_trace(amxdstatus, exit, ERROR, "can not add AccessControl AccessPolicy Parameter - %i", amxdstatus);
    } else {
        searchresult = amxc_string_search(&requested_policy, GET_CHAR(amxd_object_get_param_value(ac_obj, "AccessPolicy"), NULL), 0);
        when_failed_trace(searchresult, exit, ERROR, "Policy is not the same");
    }

    if(NULL != GET_ARG(args, "Day")) {
        rv = create_ac_schedule(ac_obj, args);
        when_failed_trace(rv, exit, ERROR, "Schedule refused");
    }
    set_ac_parameters(ac_obj, GET_BOOL(args, "Active"), GET_CHAR(args, "HostName"));
    amxdstatus = amxd_status_ok;

exit:
    amxc_string_clean(&requested_policy);
    return amxdstatus;
}

amxd_status_t _removeAccessControl(UNUSED amxd_object_t* object,
                                   UNUSED amxd_function_t* func,
                                   amxc_var_t* args,
                                   UNUSED amxc_var_t* ret) {
    amxd_status_t amxdstatus = amxd_status_invalid_arg;
    amxd_object_t* ac_obj = NULL;
    int index = 0;
    amxd_trans_t trans;
    const cstring_t phy_address = GET_CHAR(args, "PhysAddress");

    amxd_trans_init(&trans);

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);
    index = amxd_object_get_index(ac_obj);

    amxd_trans_select_pathf(&trans, "Hosts.AccessControl.");
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_del_inst(&trans, index, NULL);

    amxdstatus = amxd_trans_apply(&trans, hosts_manager_get_dm());
    // Since no accesscontrol exists anymore, allow access directly
    hosts_accesscontroller_allow_host_in_gmap(phy_address);
    when_failed_trace(amxdstatus, exit, ERROR, "Problem applying data model transaction - %i", amxdstatus);
exit:
    amxd_trans_clean(&trans);
    return amxdstatus;
}

amxd_status_t _addscheduleAccessControl(amxd_object_t* object,
                                        amxd_function_t* func,
                                        amxc_var_t* args,
                                        amxc_var_t* ret) {
    return _scheduleAccessControl(object, func, args, ret);
}

amxd_status_t _removeScheduleAccessControl(UNUSED amxd_object_t* object,
                                           UNUSED amxd_function_t* func,
                                           amxc_var_t* args,
                                           UNUSED amxc_var_t* ret) {
    amxd_status_t amxdstatus = amxd_status_invalid_arg;
    amxd_object_t* ac_obj = NULL;
    amxd_object_t* temp_obj = NULL;
    int rv = 0;
    int ac_index = 0;
    int schedule_index = 0;
    int endresult = 0;
    int result = 0;
    amxd_trans_t trans;
    amxc_var_t schedule;
    const cstring_t phy_address = GET_CHAR(args, "PhysAddress");

    amxc_var_init(&schedule);
    amxd_trans_init(&trans);

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);
    ac_index = amxd_object_get_index(ac_obj);
    temp_obj = amxd_object_findf(ac_obj, ".Schedule.");

    amxd_object_for_each(instance, it, temp_obj) {
        amxd_object_t* schedule_obj = amxc_container_of(it, amxd_object_t, it);
        amxd_object_get_params(schedule_obj, &schedule, amxd_dm_access_public);
        rv = amxc_var_compare(GET_ARG(&schedule, "Day"), GET_ARG(args, "Day"), &result);
        endresult = result;
        rv += amxc_var_compare(GET_ARG(&schedule, "StartTime"), GET_ARG(args, "StartTime"), &result);
        endresult += result;
        rv += amxc_var_compare(GET_ARG(&schedule, "Duration"), GET_ARG(args, "Duration"), &result);
        endresult += result;

        if((rv == 0) && (endresult == 0)) {
            schedule_index = amxd_object_get_index(schedule_obj);
        }
    }

    if(schedule_index == 0) {
        SAH_TRACEZ_INFO(ME, "Schedule not found");
        goto exit;
    }
    SAH_TRACEZ_INFO(ME, "Schedule found, ready to remove");

    amxd_trans_select_pathf(&trans, "Hosts.AccessControl.%i.Schedule", ac_index);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_del_inst(&trans, schedule_index, NULL);
    amxdstatus = amxd_trans_apply(&trans, hosts_manager_get_dm());
    when_failed_trace(amxdstatus, exit, ERROR, "Problem applying data model transaction - %i", amxdstatus);
exit:
    amxd_trans_clean(&trans);
    amxc_var_clean(&schedule);
    return amxdstatus;
}
