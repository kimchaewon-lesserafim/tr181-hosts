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
#include "dm_hosts_accescontrol.h"
#include "hosts_scheduler.h"

#include <gmap/gmap.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_object_expression.h>
#include <amxd/amxd_transaction.h>
#include <amxp/amxp_signal.h>
#include <amxp/amxp_slot.h>
#include <amxp/amxp_expression.h>
#include <amxb/amxb.h>

#include <amxo/amxo.h>
#include <amxo/amxo_mibs.h>
#include <amxo/amxo_save.h>


#include <amxd/amxd_transaction.h>
#include <debug/sahtrace_macros.h>

#define ME "hosts-accescontrol"

static void Block(const cstring_t phy_address) {
    amxd_object_t* ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);
    int rv = amxd_object_set_value(bool, ac_obj, "CurrectAccess", false);
    SAH_TRACEZ_ERROR(ME, "_BlockHost PhysAddress: %s - %i!", phy_address, rv);
exit:
    return;
}
static void Allow(const cstring_t phy_address) {
    amxd_object_t* ac_obj = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(ac_obj, exit, ERROR, "AccessControl for %s does not exist.", phy_address);
    int rv = amxd_object_set_value(bool, ac_obj, "CurrectAccess", true);
    SAH_TRACEZ_ERROR(ME, "_AllowHost PhysAddress: %s - %i!", phy_address, rv);
exit:
    return;
}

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
        start = atoi(amxc_string_get(&starttime, 0)) * 60 + atoi(amxc_string_get(&starttime, 3));
        new_start = atoi(amxc_string_get(&new_starttime, 0)) * 60 + atoi(amxc_string_get(&new_starttime, 3));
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
    start = atoi(starttime) * 60 + atoi(starttime);

    duration = amxd_object_get_value(int32_t, schedule, "Duration", NULL);

    SAH_TRACEZ_INFO(ME, "Time now: day %i - %i:%i", now_day, now->tm_hour, now->tm_min);
    SAH_TRACEZ_INFO(ME, "Time sched: day %i - %i:%i", day_number, atoi(starttime), atoi(starttime));

    if(now_day == day_number) {
        if(duration == 0) {
            end = (24 * 60);
        } else {
            end = start + (duration / 60);
        }

        if(((start <= now_time) && (now_time <= end))) {
            rv = 1;
        }
    }

    SAH_TRACEZ_INFO(ME, "start, end, now_time : %i - %i:%i", start, end, now_time);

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
        if(false == amxd_object_get_value(bool, ac_obj, "CurrectAccess", NULL)) {
            Allow(phy_address);
        }
        goto exit;
    }

    if(amxd_object_get_value(bool, ac_obj, "CurrectAccess", NULL)) {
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
        Allow(phy_address);
        break;
    case 2: // AccessPolicy = "ALLOW" 0 + CurrentAccess = "true" 2 + ScheduleActive = "false" 0
    case 7: // AccessPolicy = "DENY"  1 + CurrentAccess = "true" 2 + ScheduleActive = "true"  4
        Block(phy_address);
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
    amxc_string_setf(&allow_cmd, "ubus call Hosts AllowHost '{\\\"PhysAddress\\\":\\\"%s\\\"}'", phy_address);
    amxc_string_setf(&block_cmd, "ubus call Hosts BlockHost '{\\\"PhysAddress\\\":\\\"%s\\\"}'", phy_address);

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
    bool rv = false;
    amxc_string_t starttime;
    int start = 0;
    int duration = GET_INT32(args, "Duration");

    amxc_string_init(&starttime, 0);
    amxc_string_setf(&starttime, "%s", GET_CHAR(args, "StartTime"));
    start = atoi(amxc_string_get(&starttime, 0)) * 60 + atoi(amxc_string_get(&starttime, 3));

    if((start + duration / 60) <= (24 * 60)) {
        rv = true;
    }
    amxc_string_clean(&starttime);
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
        if(!(amxd_object_get_value(bool, ac_obj, "CurrectAccess", NULL))) {
            Allow(old_phy_address);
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
    bool currect_access = GETP_BOOL(event_data, "parameters.CurrectAccess");

    hosts_scheduler_remove_all_ac_schedules(phy_address);
    if(!currect_access) {
        Allow(phy_address);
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
    const cstring_t phy_address = GET_CHAR(amxd_object_get_param_value(ac_obj, "PhysAddress"), NULL);

    schedule = GETP_ARG(event_data, "parameters");
    hosts_scheduler_remove_ac_schedule(ac_obj, schedule);
    enforce_ac(phy_address);
}

// Validation Function
amxd_status_t _check_schedule_overlap(amxd_object_t* object,
                                      UNUSED amxd_param_t* param,
                                      UNUSED amxd_action_t reason,
                                      UNUSED const amxc_var_t* const args,
                                      UNUSED amxc_var_t* const retval,
                                      UNUSED void* priv) {
    amxd_status_t status = amxd_status_unknown_error;
    int rv = 0;
    amxd_object_t* temp_obj = NULL;
    amxc_var_t schedule;
    amxc_string_t schedule_alias;
    amxc_string_init(&schedule_alias, 0);
    amxc_var_init(&schedule);

    temp_obj = amxd_object_findf(object, ".^");
    amxd_object_get_params(object, &schedule, amxd_dm_access_public);
    amxc_string_setf(&schedule_alias, "%s", GET_CHAR(&schedule, "Alias"));

    amxd_object_for_each(instance, it, temp_obj) {
        amxd_object_t* scheduleobj = amxc_container_of(it, amxd_object_t, it);
        if(0 == amxc_string_search(&schedule_alias, GET_CHAR(amxd_object_get_param_value(scheduleobj, "Alias"), NULL), 0)) {
            break;
        }
        rv = check_schedule_overlap(scheduleobj, &schedule);
        if(rv != 0) {
            SAH_TRACEZ_INFO(ME, "OVERLAP DETECTED");
            goto exit;
        }
    }
    status = amxd_status_ok;
exit:
    amxc_string_clean(&schedule_alias);
    amxc_var_clean(&schedule);
    return status;
}
amxd_status_t _check_duration_in_day(amxd_object_t* object,
                                     UNUSED amxd_param_t* param,
                                     UNUSED amxd_action_t reason,
                                     UNUSED const amxc_var_t* const args,
                                     UNUSED amxc_var_t* const retval,
                                     UNUSED void* priv) {
    amxd_status_t status = amxd_status_unknown_error;
    amxc_var_t schedule;
    amxc_string_t starttime;
    amxc_var_init(&schedule);
    amxc_string_init(&starttime, 0);

    amxd_object_get_params(object, &schedule, amxd_dm_access_public);

    amxc_string_setf(&starttime, "%s", GET_CHAR(&schedule, "StartTime"));

    if(amxc_string_search(&starttime, ":", 0) != 2) {
        status = amxd_status_ok;
    } else if(check_duration_limit(&schedule)) {
        status = amxd_status_ok;
    }

    amxc_string_clean(&starttime);
    amxc_var_clean(&schedule);
    return status;
}

amxd_status_t _check_is_empty_or_in(amxd_object_t* object,
                                    amxd_param_t* param,
                                    amxd_action_t reason,
                                    const amxc_var_t* const args,
                                    amxc_var_t* const retval,
                                    void* priv) {
    amxd_status_t rv = amxd_status_unknown_error;

    rv = amxd_action_param_check_is_in(object, param, reason, args, retval, priv);

    if(rv != amxd_status_ok) {
        const char* input = amxc_var_constcast(cstring_t, args);
        if((input == NULL) || (*input == 0)) {
            rv = amxd_status_ok;
        }
    }

    return rv;
}

// Datamodel methods
amxd_status_t _blockHost(UNUSED amxd_object_t* object,
                         UNUSED amxd_function_t* func,
                         amxc_var_t* args,
                         UNUSED amxc_var_t* ret) {
    const cstring_t phy_address = GET_CHAR(args, "PhysAddress");
    Block(phy_address);
    return 0;
}

amxd_status_t _allowHost(UNUSED amxd_object_t* object,
                         UNUSED amxd_function_t* func,
                         amxc_var_t* args,
                         UNUSED amxc_var_t* ret) {
    const cstring_t phy_address = GET_CHAR(args, "PhysAddress");
    Allow(phy_address);
    return 0;
}

amxd_status_t _scheduleAccesControl(UNUSED amxd_object_t* object,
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
        when_null_trace(ac_obj, exit, ERROR, "can not add AccesControl Object - %i", amxdstatus);
        amxdstatus = amxd_object_set_value(cstring_t, ac_obj, "AccessPolicy", GET_CHAR(args, "AccessPolicy"));
        when_failed_trace(amxdstatus, exit, ERROR, "can not add AccesControl AccessPolicy Parameter - %i", amxdstatus);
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

amxd_status_t _removeAccesControl(UNUSED amxd_object_t* object,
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

amxd_status_t _addscheduleAccesControl(amxd_object_t* object,
                                       amxd_function_t* func,
                                       amxc_var_t* args,
                                       amxc_var_t* ret) {
    return _scheduleAccesControl(object, func, args, ret);
}

amxd_status_t _removeScheduleAccesControl(UNUSED amxd_object_t* object,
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
