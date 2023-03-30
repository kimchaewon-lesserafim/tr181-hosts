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

static int check_schedule_overlap(amxd_object_t* schedule, amxc_var_t* args) {
    int rv = 0;
    int day_number = 7;
    int new_day_number = 7;
    int duration = 0;
    int new_duration = 0;
    int start = 0;
    int new_start = 0;
    int end = 0;
    int new_end = 0;
    amxc_string_t day;
    amxc_string_t starttime;
    amxc_string_t new_starttime;
    amxc_string_init(&day, 0);
    amxc_string_init(&starttime, 0);
    amxc_string_init(&new_starttime, 0);

    amxc_string_setf(&day, "%s", GET_CHAR(args, "Day"));
    new_day_number = day_string_to_number(&day);
    amxc_string_setf(&day, "%s", GET_CHAR(amxd_object_get_param_value(schedule, "Day"), NULL));
    day_number = day_string_to_number(&day);
    amxc_string_setf(&starttime, "%s", GET_CHAR(amxd_object_get_param_value(schedule, "StartTime"), NULL));
    amxc_string_setf(&new_starttime, "%s", GET_CHAR(args, "StartTime"));

    duration = amxd_object_get_value(int32_t, schedule, "Duration", NULL);
    new_duration = GET_INT32(args, "Duration");

    if(new_day_number == day_number) {
        start = time_string_to_minutes(amxc_string_get(&starttime, 0));
        when_false_trace((start >= 0), exit, ERROR, "Time is not formed as expected");
        new_start = time_string_to_minutes(amxc_string_get(&new_starttime, 0));
        when_false_trace((new_start >= 0), exit, ERROR, "Time is not formed as expected");
        if(duration == 0) {
            end = (24 * 60);
        } else {
            end = start + (duration / 60);
        }
        if(new_duration == 0) {
            new_end = (24 * 60);
        } else {
            new_end = new_start + (new_duration / 60);
        }

        if(((start <= new_start) && (new_start <= end)) || ((start <= new_end) && (new_end <= end)) || ((new_start <= start) && (start <= new_end)) || ((new_start <= end) && (end <= new_end))) {
            rv = 1;
        }
    }

    SAH_TRACEZ_INFO(ME, "Time schedules: Day %i - %i & Time: %s - %s & Duration %i - %i", new_day_number, day_number, amxc_string_get(&new_starttime, 0), amxc_string_get(&starttime, 0), new_duration, duration);
exit:
    amxc_string_clean(&day);
    amxc_string_clean(&starttime);
    amxc_string_clean(&new_starttime);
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

    SAH_TRACEZ_INFO(ME, "minutes since midnight: time-start, time-end, time-now : %i -> %i -- %i", start, end, now_time);
exit:
    amxc_string_clean(&day);
    return rv;
}

static int enforce_ac(const cstring_t phy_address) {
    int rv = 0;
    amxd_object_t* ac_obj = NULL;
    amxd_object_t* temp_obj = NULL;
    amxc_string_t allow;
    amxc_var_t schedule;
    amxc_ts_t now;
    struct tm tmp;
    int enforce = 0;
    const cstring_t policy = NULL;

    amxc_var_init(&schedule);
    amxc_string_init(&allow, 0);
    amxc_string_setf(&allow, "Allow");

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);
    temp_obj = amxd_object_findf(ac_obj, ".Schedule.");

    amxc_ts_now(&now);
    amxc_ts_to_tm_local(&now, &tmp);

    policy = GET_CHAR(amxd_object_get_param_value(ac_obj, "AccessPolicy"), NULL);

    if(false == amxd_object_get_value(bool, ac_obj, "Enable", NULL)) {
        if(false == amxd_object_get_value(bool, ac_obj, "CurrentAccess", NULL)) {
            rv = hosts_accesscontroller_allow_host(phy_address);
            when_failed_trace(rv, exit, ERROR, "Allow Host PhysAddress: %s - %i!", phy_address, rv);
        }
        goto exit;
    }

    if(amxd_object_get_value(bool, ac_obj, "CurrentAccess", NULL)) {
        enforce += 2;
    }

    if(amxc_string_search(&allow, policy, 0) != 0) {
        enforce += 1;
    }

    amxd_object_for_each(instance, it, temp_obj) {
        amxd_object_t* schedule_obj = amxc_container_of(it, amxd_object_t, it);
        rv = check_schedule_active(schedule_obj, &tmp);
        if((rv != 0) && (amxd_object_get_value(bool, schedule_obj, "Enable", NULL))) {
            enforce += 4;
            break;
        }
    }

    switch(enforce) {
    case 1: // AccessPolicy = "DENY"  1 + CurrentAccess = "false" 0 + ScheduleActive = "false" 0
    case 4: // AccessPolicy = "ALLOW" 0 + CurrentAccess = "false" 0 + ScheduleActive = "true"  4
        rv = hosts_accesscontroller_allow_host(phy_address);
        when_failed_trace(rv, exit, ERROR, "Allow Host PhysAddress: %s - %i!", phy_address, rv);
        break;
    case 2: // AccessPolicy = "ALLOW" 0 + CurrentAccess = "true" 2 + ScheduleActive = "false" 0
    case 7: // AccessPolicy = "DENY"  1 + CurrentAccess = "true" 2 + ScheduleActive = "true"  4
        rv = hosts_accesscontroller_block_host(phy_address);
        when_failed_trace(rv, exit, ERROR, "Block Host PhysAddress: %s - %i!", phy_address, rv);
        break;
    default:
        break;
    }

exit:
    amxc_var_clean(&schedule);
    amxc_string_clean(&allow);
    return 0;
}

static int set_ac_commands(const cstring_t phy_address) {
    amxc_string_t allow;
    amxc_string_t allow_cmd;
    amxc_string_t block_cmd;
    amxd_object_t* ac_obj = NULL;
    const cstring_t policy = NULL;

    amxc_string_init(&allow_cmd, 0);
    amxc_string_init(&block_cmd, 0);
    amxc_string_init(&allow, 0);

    ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);

    policy = GET_CHAR(amxd_object_get_param_value(ac_obj, "AccessPolicy"), NULL);

    amxc_string_setf(&allow, "Allow");
    amxc_string_setf(&allow_cmd, "ubus call Hosts allowHost '{\\\"PhysAddress\\\":\\\"%s\\\"}'", phy_address);
    amxc_string_setf(&block_cmd, "ubus call Hosts blockHost '{\\\"PhysAddress\\\":\\\"%s\\\"}'", phy_address);

    if(amxc_string_search(&allow, policy, 0) == 0) {
        amxd_object_set_value(cstring_t, ac_obj, "StartCommand", amxc_string_get(&allow_cmd, 0));
        amxd_object_set_value(cstring_t, ac_obj, "EndCommand", amxc_string_get(&block_cmd, 0));
    } else {
        amxd_object_set_value(cstring_t, ac_obj, "StartCommand", amxc_string_get(&block_cmd, 0));
        amxd_object_set_value(cstring_t, ac_obj, "EndCommand", amxc_string_get(&allow_cmd, 0));
    }
    amxc_string_clean(&allow_cmd);
    amxc_string_clean(&block_cmd);
    amxc_string_clean(&allow);
exit:
    return 0;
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
    set_ac_commands(phy_address);
    enforce_ac(phy_address);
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
    set_ac_commands(new_phy_address);

    if((old_phy_address != NULL)) {
        if(!(amxd_object_get_value(bool, ac_obj, "CurrentAccess", NULL))) {
            hosts_accesscontroller_allow_old_host(old_phy_address);
            hosts_accesscontroller_block_host(new_phy_address);
        }
        hosts_scheduler_remove_all_ac_schedules(old_phy_address);
    }

    hosts_scheduler_remove_all_ac_schedules(new_phy_address);
    if(enable) {
        hosts_scheduler_add_all_ac_schedules(ac_obj);
    }

    enforce_ac(new_phy_address);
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
}

void _ac_event_schedule_added(UNUSED const cstring_t const event_name,
                              const amxc_var_t* const event_data,
                              UNUSED void* const priv) {
    amxd_object_t* schedule_obj = amxd_dm_findf(hosts_manager_get_dm(), "%s%i.", GET_CHAR(event_data, "path"), GET_INT32(event_data, "index"));
    amxd_object_t* ac_obj = amxd_object_findf(schedule_obj, ".^.^");

    const cstring_t phy_address = GET_CHAR(amxd_object_get_param_value(ac_obj, "PhysAddress"), NULL);

    hosts_scheduler_add_schedule(schedule_obj);

    enforce_ac(phy_address);
}
void _ac_event_schedule_changed(UNUSED const cstring_t const event_name,
                                const amxc_var_t* const event_data,
                                UNUSED void* const priv) {
    const cstring_t day = NULL;
    const cstring_t starttime = NULL;
    const cstring_t phy_address = NULL;
    amxc_var_t* duration = NULL;
    amxc_var_t* data = NULL;
    amxc_var_t schedule;
    amxd_object_t* schedule_obj = amxd_dm_findf(hosts_manager_get_dm(), "%s.", GET_CHAR(event_data, "path"));
    amxd_object_t* ac_obj = amxd_object_findf(schedule_obj, ".^.^");

    amxc_var_init(&schedule);
    amxd_object_get_params(schedule_obj, &schedule, amxd_dm_access_public);

    phy_address = GET_CHAR(amxd_object_get_param_value(ac_obj, "PhysAddress"), NULL);
    duration = GETP_ARG(event_data, "parameters.Duration");
    day = GETP_CHAR(event_data, "parameters.Day.from");
    starttime = GETP_CHAR(event_data, "parameters.StartTime.from");

    if(duration != NULL) {
        data = GET_ARG(&schedule, "Duration");
        amxc_var_set(int32_t, data, GETP_INT32(event_data, "parameters.Duration.from"));
    }
    if(day != NULL) {
        data = GET_ARG(&schedule, "Day");
        amxc_var_set(cstring_t, data, day);
    }
    if(starttime != NULL) {
        data = GET_ARG(&schedule, "StartTime");
        amxc_var_set(cstring_t, data, starttime);
    }
    hosts_scheduler_change_schedule(schedule_obj, &schedule);

    enforce_ac(phy_address);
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
    enforce_ac(phy_address);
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
    int schedule_index = 0;
    int schedule_obj_index = 0;
    bool schedule_obj_status = false;
    bool duration_limit = false;
    amxd_object_t* temp_obj = NULL;
    amxc_var_t schedule;
    amxc_var_init(&schedule);

    temp_obj = amxd_object_findf(object, ".^");
    schedule_index = amxd_object_get_index(object);
    amxd_object_get_params(object, &schedule, amxd_dm_access_public);

    if(false == GET_BOOL(&schedule, "Enable")) {
        status = amxd_status_ok;
        goto exit;
    }
    rv = time_string_to_minutes(GET_CHAR(&schedule, "StartTime"));
    when_false_trace((rv >= 0), exit, ERROR, "Time is not formed as expected");

    amxd_object_for_each(instance, it, temp_obj) {
        amxd_object_t* schedule_obj = amxc_container_of(it, amxd_object_t, it);

        schedule_obj_status = amxd_object_get_value(bool, schedule_obj, "Enable", NULL);
        schedule_obj_index = amxd_object_get_index(schedule_obj);

        if((true == schedule_obj_status) && (schedule_obj_index != schedule_index)) {
            SAH_TRACEZ_INFO(ME, "Checking overlap between %i and %i", schedule_obj_index, schedule_index);
            rv = check_schedule_overlap(schedule_obj, &schedule);
            when_failed_trace(rv, exit, ERROR, "Active overlap detected between %s and %s", GET_CHAR(&schedule, "Alias"), GET_CHAR(amxd_object_get_param_value(schedule_obj, "Alias"), NULL));
        }
    }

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
    return 0;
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
    return 0;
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
